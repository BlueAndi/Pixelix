# ESP32 4 MB

Classic dual-core ESP32 development boards with 4 MB flash and no PSRAM. They are the smallest targets of PIXELIX: the feature profile decides what fits into the flash.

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
| `az-delivery-devkit-v4-LED-32x8` | AZ-Delivery ESP-32 Dev Kit C V4 | LED matrix 32x8 (WS2812B) | `small` | 4 MB | - | `4MB.csv` | [AZ-Delivery ESP-32 Dev Kit C V4](../../boards/README.md#az-delivery-esp-32-dev-kit-c-v4) |
| `esp32doit-devkit-v1-LED-32x8` | DOIT ESP32 DEVKIT V1 | LED matrix 32x8 (WS2812B) | `small` | 4 MB | - | `4MB.csv` | [DOIT ESP32 DEVKIT V1](../../boards/README.md#doit-esp32-devkit-v1) |
| `esp32doit-devkit-v1-HUB75-64x64` | DOIT ESP32 DEVKIT V1 | HUB75 panel 64x64 | `tiny` | 4 MB | - | `4MB.csv` | [DOIT ESP32 DEVKIT V1 - HUB75 panel](../../boards/README.md#doit-esp32-devkit-v1---hub75-panel) |
| `esp32-nodemcu-LED-32x8` | ESP32 NodeMCU (NodeMCU-32S) | LED matrix 32x8 (WS2812B) | `small` | 4 MB | - | `4MB.csv` | [ESP32 NodeMCU](../../boards/README.md#esp32-nodemcu) |

Sources: [config/board.ini](../../../config/board.ini), [config/display.ini](../../../config/display.ini), the overview table in [doc/boards/README.md](../../boards/README.md).

## Deployment

![esp32-4mb-deployment](../svg/esp32_4mb_deployment.svg)

Pixelix (`firmware.bin`) is stored in `ota_0`, the PixelixUpdater in `factory` and the web pages and configuration in the LittleFS partition `spiffs`. The LED matrix is driven over one data line by NeoPixelBus, the HUB75 panel over the parallel HUB75 interface by the ESP32-HUB75-MatrixPanel-I2S-DMA library. Light sensor, temperature sensor and user button are wired as configured in `config/board.ini`. The structure of the flash is described in [esp32-common.md](esp32-common.md#partition-tables).

## Static view

![esp32-4mb-layers](../svg/esp32_4mb_layers.svg)

- HAL: `HalLedMatrix` or `HalHub75Esp32` (board and display driver, one per environment), `HalEsp32` (button, buzzer, system and clock driver), `HalCommon` (LED driver), `Sensors`.
- Feature profiles: [`small`](../../../config/configSmall.ini) for the LED matrix boards, [`tiny`](../../../config/configTiny.ini) for the HUB75 board.
- Compared with `normal`, `small` drops `MqttService` with `MqttApiTopicHandler`, `AudioService` and `TimerService`, and the plugins ChicagoBusTracker, DDP, GameOfLife, GrabViaMqtt, Gruenbeck, IconTextLamp, OpenWeather, Rainbow, SignalDetector, SoundReactive and Volumio (14 plugins remain).
- `tiny` drops in addition Countdown, Fire, Matrix, Sensor, Sunrise, WifiStatus and Worm (7 plugins remain).

## Startup and update

The startup and update flow is identical to the shared ESP32 flow.

![esp32-startup-update](../svg/esp32_startup_update.svg)

See [esp32-common.md](esp32-common.md#boot-chain-and-update) for the description and [FreeRTOS tasks](esp32-common.md#freertos-tasks) for the task model.

## Characteristics

- Dual-core ESP32 (2x Xtensa LX6, 240 MHz, 520 kB SRAM) without PSRAM; every buffer is in internal RAM.
- 4 MB flash with the 4 MB partition table: 1728 KiB for Pixelix, 1408 KiB for the filesystem.
- No MQTT, no audio, no timers in the default profiles, therefore no Home Assistant integration over MQTT; REST and the web interface are available.
- The HUB75 environment is the only one in the family with a 64x64 display and uses the smallest profile `tiny`.

## Optimisation

**Bottleneck: flash, and RAM because there is no PSRAM.**

| Figure | Value | Source |
| ------ | ----- | ------ |
| Application partition `ota_0` | 1728 KiB | `partitionTables/4MB.csv` |
| Filesystem partition `spiffs` | 1408 KiB | `partitionTables/4MB.csv` |
| Updater partition `factory` | 832 KiB | `partitionTables/4MB.csv` |
| Internal SRAM | 520 kB (320 kB DRAM / 200 kB IRAM) | overview table in `doc/boards/README.md` |
| PSRAM | none | overview table, no `BOARD_HAS_PSRAM` |

- The firmware must fit into 1728 KiB. A new service or plugin is added to `small` or `tiny` only if it is needed on these boards; otherwise it goes into `normal` only. Check the size of the firmware of every environment of this family before adding a library.
- The web pages, plugin pages and icons share 1408 KiB of LittleFS with the configuration and the plugin data. Keep web assets small and compressed.
- Every environment of this family sets `CONFIG_COLOR_DEPTH=16` in `config/board.ini`: the frame buffers of the graphics stack use RGB565 instead of the default 32 bit colour (`lib/YAGfx/src/YAColor.h`), which halves the memory per pixel. Keep it for new boards of this family.
- Without PSRAM, `PsramJsonDocument` falls back to the normal heap (`lib/Utilities/src/PsramJsonDocument.hpp`). Large JSON documents (REST responses of plugins, configuration) therefore compete with Wi-Fi, TCP/IP and the web server for internal RAM. Size JSON documents to what is needed and release them early.
- HTTPS requests need a TLS session on the heap; on these boards a request may fail if the heap is fragmented. Plugins should tolerate failed requests and retry later.
- The HUB75 driver keeps its DMA frame buffers in internal RAM (the classic ESP32 cannot use PSRAM for DMA); together with the flash this is the reason why the HUB75 board uses `tiny` (estimate, not measured). A larger panel or a deeper colour depth costs RAM directly.
- Monitor the heap with the heap sensor (`CONFIG_SENSOR_HEAP_ENABLE`), which reports the free heap at runtime.

## Related documents

- [ESP32 common part](esp32-common.md): boot chain, partition tables, FreeRTOS tasks
- [Architecture README](../README.md): the platform independent architecture
- [Boards](../../boards/README.md): hardware of the boards
- [SW-UPDATE.md](../../config/SW-UPDATE.md): installation and update
