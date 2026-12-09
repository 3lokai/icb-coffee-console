# Bluetooth scale compatibility roadmap

> **Important:** A planned or experimental driver is **not** a promise of compatibility. The public v0.1 firmware remains a developer-preview candidate subject to the [release checklist](release-checklist.md). The Felicita Parallel protocol has been tested on the private prototype; the public firmware still requires its own clean-build/hardware validation.

## Compatibility matrix (as of December 2026)

| Brand | Exact models | Status | Development tracking |
| --- | --- | --- | --- |
| Felicita | Parallel | **Prototype hardware-tested** | [Existing driver](../main/scale.c), [protocol](felicita-protocol.md) |
| BOOKOO | Themis Mini / Mini Scale | **Decoder only — unsupported** | [#2](https://github.com/3lokai/icb-coffee-console/issues/2), [notes](bookoo-protocol-experimental.md) |
| BOOKOO | Themis Ultra / Ultra Scale | **Decoder only — unsupported** | [#3](https://github.com/3lokai/icb-coffee-console/issues/3), [notes](bookoo-protocol-experimental.md) |
| Decent | Decent Scale / Half Decent | **Planned — unsupported** | [#4](https://github.com/3lokai/icb-coffee-console/issues/4) |
| Acaia | Lunar, Pearl, Pearl S, Pyxis (version-dependent) | **Research — unsupported** | [#5](https://github.com/3lokai/icb-coffee-console/issues/5) |
| DiFluid | Microbalance, Microbalance Ti | **Research — unsupported** | [#6](https://github.com/3lokai/icb-coffee-console/issues/6) |
| Timemore | DOT (TES017); Basic 3 (TES016) reportedly the same protocol | **Decoder only — unsupported** | [#7](https://github.com/3lokai/icb-coffee-console/issues/7), [notes](timemore-protocol-experimental.md) |
| Timemore | Older models advertising "Timemore Scale" (exact Black Mirror models unconfirmed) | **Decoder only — unsupported** | [#7](https://github.com/3lokai/icb-coffee-console/issues/7), [notes](timemore-protocol-experimental.md) |
| Varia | AKU / AKU Pro Bluetooth-enabled models | **Research — unsupported** | [#8](https://github.com/3lokai/icb-coffee-console/issues/8) |

This is **not** a ranking of market share. These families were chosen because community software supports them, manufacturers have published protocols, or contributors may be able to help test them. **Not every scale of a named brand has Bluetooth**, and different model generations may use incompatible formats.

### Status definitions

- **Hardware-tested:** demonstrated with the *exact* device model and firmware, including weight, tare, disconnect/reconnect and a full brew. State which build was tested.
- **Experimental — unverified:** implementation exists with passing offline tests, but hardware verification remains outstanding. Do not promise it works; do not enable it by default for general release.
- **Decoder only:** the packet decoder and tare command exist in `main/scale_protocols.c` with host tests built from published documentation, but the Console does not discover or connect to the scale and nothing has been tested on hardware.
- **Planned / research:** documentation or GitHub issue exists; driver not implemented.

All weight-based stages gracefully fall back to the manual Done button when a compatible BLE scale is not available.

## Choosing a scale (planned)

Today the Console connects automatically to the first Felicita it finds, remembers it, and **Forget scale** in Settings > Connections clears it. The agreed design for multiple brands:

- With no remembered scale, scan for every supported scale and identify the brand from its advertised name and service (Felicita by name; BOOKOO service `0FFE`; Timemore "Timemore Scale" / `181D`; Timemore DOT "TIMEMORE_Dot" / `FFF0`).
- Exactly one found: connect and remember it with its brand, as today.
- More than one found: list them with signal strength and let the user tap one. Brewing never waits on this; manual Done still works.
- Switching scales: **Forget scale**, then the same flow.
- Scales without a hardware-tested driver stay behind an opt-in "untested scales" setting.

## Development strategy without physical devices

1. Refactor `main/scale.c` into vendor-independent BLE lifecycle and per-model drivers, **preserving the Felicita behavior**. Use small, reviewable PRs referencing [tracking issue #9](https://github.com/3lokai/icb-coffee-console/issues/9).
2. Derive model-specific byte fixtures from **documented** protocols (not invented recordings). Host-test parsing, checksums, units, negative readings, truncated/invalid frames and optional commands.
3. Keep a driver **experimental** after passing host/firmware builds; an offline fixture doesn't establish real radio/GATT compatibility.
4. Ask owners for hardware testing. Require model number, scale firmware version, advertised BLE name, service and characteristic UUIDs, actual packet examples, tare results, reboot/reconnect behavior and a full guided brew. **Redact BLE MACs, account tokens and all personally identifying data.**
5. Record hardware-test results in the model issue, then change compatibility status only after results are reproducible.

### Source material (read, do not blindly copy)

- BOOKOO official MIT-licensed protocols: [Mini](https://github.com/BooKooCode/OpenSource/blob/main/bookoo_mini_scale/protocols.md), [Ultra](https://github.com/BooKooCode/OpenSource/blob/main/bookoo_ultra_scale/protocols.md).
- [Decent official BLE Scale API](https://decentespresso.com/decentscale_api) for Decent/Half Decent variants.
- [BeanConqueror supported devices](https://beanconqueror.com/blog/compatible-devices/) and [DecentBridge](https://github.com/Kulitorum/DecentBridge) are useful cross-checks.
- [Parent roadmap #9](https://github.com/3lokai/icb-coffee-console/issues/9) and model-specific issues document the acceptance conditions.

**License warning:** BeanConqueror is GPL-3.0 while this repository is Apache-2.0. Read publicly documented protocol facts but do not transplant GPL-3.0 driver code without resolving licensing. Record licenses/attribution for any borrowed MIT-compatible implementation, or write original drivers.

## Volunteer testing

**Have a BLE coffee scale?** Comment in the corresponding issue with the exact model and firmware version and whether you can test a developer build. If yours is missing, [open a new issue](https://github.com/3lokai/icb-coffee-console/issues/new) with a model number and a link to the manufacturer's Bluetooth documentation. No need to buy hardware just to help: documentation review, parser fixtures and build tests also help.
