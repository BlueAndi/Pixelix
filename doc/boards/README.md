# PIXELIX <!-- omit in toc -->

![PIXELIX](../images/LogoBlack.png)

[![License](https://img.shields.io/badge/license-MIT-blue.svg)](http://choosealicense.com/licenses/mit/)

## Boards <!-- omit in toc -->

Pixelix supports different ESP32 development boards. Own PCBs were developed too for easier assembling of e.g. the LED matrix, sensors, etc.

To find out which part shall be connected to which pin of your development board you can see in the following chapters.

- [Development Boards](#development-boards)
  - [Overview](#overview)
  - [Adafruit ESP32 Feather V2](#adafruit-esp32-feather-v2)
  - [Adafruit MatrixPortal ESP32-S3 - HUB75 panel](#adafruit-matrixportal-esp32-s3---hub75-panel)
  - [AZ-Delivery ESP-32 Dev Kit C V4](#az-delivery-esp-32-dev-kit-c-v4)
  - [DOIT ESP32 DEVKIT V1](#doit-esp32-devkit-v1)
  - [DOIT ESP32 DEVKIT V1 - HUB75 panel](#doit-esp32-devkit-v1---hub75-panel)
  - [ESP32-S3 DEVKITC-1-N16R8V](#esp32-s3-devkitc-1-n16r8v)
  - [ESP32 NodeMCU](#esp32-nodemcu)
  - [LILYGO® TTGO ESP32 T-Display](#lilygo-ttgo-esp32-t-display)
  - [LILYGO® ESP32 T-Display S3](#lilygo-esp32-t-display-s3)
  - [M5Stack Core ESP32 WiFi and Bluetooth Module Development Board](#m5stack-core-esp32-wifi-and-bluetooth-module-development-board)
  - [WEMOS Lolin S2 Mini](#wemos-lolin-s2-mini)
- [Pixelix Board v1.5](#pixelix-board-v15)
- [Pixelix Board v2.0](#pixelix-board-v20)
- [Pixelix Board v2.1](#pixelix-board-v21)
- [Ulanzi TC001 smart pixel clock](#ulanzi-tc001-smart-pixel-clock)
- [Ulanzi TC002 smart pixel clock (experimental)](#ulanzi-tc002-smart-pixel-clock-experimental)
- [Issues, Ideas And Bugs](#issues-ideas-and-bugs)
- [License](#license)
- [Contribution](#contribution)

## Development Boards

### Overview

| Eval. Board                      | MCU      | Cores | Frequency | SRAM (DRAM/IRAM) | PSRAM | Flash      |
| -------------------------------- | -------- | ----- | --------- | ---------------- | ----- | ---------- |
| Adafruit ESP32 Feather V2        | ESP32    | 2     | 240 MHz   | 520 kB (320/200) | 2 MB  | 8 MB       |
| Adafruit MatrixPortal ESP32-S3   | ESP32-S3 | 2     | 240 MHz   | 520 kB (320/200) | 2 MB  | 8 MB       |
| AZ-Delivery ESP-32 Dev Kit C V4  | ESP32    | 2     | 240 MHz   | 520 kB (320/200) | -     | 4 MB       |
| DOIT ESP32 DEVKIT V1             | ESP32    | 2     | 240 MHz   | 520 kB (320/200) | -     | 4 MB       |
| ESP32-S3 DEVKITC-1-N16R8V        | ESP32-S3 | 2     | 240 MHz   | 520 kB (320/200) | 8 MB  | 16 MB      |
| ESP32 NodeMCU                    | ESP32    | 2     | 240 MHz   | 520 kB (320/200) | -     | 4 MB       |
| LILYGO&reg; TTGO ESP32 T-Display | ESP32    | 2     | 240 MHz   | 520 kB (320/200) | -     | 4 or 16 MB |
| LILYGO&reg; ESP32 T-Display S3   | ESP32-S3 | 2     | 240 MHz   | 520 kB (320/200) | 8 MB  | 16 MB      |
| M5Stack Core ESP32               | ESP32    | 2     | 240 MHz   | 520 kB (320/200) | -     | 16 MB      |
| WEMOS Lolin S2 Mini              | ESP32-S2 | 1     | 240 MHz   | 520 kB (320/200) | 2 MB  | 4 MB       |
| Ulanzi TC001                     | ESP32    | 2     | 240 MHz   | 520 kB (320/200) | -     | 4 MB       |

### Adafruit ESP32 Feather V2

- Manufacturer: [Adafruit](https://learn.adafruit.com/adafruit-esp32-feather-v2)
- Pinning:
  - Board: [board:adafruit_feather_esp32_v2-LED-32x8](../../config/board.ini)
  - Display: [display:led_matrix_column_major_alternating](../../config/display.ini)
- Compatible with Pixelix boards.

### Adafruit MatrixPortal ESP32-S3 - HUB75 panel

- Manufacturer: [Adafruit](https://learn.adafruit.com/adafruit-matrixportal-s3)
- Pinning:
  - Board: [board:adafruit_matrixportal_s3-HUB75-64x64](../../config/board.ini)
  - Display: [display:hub75-adafruit-matrixportal-esp32s3](../../config/display.ini)
- Not compatible with Pixelix boards.
- [Housing](./hub75/housing/hub75.scad) for HUB74 64x64 pixel 3 mm pitch (192x192x15 mm)

### AZ-Delivery ESP-32 Dev Kit C V4

- Manufacturer: [AZ-Delivery](https://www.az-delivery.de/products/esp-32-dev-kit-c-v4)
- Pinning:
  - Board: [board:az-delivery-devkit-v4-LED-32x8](../../config/board.ini)
  - Display: [display:led_matrix_column_major_alternating](../../config/display.ini)
- Compatible with Pixelix boards.

### DOIT ESP32 DEVKIT V1

- Pinning:
  - Board: [board:esp32doit-devkit-v1-LED-32x8](../../config/board.ini)
  - Display: [display:led_matrix_column_major_alternating](../../config/display.ini)
- Compatible with Pixelix boards.

### DOIT ESP32 DEVKIT V1 - HUB75 panel

- Pinning:
  - Board: [board:esp32doit-devkit-v1-HUB75-64x64](../../config/board.ini)
  - Display: [display:hub75-esp32](../../config/display.ini)
- Pixelix boards doesn't support HUB75 panels.

### ESP32-S3 DEVKITC-1-N16R8V

- Reference design: [ESP32-S3-DevKitC-1](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/index.html)
- Pinning:
  - LED matrix 32x8
    - Board: [board:esp32-s3-devkitc-1-n16r8v-LED-32x8](../../config/board.ini)
    - Display: [display:led_matrix_column_major_alternating](../../config/display.ini)
  - LED matrix 32x16
    - Board: [board:esp32-s3-devkitc-1-n16r8v-LED-32x16](../../config/board.ini)
    - Display: [display:led_matrix_32x16_column_major_alternating](../../config/display.ini)
- Not compatible with Pixelix boards.

### ESP32 NodeMCU

- Pinning:
  - Board: [board:esp32-nodemcu-LED-32x8](../../config/board.ini)
  - Display: [display:led_matrix_column_major_alternating](../../config/display.ini)
- Compatible with Pixelix boards.

### LILYGO&reg; TTGO ESP32 T-Display

The LILYGO&reg; TTGO ESP32 T-Display is handled separately because it uses its onboard display instead of an external LED matrix.

- Manufacturer: [Lilygo](https://lilygo.cc/products/t-display?srsltid=AfmBOoqYRjCX8MV0n_o-94-pFiF6-dUzS7QKkgV3mP2jYdcxx3uaqSSq)
- Pinning:
  - Board: [board:lilygo-ttgo-t-display-TFT-32x8](../../config/board.ini)
  - Display: [display:lilygo_ttgo_tdisplay](../../config/display.ini)
- Not compatible with Pixelix boards.

### LILYGO&reg; ESP32 T-Display S3

The LILYGO&reg; ESP32 T-Display S3 is handled separately because it uses its onboard display instead of an external LED matrix.

- Manufacturer: [Lilygo](https://www.lilygo.cc/products/t-display-s3)
- Pinning:
  - Variant: 32x8
    - Board: [board:lilygo-t-display-s3-TFT-32x8](../../config/board.ini)
    - Display: [display:lilygo_tdisplay-s3-32x8](../../config/display.ini)
  - Variant: 64x16
    - Board: [board:lilygo-t-display-s3-TFT-64x16](../../config/board.ini)
    - Display: [display:lilygo_tdisplay-s3-64x16](../../config/display.ini)
- Not compatible with Pixelix boards.

### M5Stack Core ESP32 WiFi and Bluetooth Module Development Board

- Manufacturer: [M5Stack](https://m5stack.com/)
- Pinning:
  - Board: [board:m5stack_core-TFT-32x8](../../config/board.ini)
  - Display: [display:m5stack_core](../../config/display.ini)
- Not compatible with Pixelix boards.

### WEMOS Lolin S2 Mini

- Manufacturer: [WEMOS](https://www.wemos.cc/en/latest/s2/s2_mini.html)
- Pinning:
  - Board: [board:wemos_lolin_s2_mini-LED-32x8](../../config/board.ini)
  - Display: [display:led_matrix_column_major_alternating](../../config/display.ini)
- Not compatible with Pixelix boards.

## Pixelix Board v1.5

This board was original developed with a ESP32 DevKit V1 development board as piggy bag.

- [Hardware description](./pixelix/v1.5/ELECTRONIC.md)
- [Bill of material](./pixelix/v1.5/BOM.md)
- [Pinning](../../lib/HalLedMatrix/src/Board.h)
- [Schematic](./pixelix/v1.5/schematics/)
- [PCB](./pixelix/v1.5/pcb/)
- [Housing Part 1](https://www.thingiverse.com/thing:2791276)
- [Housing Part 2](https://www.thingiverse.com/thing:3884621)

## Pixelix Board v2.0

The Pixelix board v2.0 is the successor of Pixelix board v1.5. It was designed for ESP32 DevKit V4 (4 MB flash) and the Adafruit ESP32 Feather V2 (8 MB flash) development board as piggy bag.

- [Hardware description](./pixelix/v2.0/ELECTRONIC.md)
- [Bill of material](./pixelix/v2.0/BOM.md)
- [Pinning](../../lib/HalLedMatrix/src/Board.h)
- [Housing](./pixelix/housing/)

## Pixelix Board v2.1

The Pixelix board v2.1 is the successor of Pixelix board v2.0. It was designed for ESP32 DevKit V4 (4 MB flash) and the Adafruit ESP32 Feather V2 (8 MB flash) development board as piggy bag.

- [Hardware description](./pixelix/v2.1/ELECTRONIC.md)
- [Bill of material](./pixelix/v2.1/BOM.md)
- [Pinning](../../lib/HalLedMatrix/src/Board.h)
- [Housing](./pixelix/housing/)

## Ulanzi TC001 smart pixel clock

- Manufacturer: [Ulanzi](https://www.ulanzi.com/products/ulanzi-pixel-smart-clock-2882)
- Pinning:
  - Board: [board:ulanzi-tc001-LED-32x8](../../config/board.ini)
  - Display: [display:led_matrix_row_major_alternating](../../config/display.ini)

## Ulanzi TC002 smart pixel clock (experimental)

Experimental: Pixelix runs as a Linux application on the clock, it is not flashed. Milestone 1 can only be started from a PC with adb, nothing is installed.

- Environment: `ulanzi-tc002-LED-52x16`
- Documentation: [Ulanzi TC002](./ulanzi-tc002/README.md)

## Issues, Ideas And Bugs

If you have ideas or found a bug, create an [issue](https://github.com/BlueAndi/Pixelix/issues). If you want to fix it yourself, clone the repository and open a pull request.

## License

The whole source code is published under the [MIT license](http://choosealicense.com/licenses/mit/).
Consider the different licenses of the used third party libraries too!

## Contribution

Unless you explicitly state otherwise, any contribution intentionally submitted for inclusion in the work by you, shall be licensed as above, without any
additional terms or conditions.
