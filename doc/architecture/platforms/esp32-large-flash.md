# ESP32 8/16 MB

Classic dual-core ESP32 boards with 8 or 16 MB flash. Flash is plentiful, so they use the full feature profile `normal`. What limits them is internal RAM: only the Adafruit Feather V2 has PSRAM.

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
| `adafruit_feather_esp32_v2-LED-32x8` | Adafruit ESP32 Feather V2 | LED matrix 32x8 (WS2812B) | `normal` | 8 MB | 2 MB | `8MB.csv` | [Adafruit ESP32 Feather V2](../../boards/README.md#adafruit-esp32-feather-v2) |
| `lilygo-ttgo-t-display-TFT-32x8` | LILYGO TTGO ESP32 T-Display | TFT ST7789 135x240, shows 32x8 | `normal` | 8 MB (configured) | - | `8MB.csv` | [LILYGO TTGO ESP32 T-Display](../../boards/README.md#lilygo-ttgo-esp32-t-display) |
| `m5stack_core-TFT-32x8` | M5Stack Core ESP32 | TFT ILI9341 320x240, shows 32x8 | `normal` | 16 MB | - | `16MB.csv` | [M5Stack Core ESP32](../../boards/README.md#m5stack-core-esp32-wifi-and-bluetooth-module-development-board) |

Sources: [config/board.ini](../../../config/board.ini), [config/display.ini](../../../config/display.ini), the overview table in [doc/boards/README.md](../../boards/README.md). The Feather V2 gets `BOARD_HAS_PSRAM` from its PlatformIO board definition (`adafruit_feather_esp32_v2`), not from `config/board.ini`. The overview table lists the T-Display with "4 or 16 MB" flash; the environment is configured for 8 MB (`board_upload.flash_size`).

## Deployment

![esp32-large-flash-deployment](../svg/esp32_large_flash_deployment.svg)

The flash has the same structure as on every ESP32, only `ota_0` and the filesystem are larger, see [esp32-common.md](esp32-common.md#partition-tables). The Feather V2 drives a WS2812B LED matrix with NeoPixelBus; the T-Display and the M5Stack Core show the 32x8 pixel matrix enlarged on their TFT, driven over SPI by TFT_eSPI. An I2S microphone is optional on all three boards (`CONFIG_PIN_I2S_*`), it feeds the `AudioService`.

## Static view

![esp32-large-flash-layers](../svg/esp32_large_flash_layers.svg)

- HAL: `HalLedMatrix` (Feather V2) or `HalTftDisplay` (T-Display, M5Stack Core) for board and display driver, `HalEsp32`, `HalCommon`, `Sensors`.
- Feature profile: [`normal`](../../../config/configNormal.ini), the full set of services (including `MqttService`, `AudioService`, `TimerService`) and 25 plugins.

## Startup and update

The startup and update flow is identical to the shared ESP32 flow.

![esp32-startup-update](../svg/esp32_startup_update.svg)

See [esp32-common.md](esp32-common.md#boot-chain-and-update) for the description and [FreeRTOS tasks](esp32-common.md#freertos-tasks) for the task model, including the `AudioDrvTask` on the protocol core.

## Characteristics

- Dual-core ESP32 (2x Xtensa LX6, 240 MHz, 520 kB SRAM).
- Full feature set: MQTT with Home Assistant discovery, audio (spectrum analyzer, signal detector), timers and all generic plugins.
- Two boards use a TFT instead of LEDs; the TFT shows the logical pixel matrix (32x8) scaled up, so plugins see the same display size as on an LED matrix.
- PSRAM only on the Feather V2 (2 MB).

## Optimisation

**Bottleneck: internal RAM.** The flash has room: 4160 KiB (8 MB) or 11968 KiB (16 MB) for Pixelix.

| Figure | Value | Source |
| ------ | ----- | ------ |
| Application partition `ota_0` | 4160 KiB (8 MB) / 11968 KiB (16 MB) | `partitionTables/8MB.csv`, `16MB.csv` |
| Filesystem partition `spiffs` | 3072 KiB (8 MB) / 3456 KiB (16 MB) | `partitionTables/8MB.csv`, `16MB.csv` |
| Internal SRAM | 520 kB (320 kB DRAM / 200 kB IRAM) | overview table in `doc/boards/README.md` |
| PSRAM | 2 MB on Feather V2, none on T-Display and M5Stack Core | overview table, board definitions |

- `normal` runs every service at the same time: Wi-Fi, web server, MQTT, REST requests over HTTPS and the audio sampling. On the boards without PSRAM all of it shares the internal heap. Add new services with their heap use in mind and test on the T-Display or the M5Stack Core, not only on the Feather V2.
- `PsramJsonDocument` uses PSRAM where it is available and falls back to the heap (`lib/Utilities/src/PsramJsonDocument.hpp`). On the Feather V2 large JSON documents therefore do not burden the internal heap; on the other two boards they do.
- HTTPS (TLS) needs a large contiguous block on the heap per request; a fragmented heap makes it fail first. `RestService` runs one request at a time, keep it that way.
- The audio driver samples I2S over DMA into internal RAM and runs on the protocol core (`AudioDrvTask`); it is started only when a plugin needs audio.
- TFT boards: TFT_eSPI draws the scaled pixels directly over SPI, there is no full TFT frame buffer in RAM. Keep it that way, a 320x240 frame buffer would not fit into the internal heap next to Wi-Fi.

## Related documents

- [ESP32 common part](esp32-common.md): boot chain, partition tables, FreeRTOS tasks
- [Architecture README](../README.md): the platform independent architecture
- [Boards](../../boards/README.md): hardware of the boards
- [SW-UPDATE.md](../../config/SW-UPDATE.md): installation and update
