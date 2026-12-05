# ADR-002: Beanconqueror integration route

Status: **route 1 proven with sample brews on the user's phone (2026-10-06)**, using a
side-loaded build newer than 8.7.0. The Play Store 8.7.0 release doesn't have it yet.

Source: Beanconqueror `8fd93502` (2026-10-05, `v8.7.0-87`). The user runs
**Android, Beanconqueror 8.7.0** (reported 2026-10-05), so route 1 is not available on
that install yet.

## Option B (LAN bridge): not available

Beanconqueror has no HTTP server or LAN listener. The WebSocket code in the repo is a
client used by barista mode and the Sanremo machine. Nothing in it can receive a brew over
the LAN. Option B would need a bridge that Beanconqueror doesn't have.

## Candidate routes

### 1. `beanconqueror://ADD_BREW` brew handoff (preferred, but unreleased)

- Added 2026-09-21 (`6d7d1a31`). It is **not in v8.7.0**, the latest tag, so it only works
  with a build newer than 8.7.0.
- Wire format: envelope JSON (`src/interfaces/brew/IHandoff.ts`, schema `v: 1`) → gzip →
  unpadded base64url → split into chunks of ≤400 characters:
  `beanconqueror://ADD_BREW?len=<total>&shareBrew0=…&shareBrew1=…`
- Required fields: `brew.date` (ISO 8601), `waterIn` (ml), `beverageOut` (g),
  `brewTime`, `preparationMethod`, `note`, `imported{source,sourceName,schema}`.
  Optional: `doseIn`, `temperature`, `grindSize`, `grinderName`, `rating`, `bloomTime`,
  and `flow` (a delta-coded weight series in decigrams).
- Bean, grinder and preparation are matched **by name** against the user's entries,
  with a fallback when there's no unique match.
- **No de-duplication.** The envelope has no brew ID, so sending the same brew twice
  creates two brews. Sprint 4's "no duplicates" requirement has to be met on the Console side.
- Transport from the Console: show the URL as a QR code and scan it with the phone
  camera (both iOS and Android register the `beanconqueror` scheme). The gzip+base64
  size of a summary-only brew should fit in a QR code; a full flow series probably won't
  (**pending**).

### 2. visualizer.coffee share code (released, needs internet)

`beanconqueror://VISUALIZER_SHARE` is in v8.7.0. Beanconqueror pulls the shot from
`https://visualizer.coffee/api/shots/shared`. That route needs a cloud account and internet
on both devices, and the data is espresso-shaped. Fallback only.

### 3. Manual entry

Always works, and serves as the baseline.

## Spike progress (route 1)

- Side-by-side test app: a debug APK built from `8fd93502` in a separate worktree
  `third_party/beanconqueror-side/` (gitignored). Its app ID is `com.beanconqueror.app.coffeeconsole`
  and its label is "BC dev", so it installs next to the Play Store app and doesn't touch it.
  It uses upstream's CI steps (`.github/workflows/android_nightly.yml`) with JDK 21 (mise
  temurin-21), the Android SDK in `~/Android/Sdk` and pnpm 10.
- Sample links come from `scripts/bc-handoff.py`. A summary-only brew is a 435-character
  URL; adding a 181-point synthetic flow trace makes it 542 characters. Both fit in a QR
  code, and both pass upstream's `brew-handoff.decoder.ts` (run under Node). A real noisy
  trace will compress worse, so its size is still **pending**.
- Phone import (user, 2026-10-06, Android, BC dev): **both sample QR codes, with and
  without the flow trace, imported.** Scanning with the camera opened BC dev.
  Before an import works, the app needs at least one bean and one preparation method
  (`canImportBrewIfNotShowMessage`). The user checked the imported brews against the values sent and reported that
  it "worked for both cases".
- Side effect: after the import, BC dev keeps showing "ZIP file could not be saved".
  The likely cause is the automatic-backup sanity check in
  `uiStorage.hasCorruptedData()`, which treats "brews > 0 but no grinder" as corrupted
  data and skips the backup. The import doesn't require a grinder, so a fresh install
  that receives a brew without `grinderName` lands in exactly that state. Adding a grinder
  should clear it (**pending confirmation**). This is an upstream edge case, not data
  loss. The Console should also always send `grinderName`.

## Field mapping (from `BrewImportService.build()`, checked on the phone)

| Envelope | Beanconqueror brew |
| --- | --- |
| `doseIn.value` | `grind_weight` |
| `waterIn.value` | `brew_quantity` (ML) |
| `beverageOut.value` | `brew_beverage_quantity` (GR) |
| `brewTime` (s, fractional) | `brew_time` + `brew_time_milliseconds` |
| `temperature` | `brew_temperature` |
| `grindSize` | `grind_size` |
| `bloomTime`, `firstDripTime` | `coffee_blooming_time`, `coffee_first_drip_time` |
| `rating` | `rating`, clamped to the user's rating scale |
| `date` | `config.unix_timestamp` |
| `bean.name`, `grinderName`, `preparationMethod` | linked by unique name; otherwise a fallback, with a note added |
| `note` | `note` (plus any matching notes) |
| `flow` | saved as the brew's flow-profile graph |

## Manual steps and limitations

- Phone: install the newer build (for now), and create at least one bean, brew method and
  grinder in it.
- Each brew: scan the Console's QR code with the camera and choose Beanconqueror.
- Nothing de-duplicates, so the Console must track what has been delivered.
- A real flow trace will make the QR code bigger, so the size has to be checked with real data.

## Next step (superseded)

Send one hand-built sample brew through route 1 on the user's phone and record what
lands in Beanconqueror (field mapping, manual steps, limitations).
