# Ulanzi TC001

The Ulanzi TC001 smart pixel clock: a finished product with a classic ESP32, 4 MB flash, no PSRAM, a 32x8 LED matrix, three buttons, a buzzer, a battery, a light sensor, a real time clock and a temperature/humidity sensor. PIXELIX replaces the Ulanzi firmware and is flashed like on every ESP32 board.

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
| `ulanzi-tc001-LED-32x8` | Ulanzi TC001 | LED matrix 32x8 (WS2812B, row major alternating) | `ulanziTC001` | 4 MB | - | `4MB.csv` | [Ulanzi TC001 smart pixel clock](../../boards/README.md#ulanzi-tc001-smart-pixel-clock) |

Sources: [config/board.ini](../../../config/board.ini) (`board:ulanzi-tc001-LED-32x8`), [config/display.ini](../../../config/display.ini) (`display:led_matrix_row_major_alternating`), the overview table in [doc/boards/README.md](../../boards/README.md).

## Deployment

![tc001-deployment](../svg/tc001_deployment.svg)

The flash has the 4 MB structure of [esp32-common.md](esp32-common.md#partition-tables). The peripherals and their pins as configured in `config/board.ini`:

| Peripheral | Connection | Configuration |
| ---------- | ---------- | ------------- |
| LED matrix 32x8 | GPIO 32, NeoPixelBus | `CONFIG_PIN_LED_MATRIX_OUT`, `CONFIG_LED_TOPO=RowMajorAlternatingLayout` |
| Buttons left, OK, right | GPIO 26, 27, 14 | `CONFIG_BUTTON_CTRL=3` (three button control) |
| Reset button | GPIO 13 | `CONFIG_PIN_BUTTON_RESET` |
| Buzzer | GPIO 15 | `CONFIG_PIN_BUZZER_OUT`, `CONFIG_MELODY_SERVICE_ENABLE=1` |
| Light sensor GL5516 | ADC, GPIO 35 | `CONFIG_SENSOR_LDR` |
| Battery | ADC, GPIO 34 | `CONFIG_SENSOR_BATTERY_ENABLE=1` |
| RTC DS1307, SHT3x | I2C, GPIO 21 (SDA) / 22 (SCL) | `CONFIG_RTC_DRV=RTC_TYPE_1307`, `CONFIG_SENSOR_SHT3X_ENABLE=1` |

## Static view

![tc001-layers](../svg/tc001_layers.svg)

- HAL: `HalLedMatrix` (board and display driver), `HalEsp32` (button, buzzer, system driver and the clock driver with the DS1307), `HalCommon`, `Sensors` (light, battery, SHT3x, heap, Wi-Fi, system).
- Feature profile: [`ulanziTC001`](../../../config/configUlanziTC001.ini). Compared with `normal` it drops `AudioService` and 16 plugins (ChicagoBusTracker, DDP, Fire, GameOfLife, GrabViaMqtt, Gruenbeck, IconTextLamp, Matrix, OpenWeather, Rainbow, Sensor, SignalDetector, SoundReactive, Volumio, WifiStatus, Worm) and adds `MelodyService` (buzzer), `AlarmService` and the Battery plugin. Unlike the 4 MB development boards it keeps `MqttService`, `MqttApiTopicHandler` and `TimerService` (10 plugins).

## Startup and update

The startup and update flow is identical to the shared ESP32 flow.

![esp32-startup-update](../svg/esp32_startup_update.svg)

See [esp32-common.md](esp32-common.md#boot-chain-and-update). With three buttons, any button pressed in the `ErrorState` switches to the PixelixUpdater, which makes a recovery possible without a PC. The first installation replaces the Ulanzi firmware over USB, see [SW-UPDATE.md](../../config/SW-UPDATE.md).

## Characteristics

- Classic dual-core ESP32 (520 kB SRAM) without PSRAM, 4 MB flash.
- The only ESP32 target with buzzer, battery and RTC; `MelodyService` and `AlarmService` play notifications and alarms on the buzzer, the RTC keeps the time without network.
- Three button control: left, OK and right are the user interface of the device (`ThreeButtonCtrl` in `src/main.cpp`).
- Battery powered: the supply current is limited to 800 mA (`CONFIG_SUPPLY_CURRENT=800U`), the LED driver scales the luminance down so that the 256 LEDs never draw more (`setBrightness()` in `lib/HalLedMatrix/src/DisplayDrv.h`).

## Optimisation

**Bottleneck: flash, and RAM because there is no PSRAM.** It is the 4 MB family with more services.

| Figure | Value | Source |
| ------ | ----- | ------ |
| Application partition `ota_0` | 1728 KiB | `partitionTables/4MB.csv` |
| Filesystem partition `spiffs` | 1408 KiB | `partitionTables/4MB.csv` |
| Internal SRAM | 520 kB (320 kB DRAM / 200 kB IRAM) | overview table in `doc/boards/README.md` |
| PSRAM | none | overview table |
| Supply current limit | 800 mA | `CONFIG_SUPPLY_CURRENT` in `config/board.ini` |
| Colour depth | 16 bit (RGB565) | `CONFIG_COLOR_DEPTH=16` in `config/board.ini` |

- The profile keeps MQTT, timers, melodies and alarms, which the 4 MB development boards drop. Every further service or plugin competes with them for the 1728 KiB of `ota_0`; prefer removing a plugin from `ulanziTC001` over growing the firmware.
- The rules for RAM of the [4 MB family](esp32-4mb.md#optimisation) apply unchanged: no PSRAM, JSON documents on the heap, HTTPS needs a contiguous heap block.
- Power: brightness above the current limit has no effect, because the luminance is scaled down. A plugin that wants a bright display should rather use fewer lit pixels.
- Battery: the battery sensor reads the ADC on GPIO 34; keep the sampling in the sensor's cycle and do not poll it from plugins.

## Related documents

- [ESP32 common part](esp32-common.md): boot chain, partition tables, FreeRTOS tasks
- [ESP32 4 MB](esp32-4mb.md): the same flash and RAM limits
- [Architecture README](../README.md): the platform independent architecture
- [Boards](../../boards/README.md): hardware of the boards
- [SW-UPDATE.md](../../config/SW-UPDATE.md): installation and update
