# Hardware and bill of materials

| Item | Qty | Notes |
| --- | ---: | --- |
| Waveshare ESP32-S3-Touch-LCD-4.3C | 1 | [Manufacturer board and schematic](https://www.waveshare.com/esp32-s3-touch-lcd-4.3c.htm); exact model only |
| USB-C cable and suitable 5 V supply | 1 | Follow manufacturer's input requirements; data-capable cable for flashing |
| microSD card | 1 | FAT32 for recipes and brew history; back up existing data |
| Felicita Parallel BLE scale | optional | Needed for automatic live-weight guidance; manual timer is separate |
| Insulating enclosure, feet, fasteners | optional | Prototype used PVC foamboard; final drawings and dimensions pending |
| Protected 3.7 V single-cell Li-Po | optional | Not in first acceptance baseline; verify polarity, charger and ratings before connecting |

Start USB-powered on a nonconductive dry surface. No soldering or external wiring is required for this baseline. Keep exposed electronics and power connections away from water, steam and heat. Avoid pressure on the LCD or battery; allow clearance for speaker, ports and ventilation. Use the board's existing switch. Optional battery/external switch wiring, enclosure plans and purchase links will follow verified specifications.

## Wiring overview (USB only)

    5 V USB supply / PC -- USB-C cable --> 4.3C board
                                             | built-in LCD/touch/speaker
                                             | microSD
    Felicita Parallel <------- BLE ---------+

Check the exact USB connector and input requirements against manufacturer documentation.

## India sourcing (checked 30 November 2026)

| Item | Source | Status |
| --- | --- | --- |
| Waveshare 4.3C, SKU 33799 | [Hubtronics](https://hubtronics.in/esp32-s3-touch-lcd-4-3c) | Exact prototype board; listed ₹4,320 incl. GST, not a receipt |
| 26 AWG hookup cable | [Robu red/black/green cable](https://robu.in/product/26awg-3-core-silicone-cable-multicore/) | Example source; exact prior SKU not confirmed; optional |
| Protected 3.7 V 2000 mAh cell | [Robu NOVA 103450](https://robu.in/product/nova-103450-2000mah-3-7v-lipo-battery-pack/) | Candidate only, ₹329 listed; not the prototype's KP-523450 |
| External switch | [Robu slide switches](https://robu.in/product-category/slide-switches/) | Optional; exact switch and rated wiring not verified |
| microSD / USB-C / enclosure materials | Local or existing supplies | No verified order link |

Prices and availability can change. Use the manufacturer [4.3C documentation](https://docs.waveshare.com/ESP32-S3-Touch-LCD-4.3C) for the MX1.25 battery header and onboard charging. Do not assume wire colors or connector pin order; verify polarity and charger/cell compatibility. The prototype used a spare KP-523450 3.7 V 2000 mAh cell, connector adapted locally. No additional charge/boost board is required for the USB-only baseline. The candidate battery has a different size; do not assume it fits.

On battery, the firmware warns once below about 3.4 V and turns itself off (deep sleep) below about 3.2 V, never during a brew or with a brew still unsaved. After charging, press RESET or switch the battery off and on. Deep sleep still drains the cell slowly through the board's charger and display supply; switch the battery off for storage. These thresholds came from one full-brightness run on the prototype and are not calibrated for other cells.

## Prototype enclosure notes (not a cutting template)

The previous foamboard concept uses a tilted display; the prototype enclosure used 5 mm PVC foamboard with a planned removable 3 mm front frame. The measured screen-area reference was approximately 110 × 74 mm, with a reported ~7 mm bezel. These are workshop measurements, not a certified board outline or final cut sizes. Confirm actual exterior dimensions, screw holes, USB-C access, clearance and battery separation on the physical unit before cutting. Final photographs and measured enclosure plan remain pending.
