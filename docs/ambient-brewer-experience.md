# Ambient wake and illustrated brewing experience

Feature branch: `feature/ambient-brewer-experience`. Prototype pending firmware build and hardware verification.

## UX
- Sound wake was removed on 2026-12-05 (never used, and the mic stayed open once enabled). Touch is the only wake; the clock resumes the previous screen. A saved `display/sound` NVS value is ignored.
- Dashboard prioritizes guided brew and quick scale; manual timer/scale screen retains tare, start/stop and reset.
- Horizontal illustrated brewer picker: Hario Switch, Hario Neo, AeroPress, Pulsar Mini, French Press. Since 2026-11-21 the pictures are 176x176 RGB565A8 files on the SD card (`/coffee/brewers/`), read into PSRAM at boot; the 64x64 built-in versions were removed. The screensaver shows a different 800x480 background from `/coffee/saver/` each time it starts. No image decoder needed; see `scripts/make-sd-assets.py`.
- Recipe list and pre-brew review carry brewer artwork; guided brew shows brewer thumbnail, stage count and progress. Engine and scale topology unchanged.
- French Press starter recipe: 15g / 250g / 93 C, 4-minute steep; validate and try on real hardware before treating as calibrated.
- Ratings, persistence/history, Beanconqueror handoff, Gemma suggestions, production illustrations and animated transitions are separate work, not implemented here.

## Sound
Removed 2026-12-05: the firmware never opens the ES7210 mic. Only the ES8311 speaker is used, for cues.

## Verification checklist
- Clean ESP-IDF 6.0.2 build; inspect app size against current 2 MiB factory partition before flashing. Do not change partition table merely to fit the build without review.
- Run existing host brew tests, which validate every bundled recipe; verify French Press independently.
- On hardware: all five carousel cards scroll and select; assess image sharpness, clipping, touch targets, title/weight/flow/progress layout and summary.
- Test manual scale/timer and guided brew; verify no display sleep during active brew/manual timer; ensure all old beep cues still sound.
- Confirm the idle clock and touch wake; verify settings survive reboot.
- Test battery and USB operation; measure awake/standby current before estimating battery life.
- Hardware tests and build not performed by the remote editor.
