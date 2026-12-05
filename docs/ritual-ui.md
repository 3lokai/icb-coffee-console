# Ritual UI (800 x 480)

Flow: 2.4 s startup -> image-led home -> brewer -> recipe -> adjust dose/water/ratio/temperature -> preparation -> live brewing -> completion -> rating -> save/history.

The existing screen saver remains. Home rotates existing SD /coffee/saver/*.bin pictures every 12 seconds. Optional /coffee/boot/000.bin through 015.bin RGB565 frames at 150 ms per frame; the native branding fade is the fallback. No new video file supplied; use the existing LVGL image format, not an MP4 decoder. Boot frame assets remain optional and can be copied directly to the card. Existing account, settings, battery and OTA infrastructure remains; merge carefully if concurrent changes touch main.c.

Layout: reserve top 32 pixels for global battery; 20-24 px side margins. Live view: header y34-66, progress y72-80, title y92-140, instructions y144-200, metrics y212-306, flow y310-346, guidance y350-377, bottom actions y400-464. Setup has four 370x104 cards at x24/406, y136/248. Rating has four 54px rows beginning y116, 60px pitch, and bottom actions below y398. Recipe and brewer lists scroll within their viewport, not the entire screen. Some long names truncate rather than overlap. Static rectangle checks cover the fixed-position live/setup/ready regions; this is not a rendered LVGL screenshot test.

## Behaviour
- Same flow with and without external Felicita scale. Timed waits auto-advance; manual actions and drawdown require Done. The existing scale-assisted action inference remains.
- Starting without a valid baseline locks the brew into manual weight progression for that brew; never infer cumulative water from a scale attached after start. If a scale was present at start, a temporary dropout permits manual confirmation, with automatic weighing restored on reconnect (assuming the scale zero hasn't changed). Measured-only trace; missing final water is JSON null; history shows unmeasured.
- Dose preserves ratio subject to validator bounds. Water or ratio updates the other value. Structured cumulative targets rescale from the original recipe. Timing and flow guidance stay unchanged; adjusted pour text uses the structured target to avoid contradictory embedded grams. Actual water and planned water remain distinct.
- Existing records/ratings persistence retained; no separate Quick scale workflow. The manual_timer_busy ABI remains false for OTA.
- No new ICB login or battery calibration changes here.

## Acceptance
Run host tests (test/brew_test.c), record validator and signed firmware build. Inspect real 800x480 screenshots of every screen with the longest recipe name/preparation and notes; check portrait-independent orientation and global battery overlay. Verify rotation, missing SD assets, manual brew with no scale, automatic brew, timed waits, scale dropout/reconnect, manual confirmations, adjusted recipe targets, and save/reboot. Confirm keyboard, scroll, all touch targets and audio cues on hardware. No signed build or physical screenshot verification performed remotely.
