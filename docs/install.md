# Build and install

Developer preview; verify CI and hardware on a backed-up exact board. Toolchain: ESP-IDF v6.0.2, ESP32-S3, Waveshare BSP 3.0.1 (local patched override), LVGL 9.4.0, pinned dependency lock. Follow [ESP-IDF installation](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/get-started/index.html).

## Build

Install and activate ESP-IDF v6.0.2. Clone this repository and run from its root:

```sh
idf.py set-target esp32s3
idf.py build
```

No Wi-Fi credentials, signing key or ICB login required. Do not reuse a signed sdkconfig from another project. Keep generated files out of Git.

## Flash after build validation

1. Disconnect battery and other peripherals; connect exact 4.3C board with USB data cable. Identify its actual serial port from the OS device list.
2. Back up the complete 16 MB flash locally using esptool and verify size and SHA-256. See [esptool documentation](https://docs.espressif.com/projects/esptool/en/latest/esp32s3/). Do not publish flash backups, which can contain credentials. Back up SD contents too.
3. Replace PORT below with the verified board's port (for example COM3 or /dev/ttyACM0). Flashing replaces bootloader, partition table and app. Do not routinely erase the whole chip.

```sh
idf.py -p PORT flash monitor
```

4. Exit monitor with Ctrl+]. Confirm display, touch, audio, SD, Wi-Fi and scale in Settings. Follow the hardware checklist.

For recovery use the [official Waveshare repository](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-4.3C). No tested prebuilt firmware yet. CI artifacts, if available, are untested development binaries. The candidate has no Wi-Fi update server; USB is the recovery path. RTC uses IST by default; timezone selection pending.
