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
