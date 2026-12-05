# Toolchain and initial build

## Version provenance

ESP-IDF v6.0.2 is listed in the exact board's
[official CI configuration](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-4.3C/blob/main/config/ci.json).
The local SDK reports v6.0.2 and commit
`7101770dc6db2667b3c477cc31365dd1acd6db4e`. Its Python environment
(`~/.espressif/python_env/idf6.0_py3.15_env`) was rebuilt on mise Python 3.15.2 on
2026-11-21, after mise's `latest` moved past 3.14.7 and broke the old env; the clean
build passed with 0 warnings. `export.sh` picks the env from whichever `python3` comes
first on PATH. Interactive shells get mise 3.15.2. A non-interactive shell can get
system 3.14 instead, so there set
`IDF_PYTHON_ENV_PATH=~/.espressif/python_env/idf6.0_py3.15_env` before sourcing.
`.venv-esptool/` is on 3.15.2 too (esptool 5.1.0).

The downloaded managed BSP manifest reports version 3.0.1, requires IDF >=5.3,
and identifies upstream commit `bfeb6e6d5737178cdde78b630c8118074da0a657`, path
`bsp/esp32_s3_touch_lcd_4_3c` in
[Waveshare-ESP32-components](https://github.com/waveshareteam/Waveshare-ESP32-components).
The application manifest requires exactly IDF 6.0.2 and BSP 3.0.1. Resolved hashes
and versions are recorded in `dependencies.lock`; do not edit managed source files.

## Configuration provenance

QIO 80 MHz flash, 16 MB flash size, octal 80 MHz PSRAM and 240 MHz CPU settings
come from the exact board's
[03_lcd defaults](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-4.3C/blob/main/examples/esp-idf/03_lcd/sdkconfig.defaults).
These upstream `main` links are mutable; this project's committed defaults record
the settings selected for bring-up. Instruction/rodata relocation into PSRAM is
unnecessary for the serial test and is not enabled.

USB Serial/JTAG is selected for the confirmed native Espressif USB interface.
The custom partition table provides NVS, PHY data and a 2 MiB factory app, leaving
the remainder unallocated. It is an initial project layout, not a copy of the
factory image's partition layout. Flashing it requires the preserved full dump
for exact factory recovery.

The initial serial increment did not initialize display, expander, touch, SD or audio.
The BSP resolves `custom_io_expander_ch32v003` 2.0.0; subsequent schematic/protocol validation and
peripheral results are recorded in [hardware-bringup.md](hardware-bringup.md).

## Verification

On 2026-10-05, `idf.py build` succeeded from a new build directory and generated
configuration using the pinned versions. The BSP and its dependencies compiled.
`build/coffee_console.bin` is 172,304 bytes (`0x2a110`), within the 2 MiB app
partition. Configuration confirms USB Serial/JTAG, 16 MB flash and octal 80 MHz
PSRAM with startup memory testing enabled.

ESP-IDF emits upstream Kconfig notes about bool defaults and duplicate Bluetooth
rename mappings; they did not prevent configuration or compilation. The SDK's
esptool is 5.4.0; this is separate from the isolated 5.1.0 factory-backup tool.
Flash arguments use `dio` for the image header even though QIO is configured:
ESP-IDF's `components/esptool_py/Kconfig.projbuild` explicitly uses DIO headers for
QIO/QOUT and upgrades the mode in the bootloader. No mode workaround was applied.

The first sandboxed build could not create the component cache; the build succeeded
with approved cache/network access. The build step itself did not flash firmware. The subsequent host flash and boot
are verified below.

## First hardware boot — verified 2026-10-05

Reviewed saved ESP-IDF logs in `build/log/`:
`idf_py_stdout_output_1005504` (flash), `idf_py_stdout_output_1007780`
(monitor), and its matching stderr log.

- Flash tool identified the chip as ESP32-S3 revision v0.2.
- Bootloader, partition table and app writes all passed hash verification.
- Bootloader reports ESP-IDF v6.0.2, QIO flash at 80 MHz, 16 MB flash.
- Octal PSRAM: 8 MB at 80 MHz; `SPI SRAM memory test OK`.
- Application reports flash 16,777,216 bytes and PSRAM 8,388,608 bytes.
- Four heartbeat entries appear at log timestamps 529, 5529, 10529 and 15529 ms;
  free heap remains 8,745,400 bytes. This is a short boot check, not a soak test.
- Reset reason is `USB_UART_CHIP_RESET`; monitor stderr contains address decoding,
  with no panic shown in the captured boot.

Serial and memory bring-up pass. Display, touch, SD, Wi-Fi, audio and BLE remain
unverified by this firmware. Raw logs are generated/ignored; this summary preserves
observed results in documentation.
