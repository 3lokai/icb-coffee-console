# CLAUDE.md

Guidance for Claude Code in this repository. Machine-specific details (serial port, test
devices, local paths) are in `CLAUDE.local.md`, which is gitignored.

## What this is

ICB Coffee Console: ESP-IDF + LVGL firmware for the **Waveshare ESP32-S3-Touch-LCD-4.3C**
(not 4.3 or 4.3B): 16 MB flash, 8 MB octal PSRAM, 800×480 RGB LCD, GT911 touch, microSD. A
touchscreen companion for manual coffee brewing: guided recipes, live weight and flow from a
Felicita BLE scale, timer, audio cues, brew records, ICB account and coffee collection.

Since 2026-12-06 this public repo is the only one in use; the private prototype repo
(coffee-dashboard) is archived. Its history, PRD and sprint notes stay there.

**Pinned versions:** ESP-IDF **v6.0.2** (`. ~/esp/esp-idf-v6.0.2/export.sh`), BSP
`waveshare/esp32_s3_touch_lcd_4_3c` **3.0.1**, LVGL 9.4.0, everything pinned in
`main/idf_component.yml` and `dependencies.lock`. Don't switch versions to get past a build
failure. The BSP is a local copy in `components/waveshare__esp32_s3_touch_lcd_4_3c/` (RGB bounce
buffers on, which fixed flicker; see its `COFFEE_CONSOLE_PATCH.md`). Edit that copy, never
`managed_components/`.

## Build modes (docs/ota.md)

- **Default / DIY / CI:** `idf.py build`. Unsigned, no Wi-Fi push server. CI must keep
  building with no secrets.
- **Release:** `idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.release" reconfigure`
  then `idf.py build`. Signed with `secrets/ota_signing_key.pem`; the app then accepts only
  updates signed with that key. Never turn on the signature options without the key: an app
  built to check signatures but unsigned aborts at boot.
- **Developer board:** release setup plus `CONFIG_COFFEE_DEV_PUSH=y` in `sdkconfig`. Adds the
  push server (`main/push.c`, password `secrets/push_token`) and mDNS `coffee-console.local`.
  `scripts/push.py` sends firmware/SD files, screenshots, taps; refused during a brew; rollback
  if new firmware doesn't confirm itself within 10 s. Never ship it to other people's boards.
- Customer updates will be pulled from ICB (planned, not built).

Flash layout: two 4 MB app slots (`ota_0`/`ota_1`). `idf.py app-flash` writes `ota_0`; check
the boot log for which version actually started.

## Host tests

```sh
cc -std=c11 -Wall -Imain test/brew_test.c main/brew.c main/recipes.c main/flow.c -lm -o /tmp/brew_test && /tmp/brew_test
cc -std=c11 -Wall -Imain test/battery_test.c main/battery.c -o /tmp/battery_test && /tmp/battery_test
cc -std=c11 -Wall -Imain test/flow_test.c main/flow.c -lm -o /tmp/flow_test && /tmp/flow_test
cc -std=gnu11 -Wall -Wextra -Imain test/bag_usage_test.c main/bag_usage.c -o /tmp/bag_usage_test && /tmp/bag_usage_test
cc -std=c11 -Wall -Imain test/ascii_fold_test.c main/ascii_fold.c -o /tmp/ascii_test && /tmp/ascii_test
cc -std=c11 -Wall -Wextra -Werror -Imain test/scale_protocols_test.c main/scale_protocols.c -o /tmp/scale_protocols_test && /tmp/scale_protocols_test
cc -std=c11 -Wall -Imain -Imanaged_components/espressif__cjson/cJSON test/recipe_json_test.c main/recipe_json.c main/brew.c managed_components/espressif__cjson/cJSON/cJSON.c -lm -o /tmp/recipe_json_test && /tmp/recipe_json_test
cc -std=c11 -Wall -Imain -Imanaged_components/espressif__cjson/cJSON test/bags_test.c main/bags.c main/ascii_fold.c managed_components/espressif__cjson/cJSON/cJSON.c -lm -o /tmp/bags_test && /tmp/bags_test
```

## Where things are

- Brew engine: `main/brew.c`, `main/recipes.c`, spec `docs/brew-engine.md`. Brew screen and
  cues: `main/brew_ui.c`, `main/audio.c` (speaker only; the mic is never used).
- Scale: `main/scale.c`, `main/flow.c`, protocol `docs/felicita-protocol.md`.
- Display, screensaver, screen off, battery indicator and low-battery handling:
  `main/display_ui.c`; battery curve `main/battery.c` (from a measured discharge run).
- Settings > Connections (`main/connect_ui.c`), clock/RTC (`main/clock.c`), ICB account
  (`main/icb_account.c`, `docs/icb-device-login.md`) and coffee collection
  (`main/coffee_collection.c`) against `https://api.indiancoffeebeans.com/v1/console/*`.
- SD card: pictures and recipes under `/sdcard/coffee/` (`main/assets.c`,
  `main/recipe_store.c`, parser `main/recipe_json.c`). Sources in `assets/`;
  `scripts/make-sd-assets.py` builds `build-sd/coffee/`. Missing card or file = text only.
- Brew records: `main/brew_records.c`, JSON in `/sdcard/coffee/brews/`.
- UI uses the ICB brand (`main/brand.c`, fonts in `main/fonts/` from `scripts/gen-fonts.py`),
  never Montserrat. New buttons default to filled primary; `brand_outline()`/`brand_card()`
  otherwise. Mockups in `docs/mockups/`. Upright screen only.

## Product rules

- AI may suggest recipes; it never controls a brew. Brewing works with no network.
- Recipes and brewers are data, run by one generic state machine. Validate every recipe.
- Losing Wi-Fi never interrupts a brew.
- Beanconqueror is the system of record for history (`ADD_BREW` QR handoff, ADR-002).
- The Console owns the scale's BLE link (ADR-001); never design for two clients.
- Dark, appliance-like UI with large touch targets.

## Hard rules

- Take pins and configuration from the official 4.3C repo, BSP or schematic; never guess or
  reuse 4.3/4.3B settings.
- Erase flash only when required. Never format the SD card or overwrite files on it without
  asking. Flashing the app is routine; explain anything else destructive and ask first.
- Never commit `secrets/`, `sdkconfig`, flash dumps, `.venv*/` or build outputs. This repo is
  public: no MAC addresses, IPs, serial paths, personal details or keys in tracked files.
- Keep docs honest: unverified items are "pending"; never record a result that wasn't observed.
  Behaviour judged by eye or ear needs the owner's confirmation.
