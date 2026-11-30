# Local BSP 3.0.1 override

Unmodified registry BSP 3.0.1 source from Waveshare commit
`bfeb6e6d5737178cdde78b630c8118074da0a657`, except in `esp32_s3_touch_lcd_4_3c.c`:
enable `bounce_buffer_size_px = BSP_LCD_H_RES * 10`, and (2026-11-21) give a rotated display
the frame buffer count the LVGL adapter requires (`rgb_fbs`, 3 instead of 2) for
Settings > Screen "Upside down".
The upstream LICENSE is retained. Registry cache metadata is excluded.

This matches the official 4.3C example at board-repository revision
`44e412f08c1e68c0da826bc5f51436f156a02eea`,
`examples/esp-idf/12_lvgl_transplant/components/rgb_lcd_port/rgb_lcd_port.h`.
It addresses RGB shifts/flicker under combined display and network load.
No pins, timings, touch, audio or SD drivers are replaced.

The root sdkconfig.defaults selects two framebuffers, PSRAM code/rodata placement,
64-byte cache lines and performance optimization from that official example.
Continuous VSYNC restart is disabled; the RGB driver handles bounce-buffer recovery.
Remove this override when a pinned upstream BSP exposes equivalent buffering.
