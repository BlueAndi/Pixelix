# ESP32-S2

The single-core ESP32-S2 on the WEMOS Lolin S2 Mini, with 4 MB flash and 2 MB PSRAM. It has the flash limits of the 4 MB boards and in addition only one core for display, Wi-Fi and web server.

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
| `wemos_lolin_s2_mini-LED-32x8` | WEMOS Lolin S2 Mini | LED matrix 32x8 (WS2812B) | `smallNoI2s` | 4 MB | 2 MB | `4MB.csv` | [WEMOS Lolin S2 Mini](../../boards/README.md#wemos-lolin-s2-mini) |

Sources: [config/board.ini](../../../config/board.ini), [config/display.ini](../../../config/display.ini), the overview table in [doc/boards/README.md](../../boards/README.md). `BOARD_HAS_PSRAM` comes from the PlatformIO board definition `lolin_s2_mini`.

## Deployment

![esp32-s2-deployment](../svg/esp32_s2_deployment.svg)

The flash has the 4 MB structure of [esp32-common.md](esp32-common.md#partition-tables). The LED matrix is driven by NeoPixelBus over one data line. USB is the native USB of the S2 (`ARDUINO_USB_MODE=0`, `ARDUINO_USB_CDC_ON_BOOT=1` from the board definition); no I2S microphone is connected.

## Static view

![esp32-s2-layers](../svg/esp32_s2_layers.svg)

- HAL: `HalLedMatrix` (board and display driver), `HalEsp32`, `HalCommon`, `Sensors`.
- Feature profile: [`smallNoI2s`](../../../config/configSmallNoI2s.ini). Like `small` it has no `AudioService`, `MqttService` and `TimerService`; compared with `small` it contains GameOfLife instead of WifiStatus (14 plugins).

## Startup and update

The startup and update flow is identical to the shared ESP32 flow.

![esp32-startup-update](../svg/esp32_startup_update.svg)

See [esp32-common.md](esp32-common.md#boot-chain-and-update). The tasks of the [task model](esp32-common.md#freertos-tasks) exist as well, except the second-core tasks `IDLE1` and `ipc1`, and all of them run on core 0.

## Characteristics

- Single-core ESP32-S2 (1x Xtensa LX7, 240 MHz) with 2 MB PSRAM.
- `CONFIG_FREERTOS_UNICORE` is set by the framework; the environment defines `APP_CPU_NUM=PRO_CPU_NUM`, so every task which is pinned to the application core elsewhere (`loopTask`, `processTask`, `buttonTask`, `async_tcp`, ...) runs on core 0 together with Wi-Fi and the TCP/IP stack.
- Same flash layout and nearly the same feature profile as the 4 MB family.

## Optimisation

**Bottleneck: flash, RAM and CPU.**

| Figure | Value | Source |
| ------ | ----- | ------ |
| Application partition `ota_0` | 1728 KiB | `partitionTables/4MB.csv` |
| Filesystem partition `spiffs` | 1408 KiB | `partitionTables/4MB.csv` |
| Cores | 1 | overview table in `doc/boards/README.md` |
| PSRAM | 2 MB | overview table, board definition |
| Colour depth | 16 bit (RGB565) | `CONFIG_COLOR_DEPTH=16` in `config/board.ini` |

- Flash: the rules of the [4 MB family](esp32-4mb.md#optimisation) apply, the firmware must fit into 1728 KiB.
- CPU: the display update, the plugin processing, the web server and Wi-Fi share one core. A plugin which computes a lot in `process()` or `update()` delays the web interface and the Wi-Fi handling directly. Keep `update()` to drawing only, as the plugin lifecycle demands, and avoid busy waiting anywhere.
- Task priorities matter more than on the dual-core boards: a task with a higher priority than the Wi-Fi tasks starves the network.
- RAM: `PsramJsonDocument` uses the 2 MB PSRAM for JSON documents; the graphics frame buffers use RGB565 (`CONFIG_COLOR_DEPTH=16`) to halve their size.
- No audio: the profile contains no `AudioService` and no audio plugins, nothing on this board uses I2S.

## Related documents

- [ESP32 common part](esp32-common.md): boot chain, partition tables, FreeRTOS tasks
- [ESP32 4 MB](esp32-4mb.md): the same flash limits
- [Architecture README](../README.md): the platform independent architecture
- [Boards](../../boards/README.md): hardware of the boards
- [SW-UPDATE.md](../../config/SW-UPDATE.md): installation and update
