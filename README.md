# ICB Coffee Console

A touchscreen companion for manual specialty coffee brewing.

**v0.1 developer preview — untested source candidate.** This is not yet a tested firmware release. Do not flash until the clean build and hardware checklist passes.

## Features

- Guided recipes, live weight and flow rate with a compatible BLE scale.
- Manual brewing timer, audio cues, local brew records and ratings.
- Wi-Fi setup, screen settings, SD recipes and RTC clock.
- Target: Waveshare ESP32-S3-Touch-LCD-4.3C (800×480 capacitive touch, 16 MB flash, 8 MB PSRAM). Not the 4.3B or similar boards.
- Felicita Parallel is the prototype's tested BLE scale. Other scales are not yet supported; disconnect phone apps before pairing.

This candidate uses LVGL's bundled Montserrat fonts, USB flashing, and optional user-provided images. The original private artwork, development notes, history, and factory dumps are not included. ICB account/catalogue integration is experimental and disabled by default. The Wi-Fi firmware/file upload server is disabled.

## Build your own

1. [Hardware and BOM](docs/hardware.md)
2. [Build and installation](docs/install.md)
3. [Recipes and SD assets](docs/recipes.md)
4. [Hardware validation and release checklist](docs/release-checklist.md)

See [contributing](CONTRIBUTING.md) for scale support, hardware and recipes. Third-party components retain their own terms; see [third-party provenance](THIRD_PARTY.md). Original project code is licensed under Apache-2.0 (see LICENSE); third-party code and assets retain their applicable terms. Third-party provenance review and hardware validation remain release gates. Do not distribute candidate binaries as tested releases.
