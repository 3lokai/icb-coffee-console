# Offline voice guidance and hands-free commands

**Proposal for the Waveshare 4.3C.** No voice feature ships in this change. The [recording list](voice-lines.csv) contains every English line for two interchangeable voice packs. Hardware, recognition quality and resource fit are pending.

The voice gives the action. The display carries all quantities, ratios, weights, temperatures, timings and recipe details. The existing tones give time-critical feedback. Never speak numbers, assemble number fragments, read recipe text aloud or introduce per-recipe recordings. The console must remain usable with no microphone, card, scale, network or voice pack.

## Recording handoff

Both speakers read **all 60 rows** in [voice-lines.csv](voice-lines.csv) separately. Read only `spoken_text`, in order. Do not record the commands below. Those are phrases for testing recognition live. No voice training or cloning is required.

| Session | Clip IDs | Use |
| --- | --- | --- |
| A | A01–A12 | Pilot with guided brewing, valve, drain and completion |
| B | B01–B12 | Screen prompts, scale changes and record status |
| C | C01–C12 | Spoken answers, previews and help |
| D | D01–D12 | Optional preparation and pouring techniques |
| E | E01–E12 | Optional actions and finishing techniques |

- Record **A first** for each speaker and audition through the actual speaker. Check intelligibility over kettle noise before doing B–E. A alone supports a partial pilot.
- Use the same quiet room, mic position and relaxed coaching voice. Record mono WAV at 44.1 or 48 kHz if available. Preserve the original phone file if it uses another format. Leave room tone at both ends and roughly two seconds between lines. Keep each line intact. Record a correction separately, e.g. `voice-b/retakes/B05.wav`.
- Hand over private folders `voice-a/` and `voice-b/`, each containing sessions `A.wav` through `E.wav` or equivalent originals. Send both folders and this CSV to the implementer privately. This repository is public. Keep masters, retakes, processed voices, speaker identities and recorded mic samples out of Git, CI artifacts and logs. Obtain permission from each speaker before distribution.
- Treat IDs as permanent. Never renumber or reuse them for different words. Keep original clips when a new recipe is added. Do not mix speakers if a file is missing.

## Delivery sequence

1. **Playback first.** Build a local packer and a small playback integration behind an off-by-default setting. Start with session A, with the mic off. Preserve all existing tones. Allow selection of either pack and preview A01. Verify both voices by ear.
2. **Stage guidance.** Add a host-testable event-to-clip resolver and the remaining sessions. Exercise the existing recipes, edited targets, manual brews and disconnects. Deal with missing clips and noisy cues before adding recognition.
3. **Local commands.** Prototype an explicit listening window on Prepare and the brew screen. Prove recognition on queries first, then enable guarded commands. Offer hands-free listening for the current brew only after false-trigger tests. Do not restore idle sound wake.
4. **Release gate.** Measure memory, flash, battery use and latency with display, scale and audio active. Keep playback available if recognition cannot fit. Do not ship a model, voice or new dependency before reviewing redistribution rights.

### Pack format and audio path

Use the CSV as the ordered input. Split sessions locally, flag anything other than 12 takes per session, and check each boundary and transcript before assigning IDs. Never silently shift later IDs after a missed take. Prefer explicit retakes. Trim conservatively, preserve consonants, match loudness across packs, prevent clipping and strip metadata. Export one mono signed 16-bit little-endian PCM WAV at 22,050 Hz per ID, matching [audio.c](../main/audio.c). Keep masters unchanged. Validate unique IDs, valid format, no empty files and identical ID sets for both complete packs. Report missing, duplicate and unexpected clips by speaker. Permit partial packs only for tests or graceful degradation.

Stage output outside Git. Proposed runtime location is `/sdcard/coffee/voices/en/v1/<pack>/<clip_id>.wav`, e.g. `/sdcard/coffee/voices/en/v1/voice-a/A04.wav`. Use fixed pack choices and allowlisted IDs. Never derive paths from recipe text. Keep the default asset build and CI working without personal audio or model files. Stage files locally. Back up the card and obtain approval before overwriting any existing file.

Extend the existing speaker worker. Stream bounded chunks off the UI thread and arbitrate all playback through one owner. Never queue an urgent tone behind a whole sentence or the existing inter-cue delay. Stop and scale-loss tones pre-empt speech. Keep approach, high-flow and completion tones. Skip stale, duplicate or overlapping speech. Respect master mute and volume. Give speech its own off switch. Card removal, corrupt audio, memory pressure or a codec fault must leave touch, timers, scale and available tones operational.

## Universal prompt rules

Use [brew.c](../main/brew.c), [brew_ui.c](../main/brew_ui.c) and the **current adjusted recipe** as the authority. Starts without a scale are supported. Tag requests with brew instance, screen, stage and active state. Resolve against the final state after a tick, recheck before playback and interrupt invalidated cues. Speak on transitions, never on every redraw. In a rapid sequence favour the current action and omit commentary.

| State or event | Guidance |
| --- | --- |
| Prepare | B01 or a reviewed setup cue D01–D07. A01 for ready or voice preview. A02 if live, A03 if starting manually. Avoid stacking these. |
| Pending scheduled or manual start | A08 while waiting for a scheduled start, B02 only when Start step is available. Suppress short gaps. Never announce a future action as if it were due. |
| Active bloom, pour or timed wait | A05, A07 or A06 respectively. A pour target is cumulative water from brew start. Keep the precise adjusted target visible. |
| Active action or drawdown | B03 or B04 by default. A drawdown may mean pressing, draining or serving. A11 only when Done is visible and enabled, as a hint. |
| Approaching target or target reached | Keep CUE_APPROACH and CUE_STOP immediate. No spoken countdown or delayed stop instruction. |
| High flow | Keep CUE_FLOW_HIGH. B08 is optional once per sustained episode, only while still high and outside approach. |
| Scale lost or restored | B05 or B06 after the existing alert, only on genuine transitions. A manual start has no baseline. Ignore late readings in that mode and suppress the initial loss announcement. |
| Finished or cancelled | A12 on EV_COMPLETE after CUE_DONE. B09 on EV_CANCELLED. Flush obsolete guidance. |
| Rating or saving | B10 on entering ratings. B11 only after confirmed local write success. B12 on rejection or failed write. Never imply a cloud sync. |
| Answer or recovery | Use the table below. C10 for a recognised but unavailable action, C11 once on uncertain speech in an explicit request window. Silence on background noise. |

**Optional technique cues.** Keep the strict recipe parser and existing recipe files compatible. Start with a reviewed allowlist keyed by stage type and exact instruction text, independent of recipe name, dose, target, time and stage index. Use only complete semantic matches. For example, the bundled actions “Close the Switch” and “Close the valve” both use A04, their open equivalents A09, and “Let it drain” as a drawdown uses A10. “Break the crust and skim” uses E07. Do not strip numbers, guess from keywords or treat a compound instruction as a single action. If details matter, use the generic screen cue.

D01–D07 are setup options, D08–D12 are pouring techniques and E01–E12 are actions or finishes. These are available for future matching instructions. Never play the list as a sequence. Unknown stages should continue through normal recipe validation. Unknown wording on a valid stage always gets the generic cue. If a specific clip is missing, fall back to the same speaker’s generic clip, then tones and text.

### Example pilot

On the bundled Switch hybrid, expect A04 → A05 → A06 → A07 → A08 **only if waiting** → A09 → A10 → A12. Let the engine decide when each stage begins and ends. Test again with edited water and a manual start. The screen shows adjusted targets. Use A03 instead of A02 when starting without a scale. The same valve clips work for the Pulsar Mini. A press instruction must never play A10.

## Recognition vocabulary • live test only

Proposed English phrases for the [ESP-SR MultiNet](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/speech_command_recognition/README.html) prototype. Each phrase maps to one intent. Retain the matched phrase ID for timing queries. Validate the dictionary and pronunciation on device. These are fixed alternatives, not general dictation. Never infer a new action from an unmatched phrase.

| Intent | Phrases to try | Guard and result |
| --- | --- | --- |
| Begin | Start brewing / Start my brew / Let’s start brewing | Prepare only, with the same checks as Start brewing. Respect pending records and the selected bag. |
| Start step | Start this step / Begin this step | Only an enabled Start step for a waiting manual stage. |
| Finish step | Step complete / I’m done with this step / Mark this step done | Only an enabled Done for an action, drawdown or non-live pour or bloom. Never skip a timed wait or a live pour. |
| Repeat | Repeat that / Say that again / What should I do now | Replay the applicable current instruction, including a pending-start cue. Never replay a stale instruction. |
| Preview | What’s next / What comes next / Tell me the next step | C01–C05 by upcoming stage type in order bloom, pour, wait, action, drawdown. C06 when no stage follows. For a pending stage, preview that stage. Never advance. |
| Timing | How much time is left / Check the timer / How long has it been | C07 when the relevant timer is visible. Elapsed time is distinct from remaining time. Use C10 if the requested value is unavailable. |
| Target | How much should I pour / What’s my target / Where do I stop | C08 during a pour or bloom with a visible target. |
| Weight | How much have I poured / What’s the weight / Check the weight | C09 only for valid, live, displayed water weight. Otherwise B07. |
| Scale status | Is the scale connected / Check the scale | A02 for usable live readings. B07 without a valid baseline or fresh signal. |
| Help | What can I say / Voice help / Help me out | C12 and show commands valid on this screen. |
| Quiet | Mute the voice / Turn off voice guidance | Silence speech, retain tones and show visual feedback. Keep listening only if separately enabled and clearly indicated. |
| Resume speech | Turn on voice guidance / Unmute the voice | Restore spoken guidance, honour master mute. Show a touch alternative. |

### Firmware constraints

- Default mic off. Show an unmistakable listening state and a touch control to stop it. Close capture when leaving eligible screens, on cancellation, completion, sleep or shutdown. Avoid ambient recording, network calls, stored speech and raw mic logs. Gate recognition during all output and its acoustic tail, including C12, so the speaker cannot command itself.
- Use the pinned IDF, patched 4.3C BSP and LVGL versions in [CLAUDE.md](../CLAUDE.md). Verify codec and SD coexistence. The current output runs at 22,050 Hz while MultiNet needs 16 kHz mono PCM. Verify the shared I²S clock and channel layout. Resample as needed. Do not assume independent sample clocks. Evaluate [SD model loading](https://github.com/espressif/esp-sr/blob/master/Kconfig.projbuild) with the chosen compatible release. SD storage does not increase runtime RAM. Preserve both OTA slots and the unsigned default build.
- Post recognised intents to the LVGL task. Capture state at speech onset, reject expired, duplicate, low-confidence or mismatched results and refresh scale and engine state before dispatch. Share the existing button guards, including the recheck in `primary_clicked`. A single utterance must never trigger a second step after automatic advancement. Queries are read-only.
- Keep hold-to-cancel, discard, save, ratings, bag deductions, physical tare and recipe edits touch-only. No new pause, timer reset, skip or AI-driven progression. Preserve current automatic logging and bag-use behaviour. No spoken command should bypass a confirmation.

## Acceptance checklist for implementation

- [ ] Test the packer with silence, missing and extra takes, retakes, file corruption, unequal voice packs and absent SD. Confirm prompts contain no quantities or recipe names. Verify session A on the board before doing the rest.
- [ ] Replay the five bundled and sixteen SD recipes at the proposal baseline, plus an unfamiliar valid recipe. Test changed water, immediate transitions, delayed starts, manual starts, scale loss and reconnection, stale and negative readings, failure to save and cancellation. Inspect the effective stage type and target, never a hardcoded recipe position.
- [ ] Test every intent in a permitted and forbidden state. Include speech spanning auto-advance, repeated detections, touch racing a command and both recorded voices playing help. Require zero unintended transitions in the test set. Check voice-off parity against existing brew traces.
- [ ] Run existing host regressions and the default ESP-IDF build. Record app size, minimum internal heap and PSRAM, task stack margins, missed BLE frames, UI responsiveness, stop-tone latency and battery drain versus the voice-off baseline. Test no Wi-Fi, SD removal and missing models. No release if critical cues are delayed or core brewing regresses.
- [ ] With both speakers, test every phrase in quiet and with kettle and grinder noise. Log only phrase IDs and outcomes. Report misses, wrong intents, false activations and response latency by condition. Get owner confirmation of tone, pronunciation and clarity. All measurements and listening checks are pending.
