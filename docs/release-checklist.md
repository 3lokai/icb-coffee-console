# Release gate — v0.1 developer preview

Source imported from a private prototype; since 2026-12-06 this repo is the only one in use. The default (unsigned) build was flashed to the prototype 4.3C on 2026-12-06 and booted (Wi-Fi, scale scan, battery reading; push server off).

- [x] Owner confirms Apache-2.0 for original project code; LICENSE added.
- [ ] Audit code provenance (including GPL-3.0 Beanconqueror references), dependencies and notices.
- [ ] Scan full new tree/history for credentials and personal identifiers; verify no private keys, tokens, flash dumps or sensitive data.
- [x] First clean CI firmware compilation succeeded without private secrets.
- [x] Full host tests pass (2026-12-06: brew, battery, flow, ascii_fold, recipe JSON with all 16 recipe files).
- [ ] Owner confirms Gambetta/Ranade bitmap redistribution terms and permission for the adapted recipes and artwork.
- [x] Exact Waveshare 4.3C, default (unsigned) build 8877ca8 on 2026-12-06: boot, touch, display layout with ICB fonts, brewer pictures, audio beep, SD (20 recipes: 5 bundled + 15 from the card). Owner checked touch, layout, pictures and audio on the device.
- [ ] Recovery: a deliberately failing build rolls back to the previous one (tested on the private prototype 2026-11-21, not yet from this repo).
- [x] Default build: no HTTP update/file server listening (port 80 refused, 2026-12-06).
- [ ] New Wi-Fi setup from scratch and reconnect (only a saved network has been tested).
- [ ] Felicita Parallel pairing, tare, signed negative readings, live flow, reconnect; manual timer without scale.
- [ ] Complete recipe, rate, save and confirm recent history after reboot; test absence of images and SD.
- [ ] ICB account (on by default since 2026-12-06): verify revocation, expiry, account isolation and rate limits.
- [ ] Battery testing separately, only with verified polarity, protected cell and manufacturer charger requirements.
- [ ] Owner provides enclosure photos/dimensions and purchase links; add rights-cleared screenshots.
- [ ] Publish tested firmware, flash instructions and hashes after gates pass.

Do not tag a tested release or distribute CI binaries as production-ready before acceptance.
