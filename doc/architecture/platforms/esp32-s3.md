# ESP32-S3

Dual-core ESP32-S3 boards with 8 or 16 MB flash and PSRAM. They are the largest ESP32 targets: HUB75 panels up to 64x64, a TFT with 8-bit parallel interface and the Makapix variants, which keep a file cache in PSRAM.

- [Boards in this family](#boards-in-this-family)
- [Deployment](#deployment)
- [Static view](#static-view)
- [Startup and update](#startup-and-update)
- [Characteristics](#characteristics)
- [Optimisation](#optimisation)
- [Related documents](#related-documents)

## Boards in this family

| Environment | Board | Display | Feature profile | Flash | PSRAM | Partition table | Hardware |
| ----------- | ----- | ------- | --------------- | ----- | ----- | --------------- | -------- |
| `adafruit_matrixportal_s3-HUB75-64x64` | Adafruit MatrixPortal ESP32-S3 | HUB75 panel 64x64 | `normal` | 8 MB | 2 MB | `8MB.csv` | [Adafruit MatrixPortal ESP32-S3](../../boards/README.md#adafruit-matrixportal-esp32-s3---hub75-panel) |
| `adafruit_matrixportal_s3-HUB75-64x64-makapix` | Adafruit MatrixPortal ESP32-S3 | HUB75 panel 64x64 | `makapixNormal` | 8 MB | 2 MB, PSRAMFS 1 MiB | `8MB.csv` | [Adafruit MatrixPortal ESP32-S3](../../boards/README.md#adafruit-matrixportal-esp32-s3---hub75-panel) |
| `esp32-s3-devkitc-1-n16r8v-LED-32x8` | ESP32-S3-DevKitC-1-N16R8V | LED matrix 32x8 (WS2812B) | `normal` | 16 MB | 8 MB | `16MB.csv` | [ESP32-S3 DEVKITC-1-N16R8V](../../boards/README.md#esp32-s3-devkitc-1-n16r8v) |
| `esp32-s3-devkitc-1-n16r8v-LED-32x16` | ESP32-S3-DevKitC-1-N16R8V | LED matrix 32x16 (WS2812B) | `normal` | 16 MB | 8 MB | `16MB.csv` | [ESP32-S3 DEVKITC-1-N16R8V](../../boards/README.md#esp32-s3-devkitc-1-n16r8v) |
| `lilygo-t-display-s3-TFT-32x8` | LILYGO T-Display-S3 | TFT ST7789 170x320, shows 32x8 | `normal` | 16 MB | 8 MB | `16MB.csv` | [LILYGO ESP32 T-Display S3](../../boards/README.md#lilygo-esp32-t-display-s3) |
| `lilygo-t-display-s3-TFT-64x16` | LILYGO T-Display-S3 | TFT ST7789 170x320, shows 64x16 | `normal` | 16 MB | 8 MB | `16MB.csv` | [LILYGO ESP32 T-Display S3](../../boards/README.md#lilygo-esp32-t-display-s3) |
| `lilygo-t-display-s3-TFT-64x16-makapix` | LILYGO T-Display-S3 | TFT ST7789 170x320, shows 64x16 | `makapixNormal` | 16 MB | 8 MB, PSRAMFS 2 MiB | `16MB.csv` | [LILYGO ESP32 T-Display S3](../../boards/README.md#lilygo-esp32-t-display-s3) |

Sources: [config/board.ini](../../../config/board.ini), [config/display.ini](../../../config/display.ini), the overview table in [doc/boards/README.md](../../boards/README.md). `BOARD_HAS_PSRAM` is set in `config/board.ini` for the DevKitC-1 and the T-Display-S3, and by the PlatformIO board definition `adafruit_matrixportal_esp32s3` for the MatrixPortal S3. The PSRAMFS sizes are `CONFIG_FILESYSTEM_PSRAMFS_SIZE` in `config/board.ini`.

## Deployment

![esp32-s3-deployment](../svg/esp32_s3_deployment.svg)

The flash has the same structure as on every ESP32, see [esp32-common.md](esp32-common.md#partition-tables). New compared with the classic ESP32 is the PSRAM, and on the Makapix variants a RAM file system in it: PSRAMFS, mounted at start-up by `lib/Utilities/src/FileSystem.cpp` and used by the Makapix plugin as file cache (`FILE_CACHE_FS` in `lib/MakapixPlugin/src/MakapixTypes.h`). Its content is lost at every restart. The MatrixPortal S3 drives a HUB75 panel, the DevKitC-1 a WS2812B LED matrix, the T-Display-S3 its TFT over an 8-bit parallel bus (`TFT_PARALLEL_8_BIT`).

## Static view

![esp32-s3-layers](../svg/esp32_s3_layers.svg)

- HAL: `HalHub75Esp32` (MatrixPortal S3), `HalLedMatrix` (DevKitC-1) or `HalTftDisplay` (T-Display-S3) for board and display driver, `HalEsp32`, `HalCommon`, `Sensors`.
- Feature profiles: [`normal`](../../../config/configNormal.ini), and [`makapixNormal`](../../../config/configMakapixNormal.ini) for the Makapix variants. `makapixNormal` is `normal` without `AudioService`, `MqttApiTopicHandler`, ChicagoBusTracker, GrabViaMqtt, SignalDetector and SoundReactive, plus the Makapix plugin, which uses `MqttService` and `HttpService` itself (22 plugins).

## Startup and update

The startup and update flow is identical to the shared ESP32 flow.

![esp32-startup-update](../svg/esp32_startup_update.svg)

See [esp32-common.md](esp32-common.md#boot-chain-and-update). On the Makapix variants the filesystem start-up mounts PSRAMFS in addition to LittleFS; it starts empty after every boot, therefore an update does not touch it.

## Characteristics

- Dual-core ESP32-S3 (2x Xtensa LX7, 240 MHz) with PSRAM on every board of the family.
- The only family with Makapix variants and a RAM file system.
- Largest displays of the ESP32 targets: HUB75 64x64 and a TFT showing 64x16.
- The MatrixPortal S3 has no I2S microphone (`CONFIG_PIN_I2S_*` not connected), the audio plugins are compiled in but cannot run there.
- USB is the native USB of the S3; the board definitions enable `ARDUINO_USB_CDC_ON_BOOT` or `ARDUINO_USB_MODE`.

## Optimisation

**Bottleneck: internal RAM for everything that cannot move to PSRAM.** Flash and PSRAM have room.

| Figure | Value | Source |
| ------ | ----- | ------ |
| Application partition `ota_0` | 4160 KiB (8 MB) / 11968 KiB (16 MB) | `partitionTables/8MB.csv`, `16MB.csv` |
| Filesystem partition `spiffs` | 3072 KiB (8 MB) / 3456 KiB (16 MB) | `partitionTables/8MB.csv`, `16MB.csv` |
| PSRAM | 2 MB (MatrixPortal S3), 8 MB (DevKitC-1, T-Display-S3) | overview table in `doc/boards/README.md` |
| PSRAMFS | 1 MiB (MatrixPortal S3, "half of total free PSRAM"), 2 MiB (T-Display-S3, "quarter of total free PSRAM") | comments in `config/board.ini` |

- PSRAM holds large, non time critical data: JSON documents (`PsramJsonDocument` allocates with `ps_malloc()` first), the Makapix file cache, image data of plugins.
- Internal RAM must hold what PSRAM cannot serve: DMA buffers (HUB75 panel, I2S microphone, LCD bus of the T-Display-S3), FreeRTOS task stacks, interrupt handlers and the Wi-Fi and TCP/IP buffers. A larger HUB75 chain or a deeper colour depth grows the DMA buffers.
- The HUB75 refresh runs by DMA in the background; Wi-Fi traffic and the display update share the bus and the memory bandwidth with it. Visible flicker under Wi-Fi load is a hint to lower the colour depth (`CONFIG_HUB75_PIXEL_COLOR_DEPTH_BITS`, 8 by default in `config/display.ini`) (estimate, not measured).
- On the MatrixPortal S3 the 1 MiB PSRAMFS takes half of the free PSRAM; increase it only together with a measurement of the remaining PSRAM.
- `makapixNormal` drops `AudioService` and the MQTT topic handler, which keeps RAM free for the Makapix plugin; do not add them back to that profile without checking the heap.

## Related documents

- [ESP32 common part](esp32-common.md): boot chain, partition tables, FreeRTOS tasks
- [Architecture README](../README.md): the platform independent architecture
- [Boards](../../boards/README.md): hardware of the boards
- [SW-UPDATE.md](../../config/SW-UPDATE.md): installation and update
- [PLUGINS.md](../../PLUGINS.md): the Makapix plugin
