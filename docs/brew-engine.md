# Brew engine (Sprint 2)

Visual walkthrough of each step: [`brew-flow.html`](brew-flow.html).

Code: `main/brew.h`, `main/brew.c`, bundled recipes in `main/recipes.c`.
Host test (run from the repo root; it replays `test/traces/`): `cc -std=c11 -Wall -Imain test/brew_test.c main/brew.c main/recipes.c main/flow.c -lm -o /tmp/brew_test && /tmp/brew_test`

The engine is pure C with no ESP-IDF or LVGL dependency. It doesn't read a clock or the
scale itself: the caller feeds it readings plus a monotonic timestamp, and it reports
events through a callback.

## Recipe schema

The JSON shape below mirrors `recipe_t` one-to-one. Bundled recipes are C data. Recipe files
(since 2026-11-21) are parsed from JSON into the same struct by `main/recipe_json.c`
(`espressif/cjson` 1.7.19, since ESP-IDF 6 no longer bundles cJSON), then passed to
`recipe_validate()`. Saved (Sprint 3) and generated (Sprint 5) recipes will take the same path.

**Recipe files on the SD card:** one recipe per `/sdcard/coffee/recipes/*.json` (max 8 KB, max
64 recipes in total), read at boot by `main/recipe_store.c`. A file whose brewer and name match
an earlier recipe replaces it; an invalid file is logged and skipped. A new brewer name just
appears in the picker (unless hidden in Settings > My brewers, saved in NVS `brewers/hidden`); its picture is `/sdcard/coffee/brewers/<name in lower case, spaces as
->.bin`. Sources live in `assets/recipes/` (15 adapted from ICB's expert recipes) and reach the
card through `scripts/make-sd-assets.py` and `scripts/push.py files` (docs/ota.md).
`test/recipe_json_test.c` checks the parser and every file in `assets/recipes/`.

The parser is strict: unknown keys, wrong types, fractional or negative seconds and over-long
or non-ASCII text (the fonts are ASCII only) are errors. `name`, `brewer`, `dose`,
`target_water`, `temperature` and `stages` are required. Optional: `grind`, `prepare` (up to
127 characters, shown on the recipe summary: things done before the dose step, such as rinsing
the filter or putting ice in the carafe) and `source` (credit; not shown on the device).

```json
{
  "name": "Two-pour", "brewer": "Hario Neo",
  "dose": 15, "target_water": 250, "temperature": 93, "grind": "Medium-fine",
  "stages": [
    {"type": "bloom", "target_weight": 45, "target_flow": 4, "instructions": "Bloom"},
    {"type": "wait", "duration": 35},
    {"type": "action", "start": "at_time", "start_at": 120, "instructions": "Open the Switch"},
    {"type": "pour", "target_weight": 250, "target_flow": 5, "duration": 30},
    {"type": "drawdown", "duration": 60}
  ]
}
```

A brewer is currently just a name on the recipe. A brewer record will be added once
something per-brewer is needed, such as default recipes or ICB data.

### Units and references

- Weights are in grams. **Pour targets count cumulative water since the brew started**,
  not the amount added in that stage.
- **Dose:** the user weighs the beans before grinding and enters the dose on the dose screen
  (default from the recipe, 0.1 g steps). The scale doesn't check it. It's recorded for
  the brew; pour targets aren't scaled to it.
- **Tare reference:** when the user taps Continue after the dose, the current reading
  becomes the zero (a software tare). Water = reading − that zero. The scale's own display
  keeps showing coffee plus water. No scale tare runs mid-brew, so there's no race with a
  tare command.
- Times are in seconds. `start_at` counts brew time from Continue; `duration` counts from
  the start of the stage. Brew timing comes only from the monotonic clock the caller
  passes in (`esp_timer` on the device), so an NTP or wall-clock change can't affect it.
- Flow is in g/s. It comes from `flow.c` (Beanconqueror-style smoothing, 1 s window).

### Stage types (no brewer-specific code)

| type | ends when | notes |
|---|---|---|
| `bloom`, `pour` | live water ≥ `target_weight` | emits approaching (10 g before), target reached, flow too high |
| `wait` | `duration` has elapsed | duration required |
| `drawdown` | the user taps | `duration` is the expected time, shown as elapsed / expected. The brew timer runs until the tap |
| `action` | the user taps, or water rises 3 g when the next stage is a pour that starts right after it | instructions required. Covers Switch/Pulsar OPEN/CLOSE, stir, press |

Start conditions: `after_previous` (default), `at_time` (brew elapsed ≥ `start_at`),
`manual` (the user taps). Stages run strictly in order. A tap (`brew_confirm`) starts a
waiting manual stage, or ends the active stage. Ending an active pour by tap is the escape
hatch if the scale is lost for good. The UI decides when to offer it.

### Validation bounds (`recipe_validate`)

1–16 stages. Dose 1–100 g. Target water 10–1000 g. Temperature 0–100 °C. Durations and
start times 0–1800 s. Flow 0–20 g/s. Every number must be finite. Names, brewer and grind
must fit in 31 chars and instructions in 63, NUL-terminated (name and brewer required).
Enums must be in range. Pour targets must rise by at least 1 g each time, stay within
target water, and the last one must equal target water (±0.5 g). `at_time` starts must
not go backwards. A recipe is about 1.4 KB in memory.

## Events

`EV_STAGE_START` (on a pour or bloom this is the "start pouring" cue and
the next-stage notice), `EV_APPROACHING`, `EV_TARGET_REACHED` (stop pouring),
`EV_FLOW_HIGH` (flow > target × 1.3; re-arms once flow drops below target),
`EV_SCALE_LOST`, `EV_SCALE_BACK`, `EV_COMPLETE`, `EV_CANCELLED`.

## Failure paths (all covered by `test/brew_test.c`)

- **Continue** needs a live reading to zero on; otherwise the tap is ignored.
- **Stale or missing readings** (`live == false`, which `scale.c` sets after 2 s without a
  frame): water and flow freeze, flow guidance stops, nothing is logged, and no pour can
  progress. Wait and drawdown timers keep running.
- **Reconnect:** readings are used as they arrive. If the scale was power-cycled, its zero
  has moved and the water figure is wrong. The user can skip pours by tapping; the engine
  can't detect this.
- **Negative weight** (brewer lifted, or the scale tared mid-brew): water drops below the
  targets, so nothing progresses until it comes back.
- **Cancel:** the engine stops emitting events and ignores later ticks and taps.

## Brew log

Water is sampled every ≥ 200 ms while readings are live, along with the start and end
time of each stage. It holds 4096 samples (32 KB), which covers 13.6 minutes. When it
fills, it keeps every other sample and doubles the interval, so a long brew still has
its whole graph at lower resolution. Nothing is ever dropped from the end.

## On the device

`main/brew_ui.c` contains Home → **Brew** → brewer → recipe → brew screen. The engine runs in a
50 ms LVGL timer fed by `scale_get()` and `esp_timer`. Events go to `main/audio.c`, which
plays tone cues from a queue on its own task, so cues never block the UI. The cue set is
the `cues[]` table, and volume is set under Settings. Cancel needs a long press. When a
brew ends or is cancelled, the log goes to serial as `stage,i,start,end` and
`trace,t_ms,water_g` lines. Those lines are the recorded trace for host replays.

## Host simulator: evaluation (start of Sprint 2)

The question was an Apollo2-style simulator: the engine and the LVGL UI running on the PC
against a fake scale.

- **The engine:** done. It's a plain host binary like `flow_test`, using `cc` rather
  than the ESP-IDF `linux` target. That's less to maintain, and the engine doesn't touch
  IDF. Synthetic 14 Hz traces go through the real `flow.c`.
- **The UI:** deferred to Sprint 3. LVGL's SDL driver works with the SDL2 2.32 already
  installed on the host, and the brew screen could run against a scripted scale. But
  Sprint 2's UI is temporary, and the hardware check still decides what ships. Revisit
  when the production UI starts.
- **Still to do:** record a real pour trace (one reading per line) at the next hardware
  checkpoint, and replay it through the test.
