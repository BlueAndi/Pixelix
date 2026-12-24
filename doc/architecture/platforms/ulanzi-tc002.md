# Ulanzi TC002

The Ulanzi TC002 smart pixel clock runs Linux on a SigmaStar SSD210. PIXELIX is not flashed like on an ESP32: it runs as a statically linked Linux program next to the stock system, started by a bootstrap library and watched by a supervisor which installs web updates and rolls back a bad firmware. The status is experimental.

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
| `ulanzi-tc002-LED-52x16` | Ulanzi TC002 (SigmaStar SSD210, 2x Cortex-A7) | LED matrix 52x16 behind a pixel MCU | `ulanziTC002` | 32 MiB SPI NOR | - (36 MB RAM) | MTD partitions of the stock system | [Ulanzi TC002](../../boards/ulanzi-tc002/README.md) |

Sources: [config/board.ini](../../../config/board.ini) (`board:ulanzi-tc002-LED-52x16`), [config/display.ini](../../../config/display.ini) (`display:tc002_52x16`), [config/configUlanziTC002.ini](../../../config/configUlanziTC002.ini) and the device findings in [doc/boards/ulanzi-tc002/README.md](../../boards/ulanzi-tc002/README.md).

## Deployment

![tc002-deployment](../svg/tc002_deployment.svg)

- Yellow artifacts are installed by PIXELIX, grey ones belong to the stock Ulanzi firmware.
- `supervisor` and `program` (PIXELIX) are static musl executables in `/data/pixelix/bin` on the jffs2 partition `data`. `program.prev` is the previous firmware, kept for the rollback.
- The bootstrap library `libpixelix-boot.so` lives in the rebuilt read-only `res` partition; `etc/EasyUI.cfg` there points to it instead of the stock `libzkgui.so`. The stock configuration is kept as `etc/EasyUI-ulanzi.cfg` for the fallback.
- `pixelix-audiod` is embedded in `program`, written to `/tmp/pixelix` at start and runs against the glibc 2.30 of the stock root filesystem, because the vendor audio library `libmi_ao.so` needs it.
- Staged updates and the logs are in `/tmp`, a tmpfs in RAM.
- The pixel MCU receives the frames over SPI (`spidev0.0`) with a latch on GPIO 35 and is controlled over UART `ttyS1` at 1.5 Mbaud. Buttons and knob are read over evdev/GPIO, the speaker through MI_AO with the amplifier on GPIO 9.

## Static view

![tc002-layers](../svg/tc002_layers.svg)

- HAL: `HalTc002` (board, display driver with a frame worker thread, buzzer driver for the speaker, input poller), `HalTc002Net` (system driver, clock driver, Wi-Fi bring-up with `wpa_supplicant`, DHCP and SNTP), `HalNative` (button driver, Arduino compatible host APIs), `HalCommon` (LED driver), `Tc002Core` (protocol and policy code without Linux calls, unit tested on the host).
- Separate executables, built from their own libraries and not linked into `program`: `supervisor` (`Tc002Supervisor`), `libpixelix-boot.so` (`Tc002Boot`), `pixelix-audiod` (`Tc002Audiod`, embedded as image).
- Feature profile: [`ulanziTC002`](../../../config/configUlanziTC002.ini), derived from the native profile. No `AudioService` (no I2S input), no sensors and therefore no sensor plugins (Sensor, TempHumid), `MelodyService` and `AlarmService` play through the speaker; 21 plugins.
- The same platform libraries as the [native simulator](native.md) (`ArduinoNative`, `AsyncTcpNative`, `AsyncUdpNative`, `HttpClientNative`), but `HalTc002` instead of the SDL simulator `HalLedMatrixNative`.

## Startup and update

![tc002-startup-update](../svg/tc002_startup_update.svg)

- `init` starts the stock app launcher `zkgui`, which loads the bootstrap library from `res`. Its ELF constructor reads the boot counter `/data/pixelix/state/boot-attempts`: below 3 it increments the counter and replaces `zkgui` by the supervisor (`execve`, same process); otherwise it starts the Ulanzi app as fallback.
- The supervisor sets `sys.zkapp.state = running` at once (otherwise `zkdaemon` reflashes `res`), schedules the USB checks at 5, 15 and 30 s and starts `program` as child process. Then it disables adb over the network (`service.adb.tcp.port=0`, restart of `adbd`); adb over USB stays. After 60 s without crash PIXELIX counts as healthy and the boot counter is reset.
- Web update: the update page of the web interface takes `program` (firmware) or `data.tar` (filesystem). PIXELIX checks the upload, stages it in `/tmp/pixelix/update` and requests a restart with exit code 0. The supervisor installs it before the next start: the firmware becomes `program`, the old one `program.prev`; `data.tar` is merged into `/data/pixelix/data`, runtime state is kept.
- Rollback: if a new firmware fails three times before the healthy mark, the supervisor restores `program.prev` and keeps the bad one as `program.failed`. A crash without pending update restarts with back-off from 1 s up to 30 s.
- The supervisor and the bootstrap library are not part of the web update; the USB installer (WebUSB, adb) or `scripts/tc002_install.py` installs them, see [SW-UPDATE.md](../../config/SW-UPDATE.md#ulanzi-tc002-web-update-and-rollback).

## Characteristics

- Linux 4.9.84 on 2x Cortex-A7 (armhf) instead of FreeRTOS; PIXELIX runs as a process, the HAL uses threads instead of FreeRTOS tasks.
- Cross-compiled with Zig into a static musl executable, so it does not depend on the libraries of the stock root filesystem; only the audio helper uses the stock glibc.
- The stock system stays installed and is the fallback; a backup of `res` is required before the installer flashes.
- 52x16 pixels, the only target with this resolution (the [native simulator](native.md) `native-LED-52x16` has the same layout for development).
- TLS client: the REST plugins reach `https://` endpoints and the MQTT broker may use TLS, see the [native simulator](native.md) for the details of the client.

## Optimisation

**Bottleneck: RAM, and the small writable flash.** There is plenty of CPU.

| Figure | Value | Source |
| ------ | ----- | ------ |
| RAM | about 36 MB, about 17 MB available | `doc/boards/ulanzi-tc002/README.md` (section 6, run-only note) |
| `MemAvailable` measured | 17.1 MB before the start, 17.7 MB with PIXELIX running (stock app stopped) | acceptance checklist in `doc/boards/ulanzi-tc002/README.md` |
| `/tmp` | tmpfs, 16 MiB maximum, counts against RAM | `doc/boards/ulanzi-tc002/README.md` |
| `/data` | jffs2, 8 MiB, the only persistent writable storage, shared with the stock app | `doc/boards/ulanzi-tc002/README.md` |
| `program` | about 1.2 MB, `-Os`, stripped at link time | `doc/boards/ulanzi-tc002/README.md` |
| `data/` | about 1.2 MB | `doc/boards/ulanzi-tc002/README.md` |
| Upload limit | 4 MiB, and what fits into `/tmp`, `MemAvailable` less 8 MiB and `/data` | `doc/boards/ulanzi-tc002/README.md`, web update |
| Frame interval | at least 15 ms between frames (stock app), latch sequence 5 ms | `doc/boards/ulanzi-tc002/README.md`, display path |
| Audio helper | about 10 KB, about 3 % CPU | `doc/boards/ulanzi-tc002/README.md`, speaker |

- Build size matters for RAM, not for flash: the executable is loaded into RAM. Keep `-Os` and the stripping; an unoptimised debug build with the undefined behaviour sanitizer (12.3 MB) exhausted the RAM on the device and blocked `adbd` until a reboot.
- Everything in `/tmp` costs RAM: staged uploads, logs and the audio helper. An upload stays in `/tmp` until the restart, which is why the upload is limited by `MemAvailable`.
- `/data` has 8 MiB for the program, `program.prev`, the web data and the settings, and is shared with the stock app. Do not write large or frequent files there; jffs2 also wears the flash.
- The display worker transmits at most one frame per 15 ms; drawing faster than that gains nothing.
- Every adb shell lets `adbd` create a thread with an 8 MiB stack; with little free RAM the device refuses new shells. Device jobs therefore check `MemAvailable` before they start (see the device jobs in the TC002 README).

## Related documents

- [Ulanzi TC002](../../boards/ulanzi-tc002/README.md): installation, device jobs, recovery and device findings
- [Native simulator](native.md): the same host libraries, used for development
- [Architecture README](../README.md): the platform independent architecture
- [SW-UPDATE.md](../../config/SW-UPDATE.md#ulanzi-tc002-web-update-and-rollback): web update and rollback
