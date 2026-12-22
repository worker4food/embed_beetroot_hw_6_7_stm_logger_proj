# STM32 environment logger

Reads temperature, pressure and humidity from a BME280 once per second, timestamps each sample from a DS1307 RTC, shows the values on an SSD1306 OLED and logs them to the internal Flash. Controlled over a UART console.

An STM32CubeMX/CMake firmware project for the STM32F411CEU6 (Black Pill-style board), using FreeRTOS.

## Wiring

| STM32 pin | Connect to | Notes |
|-----------|------------|-------|
| PB6 | SCL of all I2C devices | I2C1, 100 kHz |
| PB7 | SDA of all I2C devices | I2C1 |
| PA9 (TX) | USB-UART adapter RX | USART1 |
| PA10 (RX) | USB-UART adapter TX | USART1 |

The on-board LED (PC13) is used as the sleep indication LED, see the `led` command.

### I2C devices

All three devices share the I2C1 bus.

| Device | 7-bit address | Purpose |
|--------|---------------|---------|
| BME280 | `0x76` | Temperature, pressure, humidity |
| SSD1306 OLED, 128x64 | `0x3C` | Display |
| DS1307 | `0x68` | Real-time clock |

- The addresses are set in `app/include/hw_config.h`. BME280 modules with SDO pulled high use `0x77`, and some OLED modules use `0x3D`.
- A BMP280 will not work: the firmware checks the BME280 chip ID (`0x60`).
- The DS1307 and BME280 are required. If either one fails to initialize, the firmware prints an error to the console and does not start.
- The DS1307 must already be running with a valid time (year 2024 or later). The firmware waits up to 15 s for it and cannot set the clock itself.

## Prerequisites

- STM32CubeIDE or STM32CubeCLT (tested with STM32CubeCLT 1.22.0)

```sh
$ cmake --version
cmake version 4.3.1

$ ninja --version
1.13.2

$ STM32_Programmer_CLI --version
STM32CubeProgrammer version: 2.23.0

$ arm-none-eabi-gcc --version
arm-none-eabi-gcc (GNU Tools for STM32 14.3.rel1.20251027-0700) 14.3.1 20250623
```

## Build

```sh
cmake --preset Debug
cmake --build --preset Debug
```

Substitute `Release` for `Debug` above for a release build.

## Flash

Connect the board over SWD, then run:

```sh
STM32_Programmer_CLI -c port=SWD -d build/Debug/stm_logger_proj.elf -v -s
```

## Console

Connect to USART1 at 115200 baud, 8N1.

```text
> help

help:
 Lists all the registered commands

status: Show current sensor readings and buffer usage
log <on|off>: Enable or disable periodic Flash logging
led <on|off>: Enable or disable the sleep LED (on = MCU awake)
flush: Flush RAM log buffer to Flash
erase: Erase Flash log sector
dump [count|all]: Print last <count> (default 10) or all Flash records
```

After reset, logging is on and the sleep indication LED is off.

The log uses Flash sector 7 (128 KB, 8192 records). When it is full, logging stops until you run `erase` and then `log on`.
