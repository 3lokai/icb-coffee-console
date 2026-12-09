# Console Lite — engineering brief and RFQ (2026-11-30)

**Status: architecture and procurement discovery only. NOT a schematic, PCB layout, released BOM or fabrication package.** No orders placed. Objective: hobbyist-replicable open hardware, not production or certification. Reference prototype: Waveshare 4.3C, board-only benchmark INR 4,320 (docs/hardware.md).

## Design targets
- Preserve existing 800×480 landscape LVGL UI and Felicita Parallel BLE scale support; manual brewing, recipes, assets and history; Wi-Fi, USB flashing, audible cues, touch, microSD.
- ESP32-S3-WROOM-1-N16R8 (16 MB flash, octal 8 MB PSRAM) module, not bare IC; existing sdkconfig.defaults and partitions.csv rely on these resources.
- USB 5 V powered rev A with native USB Serial/JTAG, USB-C receptacle at enclosure edge, CC1/CC2 sink resistors, appropriate ESD and overcurrent protection, regulated 3.3 V with load/transient margin, EN/BOOT controls and debug/test pads. USB supply and backlight current budget must be measured. No battery connection on rev A unless independently reviewed.
- 16-bit parallel RGB565 preferred, LCD timing and initialization from exact supplier datasheet, touch I2C and reset/interrupt as required, correctly rated constant-current backlight driver. 800×480 RGB565 framebuffer 768,000 bytes; double buffer 1,536,000 bytes; verify DMA/bounce buffers and concurrent BLE/Wi-Fi stability.
- microSD (SPI preferred if GPIO budget allows; no silent format); PWM passive piezo with appropriate driver; expansion I2C/3.3 V/GND; optional RTC footprint if cost permits. Remove CAN, RS485, isolated I/O, mic and codec; ambient wake disabled, NTP replaces RTC initially; warn when offline clock invalid.
- No pin assignment until panel pinout and peripheral budget verified. Reserve USB GPIO19/20, avoid flash/PSRAM occupied pins, strapping pins and input-only constraints; validate exact module datasheet. Antenna at edge with keepout, preferably outside carrier board; avoid metal/display interference. Quote 2 vs 4 layers, prefer 4 if signal integrity or return paths require.
- Mechanical: exact LCD/CTP outline, connector pitch/contact direction, mounting points, bezel and enclosure fit; protect from splash/steam, no claims of waterproofing. Keep battery/charging for rev B, with protected 1S cell, power-path and suitable regulator/thermal/charge-current review.

## Display selection (blocking)
Preferred native landscape 4.3 inch 800×480 RGB panel with capacitive I2C touch, RGB565 compatibility, readily available 5/10/25 pieces, documented pinout/initialization/timings/backlight and drawings.
- Candidate DWIN LI48800T043TD3098-TC: Evelta SKU 353-LI48800T043TD3098-TC INR 1299.18 incl GST, 10+ INR 1045.95 ex GST. https://evelta.com/4-3-inch-480x800-tft-lcd-display-module-capacitive-touch-300nit/ . Native portrait 480×800, ST7701S, 40 pin 0.5 mm RGB24 per listing. Do not assume pin-compatible; confirm exact touch IC/FPC, 3-wire initialization if needed, RGB565 mapping, scan timings and rotation/performance; availability not confirmed.
- Landscape SmartElex ST7265 4.3 inch capacitive 800×480: INR 2502 listed https://robu.in/product-category/smartelex-tft-display/ ; expensive fallback, not purchase recommendation.
- Ask distributor for native landscape alternative below INR 900–1100 incl GST at 10 units, or low-cost integrated Sunton ESP32-8048S043C (verify memory/revision, price, availability and schematic). Integrated board may beat custom PCB at low volume; no verified Indian quote for Sunton.
- ESP32 module INR 407.10 incl GST, 10+ INR 327.75 ex GST: https://evelta.com/esp32-s3-wroom-1-n16r8-wi-fi-ble-module-transceiver-16mb-flash-pcb-antenna/
- Existing console cable only: DFRobot FIT0953 INR 318.60 https://evelta.com/type-c-l-shaped-male-to-female-extension-cable/ . Verify fit, USB data, charging current <= cable rating (2 A) before mounting. Do not assume USB-C extension compliance.

## Economics / decision gates
Planning assumptions, not quotes, for 10 assembled USB-only units: module 387, display 1234 (listed tiers incl GST), rest of electronics 250–450, PCB fabrication + SMT 350–750, enclosure 100–200; total INR 2321–3021/unit excluding shipping, one-time NRE, USB supply, SD card, rework and battery. Aim for <=2500 recurring, stretch <=2000 with cheaper panel. Compare landed integrated alternative. NRE amortization at 10 units is NRE/10; custom PCB may never be cheaper for small batch. Request separate NRE and recurring line items. No purchase of panels or bare modules until exact part frozen by designer; start with 1 display sample after confirmation, 2 assembled prototypes before 5–10 units.

## Supplier RFQ
Evelta sales@evelta.com: ask display/CTP spec and sample/5/10/25 incl GST pricing, current stock/reorder lead time, native landscape alternatives, integrated board alternative, FPC connector part number. 
T-Works Hyderabad enquiries@tworks.in https://tworks.telangana.gov.in/product-design-form : ask maker-friendly schematic/layout review, PCB fabrication and two assembled boards, bring-up lab access, KiCad support, fees and whether they can co-design with owner.
LionCircuits sales@lioncircuits.com https://www.lioncircuits.com/pcb-design-services : quote design review vs full schematic/layout, 2 prototypes, 5/10/25 assembled; NRE, stencil, panelization, components, setup, GST/shipping separate. 
SRM Designs Hyderabad info@srmdesigns.in https://www.srmdesigns.in/contact/ : fallback local design/bring-up quote.
Required design handover: editable KiCad project, schematic, PCB, exact BOM with MPN and alternate parts, footprint libraries, pin map, Gerbers, drill files, CPL/pick-and-place, assembly drawing, stackup, test plan, design notes, ownership and permission to publish open-source hardware (license to be agreed). No fabrication before ERC/DRC, independent electrical review and approved samples/quotes.

## Firmware migration checklist
- [x] Initial audit README, main/CMakeLists.txt, main/idf_component.yml, sdkconfig.defaults, partitions.csv, main/main.c, main/audio.c, main/battery.c, main/clock.c, main/sd_test.c.
- [ ] Search all BSP references and inventory exact functions, config and pin uses; preserve existing target/build unchanged.
- [ ] Add board selection and neutral display/touch/backlight/storage/audio/clock/power interfaces. Existing Waveshare adapter first; new target second.
- [ ] Replace codec audio with PWM tone sequence, disable ambient mic UI, optional RTC and battery UI capability flags. Remove expander-specific SD control on new target; no silent formatting. No use of old battery percentage curve on new board.
- [ ] Validate panel refresh/rotation, touch coordinate transform, no tearing/underrun under BLE+Wi-Fi+SD; monitor heap/PSRAM; preserve SD path and record format.
- [ ] Clean build both board targets, test USB flash, boot/recovery, backlight, SD, offline clock warning, BLE reconnect, flow and guided/manual brewing, sound cues, Wi-Fi, 60-minute soak, power/thermal and enclosure clearance. Record test results before public release.

## References
https://docs.waveshare.com/ESP32-S3-Touch-LCD-4.3C
https://documentation.espressif.com/esp-hardware-design-guidelines/en/latest/esp32s3/index.html
https://docs.espressif.com/projects/esp-faq/en/latest/software-framework/peripherals/lcd.html
https://www.openhasp.com/0.7.0/hardware/sunton/esp32-8048s0xx/

## Owner next action
Order existing console extension only (and unrelated generic spares if desired). Contact T-Works with working prototype, repo and brief; email Evelta for panel sourcing in parallel. Approve exact panel and NRE ceiling before schematic/layout work. 
