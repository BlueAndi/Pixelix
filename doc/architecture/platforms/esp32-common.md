# ESP32 Common Part

This document holds what all ESP32 based platform families have in common: [ESP32 4 MB](esp32-4mb.md), [ESP32 8/16 MB](esp32-large-flash.md), [ESP32-S3](esp32-s3.md), [ESP32-S2](esp32-s2.md) and [Ulanzi TC001](ulanzi-tc001.md). The family documents link here instead of repeating it. The platform independent architecture is in the [architecture README](../README.md).

- [Boot chain and update](#boot-chain-and-update)
- [Partition tables](#partition-tables)
- [FreeRTOS tasks](#freertos-tasks)
- [Reference hardware](#reference-hardware)
- [Related documents](#related-documents)

## Boot chain and update

![esp32-startup-update](../svg/esp32_startup_update.svg)

- The ROM bootloader loads the 2nd stage bootloader, which reads the selected boot partition from `otadata` and starts either Pixelix in `ota_0` or the [PixelixUpdater](https://github.com/BlueAndi/PixelixUpdater) in `factory`.
- Pixelix never writes its own application partition. To update, it sets `factory` as boot partition (`RestartMgr::setFactoryAsBootPartition()` in [src/Restart/RestartMgr.cpp](../../../src/Restart/RestartMgr.cpp), `esp_ota_set_boot_partition()`) and restarts. The switch is requested by the Update page of the web interface (REST), by the MiniTerminal command `restart updater` and by a button press in the `ErrorState`.
- The PixelixUpdater receives `firmware.bin` or `littlefs.bin` from the browser, writes `ota_0` or the filesystem partition and boots Pixelix again. It is a separate project; its internals are not part of this repository.
- The display configuration (width, height, panel topology) is compiled into the firmware. There is no runtime setting for it; it changes only with the firmware of another environment.
- The first installation, and every update over USB, is done with the web USB installer, esptool or PlatformIO, see [SW-UPDATE.md](../../config/SW-UPDATE.md). "Keep settings" in the USB installer keeps the `nvs` partition.

## Partition tables

Every ESP32 board uses one of the three tables in [partitionTables/](../../../partitionTables/), selected by `board_build.partitions` in [config/board.ini](../../../config/board.ini). The structure is the same, only `ota_0` and the filesystem grow with the flash size.

| Partition | Type | 4 MB | 8 MB | 16 MB | Content |
| --------- | ---- | ---- | ---- | ----- | ------- |
| `nvs` | data, nvs | 20 KiB | 20 KiB | 20 KiB | Device settings (`SettingsService`, Preferences) |
| `otadata` | data, ota | 8 KiB | 8 KiB | 8 KiB | Selected boot partition |
| `factory` | app, factory | 832 KiB | 832 KiB | 832 KiB | PixelixUpdater |
| `app` | app, ota_0 | 1728 KiB | 4160 KiB | 11968 KiB | Pixelix (`firmware.bin`) |
| `spiffs` | data, spiffs | 1408 KiB | 3072 KiB | 3456 KiB | Filesystem, LittleFS content (`littlefs.bin`): web pages, configuration, plugin data |
| `coredump` | data, coredump | 64 KiB | 64 KiB | 64 KiB | Core dump after a crash, see [COREDUMP-ANALYSIS.md](../../COREDUMP-ANALYSIS.md) |

The flash addresses of the binaries are listed in [SW-UPDATE.md](../../config/SW-UPDATE.md#flash-layout-information).

## FreeRTOS tasks

PIXELIX runs on the ESP-IDF FreeRTOS of the Arduino-ESP32 framework. A FreeRTOS task is modelled as an artifact deployed in the execution environment that schedules it. The diagram shows the dual-core variants; the single core ESP32-S2 runs all tasks on one core, see [esp32-s2.md](esp32-s2.md).

![esp32-tasks](../svg/esp32_tasks.svg)

| Task name            | Core        | Description                                                                                                                                                                                                                                              |
| -------------------- | ----------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| arduino_events       | APP_CPU     | WiFi handling, see details in Arduino framework WiFiGeneric.cpp                                                                                                                                                                                          |
| async_tcp            | PRO_CPU     | AsyncTCPSock library uses the task to interact with the LwIP TCP/IP stack and the application.                                                                                                                                                           |
| AudioDrvTask         | PRO_CPU     | The audio driver receives the I2S samples via DMA and notifies its observers. It runs on the other core for load sharing.                                                                                                                                |
| buttonTask           | APP_CPU     | The task is triggered by a hardware button and provides its status.                                                                                                                                                                                      |
| esp_timer            | PRO_CPU     | [High resolution timer](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/system/esp_timer.html#high-resolution-timer) task, which calls the timer callbacks.                                                                    |
| eventTask            | PRO_CPU     | Internal [event loop library](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/system/esp_event.html#event-loop-library) task of ESP-IDF. It dispatches posted system events (e.g. WiFi/TCP-IP) to registered handlers.         |
| HttpSrvWork          | APP_CPU     | Worker task of the `HttpService`. It performs the blocking HTTPClient call, so the loop task is never blocked.                                                                                                                                           |
| IDLE0                | PRO_CPU     | Idle task created for CPU 0. See [FreeRTOS applications](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/system/freertos.html#esp-idf-freertos-applications).                                                                  |
| IDLE1                | APP_CPU     | Idle task created for CPU 1. See [FreeRTOS applications](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/system/freertos.html#esp-idf-freertos-applications).                                                                  |
| ipc0                 | PRO_CPU     | IPC task created for CPU 0. IPC tasks are used to implement the Inter-Processor-Call feature. See [FreeRTOS applications](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/system/freertos.html#esp-idf-freertos-applications). |
| ipc1                 | APP_CPU     | IPC task created for CPU 1. IPC tasks are used to implement the Inter-Processor-Call feature. See [FreeRTOS applications](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/system/freertos.html#esp-idf-freertos-applications). |
| loopTask             | APP_CPU     | The standard Arduino loop task. It calls `setup()` once and periodically `loop()`. The system state machine and `Services::processAll()` run here.                                                                                                       |
| mdns                 | PRO_CPU     | mDNS (multicast UDP) service.                                                                                                                                                                                                                            |
| network_event        | APP_CPU     | The task processes system events, e.g. WiFi and TCP/IP events. See [event loop library](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/system/esp_event.html#event-loop-library) for more information.                        |
| processTask          | APP_CPU     | The DisplayMgr processes the plugins in this task.                                                                                                                                                                                                       |
| tiT                  | PRO_CPU     | The LwIP TCP/IP stack task.                                                                                                                                                                                                                              |
| Tmr Svc              | PRO_CPU     | FreeRTOS timer service.                                                                                                                                                                                                                                  |
| updateTask           | no-affinity | The DisplayMgr updates the physical display there.                                                                                                                                                                                                       |
| wifi                 | PRO_CPU     | WiFi handling.                                                                                                                                                                                                                                           |

## Reference hardware

The diagram below shows the hardware of the original design, an ESP32 DevKitV1 with LED matrix, buttons, light and temperature sensor. The supported boards are listed in the family documents.

![system-diagram](../svg/system.svg)

## Related documents

- [Architecture README](../README.md), the platform independent part
- [SW-UPDATE.md](../../config/SW-UPDATE.md), installation and update
- [Boards](../../boards/README.md), the hardware of the supported boards
- [COREDUMP-ANALYSIS.md](../../COREDUMP-ANALYSIS.md), crash analysis
