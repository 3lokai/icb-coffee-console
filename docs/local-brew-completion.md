# Local brewing completion

> **Proposed L08 amendment:** [Console experience handoff](coffee-journal-l08.md) follows the [canonical platform specification](https://github.com/3lokai/icb-platform/pull/123). Existing scope remains until approved.


Merged into master on 2026-11-21. Builds with no warnings and passes the host tests (brew, flow, battery, recipe JSON); physical acceptance pending. On merge the notes screen got the shared ASCII keyboard (`brand_keyboard()`; lv_keyboard's symbol keys are blank in the brand fonts), and an unsaved brew only blocks firmware/restart, not the screensaver.

## Implemented
- Guided brew -> rating -> optional notes -> explicit Save or hold to discard.
- Ratings: overall, sweetness, acidity, body; 0 means unrated, not a zero score.
- Recent 12 brews rebuilt from SD on boot. Each saved brew has a stable 128-bit random ID and an immutable JSON file under /sdcard/coffee/brews/<id>.json.
- Schema 1 contains meta, complete recipe stage snapshot, actual stage timings and bounded sampled trace triples [elapsed_ms,water_g,flow_gps]. Trace starts at 200 ms and decimates for very long brews; stale scale samples are not logged. Coffee association is intentionally deferred, not invented.
- Worker writes .part, flushes/syncs/closes, then renames to final filename. Previous records are not overwritten; unfinished .part files are ignored on boot. FAT is not journaled; abrupt power removal while saving still requires hardware fault testing. Unsaved work is only in RAM.
- Save failure remains visible and retryable; firmware/restart refused while a brew is unsaved or saving. Generic file push can mutate only brewer, saver and recipe asset directories, not saved brew history.
- Sound wake requires quiet before rearming (reduces continuous grinder triggers); rejects dark-transition sounds. Still opt-in and uncalibrated.
- Battery indicator marked estimated; wireless battery-log.py records VBAT. Do not recalibrate the voltage curve from guesses.
- Bundled recipes validated at load; stale overshoot cannot finish a subsequent pour until a live read returns.

## Acceptance (not yet observed)
1. Build using the pinned ESP-IDF and local signing key; run existing host brew, battery, recipe JSON tests and new regression tests. Check firmware size against 4 MiB OTA slots.
2. Flash via signed OTA on stable power. Verify actual UI on 800x480, including rating keyboard, scroll, all screens, and cue volume. Test sound wake and speaker coexistence using quiet, speech, grinder and kettle.
3. Brew with Wi-Fi disabled after starting. Check timer, stage transitions, scale reconnect, cues, and save entirely offline.
4. Save one unrated brew and one rated brew with notes. Reboot; both appear in recent history. Inspect the SD JSON using scripts/check-brew-logs.py on the brews folder.
5. Test failure on missing/full/unwritable card, retry, explicit discard, restart refusal while pending, and interrupted write. Verify old files survive; never format card or intentionally corrupt existing records. Restore card from a backed-up test setup.
6. Fully charge, unplug USB, record battery voltage during representative use via python3 scripts/battery-log.py --out battery-run.csv. Supervise the run, switch off and recharge at the low-voltage warning; logger does not control power. Use measurements to calibrate voltage curve. Do not infer charge state from charger-biased USB measurements.

## Next phase (not implemented)
ICB login and coffee selection: use authenticated ICB API instead of privileged database keys on device; search roasters and canonical coffees, maintain the user's own private collection/custom coffee records, and link each brew to the selected coffee ID and a metadata snapshot. Offline caching and deferred sync, identity-scoped permissions, token renewal and sign-out. Define API against the actual ICB schema before implementation. Then map the durable record/trace to the Beanconqueror handoff, verify full graph fidelity and duplicate-safe delivery; Gemma consumes selected coffee and previous brew feedback later.
