# ICB Coffee Console

A touchscreen companion for manual specialty coffee brewing.

**v0.1 developer preview — not a production firmware release.** A clean CI build and limited real-board USB-only checks passed on 6 December 2026; other [release gates](docs/release-checklist.md), including scale reconnect and account isolation, remain incomplete. Do not distribute or describe a build as production-tested.

## Features

- Guided recipes, live weight and flow rate with a compatible BLE scale.
- Manual brewing timer, audio cues, local brew records and ratings.
- Wi-Fi setup, screen settings, SD recipes and RTC clock.
- ICB account link (QR code) and your ICB coffee collection.
- Battery indicator, low-battery warning and automatic shut-off before the cell runs flat.
- Target: Waveshare ESP32-S3-Touch-LCD-4.3C (800×480 capacitive touch, 16 MB flash, 8 MB PSRAM). Not the 4.3B or similar boards.
- Felicita Parallel is the prototype's tested BLE scale. Other scales are not yet supported; disconnect phone apps before pairing.

This is the ICB build: ICB brand fonts (Gambetta, Ranade), brewer pictures, screensaver images and 15 ICB recipes are included (see [third-party provenance](THIRD_PARTY.md)). A default build is unsigned, flashed over USB, with no Wi-Fi upload server. Signed release builds and the developer Wi-Fi push are described in [Wi-Fi updates](docs/ota.md); updates fetched from ICB are planned. Technical notes: [brew engine](docs/brew-engine.md), [Felicita protocol](docs/felicita-protocol.md), [hardware bring-up](docs/hardware-bringup.md), [toolchain](docs/toolchain.md).

## Bluetooth scale compatibility

| Scale | Status |
| --- | --- |
| **Felicita Parallel** | Prototype hardware-tested; public firmware still in developer preview |
| BOOKOO Mini and Ultra, Timemore DOT (and reportedly Basic 3), older Timemore "Timemore Scale" models | **Decoder only — not supported yet** (untested; the Console does not connect to them) |
| Decent / Half Decent | **Planned — not supported yet** |
| Acaia Lunar / Pearl / Pyxis, DiFluid Microbalance, Varia AKU | **Research — not supported yet** |

See the [full compatibility matrix and development roadmap](docs/bluetooth-scales.md) or [volunteer to test your scale](https://github.com/3lokai/icb-coffee-console/issues/9). Other BLE models must not be assumed compatible.

## Build your own

1. [Hardware and BOM](docs/hardware.md)
2. [Build and installation](docs/install.md)
3. [Recipes and SD assets](docs/recipes.md)
4. [Hardware validation and release checklist](docs/release-checklist.md)

See [contributing](CONTRIBUTING.md) for scale support, hardware and recipes. Third-party components retain their own terms; see [third-party provenance](THIRD_PARTY.md). Original project code is licensed under Apache-2.0 (see LICENSE); third-party code and assets retain their applicable terms. Third-party provenance review and hardware validation remain release gates. Do not distribute candidate binaries as tested releases.
