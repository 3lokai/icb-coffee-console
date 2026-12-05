# Wi-Fi updates and file uploads

A developer's own board takes new firmware and SD card files over Wi-Fi from
`scripts/push.py`. USB flashing always works and stays the recovery path. Boards in other
people's homes don't use this: they will fetch signed updates from ICB (planned).

## Build modes

| Build | How | Signed | Push server |
|---|---|---|---|
| DIY / CI (default) | `idf.py build` | no | no |
| Release (boards that get ICB updates) | `idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.release" reconfigure`, then `idf.py build` | yes, `secrets/ota_signing_key.pem` | no |
| Developer board | release setup plus `CONFIG_COFFEE_DEV_PUSH=y` in `sdkconfig` | yes | yes, needs `secrets/push_token` |

`sdkconfig` is gitignored, so these choices stay on your machine; a fresh clone is DIY. Never
enable the signature options without the key: ESP-IDF stops an app at boot that is built to
check update signatures but isn't signed itself (verified on hardware, 2026-12-06).

## Daily use

```sh
. ~/esp/esp-idf-v6.0.2/export.sh && idf.py build          # developer board: signed
scripts/push.py firmware                                     # installs it, the Console restarts
/usr/bin/python3 scripts/make-sd-assets.py                   # pictures + recipes -> build-sd/coffee
scripts/push.py files && scripts/push.py restart             # copy them to /sdcard/coffee
scripts/push.py delete recipes/old.json                      # remove one card file
scripts/push.py info                                         # running version and slot
```

The Console's address comes from `--host`, `$COFFEE_CONSOLE_HOST` or `secrets/push_host`, else
`coffee-console.local`: dev builds announce that name over mDNS (since 2026-12-05), so a new IP
from the router doesn't matter. Networks that block mDNS (guest Wi-Fi, client isolation) need
the IP; the Wi-Fi line on Settings → Diagnostics shows it. One dev board per network: two would
claim the same name.

## Developer builds only

The push server is a developer tool: it takes firmware, SD files, screenshots and remote taps
from anyone with the password, and that password is compiled in, so every board built with it
shares it. It is built in only with `CONFIG_COFFEE_DEV_PUSH=y` (`idf.py menuconfig` → Coffee
Console, or add the line to `sdkconfig`), **off by default**, and the build stops if the option
is on without `secrets/push_token`. Client boards never get it; they will pull signed updates
from ICB instead (planned).

## Safeguards

- **Never during a brew.** Firmware and restart requests are refused (409) while a guided brew
  (dose or running), a finished brew not yet saved or discarded, or the manual timer is active. During an install a full-screen notice
  swallows touches, so no brew can start before the restart. File uploads are allowed any time:
  pictures and recipes are only read at boot and when the screensaver starts.
- **Signed firmware** (release and developer builds, `sdkconfig.release`). Builds are signed with
  `secrets/ota_signing_key.pem` (RSA-3072, Secure Boot V2 scheme,
  `CONFIG_SECURE_SIGNED_APPS_NO_SECURE_BOOT`). The running app installs an update only if it is
  signed with the same key as itself. Unsigned DIY builds have no update path except USB. No eFuses are burned and hardware
  secure boot stays off, so USB flashing is unaffected.
- **Rollback** (every build). `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`: new firmware boots on trial and confirms
  itself after running 10 s (`push_confirm_boot()`). If it crashes or resets before that, the
  bootloader goes back to the previous firmware.
- **Password.** Every request carries `X-Console-Token`, matching `secrets/push_token` at build
  time (dev builds only, see above). Plain HTTP on the home
  network: someone sniffing the Wi-Fi could read the password and push files, but not firmware
  (signature).
- **Files stay in one folder.** Uploads and deletes go only to `/sdcard/coffee/{brewers,saver,recipes}/<path>`
  (letters, digits, `._-/`, no `..`; saved brews in `brews/` can't be touched remotely), at most 4 MB, written to `<file>.part` first and renamed when complete.

## Secrets (`secrets/`, gitignored)

| File | Made with | If lost |
|---|---|---|
| `ota_signing_key.pem` | `espsecure generate-signing-key --version 2 --scheme rsa3072 secrets/ota_signing_key.pem` | Wi-Fi updates stop being accepted. Make a new key, flash once over USB; the new key is trusted from then on |
| `push_token` | `python -c "import secrets; print(secrets.token_urlsafe(24), end='')" > secrets/push_token` | Make a new one and flash once over USB |
| `push_host` | the Console's IP, optional | |

Keep a copy of `secrets/` off this machine together with the factory backup.

## Flash layout (`partitions.csv`)

| Name | Offset | Size |
|---|---|---|
| nvs | 0x9000 | 24 KB (unchanged, so Wi-Fi and display settings survived the change) |
| otadata | 0xF000 | 8 KB |
| phy_init | 0x11000 | 4 KB |
| ota_0 | 0x20000 | 4 MB |
| ota_1 | 0x420000 | 4 MB |
| free | 0x820000 | ~7.9 MB, for Sprint 3 brew storage |

Switching from the old single 2 MB `factory` layout needed one USB flash (bootloader, partition
table, otadata, app); `idf.py flash` writes all of them.

## Endpoints (`main/push.c`)

`GET /info` (version, slot, `battery_mv`: smoothed VBAT, 0 before the first reading), `POST /firmware`, `PUT /files/<path>`, `DELETE /files/<path>`, `POST /restart`.

## Verified on hardware (2026-11-21)

- One USB flash to the new layout: booted from `ota_0`; Wi-Fi credentials in NVS survived.
- `push.py files`: 26 files (8 brewer pictures, 15 recipes, 3 backgrounds) in 21 s; after
  `push.py restart` the log showed `20 recipes (5 bundled)` and no skipped files.
- Wrong password: 401. Path `../../etc`: 400.
- `push.py firmware`: 1.77 MB in 12 s; came back as `c0636bd` from `ota_1`.
- Rollback: a signed build that aborts at boot was accepted, crashed, and the board returned to
  `c0636bd` within 8 s. otadata afterwards: `ota_0` ABORTED, `ota_1` VALID.
- Signature: the unsigned image and an image signed with another key were both refused
  (`ESP_ERR_OTA_VALIDATE_FAILED`); the running firmware was unchanged.
- Pending: the 409 refusal while a brew or the manual timer runs (needs a tap on the device).

## Screenshots

`scripts/push.py screenshot <name>` saves what is on screen right now to `screenshots/<name>.png`
(800×480, gitignored). The Console renders the active screen with `lv_snapshot` and blends the
top layer (battery, notices) over it; it works during a brew and holds the display for one frame's
render. Same password as updates.
`scripts/push.py tap X Y` presses the screen at X, Y through a second, server-only pointer, so a
screenshot tour can be driven from the PC.
`scripts/screenshot_tour.py` walks every screen with tap + screenshot (a no-scale brew it discards
at the end); `screenshot_tour.py settings` redoes only the Settings pages.

`scripts/push.py ls [dir/]` and `get <file>` read the card over Wi-Fi (for example `get battery.csv`).
`delete` also removes a saved brew from `brews/`; brews can never be written remotely.
