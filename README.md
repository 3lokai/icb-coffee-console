# ICB Coffee Console

**A little brewing companion for people who take their coffee seriously (but still want to enjoy making it).**

An open-source, touchscreen coffee console built with an **ESP32-S3** — no Raspberry Pi required. Pick a brewer and a recipe, follow the pours and pauses, see live weight and flow with a compatible Bluetooth scale, then rate and save the brew. It also works **without a scale or an internet connection**.

Built as a hands-on project from [IndianCoffeeBeans.com](https://indiancoffeebeans.com).

[![Developer preview build](https://github.com/3lokai/icb-coffee-console/actions/workflows/build.yml/badge.svg)](https://github.com/3lokai/icb-coffee-console/actions/workflows/build.yml)
[![License: Apache-2.0](https://img.shields.io/badge/code-Apache--2.0-blue.svg)](LICENSE)
![Stage: Developer preview](https://img.shields.io/badge/stage-developer%20preview-orange)

[**Build guide**](docs/install.md) · [**Hardware & BOM**](docs/hardware.md) · [**Bluetooth scales**](docs/bluetooth-scales.md) · [**Contribute**](CONTRIBUTING.md)

## A glimpse of the interface

The console is designed to feel like a small, dedicated coffee appliance rather than a mini computer.

| Ambient clock / screensaver | Display and power settings |
|:---:|:---:|
| ![Design mockup of the Coffee Console's clock screensaver with battery indicator](docs/mockups/screensaver.png) | ![Design mockup of the Coffee Console's screen timeout and brightness settings](docs/mockups/display-settings.png) |

*These are **UI design mockups**, not photographs or live firmware screenshots. Actual hardware photos and a guided-brew walkthrough are still to be added.*

## What it does

| | Feature |
|---|---|
| ☕ | **Guided brewing:** choose your brewer and recipe, adjust dose / water / ratio / temperature, prepare your setup, then follow step-by-step pours and timed waits. |
| ⚖️ | **Live scale feedback:** weight, smoothed flow rate, tare and scale-loss handling with the **Felicita Parallel** BLE prototype integration. |
| 👆 | **Brew without a scale:** manually confirm pours and actions with **Done**; a connected scale is optional. |
| 🗂️ | **Recipes and history:** bundled starter recipes, additional recipes and artwork on microSD, local brew records, ratings and notes. |
| 🔗 | **Optional ICB account:** QR-based linking and access to your ICB coffee collection; brewing itself does not require signing in. |
| 🔋 | **Built for the counter:** 4.3-inch capacitive touchscreen, speaker cues, configurable screensaver, battery indicator and low-battery shutdown. |

### The brewing flow

**Start a brew → Pick a brewer → Choose a recipe → Adjust & prepare → Brew with live guidance (or manual Done) → Rate & save.**

Recipes are data-driven and the brew engine runs locally. A dropped Wi-Fi connection should not interrupt your coffee. The Console owns its BLE scale connection while brewing; disconnect any competing phone-scale app first.

See the [brew engine](docs/brew-engine.md), [Ritual UI](docs/ritual-ui.md) and [SD card / recipe format](docs/recipes.md) for the details.

## Hardware

The current build targets **one specific board**:

| Part | Requirement |
|---|---|
| Main board | **Waveshare ESP32-S3-Touch-LCD-4.3C** — 800 × 480 capacitive LCD, 16 MB flash, 8 MB PSRAM |
| Power | USB-C, 5 V; optional compatible protected single-cell Li-Po after checking polarity and ratings |
| Storage | microSD card (FAT32) for expanded recipes, imagery and brew history |
| Scale | Optional. **Felicita Parallel** is the only scale connected by the current firmware |
| Enclosure | Optional DIY build; final enclosure drawings aren't published yet |

**Important:** This is the **4.3C**, not the Waveshare 4.3B or another similarly named board. Don't assume interchangeable pinouts or firmware.

Start with the [hardware list and sourcing notes](docs/hardware.md). No soldering is needed for the USB-powered baseline.

## Bluetooth scale compatibility

We'd love to support more scales, but **a packet decoder is not a working BLE integration**. This is the actual project status:

| Scale family | Current status |
|---|---|
| **Felicita Parallel** | **Prototype hardware-tested**; current firmware's end-to-end release checklist is still incomplete |
| **BOOKOO Mini / Ultra** | **Decoder only** — no Bluetooth connection support yet |
| **Timemore DOT / reported Basic 3 protocol; older \"Timemore Scale\" variants** | **Decoder only** — no Bluetooth connection support yet |
| **Decent / Half Decent** | Planned |
| **Acaia Lunar / Pearl / Pyxis, DiFluid Microbalance, Varia AKU** | Research backlog |

Not every model or hardware generation within a brand is BLE-compatible. See the [model-by-model compatibility matrix](docs/bluetooth-scales.md) and the [public development roadmap](https://github.com/3lokai/icb-coffee-console/issues/9).

**Own one of these scales?** We'd love help testing it. Comment on the relevant [scale issue](https://github.com/3lokai/icb-coffee-console/issues/9) with the *exact model and firmware version*, or use the [hardware-test issue form](https://github.com/3lokai/icb-coffee-console/issues/new/choose). No need to buy new hardware just to contribute.

## Build the developer preview

The project uses **ESP-IDF v6.0.2**, LVGL **9.4.0**, and a locally patched Waveshare BSP **3.0.1**. Dependencies are pinned.

1. Get the exact **ESP32-S3-Touch-LCD-4.3C** board and an appropriate USB-C data cable.
2. Follow [Build & install](docs/install.md) to set up ESP-IDF and build the source.
3. **Back up your board's flash and microSD** before flashing. Replacing firmware is not risk-free.
4. After flashing, check touch, display, audio, local brewing and optional BLE on your hardware.
5. For brewer artwork and extra recipes, use the [microSD asset instructions](docs/recipes.md).

The default developer build is **unsigned** and has **no Wi-Fi firmware-upload server**. Signed updates and the developer-only push workflow are documented separately in [Wi-Fi updates](docs/ota.md). **There is no production-tested prebuilt firmware release.**

## Project status: developer preview

A clean CI build and limited checks on the exact Waveshare board passed on **6 December 2026**. That is useful progress, **not a claim of release readiness**.

Still pending in the [release checklist](docs/release-checklist.md):

- Complete real-device brew, BLE reconnect and regression testing against the current public build.
- Security review, account isolation/revocation checks and recovery scenarios.
- Rights/provenance review for third-party fonts, artwork, adapted recipes and dependencies.
- Validated firmware release binaries, installation artifacts and enclosure documentation.

You're welcome to **explore, build, report bugs and contribute**, but please don't describe this as production firmware or redistribute unverified binaries.

## Help build it

This project is open to coffee people, firmware developers, designers and anyone with a BLE scale willing to help test.

- [Open an issue or suggest a feature](https://github.com/3lokai/icb-coffee-console/issues/new/choose)
- [See upcoming scale integrations](https://github.com/3lokai/icb-coffee-console/issues/9)
- [Read contribution guidelines](CONTRIBUTING.md)
- [Browse the technical documentation](docs/references.md)

**Original project code:** [Apache-2.0](LICENSE). Third-party components and assets retain their own licences and terms; see [THIRD_PARTY.md](THIRD_PARTY.md). Redistribution clearance is still under review.

---

*Made with coffee, curiosity and an ESP32.* · [IndianCoffeeBeans.com](https://indiancoffeebeans.com)
