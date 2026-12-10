# Example of Flashing Through SPI Using the Flasher Stub

## Overview

This example demonstrates how to flash an Espressif MCU (target) with SPI download support from another MCU (host) using the `esp_serial_flasher` and the flasher stub. In this case, another Espressif MCU is used as the host. Binaries to be flashed from the host MCU to the target Espressif SoC are placed in the `target-firmware` folder and are converted into C-array during build process.

The following steps are performed in order to re-program the targets memory:

1. SPI2 through which the binaries will be transferred is initialized.
2. The host puts the slave device into the SPI download mode, connects and uploads the flasher stub by calling `esp_loader_connect_with_stub_provider()` with `esp_loader_spi_stub_provider`, which selects a bundled stub built with SPI transport support.
3. Then `esp_loader_flash_start()` is called to enter the flashing mode and erase the amount of memory to be flashed.
4. `esp_loader_flash_write()` function is called repeatedly until the whole binary image is transferred.
5. Steps 3 and 4 are repeated for the bootloader, the partition table and the app.
6. The target is reset to boot the newly flashed firmware.
7. UART2 is initialized for the connection to the target and its output is continually read and printed out.

## Hardware Required

- **Host**: Any Espressif development board (e.g., ESP32-DevKitC, ESP-WROVER-KIT, etc.)
- **Target**: Espressif MCU with SPI download support and a bundled SPI stub:
  - ESP32-C2, ESP32-C3
  - ESP32-S2, ESP32-S3
  - ESP32-H2, ESP32-H21
  - ESP32-P4
- One or two USB cables for power supply and programming.
- Jumper cables for host-to-target connections.

## Hardware Connection

This example uses the **SPI interface**. For detailed interface information, strapping pin requirements, and general hardware considerations, see the [Hardware Connections Guide](../../docs/hardware-connections.md#spi-interface).

**ESP32-S3-to-Espressif SoC Pin Assignment:**

| ESP32-S3 (host) | Espressif SoC (target) |
| :-------------: | :--------------------: |
|      IO_5       |         RESET          |
|      IO_12      |          CLK           |
|      IO_10      |           CS           |
|      IO_13      |          MISO          |
|      IO_11      |          MOSI          |
|      IO_14      |         QUADWP         |
|      IO_9       |         QUADHD         |
|      IO_13      |        STRAP_B0        |
|      IO_2       |        STRAP_B1        |
|      IO_3       |        STRAP_B2        |
|      IO_4       |        STRAP_B3        |
|      IO_6       |        UART0_RX        |
|      IO_7       |        UART0_TX        |

> [!NOTE]
>
> - **Strapping Pins**: Configuration varies by target chip - consult the target's Technical Reference Manual for the specific strapping pin values required
> - **UART Monitoring**: Optional 2-pin UART connection for real-time target output

## Prepare Target Firmware

Place the required target firmware binaries in the `target-firmware/` directory. You can use your own binaries, build them from the esp-idf examples, or build them from the source in the `test/target-example-src` directory.

**Required binaries:**

- `bootloader.bin` - ESP bootloader binary
- `partition-table.bin` - Partition table configuration
- `app.bin` - Main application binary

## Build and Flash

To run the example, type the following command:

```CMake
idf.py -p PORT flash monitor
```

(To exit the serial monitor, type `Ctrl-]`.)

See the Getting Started Guide for full steps to configure and use ESP-IDF to build projects.

## Configuration

For details about available configuration options, please refer to the top level [README.md](../../README.md).

## Example Output

Here is the example's console output:

```text
I (xxx) spi_flasher: Connected to target
I (xxx) spi_flasher: Loading bootloader...
Erasing flash (this may take a while)...
Start programming
Progress: 100 %
Finished programming
Flash verified
I (xxx) spi_flasher: Loading partition table...
Erasing flash (this may take a while)...
Start programming
Progress: 100 %
Finished programming
Flash verified
I (xxx) spi_flasher: Loading app...
Erasing flash (this may take a while)...
Start programming
Progress: 100 %
Finished programming
Flash verified
I (xxx) spi_flasher: Done!
I (xxx) spi_flasher: ********************************************
I (xxx) spi_flasher: *** Logs below are print from slave .... ***
I (xxx) spi_flasher: ********************************************
Hello world!
...
```
