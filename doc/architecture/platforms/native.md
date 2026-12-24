# Native Simulator

The native environments run the complete PIXELIX application on a Windows or Linux host. The LED matrix is simulated in an SDL3 window, the web interface is served at `http://localhost:8080`. It is meant for development of plugins, web pages and the REST/MQTT API, and is also published as a release for trying PIXELIX without hardware.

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
| `native` | Windows / Linux host | Simulated LED matrix 32x8 | `native` | - (host file system) | - | - | [TOOLCHAIN-INSTALLATION.md](../../config/TOOLCHAIN-INSTALLATION.md) |
| `native-LED-32x16` | Windows / Linux host | Simulated LED matrix 32x16 | `native` | - | - | - | [TOOLCHAIN-INSTALLATION.md](../../config/TOOLCHAIN-INSTALLATION.md) |
| `native-LED-52x16` | Windows / Linux host | Simulated LED matrix 52x16 (layout of the Ulanzi TC002) | `native` | - | - | - | [TOOLCHAIN-INSTALLATION.md](../../config/TOOLCHAIN-INSTALLATION.md) |
| `native-LED-64x64` | Windows / Linux host | Simulated LED matrix 64x64 | `native` | - | - | - | [TOOLCHAIN-INSTALLATION.md](../../config/TOOLCHAIN-INSTALLATION.md) |

Sources: [config/board.ini](../../../config/board.ini) (`board:native_common`, `board:native*`), [config/display.ini](../../../config/display.ini) (`display:led_matrix_native*`), [config/configNative.ini](../../../config/configNative.ini).

The environments `test` and `test-52x16` in [platformio.ini](../../../platformio.ini) are host builds as well, but without display and application: they run the unit tests in `test/` (32x8 and 52x16 layout).

## Deployment

![native-deployment](../svg/native_deployment.svg)

- The program runs as a normal process. The release names it `pixelix[.exe]` and starts it with `start.sh` / `start.cmd`; a PlatformIO build creates `program[.exe]` in `.pio/build/<env>`.
- There is no flash. The working directory, selected with `--work-dir`, holds the filesystem content `data/`, the settings `preferences.txt` (the `Preferences` replacement of `lib/ArduinoNative`) and the window layout `imgui.ini`. For a PlatformIO build `scripts/deploy_native_fs.py` copies `data/` to `.pio/build/<env>/fs` before the start and keeps the runtime files.
- The SDL3 window shows the LED grid and the buttons; melodies play through the audio output of the host.
- Network: the host network instead of Wi-Fi. The web server listens on port 8080 (`CONFIG_WEBSERVER_PORT=8080U`).

## Static view

![native-layers](../svg/native_layers.svg)

- HAL: `HalLedMatrixNative` (board, display driver, buzzer driver, the SDL3 + Dear ImGui LED grid simulation), `HalNative` (button, system and clock driver, virtual Wi-Fi and the ESP-IDF compatible headers), `HalCommon` (LED driver), `SensorsNative` (simulated sensors).
- Platform libraries: `ArduinoNative`, `AsyncTcpNative`, `AsyncUdpNative`, `HttpClientNative` replace the Arduino-ESP32 framework on the host; the Ulanzi TC002 uses them as well.
- Feature profile: [`native`](../../../config/configNative.ini). It has `MelodyService`, `AlarmService` and the Battery plugin with simulated sensors, no `AudioService` and no audio input plugins (24 plugins).

## Startup and update

![native-startup-update](../svg/native_startup_update.svg)

- The application startup is the common [system startup](../README.md#system-startup); there is no bootloader before it.
- A restart request ends the process (`SystemDrv::reset()` calls `quick_exit(0)` in `lib/HalNative/src/SystemDrv.cpp`); the launchers do not start it again.
- The switch to the PixelixUpdater fails: there is no `factory` partition on the host (`esp_partition_find_first()` returns `nullptr`), so the update page answers with an error.
- Update: build again, or replace the extracted release directory after a backup of its runtime files, see [SW-UPDATE.md](../../config/SW-UPDATE.md#native-application).

## Characteristics

- Same application, services and plugins as on the targets; only the HAL and the platform libraries differ.
- One simulator per layout resolution (32x8, 32x16, 52x16, 64x64), because the display size is a compile time setting.
- TLS client: `HttpService` reaches `https://` endpoints and `MqttService` TLS brokers through the mbedTLS based `WiFiClientSecure` of `HalNative`. The REST plugins do not verify the server certificate (`setInsecure()`). `MqttService` verifies the broker against the configured root CA certificate; only if no root CA is set at all (null) the verification is skipped. An empty root CA field, as the web interface sends it, makes the TLS connection fail, so leave "use TLS" off or provide the CA. A redirect which changes the scheme is not followed.
- No real sensors, no Wi-Fi radio, no flash, no PSRAM; `MemUtil::isPsramAvailable()` returns `false`.

## Optimisation

**Nothing is critical on the host.** The simulator is for functional checks, not for resource or timing measurements.

| Figure | Value | Source |
| ------ | ----- | ------ |
| Reported heap | fixed 4 MiB (`NATIVE_HEAP_SIZE`), only to keep the memory guards of the application from rejecting requests | `lib/Utilities/src/MemUtil.cpp` |
| Web server port | 8080 | `CONFIG_WEBSERVER_PORT` in `config/board.ini` |

- Heap figures, task timing and frame rates on the host say nothing about a target. Measure resource use and timing on the smallest target which runs the feature ([ESP32 4 MB](esp32-4mb.md), [Ulanzi TC002](ulanzi-tc002.md)).
- The native profile contains more than the small targets; a plugin which runs in the simulator may still not fit into `small`, `tiny` or `ulanziTC001`.
- Use `native-LED-52x16` to develop for the Ulanzi TC002 layout and `native-LED-64x64` for HUB75 panels before testing on the device.

## Related documents

- [Architecture README](../README.md): the platform independent architecture
- [Ulanzi TC002](ulanzi-tc002.md): the Linux target which shares the host libraries
- [TOOLCHAIN-INSTALLATION.md](../../config/TOOLCHAIN-INSTALLATION.md): SDL3 and the toolchain for the native build
- [SW-UPDATE.md](../../config/SW-UPDATE.md#native-application): the native release archives
