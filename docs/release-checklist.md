# Release gate — v0.1 developer preview

Source imported from a private prototype snapshot. The public variant has not been built or flashed yet.

- [x] Owner confirms Apache-2.0 for original project code; LICENSE added.
- [ ] Audit code provenance (including GPL-3.0 Beanconqueror references), dependencies and notices.
- [ ] Scan full new tree/history for credentials and personal identifiers; verify no private keys, tokens, flash dumps or sensitive data.
- [x] First clean CI firmware compilation succeeded without private secrets.
- [ ] Full host tests pass: initial run failed on missing recorded brew trace; restored a numeric-only fixture for retry.
- [ ] Exact Waveshare 4.3C: boot, touch, display layout with fallback fonts, rotation, audio, SD, recovery.
- [ ] New Wi-Fi setup and reconnect; verify no HTTP update/file server is listening.
- [ ] Felicita Parallel pairing, tare, signed negative readings, live flow, reconnect; manual timer without scale.
- [ ] Complete recipe, rate, save and confirm recent history after reboot; test absence of images and SD.
- [ ] ICB account UI off by default; before enabling, verify staging revocation, expiry, account isolation and rate limits.
- [ ] Battery testing separately, only with verified polarity, protected cell and manufacturer charger requirements.
- [ ] Owner provides enclosure photos/dimensions and purchase links; add rights-cleared screenshots.
- [ ] Publish tested firmware, flash instructions and hashes after gates pass.

Do not tag a tested release or distribute CI binaries as production-ready before acceptance.
