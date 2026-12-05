# Contributing

This is a developer-preview candidate. File reproducible issues or propose improvements before major changes. Include board and scale models, firmware revision and redacted logs. Never attach credentials, tokens, serial identifiers, private flash dumps or personal account information.

Prefer small changes, hardware interfaces and host-testable brew logic. Test on a backed-up exact board. Do not erase flash, format SD or modify battery circuitry routinely. Submit original contributions under Apache-2.0, with any third-party code or assets explicitly identified and licensed compatibly. Third-party provenance review remains a release gate.

## Adding a Bluetooth scale

Open or comment on the [model-specific BLE issue](docs/bluetooth-scales.md) **before** writing a driver. If a device is not available for testing, separate the host-testable protocol parser from NimBLE transport, include published protocol references and fixture provenance, and mark any PR as **experimental / unverified**. Existing Felicita behavior must not regress. Please volunteer hardware testing rather than buying a scale solely for the project. The maintainer only marks a model *hardware-tested* after real-device validation.
