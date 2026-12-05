# Sprint 0 peripheral bring-up

## Official 4.3C source verification

Board repository revision inspected:
`44e412f08c1e68c0da826bc5f51436f156a02eea`.

- [V1.1 schematic](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-4.3C/blob/44e412f08c1e68c0da826bc5f51436f156a02eea/hardware/schematics/ESP32-S3-Touch-LCD-4.3C-Schematics.pdf)
- [Official IO definitions](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-4.3C/blob/44e412f08c1e68c0da826bc5f51436f156a02eea/examples/esp-idf/03_lcd/components/io_extension/io_extension.h)
- [Naming conflict notes](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-4.3C/blob/44e412f08c1e68c0da826bc5f51436f156a02eea/docs/components.md)

The schematic labels the controller U10 with PD/PC/PA pins and EXIO signals,
without identifying a CH422G/CH32V003 part number in the extracted text. Its
EXIO1/EXIO2 touch-reset/backlight connections agree with the official sources.
Do not infer a physical chip marking from legacy comments.

The official 4.3C example and the managed CH32V003 driver 2.0.0 agree on I2C address
`0x24` and registers: direction `0x02`, output `0x03`, input `0x04`, PWM `0x05`,
ADC `0x06`, RTC interrupt `0x07`. BSP 3.0.1 supplies the driver and all GPIOs.
No custom or older-board expander driver is used. Physical protocol behavior will
be checked through display/backlight and touch operation on this board.

## Display and touch increment

Uses `bsp_display_start()`, the BSP's default 800×480 RGB timing at 16 MHz,
LVGL 9.4.0, GT911 detection and default unrotated touch mapping. The BSP starts
LCD/LVGL/touch together; their physical acceptance checks remain separate.
Backlight is set to 70%. The label starts with `Touch: waiting for tap` and only
changes to `Touch: OK` after a button click, which is also logged over serial.

Build passed on 2026-10-05; app size `0x84930` bytes within the 2 MiB partition.
Flashed successfully; GT911 found at `0x5d` (ID bytes `39 31 31`, config 67).
The user confirmed display and touch both work; 28 button taps were captured in
serial logs. Heartbeats remained stable for over two minutes. The gesture-disabled
warning is expected: the test uses single-point clicks only.

## SD increment

Official `05_sd/main/main.c` drives EXIO4 high before mounting; the app performs
that step via the managed expander and uses `bsp_sdcard_mount()`. Formatting is
disabled and guarded at compile time. Initial access lists the root and reports
filesystem type without creating files (the BSP mounts a write-capable volume;
this is read-only application access, not enforced media write protection).
A separate button triggers exclusive creation of a random 8.3 test filename,
write/fsync/close, reopen/read/compare, and deletion of only that new file.
Hardware verified 2026-10-05: SDHC, reported 29,818 MiB (61,067,264 sectors),
one-bit bus at 20 MHz, FAT32. Root listing produced no entries. Six button-driven
round trips logged `Write/read/delete: PASS`; user confirmed the screen remained
responsive. No formatting occurred. Long-filename support is currently disabled;
the test uses 8.3 names, and future storage work should enable long filenames.
The SD host's input-delay fallback warning did not prevent these checks.


## Wi-Fi and time increment

Uses the SDK's existing NVS station configuration via `esp_wifi_get_config()`;
no credentials are embedded in source or supplied through build configuration.
No NVS erase/recovery path is used. Initialization errors are shown explicitly.
The radio may update its own calibration data normally. The initial boot did
perform a full RF calibration and save it after rejecting outdated calibration.

Verified 2026-10-05: saved credentials found, WPA2 station connection established,
DHCP address received, RSSI approximately -48 dBm, and SNTP time synchronization
confirmed. `pool.ntp.org` is used for this bring-up test; local time is IST
(UTC+05:30). The screen shows IP/RSSI and the clock, updated every five seconds.
Retries are bounded to five after disconnection; reboot retries after exhaustion.
This is bring-up behavior, not the final reconnect policy.

The network build passed, app size `0x12ccf0` (1,232,112 bytes), and flashed data
passed hash verification. No full-chip erase or SD format was performed.
Audio and Felicita advertising checks remain pending at the user's request.


## Combined display/network regression

The user reported the image split across the screen edges after the Wi-Fi increment.
Serial logs continued normally, so boot/network success did not establish display
stability. This is consistent with the RGB DMA starvation/desynchronization behavior
in [ESP-IDF's RGB documentation](https://docs.espressif.com/projects/esp-idf/en/v6.0.2/esp32s3/api-reference/peripherals/lcd/rgb_lcd.html),
but the precise trigger has not been measured.

Testing `CONFIG_LCD_RGB_RESTART_IN_VSYNC=y`, the documented protection against
permanent DMA desynchronization. BSP source, GPIOs and 16 MHz panel timing remain
unchanged. Hardware retest passed: the user confirmed the screen is centered and stable,
Wi-Fi/time are visible, and touch/SD tests pass. Serial logs confirmed NTP sync,
four touch clicks and seven successful SD round trips with networking active.
Final app size is `0x12ccb0` (1,232,048 bytes). This short physical check does not
replace a future endurance test. Audio/BLE remain explicitly deferred by user.


## Checkpoint

Implementation committed as `0f93afc`. A fresh configuration generated from
`sdkconfig.defaults` in `build-config-check/` also confirmed 16 MB flash, octal
80 MHz PSRAM, USB Serial/JTAG and RGB restart at VSYNC. Generated files and the
factory dump are ignored by Git. The serial monitor was closed after verification;
the board remains running the verified firmware.

Remaining Sprint 0 items: speaker/audio test and Felicita BLE scan (deferred by
user), plus confirmation of a second private factory-backup copy off this machine.
No Sprint 1 scale-protocol or product UI work was started.


## Speaker test increment

After the user indicated a speaker may already be onboard, added a manual `Beep`
button and 0–50% volume slider (default 20%). The official BSP initializes ES8311,
I2S and amplifier control; no application GPIO assignments are introduced.
The test sends a 250 ms, 880 Hz mono tone at 22,050 Hz/16-bit with a short amplitude
ramp, then closes the codec. Playback runs outside the LVGL callback/lock.
Codec-write success is shown as `Audio: sent; audible?`, not proof of sound.

Build passed; app size `0x139b30`. Audible confirmation remains pending. BLE remains
deferred. The published docs confirm onboard audio electronics and speaker
interface; the physical speaker is established by listening, not by codec detection.


## Flicker and volume increment

User report: beep audible but quiet; screen flickered on every tap and on each
periodic label refresh. Flicker on any redraw (not only full refresh) matches RGB
DMA underrun while LVGL renders into PSRAM framebuffers. The local BSP override
(10-line bounce buffers, two framebuffers for `DOUBLE_DIRECT`, official example
PSRAM/cache settings) targets this but had been built, not hardware-tested.
`DOUBLE_DIRECT` unrotated requires exactly 2 framebuffers per `esp_lvgl_adapter`,
so `CONFIG_BSP_LCD_RGB_BUFFER_NUMS=2` is consistent.

Audio: tone was 880 Hz at ~-10 dBFS with slider default 20 (max 70). Changed to
2 kHz at ~-1 dBFS (closer to small-speaker resonance), slider 0–100, default 60.
The official speaker example uses volume 100. ES8311 mute in the pinned
`esp_codec_dev` only toggles REG31, so muting does not zero the volume register.

Flashed 2026-10-05; all regions hash-verified; app `0x13aee0`. Boot log clean:
display/touch/SD/Wi-Fi up, heap stable (~5.74 MB free over 21 s).
SD reports SDHC, 61,067,264 sectors (≈31.3 GB), matching the 32 GB card.
User hardware check 2026-10-05 ("beautiful"): no flicker on taps or periodic
refresh; beep loudness acceptable. Endurance testing remains future work.


## Felicita BLE scan

NimBLE (ESP-IDF v6.0.2) active scan, scan-only: the Console never connects, so it
cannot disturb Beanconqueror. Match rule from Beanconqueror
`src/classes/devices/felicita/constants.ts`: advertised name contains `FELICITA`.
NimBLE host memory is allocated from PSRAM (`CONFIG_BT_NIMBLE_MEM_ALLOC_MODE_EXTERNAL`).

Observed 2026-10-05 with the scale beside the board and Wi-Fi connected:

| Field | Value |
| --- | --- |
| Name | `FELICITA` |
| Address | (omitted), type 0 (public) |
| RSSI | -53 to -61 dBm over 35 s |
| First seen | ~4 s after scan start |
| `FFE0` in advertisement | No (identify by name; service discovered after connecting) |
| Free heap | ~5.49 MB, stable (was ~5.74 MB before BLE) |

App size `0x1723e0` (28% of partition free). The screen label shows name and RSSI;
the address is logged to serial only.

## Open observation (2026-10-06)

After one app flash, the user reported the LCD was dark, while serial showed the
firmware running normally (scale live, no reset). A hard reset brought the display back,
with a normal boot log. Cause unknown; it hasn't happened again. If it recurs, note the
timing and check whether the backlight (EXIO2) or the RGB panel is at fault.

## Battery (2026-11-21)

From the official schematic (`ESP32-S3-Touch-LCD-4.3C-Schematics.pdf`, page 1, "Battery"):
the board has a 2-pin battery connector `J5`, a battery switch `SW1`, and a `CS8501`
charger/boost (U4) that charges from USB VBUS and boosts VBAT to 5 V. R45 = 1.2 kΩ sets the
charge current to 580 mA (0.29C for the planned 2000 mAh 3.7 V cell). `VBAT` reaches the board
controller's ADC (`EXIO_ADC`) through R18 20 kΩ / R19 10 kΩ (1 %). The BSP's
`bsp_get_custom_io_adc()` converts that to VBAT in mV (×3 × 3.3 V / 1023, 10-sample average,
capped at 4200). `CHRG`/`STDBY` only drive the two LEDs, so firmware can't see the charging
state.

Schematic notes: the screen draws close to 550 mA, more than a computer's USB port supplies,
and **when connecting to a computer for debugging, turn the battery switch OFF**. At ~550 mA a
2000 mAh cell gives roughly 3 h awake; the dimmed screensaver and screen-off extend that.

Connector: Waveshare's product page (docs.waveshare.com/ESP32-S3-Touch-LCD-4.3C) calls `J5` an
**MX1.25** battery interface (1.25 mm pitch), not JST-PH 2.0. The schematic shows `J5` pin 1 = GND,
pin 2 = battery + (through `SW1` to `VBAT`). Neither source documents which `SW1` position is on.

2026-11-21: with the 2000 mAh cell plugged in, the board did **not** start on battery alone (USB
unplugged). With USB in, VBAT still read 4070 mV, the same as with no cell, so the cell was
probably not reaching `VBAT` (switch position, connector or polarity). After rechecking the
connection, the user confirmed the board runs on battery (same day).

Observed: with no cell fitted, VBAT reads 4.03–4.09 V (the charger's output), so the indicator
shows ~85–90 % until a cell is fitted. Pending: fit the cell (check connector type and polarity
against the board silkscreen before plugging in), compare the reading with a multimeter, and
tune the curve in `main/battery.c`.

### Power saving and low battery (2026-12-05, pending hardware checks)

"Screen off" used to dim the backlight only; everything else ran at full power. Now, from the
screensaver onwards, `main/display_ui.c` pauses the scale scan (`scale_set_idle()`, a live link
is kept) and puts Wi-Fi in `WIFI_PS_MAX_MODEM` (still connected, pushes answer slower); a tap
restores both. The mic (sound wake) was removed. Still running while dark: CPU at 240 MHz, the
RGB panel scan-out with bounce-buffer copies, and the speaker codec. Deep sleep after a long
dark spell would stop those; it needs touch-wake (GPIO4) tested first.

Low battery, from the smoothed VBAT (knobs at the top of `display_ui.c`, set from the 2026-11-22
full-load run, so they fire a little late at lighter loads): below **3400 mV** a dismissable
"Battery low" card and warning tone, once per discharge, never over a brew; below **3200 mV**
a "Battery empty" card, then deep sleep 10 s later with no wake source (press RESET or switch
the battery off and on after charging). It never sleeps mid-brew or with a brew still unsaved.
Deep sleep still leaves the charger's boost, board controller and LCD supply on, so the cell
keeps draining slowly; only `SW1` off stops it for storage.

The top of the curve: the reading sits flat at ~3955 mV for the first ~18 % of a run, so the
whole plateau now reads 100 % (it read 85 % on the old curve).

Unmeasured: actual current awake, dark, and in deep sleep. A meter in series with `J5` (or an
INA219) would settle the cell's real capacity; the 87 min run alone can't.
