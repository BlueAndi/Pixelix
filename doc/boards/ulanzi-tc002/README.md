# Ulanzi TC002

Pixelix runs on the Ulanzi TC002 (52x16 LED matrix) and takes the place of the Ulanzi app. The first part of this page is for owners of a TC002, the second part ("Developer documentation") for developers.

Experimental: the port is not finished (no microphone yet).

**Status of this guide:** the browser installer was run on a real TC002 (Chrome on Windows 11, 2026-12-21). What is still marked "(not yet verified on a device)" was not run on a device (the Zadig steps).

## For owners: install Pixelix on the TC002

### What you need

- The Ulanzi TC002 and a USB cable which transfers data (many cables only charge).
- A PC with **Chrome or Edge** (desktop). Other browsers have no WebUSB and cannot talk to the clock.
- **Windows:** normally nothing to install, Windows 11 sets up the needed WinUSB driver by itself. Only if the browser is refused access, see "Windows: if the browser is refused access" below.
- No running `adb` server on the PC: it blocks the browser. Close it with `adb kill-server` and quit other tools which use adb (e.g. Android Studio).
- A Pixelix release which contains the TC002 package `pixelix-<version>-ulanzi-tc002.zip`. The installer takes it from the release; you do not download it for the installation.

The installation takes a few minutes. Keep the clock powered and connected until the page reports the end.

### Windows: if the browser is refused access

For the adb interface of the clock ("Zkswe", USB ID `18D1 D002`) the browser needs the generic WinUSB driver. Windows normally installs it by itself (checked on Windows 11). Only if the browser reports that it may not open the device, install WinUSB with Zadig (these steps are not yet verified on a device):

1. Connect the clock.
2. Download and start [Zadig](https://zadig.akeo.ie/).
3. Choose Options, List All Devices, and select "Zkswe".
4. Choose the driver `WinUSB` and click Replace Driver. Then plug the clock in again.

This is needed only once per PC. If the browser still refuses the connection, close a running `adb` (see above) and try another USB port.

### Install

1. Open the [Pixelix USB installer](https://blueandi.github.io/Pixelix/) in Chrome or Edge.
2. Choose the version and the board "Ulanzi TC002".
3. **Connect:** click "Choose USB device" and choose "Zkswe". The page shows the state of the clock.
4. **Back up the Ulanzi firmware:** the page reads the partition with the Ulanzi app (`res`), shows the SHA-256 of the backup and offers it as two files: click "Download backup (.bin)" for the image `tc002-res-<mac>-<date>.bin` and then "Download backup info (.json)" for `tc002-res-<mac>-<date>.json` (MAC, SHA-256, original firmware or not). The installation continues only after both downloads were started. **Keep both files safe, on another disk or in a cloud drive.** They are the only way back to the Ulanzi app. There is no copy online and none comes with Pixelix. The installation makes this backup itself ("Back up and install") and does not write anything to the clock without it, so the separate "Back up" button is only needed if you want the backup without installing.
5. **Install:** click "Back up and install". The page makes the backup, installs Pixelix, rewrites `res` and restarts the clock. Do not unplug the clock, do not switch it off and do not close the page until the page says it is finished. Closing the page does not stop the installation on the clock, but you would not see the end.
6. **First start:** Pixelix starts about 30 seconds after the restart. It has no Wi-Fi settings yet, so it opens its own Wi-Fi access point (setup mode). Connect your phone to it and enter the data of your Wi-Fi network, as described in [Very First Startup](../../../README.md#very-first-startup) of the main README. Then the clock shows the Pixelix plugins.

The backup of the first installation holds the Ulanzi app. A later installation makes a new backup of what is on the clock then, which is Pixelix. Keep the first one: a Pixelix backup does not bring the Ulanzi app back (the page asks for a confirmation if you restore it anyway).

### Update later

After the first installation Pixelix is updated over Wi-Fi from its own web interface, without the PC and without the USB installer:

1. Download `pixelix-<version>-ulanzi-tc002.zip` from the [releases](https://github.com/BlueAndi/Pixelix/releases) and unpack it.
2. Open the web interface of the clock and the submenu "Update".
3. Upload `program` as firmware. Pixelix restarts and installs it. If the new version fails to start three times in a row, the clock goes back to the previous version by itself.
4. Upload `data.tar` as filesystem. Your plugin configuration and uploaded icons are kept.

See also [SW-UPDATE.md](../../config/SW-UPDATE.md). The web update does not replace the supervisor and the bootstrap library in `res`; they come with the installer (run the installation again).

### Web interface over HTTPS

Pixelix serves the web interface, the REST API and the websocket over HTTPS on port 443: open `https://<device-ip>/`. A request to `http://<device-ip>/` is redirected to HTTPS (path and query are kept).

- At the first start Pixelix generates a self-signed certificate for its hostname (and `<hostname>.local`) and stores it with its private key in `/tls/` of the filesystem. If the hostname contains characters which a certificate does not support, `pixelix` is used instead. The browser warns about the certificate, because no known authority signed it; accept it once.
- If the files are missing, damaged (e.g. after an interrupted write) or do not belong together, a new certificate is generated at the next start.
- `/tls/` can not be read, written, listed or deleted over the REST API, the upload of a plugin or a filesystem update, because it holds the private key. To get a new certificate, e.g. after a change of the hostname, delete it over adb (`adb shell rm -r /data/pixelix/data/tls`) and restart Pixelix.
- A filesystem update (`data.tar`) keeps `/tls/`, because it only replaces the files of the archive. An archive with files in `tls/` is rejected.
- If the HTTPS port can not be opened, Pixelix logs an error and port 80 answers every request with 503 instead of the redirect. The next restart tries it again.
- If no certificate can be loaded or generated, Pixelix logs an error and serves the web interface over plain HTTP on port 80, without redirect.
- In the Wi-Fi access point mode (captive portal) the web interface stays plain HTTP, because the captive portal detection of the clients does not work over HTTPS.
- mDNS announces `_http._tcp` on port 80, `_https._tcp` on port 443 and `_pixelix._tcp` on port 443.
- A `GET` or `HEAD` request to port 80 is redirected with 301, every other method with 308, which keeps the method and the body.

### Go back to the Ulanzi app (restore)

1. Open the installer and connect the clock.
2. In "Restore the Ulanzi firmware" select your two backup files (`.bin` and `.json`) together and click "Restore". Optionally tick "Also remove Pixelix and its settings".
3. The page writes the backup back and restarts the clock into the Ulanzi app.

The clock refuses a backup of another clock and a backup which does not hold the Ulanzi app (made while Pixelix was installed). The page then explains why and offers "Restore anyway". Use that only if you know what you do.

If the `.json` file is lost, select the `.bin` file alone. The page explains that the backup then cannot be checked for the MAC and the original firmware and offers "Restore anyway"; the page then creates the info file with the MAC of the connected clock. The clock still checks the checksum of the transfer and that the file is a `res` image. `scripts/tc002_install.py restore <bin> --force` does the same on the PC.

Keep the backup of the original Ulanzi firmware (the first one, made before the first installation) apart and name it clearly. Later backups, made while Pixelix was installed, have the same file name pattern and are refused by Restore (unless you choose "Restore anyway"). Chrome saves the files in the download folder.

### Rescue a stuck device

Pixelix protects itself: after three starts in a row which do not reach 60 seconds of running, it gives up and starts the Ulanzi app instead.

**The Ulanzi clock is shown, although Pixelix is installed.** This is that fallback. In the fallback a short helper keeps the USB connection to the PC reachable (it reconnects USB a few seconds after the power-on if the PC lost the clock), so connect with the installer as usual. Install again (this resets the counter of failed starts) or restore your backup. The helper is part of the bootstrap library of this release; an installation of this release puts it on the clock.

**The stock Ulanzi firmware is on the clock and the PC does not see it** (after the reset button, after a power loss during an installation, or on a clock which never had Pixelix). The clock drops its USB connection about 2.5 seconds after power-on. The step "Rescue a device, which drops USB" of the installer catches this window:

1. Once: click "Grant access", switch the clock off and on, and choose "Zkswe" as soon as it is listed. It disappears again after about 2.5 seconds; if it is gone, repeat.
2. Click "Start rescue", then switch the clock off and on again. Keep the USB cable connected and the page in the foreground.
3. In the window the page sends one command, which brings USB back for good a few seconds later. If it does not work at once, start the rescue again: hitting the window may need a second attempt.

Then the clock can be backed up, installed or restored as usual.

**Power loss during the installation.** Rewriting `res` takes a few seconds ("Flashing res"; the page says not to power off). If the power fails in this moment, the clock comes up with an older stock app, from the reflash image inside the clock, with `/data/pixelix` intact. This takes about a minute, with only "Ulanzi" on the display. Use the rescue above if the PC does not see the clock, then restore your backup (Ulanzi app) or install again (Pixelix). The restored backup of your own app is still the better choice than the older app from the clock: restore your backup to get your app back.

### Do not press the reset button

The reset button of the clock (held for 5 seconds while powering on) makes the stock software wipe `/data` (Pixelix and all its settings) and may reflash `res` from an image inside the clock. That image can hold an **older** stock app than the one you had, and it has no Pixelix. Do not use it. If it happened, use the rescue above and install again.

## Developer documentation

The rest of this page is for developers: the device jobs which the browser installer and `scripts/tc002_install.py` both start, the boot chain and its protections, the run-only mode, the acceptance checklists and the researched hardware facts.

## Hardware facts for the Pixelix port

Research notes for the Pixelix port to the Ulanzi TC002 (SigmaStar SSD21x, Linux 4.9.84, 52x16 LED matrix behind a pixel MCU).
Pixelix runs there as a cross-compiled Linux application.

**Status: the first part of this document is source research (superseded in part: the device checks and acceptance checklists below were run on a device in 2026-12-19/20). The facts in sections 1-6 keep their tags. Owners install Pixelix as described at the top of this page; developers see "Install Pixelix on the device".**
Every fact carries one confidence tag:

- `verified in source code`: read in publicly available source code for the TC002 (run on a device by its authors, not by us).
- `stated in docs`: written in publicly available documentation for the TC002, not backed by code we read.
- `unverified`: derived or constructed by us from the above, not observed anywhere.

## Speaker (verified on a device, 2026-12-22)

The TC002 has no buzzer but a speaker (`SP01`) at the audio block of the SSD210. The melody service plays its RTTTL melodies through it.

- **Audio helper:** the vendor library `/lib/libmi_ao.so` needs the glibc 2.30 of the device, Pixelix is a static musl executable. Therefore the small helper `pixelix-audiod` (`lib/Tc002Audiod`, about 19 KB, built by `scripts/build_tc002_audiod.py` with Zig for `arm-linux-gnueabihf.2.30`) is embedded into `program`. At boot the buzzer driver (`lib/HalTc002/src/AudiodClient.*`) writes it to `/tmp/pixelix/pixelix-audiod` and starts it with one end of a `SOCK_SEQPACKET` socket pair (`--fd 3`). The helper reports ready (`RDY1`) and plays one 8-byte command per tone change (`lib/Tc002Core/src/AudiodProtocol.h`). A helper which exits after ready is restarted on the next tone; a failed start waits 10 s, after 3 failed starts in a row the speaker stays silent until Pixelix restarts. For a manual check: `/tmp/pixelix/pixelix-audiod --selftest` plays 440 Hz for 0.5 s (stop Pixelix first, the audio output has one user).
- **Libraries:** load `libcam_os_wrapper.so` and `libmi_sys.so` with `RTLD_NOW | RTLD_GLOBAL` before `libmi_ao.so`; it does not list them as dependencies. There are no public MI_AO headers, the call sequence and the layouts were taken from the vendor's `media::SoundDevice` in `/lib/libzkmedia.so`.
- **Call sequence:** `MI_SYS_Init()`, `MI_AO_SetPubAttr(0, attr)`, `MI_AO_Enable(0)`, `MI_AO_EnableChn(0, 0)`, `MI_AO_SetMute(0, 0, 0)`, `MI_AO_SetVolume(0, 0, dB, 0)`, then `MI_AO_SendFrame(0, 0, &frame, -1)` (`0xA005200D`: buffer full, retry). Exit: `MI_AO_DisableChn(0, 0)`, `MI_AO_Disable(0)`.
- **Layouts:** `attr` is 13 × `uint32_t`: `[0]` sample rate in Hz (48000), `[4]` frame count (4), `[5]` points per frame (256), `[7]` channel count (1), the rest 0 (16 bit, master mode, mono). `frame` is 0x120 bytes, zeroed, PCM pointer at 0x08, byte length at 0x54. `MI_AO_QueryChnStat(0, 0, &state)`: 3 × `uint32_t` total, free and busy (queued) bytes.
- **Latency:** the driver queues 64 KiB (about 0.68 s) before `MI_AO_SendFrame` blocks, and `MI_AO_Disable` discards the queue. The helper therefore sends a frame only while at most 9600 bytes (100 ms) are queued, feeds silence continuously while no tone plays (keeps the rhythm exact) and waits until the queue is empty before it disables the output. A test program which exits right after its tone stays silent.
- **Amplifier:** GPIO 9, active high (device tree `soc/sound/amp-gpio = <9 1 9 1>`), driven through sysfs. The audio driver does not switch it. The helper switches it on after `MI_AO_Enable` and keeps it on while it runs; no hiss is audible.
- **Tone:** a sine wave. Every note fades in and out within 4 ms, so the joins do not click. The helper applies every command in the order of its arrival, so a repeated note starts again instead of merging with the previous one.
- **Loudness:** full volume (RTTTL volume 10) is a sine wave of amplitude 12000 at −6 dB. Lower volumes follow a logarithmic curve over 30 dB, every RTTTL volume step is 3 dB. The helper needs about 3 % CPU.
- **REST:** the API uses digest authentication. curl needs `--digest`, and a melody in the query string must be URL-encoded (`:`, `,`, `=`), otherwise the request is rejected with 401.

## Battery (verified on a device, 2026-12-22)

The pixel MCU measures the battery and reports whether the clock is externally powered. The battery plugin shows the state of charge and animates the charging while external power is present.

- **Measured:** MCU firmware V1.0.17 answers the query, the REST API reported 72 % (`/rest/api/v1/sensors/3/soc`) and the battery plugin showed it on the 52x16 panel. No frame transmission error was logged while the battery was polled.

- **Query:** `queryBatteryPower` (`03`) on `/dev/ttyS1`, see the command table below. The reply payload is 3 bytes: the state of charge in %, then the 16-bit big endian raw voltage. Pixelix shows the state of charge; a reply with another length is rejected, a value above 100 % is limited to 100 % (`lib/Tc002Core/src/McuSession.*`). A changed state of charge is logged on info level together with the raw voltage and the voltage in mV (scaled by 1.3235294, not verified), every reply on debug level (`lib/HalTc002/src/PixelMcu.cpp`).
- **Serial port:** `lib/HalTc002/src/PixelMcu.*` is the only user of the serial port. It initializes the MCU for the display driver and then reads the serial port continuously in an own thread: the MCU sends the USB state and the battery state on its own (see "Streamed states" below), and every received frame updates the stored values. A state is queried only if it was not received for 3 s; a warning is logged once if it is missing for 10 s. The sensor (`SensorMcuBattery`) returns the last received values and never blocks; until the first frame it is 0 % and not externally powered.
- **External power (verified on a device, 2026-12-26):** `queryUsbState` (`02`) replies 1 byte: `0x01` while the clock is externally powered, `0x00` without. Measured with the charging dock: every removal changed it to `0x00` within one poll, every insertion back to `0x01`, and the raw voltage dropped by about 70 (about 90 mV) on removal and rose again on insertion. Pixelix logs every change on info level ("External power: yes/no") and provides it as sensor channel `externalPower` (REST `/rest/api/v1/sensors/9/externalPower`, MQTT and Home Assistant binary sensor). The stock app queries the byte only once and caches it, so it can't serve as reference for the live behaviour.
- **Streamed states (verified on a device, 2026-12-29):** the MCU (V1.0.17) sends USB state (`02`) and battery (`03`) frames on its own, alternating, each about every 600 ms (48 to 57 bytes per 2 s), without being asked. The stock app evaluates every received frame in its receive callback, which is why it queries the USB state only once. A reader which only takes one reply per query gets the oldest queued frame: the queue grows by about two frames per state and query, the values lag behind by minutes and look frozen. Pixelix read this way until 2026-12-29; this caused the stale values observed before (e.g. the raw voltage stayed at 2976 for more than 2 minutes after the removal from the dock and jumped to 2921 after a restart, which read the queue empty while waiting for the version reply). Since every frame is evaluated, every insertion and removal is reported within about a second.
- **Charge state:** the stock app reports charging as `usbState == 1` and `GPIO_24 != 1` (sysfs `/sys/class/gpio/gpio24/value`, direction `in`). `GPIO_24` read 0 with a nearly empty battery, with and without external power; its meaning (probably "charge complete") is not verified and Pixelix doesn't use it.
- **State of charge after a deep discharge:** after the battery ran empty, the MCU reported 0 % for a long time although the raw voltage rose from about 2150 to 2720 on the charging dock; then it counted up again (1 % at raw 2722). The battery plugin therefore showed a critical state of charge while charging, until the charging animation was added. These values were read with the lagging method described in "Streamed states", so the duration is not reliable.
- **Open:** how the state of charge follows charging and discharging over a longer time. If the percent value turns out to be unusable, the raw voltage (one implementation scales it by 1.3235294 to mV) is the fallback. Whether the USB-C port of the clock also reports external power: in two tests with a confirmed lost USB data connection the byte stayed `0x01`, but the clock may still have been in the dock and the values were stale (see "Streamed states").

## Researched facts (not yet verified on a device)

### 1. Pixel MCU serial protocol (/dev/ttyS1)

| Fact | Value | Confidence |
| --- | --- | --- |
| Port and speed | `/dev/ttyS1`, 1 500 000 baud. 8N1 and no flow control are assumed, not stated. | verified in source code (baud), unverified (8N1) |
| Older note | One older document still lists "115200 / 9600"; newer documentation supersedes this with 1 500 000 | stated in docs (superseded) |
| Frame layout | `FF 55 <cmd> <len> <payload[len]> <sum_hi> <sum_lo>` | verified in source code (three independent implementations agree) |
| Header | `0xFF 0x55` | verified in source code |
| Length | 1 byte, payload length only; maximum 32 (longer frames are rejected); minimum frame is 6 bytes | verified in source code |
| Checksum | 16-bit sum of all bytes from the `FF` header up to and including the last payload byte (checksum bytes excluded), sent big-endian (high byte first). Sum unsigned bytes. | verified in source code |
| ACK for commands without data reply | `FF 55 FE 00 02 52` (command `FE`, length 0, checksum `0x0252`). The vendor demo waits for exactly this after `04` and `10`. | verified in source code |
| Replies | Same framing, same command byte as the request (the vendor demo compares `recv[2] == send[2]` for 01, 02, 03, 11) | verified in source code |
| Unsolicited frames | The MCU streams mic reports (command `01`) on its own when auto mic report is enabled; the parser must resynchronise and skip them. It also streams USB state (`02`) and battery (`03`) frames about every 600 ms each, see "Battery". | verified in source code (01), verified on device (02, 03) |

#### Command IDs

| Cmd | Name | Request payload | Reply payload | Confidence |
| --- | --- | --- | --- | --- |
| `01` | queryMicValue | none | 2 bytes, 16-bit big-endian level | verified in source code |
| `02` | queryUsbState | none | 1 byte: `0x01` externally powered, `0x00` not | verified on device |
| `03` | queryBatteryPower | none | 3 bytes: percent, then 16-bit big-endian raw voltage (one implementation scales raw by 1.3235294 to millivolts) | verified in source code |
| `04` | setAutoMicReport | 1 byte (0 or 1) | ACK `FE` | verified in source code |
| `10` | powerOff | none | ACK `FE` | verified in source code |
| `11` | queryMcuVersion | none | ASCII version string, e.g. `V1.0.17` | verified in source code |
| `13` | led register | 3 bytes (per-channel current gain, register `0x16`, 0-63, default 30). Not needed for pixels; one implementation never sends it. | not known | stated in docs |
| `06` | PCM acquisition | 2 bytes, 16-bit little-endian count of halves | PCM data | verified in source code |
| `08` | identity query | none | not known | verified in source code (exists), unverified (content) |

The MCU firmware upload commands (`updateMcu`: handshake plus CRC32 blocks) exist in the vendor library. They are not documented here and must not be used.

#### Init and query version

There is **no dedicated init command** on the wire. In the vendor demo "MCU initialization" means: open `/dev/ttyS1` at 1 500 000 baud, install the receive callback, and send **query version once**. The vendor demo states this is mandatory ("otherwise the LED panel will not work properly"). Why the panel depends on it is not documented; it is the only sequence known to work, so the port does it at start-up. (The vendor's `McuManager::initialize` only registers a callback and sets the retry count to 3.) Confidence: stated in docs.

Literal query-version request (verified in source code):

```text
TX: FF 55 11 00 01 65
    sum = 0xFF + 0x55 + 0x11 + 0x00 = 0x0165  ->  01 65
```

Confidence: verified in source code.

Literal expected reply for a documented unit (MCU `V1.0.17`):

```text
RX: FF 55 11 07 56 31 2E 30 2E 31 37 02 E7
    payload "V1.0.17" = 56 31 2E 30 2E 31 37 (7 bytes)
    sum = 0x0165 + 0x07 + 0x017B = 0x02E7
```

Confidence: **unverified**. The framing is verified in source code and the version text comes from a published measurement, but this byte string was constructed by us. No source contains a capture of a real reply. Another MCU firmware gives another string, length and checksum. A robust implementation accepts any reply with `cmd == 11`, a valid checksum and a printable payload.

Other literal requests (verified in source code):

```text
queryUsbState:        FF 55 02 00 01 56
queryBatteryPower:    FF 55 03 00 01 57
setAutoMicReport(0):  FF 55 04 01 00 01 59
```

Computed by us with the same rule (unverified): `powerOff` is `FF 55 10 00 01 64`.

Timing: a known working implementation sends one outstanding request at a time with a 500 ms reply timeout and polls battery every `--mcu-poll` seconds and USB state every second; the vendor demo retries 3 times. Confidence: stated in docs.

Open question: whether the init is needed once per power-up or before each SPI session. Both sources do it once at start-up.

### 2. Display path (known, recorded with source)

| Fact | Value | Confidence |
| --- | --- | --- |
| Panel | 52 x 16 RGB, 832 LEDs | stated in docs |
| Bus | `/dev/spidev0.0`, SPI mode 0, 8 bit, 10 000 000 Hz | stated in docs |
| Latch | GPIO 35, `/sys/class/gpio/gpio35`, idles high | stated in docs |
| Per frame | gpio35 = 0, wait 1 ms, `write()` 3072 bytes, wait 1 ms, gpio35 = 1. The falling edge appears to reset the MCU receive pointer, the rising edge latches the frame. | stated in docs |
| Frame | 3072 bytes = 16 rows x 192 bytes; row = 52 px x 3 bytes (R, G, B) + 36 zero bytes; rows top to bottom, pixels left to right | stated in docs |
| Frame rate | Stock app: at least 15 ms between frames. The whole latch sequence measured 5 ms. | stated in docs |
| Double buffering | The panel shows a frame when the next pulsed frame arrives (one frame of lag); write the final frame twice to leave an image. Not confirmed: on the tested TC002 a single frame is shown at once, see the acceptance results | stated in docs, measured |
| Level curve | 0 -> 0, else `50 + (v-1) * 205 / 254`; brightness is applied before: `byte * brightness / 100` | stated in docs |
| Pulse required | A plain write without the latch pulse never changes the panel | stated in docs |
| Serial link and pixels | One implementation: the `/dev/ttyS1` link "is not needed for pixels". Vendor demo: MCU init is required or the panel does not work. | stated in docs (contradiction) |

The contradiction in the last row is probably explained by the measuring implementation always having the MCU initialised by the stock app before taking over. Always do the init.

### 3. Buttons and knob

The sources show that buttons and knob are **claimed by kernel drivers and read through evdev**, not through raw GPIO or a userspace quadrature decoder. Raw sysfs access to GPIO 31-34, 10 and 11 is therefore unlikely to work (an export of a claimed line fails with `EBUSY`; unverified). The port should use evdev.

| Fact | Value | Confidence |
| --- | --- | --- |
| Buttons driver | `gpio-keys-polled`, poll 20 ms, debounce 5 ms, active low | stated in docs (device tree read by a third party) |
| GPIOs and keycodes | GPIO 31 = `KEY_UP` 103, GPIO 32 = `KEY_DOWN` 108, GPIO 33 = `KEY_LEFT` 105, GPIO 34 = `KEY_RIGHT` 106 | stated in docs |
| Physical mapping (the device tree names are not positions) | 108 (GPIO 32) = left button; 105 (GPIO 33) = middle button; 106 (GPIO 34) = right button; 103 (GPIO 31) = knob push | verified in source code |
| Button event node | `/dev/input/event67`, `EV_KEY`, value 1 = press, 0 = release | verified in source code |
| Knob driver | `zkswe,ssd-knob`, GPIO 10 and 11 as edge interrupts (`knob_a`, `knob_b`, irq 55 and 56), exposed as input device `knob_key` | stated in docs |
| Knob event node | `/dev/input/event68`, `EV_ABS`, code `ABS_X`; the value is a state code, not a counter | verified in source code |
| Knob detent | One detent is two events in order. **Clockwise: value 8, then 1. Counter-clockwise: value 13, then 11.** The vendor demo remembers the start value (8 or 13) and emits a step on 1 or 11 only if the previous value matches. After a clockwise detent a lone 11 can follow 85-250 ms later (the knob settles back); One implementation ignores a lone half. | verified in source code (state codes), stated in docs (settling) |
| Direction labels | One implementation first had the pairs the wrong way round and corrected it on 2026-09-11 by watching the panel; The vendor demo and that implementation agree: 8 then 1 is clockwise | stated in docs |
| evdev record | `struct input_event` is 16 bytes on this ARM32 target (32-bit time fields) | verified in source code |
| Node numbers | `event67` and `event68` are hard-coded in all known sources. A robust port finds the nodes by name in `/proc/bus/input/devices`. | unverified (stability) |
| Debug tool | `/bin/getevent` exists on the device and prints raw evdev events | stated in docs |
| Latency | Button edges are quantised to 20 ms, a press under about 20 ms can be missed; knob rotation is edge accurate | stated in docs |
| Reset button | GPIO 2, polled every 10 ms by the stock `zkdaemon`; held 5 s at power-up it wipes `/data` and reflashes. Do not use it. | stated in docs |
| Free LEDs | `GPIO_06` and `GPIO_85` (high = on) | stated in docs |
| Amplifier enable | GPIO 9 | stated in docs |

### 4. GPIO access method

| Fact | Value | Confidence |
| --- | --- | --- |
| Interface | sysfs, `/sys/class/gpio/gpioN/{value,direction}` after `echo N > /sys/class/gpio/export`. The kernel has `gpiochip0` with 88 lines and `gpiod_export`. Whether `/dev/gpiochip*` nodes exist is not stated. | stated in docs |
| Used by userspace | Only the latch GPIO 35 is driven from userspace, through the sysfs `value` file | verified in source code |
| Vendor helper | `GpioHelper::output("GPIO_35", v)` (names like `GPIO_06`); `utils/GpioHelper.h` is not part of the published vendor demo, only referenced in its README | stated in docs |

### 5. Stopping the stock app without a reboot

| Fact | Value | Confidence |
| --- | --- | --- |
| Service | The stock app is the init service `zkswe`; its process is `zkgui` (a thin loader around `libzkgui.so`); `zkdaemon` and `zkdisplay` run next to it | stated in docs |
| Stop | `setprop ctl.stop zkswe` (HTTP API and clock go away, the last frame stays on the panel) | stated in docs |
| Start again | `setprop ctl.start zkswe` (back within about 3 s). `ctl.restart zkswe` is silently ignored by this init; use stop then start. | stated in docs |
| Alternative | Killing `zkgui` is not documented; init would restart the service (about 1 s was observed for its own supervisor) | unverified |
| Effect | Releases `/dev/spidev0.0` and `/dev/ttyS1`; nothing persists, a reboot always comes up stock | stated in docs |
| Wi-Fi after stop | `wpa_supplicant` is its own init service (disabled, oneshot, started by the app with `ctl.start`) and keeps running. The DHCP client belongs to the stock app (the vendor busybox has no `udhcpc`), so a lease stays on `wlan0` until it expires and is not renewed. A known working network script loads `aic8800_bsp.ko` and `aic8800_fdrv.ko` from `/lib/modules/4.9.84` if `wlan0` is missing, starts the supplicant if `init.svc.wpa_supplicant` is not `running`, waits for carrier and starts `udhcpc` from its own static busybox. `getprop` only works with `ANDROID_PROPERTY_WORKSPACE` in the environment. | verified in source code (script), stated in docs (lease behaviour is our inference, unverified) |
| Shell | adb shell is root. The vendor busybox is nearly empty (only `top` and `ifconfig` resolve). `/bin` has `cat ls cp mv rm mkdir chmod chown date df ps kill ping mount sync touch ln getprop setprop logcat reboot mksh sh`, plus `wpa_supplicant hostapd dnsmasq vold test_fb` and the `zk*` stack. A full busybox exists at `/res/bin/busybox` only on a device with a third-party runtime installed. | stated in docs |
| adb | `adbd` on TCP 5555 without authentication (`service.adb.tcp.port=5555` in `/etc/default.prop`); also over USB (`18d1:d002`). While Pixelix runs, the supervisor disables the TCP port, see "adb over the network" below. | verified on device |

### 6. Filesystems, /tmp, tools, time

| Fact | Value | Confidence |
| --- | --- | --- |
| SoC and RAM | SigmaStar SSD21x, 2 x Cortex-A7 at 1.0 GHz (ARMv7, 32-bit), Linux 4.9.84 SMP PREEMPT, OpenWrt GCC 9.1.0. `MemTotal` about 36 MB; `MemAvailable` 12.5 MB with the stock app, 16 MB with the stock app replaced by a lean runtime | stated in docs |
| /tmp | tmpfs, 16 MiB maximum (like `/dev`, `/mnt`, `/misc`); counts against RAM. `PATH` is `/sbin:/bin:/tmp:`. | stated in docs |
| MTD partitions (32 MiB SPI NOR) | 0 `BOOT0` 320 KiB; 1 `KERNEL` 1.9 MiB; 2 `rootfs` 4.3 MiB squashfs ro; 3 `res` 8 MiB squashfs ro on `/res`; 4 `config` 704 KiB squashfs ro; 5 `MISC` 256 KiB raw; 6 `data` 8 MiB **jffs2** rw on `/data`; 7 `UDISK` 8.5 MiB vfat ro on `/mnt/storage` | stated in docs |
| res partition | **squashfs, read-only** (app library, web UI, fonts, BT tools). Repacked on the host with `mksquashfs res res-new.sqsh -comp xz -b 128K -noappend`, run as root. | stated in docs |
| Persistent writable storage | `/data` only (jffs2, 8 MiB) | stated in docs |
| `/dev/mtd*` nodes | absent; create with `mknod` (block major 31, char major 90, minor 2N) | stated in docs |
| hostapd | present in `/bin` (stock setup AP `U-Clock`) | stated in docs |
| dnsmasq | present in `/bin` (DHCP and DNS for the setup AP) | stated in docs |
| udhcpd | not mentioned in any source; the DHCP server is dnsmasq | unverified |
| udhcpc | **absent** from the vendor busybox; third-party runtimes build their own static busybox for it | stated in docs |
| mksquashfs, unsquashfs | not on the device; host tools only | stated in docs |
| RTC | none (no `/dev/rtc*`); the clock starts at 1970 on each boot. The stock app sets it by SNTP at start and every 2 h from seven hard-coded IPv4 servers (`203.107.6.88`, `182.92.12.11`, `120.25.115.20`, `103.11.143.248`, `202.73.57.107`, `158.69.48.97`, `216.218.254.202`), no DNS. With the stock app stopped **nothing sets the time**, so Pixelix needs its own NTP client. | stated in docs |
| Timezone | The OS runs in UTC; the stock app applies its timezone setting itself | stated in docs |
| Manual time set | `date -u -s "YYYY-MM-DD HH:MM:SS"` works as root | stated in docs |
| Audio | No ALSA (proprietary `mi_ao`), no I2C, no uinput | stated in docs |
| Documented versions | app 1.1.1, MCU `V1.0.17`, model `Zkswe_SSD21X_SPINOR` | stated in docs |

## Install Pixelix on the device

This is the way for developers to put Pixelix permanently on a TC002 from the repository (milestone 3); owners use the browser installer described at the top of this page, which starts the same device jobs. The device then boots into Pixelix without a PC. The original stock state can be restored at any time from the backup, which an install always takes first.

### How it works

Pixelix starts through the stock app launcher `zkgui`. The installer rebuilds the read-only `res` partition (mtd3, squashfs) on the device: `etc/EasyUI.cfg` points to the bootstrap library `libpixelix-boot.so` instead of the stock `libzkgui.so`, everything else in `res` is unchanged. The program files live in `/data/pixelix` (jffs2, survives reboots and updates).

![TC002 deployment](../../architecture/svg/tc002_deployment.svg)

![TC002 startup and web update](../../architecture/svg/tc002_startup_update.svg)

The diagram sources are [tc002_deployment.wsd](../../architecture/uml/tc002_deployment.wsd) and [tc002_startup_update.wsd](../../architecture/uml/tc002_startup_update.wsd). The architecture of the TC002 with its static view and the optimisation notes is described in [ulanzi-tc002.md](../../architecture/platforms/ulanzi-tc002.md).

Boot chain:

1. `zkgui` loads the bootstrap library, which replaces `zkgui` by the supervisor (`/data/pixelix/bin/supervisor`) in the same process. The bootstrap library does not touch USB and never blocks.
2. The supervisor sets `sys.zkapp.state` to `running` at once (otherwise the stock `zkdaemon` takes the app for crashed and reflashes `res` from `/mnt/storage/update.img`, possibly an older stock app), starts `/data/pixelix/bin/program` (Pixelix) and restarts it if it ends. A restart from the web interface or Home Assistant is back at once; after `kill -9` Pixelix is restarted after 1 s.
3. 5 s, 15 s and 30 s after its start the supervisor reconnects USB, but only if the host lost it (`/sys/class/udc/soc:Sstar-udc/current_speed` reads `UNKNOWN`).
4. After 60 s without a crash Pixelix counts as healthy and the boot counter `/data/pixelix/state/boot-attempts` is reset to 0.

Protections:

- **Boot counter:** the bootstrap library reads `boot-attempts` at every start. While it is below 3, it is incremented (written to a temporary file and renamed, so a power loss never leaves a broken counter) before Pixelix is started; the healthy mark resets it to 0. Every start counts, also a restart of the `zkswe` service by `init`. So after three starts without reaching the healthy mark the fourth start finds 3 and starts the stock Ulanzi app instead: it copies the stock configuration to `/tmp/EasyUI.cfg`, so `zkgui` loads `/res/lib/libzkgui.so`. The Ulanzi clock is shown and the counter is not reset.
- **Firmware rollback:** a firmware update installed through the web interface keeps the old program as `program.prev`. If the new program fails 3 times in a row at start, the supervisor rolls back to `program.prev` and keeps the bad one as `program.failed`.
- **Backup:** `install` does not flash without a verified backup of `res`.

### Device jobs

The whole procedure (backup, install, restore, update) runs on the device, in the supervisor, as a detached job. The browser installer and the developer script are only clients: they push files, start the job, follow its status and do the file transfers which the job asks for. Nothing of the procedure exists a second time on the PC.

Commands of the supervisor (usage text in `lib/Tc002Supervisor/src/main.cpp`, policy in `lib/Tc002Core`):

```sh
supervisor job <backup|install|restore|update> <job-dir> [--dry-run|--force|--wipe-data]
supervisor job-status <job-dir>
supervisor status
supervisor usb-keeper
```

- **`job`**: starts a job and returns at once. It checks the inputs, takes the job lock (a lock file with the PID; exit code 3 if another job runs), forks, calls `setsid`, closes the descriptors of the adb shell and logs to `<job-dir>/job.log`. The job therefore survives the end of the adb shell, a lost USB connection and a closed browser tab. The job directory is `/tmp/pixelix-job` (RAM; `/data` has only 8 MiB and cannot hold the 8 MiB backup next to the new image) and lies outside `/data/pixelix`, so `restore --wipe-data` never removes the running job. Reading `res` (`backup`, `install`) needs `MemAvailable` of at least 12 MiB (the 8 MiB image plus 4 MiB for the adb shells of the client), a restore needs 16 MiB before the backup is pushed. A job always runs from the supervisor which the client pushed into the job directory, never from the installed one, so the clients work with stock devices, milestone 3 devices (whose supervisor has no `job` command) and later versions alike.
  - `backup`: read `res` twice from the MTD device, both SHA-256 values must match, the image must list with `unsquashfs`. The result is `<job-dir>/backup.bin` and the side file `backup.json` (MAC, SHA-256, pristine flag). A backup is pristine if `res` has the stock startup library and no bootstrap library.
  - `install [--dry-run]`: stop the services, read `res` (the backup), wait for the client to pull and acknowledge it, delete it from `/tmp`, build the new image under memory watch, check it, wait for the package (`program`, `supervisor`, `data.tar`), push Pixelix to `/data/pixelix`, flash and verify `res`, reboot. `--dry-run` stops after the new image was built and checked (the listing is in the job log): nothing is flashed or pushed to `/data/pixelix`, and the services are started again. Only the temporary image `/data/pixelix/install/new.bin` (about 3 MB, needs 4.5 MiB free on `/data`) is written to the flash and removed again. `install` never flashes without a backup which the client acknowledged. The push to `/data/pixelix` replaces program, supervisor and data one after the other and needs free space for the largest step plus its reserve (64 KiB for a binary, 512 KiB for the data archive). Stopping and starting the services is no boot attempt, so every job writes the boot counter back as one less than before the job, at least 0; the bootstrap adds one when the services start again, so the counter ends at its value from before the job (at 1 if it was 0, reset by the healthy mark). `install` and `update` reset it to 0 instead.
  - `restore [--force] [--wipe-data]`: wait for the pushed `backup.bin` and `backup.json`, check checksum, MAC and pristine flag (`--force` accepts a foreign or non-pristine backup), flash, verify, reboot into the stock app. `--wipe-data` also removes `/data/pixelix`.
  - `update`: push `program`, `supervisor` and `data/` to `/data/pixelix`, no flash. Like `install` it removes the web update state of the replaced program (`program.prev`, `program.failed`, `state/update-pending`), so the supervisor neither rolls the pushed program back nor starts an older one instead.
- **`job-status`**: prints `<job-dir>/status`, which the job writes atomically as `key=value` lines: `job`, `state` (`running`, `done`, `failed`), `step` (machine name such as `stop-services`, `read-res`, `check-backup`, `wait-client`, `build-image`, `flash`, `verify`, `push-pixelix`, `reboot`), `progress`, `error` (machine code) and `message` (one English line), `flash` (`none`, `started`, `written`), and the backup's `sha256`, `mac`, `pristine`. The clients poll it every second and translate the step into their own text. A job that ends with a reboot waits 3 s after the final status, so that the clients read it before the reboot removes it.
- **Hand-over points:** where the job needs the client, it sets `step=wait-client` and `wait=<token>` and waits for the file `<job-dir>/ack-<token>`. Tokens: `backup-pulled` (content: the SHA-256 which the client computed from the pulled file; a different one aborts the job), `package-pushed`, `backup-pushed`. Without an acknowledge within 10 minutes the job fails before any write to `res`. A client which comes back (a second client, or after a lost connection) skips a hand-over whose `ack-<token>` exists.
- **`status`**: one `key=value` block with the installed versions (`supervisor-version`, `program-version`), the boot counter, the state of `res` (stock or Pixelix bootstrap), a running job, free memory and space. The push of Pixelix (`install`, `update`) writes the versions to `/data/pixelix/state/supervisor-version` and `program-version`: the version which the pushed supervisor was built with, because program and supervisor come from the same build. A web update of the program removes `program-version`, so it is shown as unknown; a value is empty if it is unknown.
- **`usb-keeper`**: the short-lived USB keeper of the Ulanzi fallback (see "Recovery").

RAM is tight (36 MB): during `install` the job stops the stock app, `zkdisplay`, `hciattach`, `zkdaemon` and `logd`, writes the new image to `/data/pixelix/install` (flash) and refuses the build if `MemAvailable` is below 12 MiB. `mksquashfs` runs under the memory watch of the supervisor (`supervisor memwatch <limit-KiB> -- <command>`), which samples `MemAvailable` on the device every 500 ms and kills `mksquashfs` if it drops below 4 MiB or can not be read; the job reports `MemAvailable` before, lowest during and after the build, and a kill aborts the install before any flash. The watch runs on the device, because every adb shell lets `adbd` create a thread with an 8 MiB stack, which the kernel refuses with less than about 8 MB free: a watch over a second adb shell failed itself, not the device. `memwatch` passes the output of the command through and prints one summary line `memwatch: min-available-kib=<n> killed=<0|1> exit=<code or -signal>` (`-1` if no sample could be read); its exit code is the one of the command, 125 if the watch killed it, 126 or 127 if it could not be started.

If a job fails before the flash, it removes its working files and starts the services again. If it fails after the flash was started, the services stay stopped and the status reports `flash=started`: the client then offers the restore of the backup. A flash which was interrupted (adb lost) keeps running on the device, because the job is detached; a second job is refused while it holds the lock.

### Developer script

```sh
python scripts/tc002_install.py [--serial <adb-serial>] <command>
```

`scripts/tc002_install.py` is a client of the device jobs. It pushes the supervisor (and for `install` and `backup` `unsquashfs`, `mksquashfs` and `libpixelix-boot.so`) into `/tmp/pixelix-job`, starts `supervisor job ...`, polls `job-status` every second and prints each step change. It does the hand-overs: it pulls the backup into `~/pixelix-tc002-backups` (`tc002-res-<mac>-<date>.bin` and `.json`, an existing backup is never overwritten) and acknowledges the SHA-256 it computed, and it pushes the package or the chosen backup.

- `backup [--backup-dir <dir>]`: the `backup` job, backup to the PC only.
- `install [--dry-run] [--backup-dir <dir>]`: the `install` job. Use `--dry-run` first on a new device; it prints the job log with the listing.
- `update`: the `update` job, for the development cycle after the first install. The plugin slots and runtime files in `/data/pixelix/data` are kept.
- `restore <backup> [--force] [--wipe-data]`: the `restore` job with the given backup and its side file. Without the side file it refuses, with `--force` it pushes a side file with the MAC of the device, the SHA-256 of the backup and `pristine` false.
- `status [--backup-dir <dir>]`: print the state of the device and the last job; a running job is followed and its hand-overs are continued.

Exit codes: 0 done, 1 failed (also if another job runs), 130 interrupted. Ctrl+C ends only the client, the job keeps running on the device; follow it with `status`. If the job fails after the flash was started, the script prints the `restore` command for the stored backup. Only USB adb is supported.

Prerequisites on the PC:

- The TC002 firmware, built (creates `program`, `supervisor` and `data.tar` in `.pio/build/ulanzi-tc002-LED-52x16`; the bootstrap library comes from the same build):

  ```sh
  platformio run --environment ulanzi-tc002-LED-52x16
  ```

- `mksquashfs` and `unsquashfs` for the device (it has none), built once with the pinned Zig toolchain from pinned, checksum-verified upstream sources (needs network access):

  ```sh
  python scripts/build_tc002_tools.py
  ```

  The result is in `.pio/tc002-tools/`.
- `adb` on the PC and the device connected via **USB**. adb over Wi-Fi is not supported.

Owners get all of this from the release package `pixelix-<version>-ulanzi-tc002.zip`, see [WORKFLOWS.md](../../WORKFLOWS.md) and `scripts/package_tc002_release.py`; the browser installer (`usb-installer/`, adb over WebUSB) uses it.

### Web update

The "Update" submenu of the web interface of the installed Pixelix takes the update (same upload page as on the ESP32, see [SW-UPDATE.md](../../config/SW-UPDATE.md)):

- **Firmware:** upload `program` from `.pio/build/ulanzi-tc002-LED-52x16`. Pixelix restarts and the supervisor installs it. The previous program is kept as `program.prev`; three failed starts roll back to it.
- **Filesystem:** upload `data.tar` from the same folder. It is merged into `/data/pixelix/data` (about 2 s): files of the build are replaced, files which the build no longer has are removed, the plugin slots and runtime files (plugin configurations, uploaded icons) are kept.

An upload is limited to 4 MiB and to what fits: the free space of `/tmp` (the file stays there until the restart), `MemAvailable` less 8 MiB, and the free space of `/data` less 64 KiB (firmware) or 512 KiB (filesystem). The supervisor checks the space on `/data` again before it applies the update and skips it otherwise (see `/tmp/pixelix/supervisor.log`); it also removes part files of interrupted uploads at its start.

The supervisor and the bootstrap library are not updated this way; use `update` or `install` for them.

### adb over the network

The stock firmware lets `adbd` listen on TCP port 5555 without authentication, and `adb shell` is root: everybody in the Wi-Fi network could take over the device. Therefore the supervisor, right after it started Pixelix, sets `service.adb.tcp.port` to `0` (like `adb usb`) and restarts `adbd` (`ctl.stop`, wait for `stopped`, `ctl.start`). adb over USB stays, so the USB installer and `scripts/tc002_install.py` keep working. The property is not persistent: after a reboot `/etc/default.prop` applies again until the supervisor disables it. In the Ulanzi fallback the supervisor does not run, so adb over the network stays available for the recovery. A restarted supervisor (property already `0`) does not restart `adbd` again.

Verified on a device (2026-12-23) after a reboot: the supervisor log shows the restart of `adbd` about 4.5 s after power-on, `/proc/net/tcp` no longer lists `00000000:15B3`, `adb connect <device-ip>:5555` is refused, adb over USB works (after the USB reconnect of the supervisor) and the web interface answers.

### Recovery

- **Pixelix does not start:** after three failed boots the Ulanzi clock appears (fallback). In the fallback the supervisor does not run, but the bootstrap library starts the short-lived USB keeper (`supervisor usb-keeper`) before the Ulanzi app, if the supervisor is installed: like the supervisor it reconnects USB at 5, 15 and 30 s after the start only if the PC lost the device (`current_speed` reads `UNKNOWN`), then it exits. It sets no system property, does not touch the boot counter or any file in `/data` and logs to stderr only. Not yet verified on a device. If USB is still lost (keeper not installed or not effective), the PC loses the device about 2.5 s after power-on. The rescue step of the browser installer automates the first of the following ways. Reach the device then either
  - by catching that USB window with an adb command which waits before the power-on: `adb wait-for-device shell ...`, or
  - over the Wi-Fi adb of the stock app (`adb connect <device-ip>:5555`, port 5555 without authentication), and from there bring USB back with a `soft_connect` toggle:

    ```sh
    adb -s <device-ip>:5555 shell 'echo disconnect > /sys/class/udc/soc:Sstar-udc/soft_connect; echo connect > /sys/class/udc/soc:Sstar-udc/soft_connect'
    ```

  Fix the cause and run `install` or `update` again. To reset the counter by hand: `adb shell 'echo 0 > /data/pixelix/state/boot-attempts'`, then reboot.
- **Back to the stock app:** `python scripts/tc002_install.py restore <backup>`.
- **Reset button (GPIO 2):** held 5 s at power-up, the stock `zkdaemon` wipes `/data` (this removes `/data/pixelix`: settings and the Pixelix program) and may reflash `res` from `/mnt/storage/update.img`. That image can hold an **older** stock app than the installed one (downgrade risk) and has no Pixelix. Do not use it; after it, run `install` again.
- **Soft USB reconnect while the PC is connected** can lose USB for good until a power cycle. Toggle `soft_connect` only when the PC has already lost the device.

### Development with the run script

`scripts/tc002_run.py` still works on an installed device. It stops the installed supervisor and Pixelix (`setprop ctl.stop zkswe`), pushes the build to `/tmp` and runs it in the foreground as described below. A reboot starts the installed Pixelix again from `/data/pixelix/bin`; the program in `/tmp` is lost.

## Run Pixelix without installing

Experimental. The program runs from `/tmp` (RAM) of the device. Settings and the `data/` folder are kept persistently in `/data/pixelix` (flash) and survive a reboot.

Prerequisites: `adb` on the PC and the device connected via USB. adb over Wi-Fi is not supported from milestone 2 on (the script rejects `--host` with exit code 2), because the stock Wi-Fi setup is replaced by the Pixelix network handling.

1. Build the firmware. The first build installs the Zig toolchain via pip and therefore needs network access.

   ```sh
   platformio run --environment ulanzi-tc002-LED-52x16
   ```

2. Run it from the repository root:

   ```sh
   python scripts/tc002_run.py [--serial <adb-serial>]
   ```

   The script pushes `.pio/build/ulanzi-tc002-LED-52x16/program` to `/tmp/pixelix/program` and makes it executable. The work directory is `/data/pixelix`, so the `data/` folder ends up as `/data/pixelix/data` (like `.pio/build/native/fs/data` in the native build). The script then stops the stock app with `setprop ctl.stop zkswe` and starts `cd /data/pixelix && exec /tmp/pixelix/program --work-dir /data/pixelix` in the foreground. Its log is shown in the terminal.

   The `data/` folder is pushed only if it changed. The script builds a manifest (relative path, size, SHA-1 per file) on the PC, reads `/data/pixelix/data.manifest` from the device with `adb shell cat` and compares both (the device has no `sha1sum`). If they differ, the old manifest is removed, the files of the old manifest which are no longer in `data/` are deleted one by one, the content of `data/` is pushed into `/data/pixelix/data` and overwrites the existing files there, and the new manifest is written last, so an aborted push is repeated by the next run. `/data/pixelix/data` is the filesystem root of Pixelix and also holds its runtime state (plugin slots in `configuration/slotConfig.json`, plugin configurations, uploaded icons, `extra/`). These files are never in a manifest, so they are kept when `data/` changes, e.g. after building another environment. The script never removes a folder; the only deletes are these single files, with paths from the manifest checked to be relative and without `..`, inside `/data/pixelix/data`.

   Before pushing the data folder the script reads the free space of `/data` with `adb shell df /data` and aborts with exit code 2 if it is less than the size of `data/` plus 1024 KiB. The `df` output format of the device is not verified yet; the parser accepts the Android toolbox format (`Filesystem Size Used Free Blksize`, sizes with K/M/G suffix or plain KiB) and the busybox format. If the output is not understood, the script prints a warning and continues instead of blocking you.

3. Stop with Ctrl+C. The panel keeps its last frame and the device stays responsive. Older `adbd` does not forward Ctrl+C to a program started without a terminal, so the script kills the program on the device when it exits and before each push (parsing `ps`, the device has neither `pidof` nor `pkill`). If a program is orphaned anyway (the PC crashed), a re-run kills it first, or run `adb shell ps` and `adb shell kill <pid>`.

4. Restore the stock app: `adb shell setprop ctl.start zkswe` or reboot the device. The program in `/tmp` is lost on reboot, `/data/pixelix` stays.

5. Wipe the settings and the pushed data (factory reset of Pixelix): `adb shell rm -r /data/pixelix`. The next script run recreates it.

Limits of the run-only mode:

- Superseded by milestone 3 for an installed device (the supervisor restarts Pixelix, see "Install Pixelix on the device"). In the run-only mode there is no supervisor: a restart from the web interface (also after some settings saves) ends Pixelix; start it again with the script.
- Ctrl+C and SIGTERM end the process without running destructors, so the cleanup of the latch GPIO is not guaranteed.
- `data/` is regenerated by whichever environment was built last. Build `ulanzi-tc002-LED-52x16` right before running the script.

Note: `/tmp` is a 16 MiB tmpfs and counts against the RAM (36 MB, about 17 MB available). The binary is built with `-Os` and stripped at link time (about 1.2 MB). Without the optimization Zig builds in its debug mode with the undefined behaviour sanitizer; that binary (12.3 MB) filled the RAM on the device, after which `adbd` could not start a shell anymore ("error: closed") until the device was rebooted. `data/` (about 1.2 MB) goes to `/data` (jffs2, 8 MiB) and is not in RAM.

### USB adb after boot (measured)

The stock firmware enables adb over USB (`sys.usb.config=adb`, gadget `18d1:d002`, shown as "Zkswe" by Windows), but about 2.5 s after power-on the PC loses the device: the USB device controller is soft-disconnected, although `/sys/class/zkswe_usb/zkswe0/state` still reads `CONFIGURED`. A soft reconnect brings it back permanently (verified for more than 10 minutes):

```sh
adb connect <device-ip>:5555        # adb over Wi-Fi works while the stock app runs
adb -s <device-ip>:5555 shell 'echo disconnect > /sys/class/udc/soc:Sstar-udc/soft_connect; echo connect > /sys/class/udc/soc:Sstar-udc/soft_connect'
adb devices                         # now also lists 0123456789ABCDEF (USB)
```

Toggling `/sys/class/zkswe_usb/zkswe0/enable` does not help. ~~For milestone 3 (Pixelix in the boot path) the reconnect has to be done by Pixelix or its bootstrap at start.~~ Superseded by ruling R13: a soft reconnect while the PC is connected can lose USB for good (see "Bootstrap library dry run" below). The bootstrap library does not touch USB; only the supervisor reconnects, and only if `/sys/class/udc/soc:Sstar-udc/current_speed` reads `UNKNOWN`. In the Ulanzi fallback nothing restores USB after a cold boot (see the recovery notes below).

## Known limitations

- Static analysis of the TC002 code (`lib/HalTc002`, `lib/HalTc002Net`, `lib/Tc002Core`) runs with `python scripts/check_clangtidy.py --environment ulanzi-tc002-LED-52x16 --fail-on-defect=medium --fail-on-defect=high`. The script passes the Zig target headers and libc++ defines to clang-tidy and, for this environment only, fails by default if a file can not be parsed (override with `--allow-parse-errors` / `--fail-on-parse-errors`; other environments only report the count of such files). `platformio check` is not supported for this environment, because PlatformIO does not know the Zig target headers, and the environment is not part of the CI check matrix.
- The shared code (`src/`, other libraries) is checked with the ESP32 environments only, not with the TC002 configuration.
- clang-format was checked locally with v22, not with the CI version 18.1.3.

## Acceptance checklist (partly run on a device, 2026-12-19/20)

Run the script and record the results.

- The panel shows the Pixelix boot screen and then the plugins; no flicker; colors correct (red/green/blue test via the IconText plugin).

  Result: works (owner, 2026-12-20): no flicker, colors correct. The display loop runs stable at 125 FPS (log).

- Left/right buttons switch slots; middle button and knob push act as OK; one knob detent switches exactly one slot; turning two detents quickly switches two slots (~0.5 s apart).

  Result: buttons and knob work (owner, 2026-12-20). Button device found by its name `soc:gpio_keys_1`, knob `knob_key`.

- Web interface reachable at `http://<device-ip>/`; display preview works; brightness change in the web interface changes the panel.

  Result: web interface works in station mode at `http://192.168.2.218/` (owner, 2026-12-20). Note: the stock app had its own web interface at the same IP; a browser may auto-complete an old stock URL (e.g. `/settings/general`), which Pixelix answers with "Invalid page requested". Display preview and brightness not recorded separately.

- Stopping Pixelix (Ctrl+C) leaves the device responsive; `setprop ctl.start zkswe` or a reboot brings back the stock app (only `/data/pixelix` persists).

  Result: the script kills the program on exit; the device stays responsive. A restart requested by the captive portal ended Pixelix cleanly, its `hostapd` and `dnsmasq` ended with it.

- RAM headroom: `cat /proc/meminfo` before and after the start; no out-of-memory kill and no hang at start with the program in `/tmp` (`data/` lives in `/data/pixelix/data` on flash).

  Result: MemAvailable 17.1 MB before the start (stock app running), 17.7 MB with Pixelix running in AP mode (stock app stopped). No OOM with the 1.2 MB binary; the 12.3 MB debug binary had exhausted the RAM (see the note above).

- Does the panel show a frame one frame late (static image lag), and is the "black frame sent twice" in DisplayDrv needed?

  Result (2026-12-20): no lag. With the black frame sent only once, the panel turned dark at every display power off, so DisplayDrv sends it once. A restart (Home Assistant) left the panel dark after the program ended, because `isReady()` now waits until the last frame is transmitted. The FPS log value counts the display updates which really took place (49 at the update period of 20 ms); before it was derived from the processing duration and showed 125.

- Does `/dev/ttyS1` accept 1 500 000 baud and does the MCU answer the version query (log line "Pixel MCU did not answer" absent)?

  Result: yes. Log: `Pixel MCU version: V1.0.17` about 13 ms after start, on every run. This also confirms the constructed reply frame of section 1.

- Knob: two quick detents give two slot changes. If two quick detents still do not give two slot changes, raise `InputMapper::KNOB_PULSE_SPACING_MS` further (it is 600 ms now).

  Result:

- Superseded by milestone 2 (Pixelix runs its own Wi-Fi handling, see the milestone 2 checklist): ~~After `setprop ctl.stop zkswe`, Wi-Fi stays connected and the web interface is reachable on port 80.~~

  Result:

## Milestone 2 acceptance checklist (partly run on a device, 2026-12-19/20)

Run over USB adb with `python scripts/tc002_run.py` and record the results. Cold boot without the Wi-Fi bring-up of the stock app (driver loading) is accepted in milestone 3.

- AP mode setup from a phone, no credentials stored: wipe the station SSID/passphrase (or `adb shell rm -r /data/pixelix`), start Pixelix, connect the phone to the access point `pixelix-<DEVICE-ID>` and open the captive portal. Note: the access point address is the configured one, by default `192.169.4.1` as documented in the top level [README.md](../../../README.md) (the design document says `192.168.4.1`). The phone gets an address via DHCP and every DNS name resolves to the access point.

  Result: works. Access point `pixelix-B2442641` (device id from the MAC address `CC:C4:B2:44:26:41`), `hostapd` reports `AP-ENABLED`, the phone got `192.169.4.51` from `dnsmasq`, the captive portal opened automatically (`GET /generate_204`), the credentials were stored and the restart worked. Findings on the way, all fixed: `dnsmasq` exited because `/var/run` does not exist (pid file now in `/tmp/pixelix`); the captive portal buttons did nothing without internet access (Bootstrap JS fallback); larger files like `bootstrap.min.css` arrived truncated over Wi-Fi (`AsyncTcpNative` closed before sending the last bytes). Caveat: with mobile data switched on, Android routes `192.169.4.1` (public address range) over the mobile network, the portal is then unreachable; switch mobile data off during the setup.

- AP mode setup from a phone with credentials stored and a button held at start: the access point is spawned instead of the station connection; enter new credentials in the captive portal.

  Result: works (2026-12-20). With credentials stored and the left button held while Pixelix starts, the access point is spawned ("Setup access point", `AP-ENABLED`); without the button Pixelix connects to the station network.

- Station mode with DHCP: Pixelix connects to the configured network and gets address, netmask, gateway and DNS server via DHCP; the web interface shows IP, RSSI, MAC, SSID and hostname. Check with `adb shell ip addr show wlan0` and `adb shell cat /proc/net/route`.

  Result: works. Own `wpa_supplicant` associated with the network, the own DHCP client got `192.168.2.218` about 0.24 s after the association, default route via `192.168.2.1`, DNS server `192.168.2.1` from the lease (`/etc/resolv.conf` is read-only, the bind mount of `/tmp/pixelix/resolv.conf` is used). Connected about 11-15 s after the start. Web interface reachable from the LAN.

- DNS lookup: a plugin which needs a name lookup works, e.g. OpenWeather, and the MQTT service connects to a broker given by its host name.

  Result: name lookup works (`pool.ntp.org` resolved for NTP). The OpenMeteo plugin resolves `api.open-meteo.com` and shows weather icon and temperature on the panel (the icons needed the generic layout fallback of the build script, because 52x16 has no own layout). The MQTT service connects to the broker `homeassistant.fritz.box:1883` by its host name, publishes the Home Assistant discovery info, and the device shows up in Home Assistant and can be controlled there. Note: a restart (web interface or Home Assistant) ends the program, because nothing restarts it before milestone 3.

- NTP time after start: the clock is set shortly after the station connection (`adb shell date`), and the local time shown by Pixelix is correct for the configured timezone.

  Result: time synchronized about 0.8 s after the connection; `adb shell date` matched the PC to the second (UTC). The local time on the panel is correct for the configured timezone (owner, 2026-12-20).

- Settings survive a reboot: change a setting in the web interface, reboot the device (`adb reboot`), start Pixelix again; the setting is kept (`/data/pixelix`).

  Result: works (2026-12-20). The Wi-Fi credentials stored in the captive portal and the plugin slots survived restarts of Pixelix and a device reboot (`adb reboot`); after the reboot the script reported "Data folder is up to date on the device", Pixelix connected after 12 s and synchronized the time.

- Unplug and replug the router (or switch its Wi-Fi off and on): Pixelix reconnects and gets an address again without a restart.

  Result: open (skipped on 2026-12-20).

- Wrong passphrase: Pixelix keeps retrying the connection without a crash and without a growing number of processes (`adb shell ps`).

  Result: works (2026-12-20). `wpa_supplicant` reports "4-Way Handshake failed - pre-shared key may be incorrect" and temporarily disables the network; Pixelix retries every 30 s, each retry starts again at `auth_failures=1` (`SELECT_NETWORK` clears the back-off). Over 100 s only Pixelix and one `wpa_supplicant` ran. With the correct passphrase restored it connected again.

- Knob pulse tuning: two quick knob detents give two slot changes, one detent exactly one. If not, tune `InputMapper::KNOB_PULSE_SPACING_MS` (it is 600 ms now) and record the chosen value.

  Result:

- No leaked processes: switch AP <-> station 5 times (button held at start versus normal start); afterwards `adb shell ps` shows no leaked `wpa_supplicant`, `hostapd` or `dnsmasq`: at most one instance of each started by Pixelix, and none of the mode not in use.

  Result: two switches AP -> station done (2026-12-20); afterwards only Pixelix and its `wpa_supplicant` ran, no `hostapd`/`dnsmasq`. The first switch found a bug: the killed AP run left `192.169.4.1` on `wlan0`, the DHCP client then sent with this address and got no answer; fixed by clearing the address and default route before a mode starts.

- Pixelix killed with `kill -9` (`adb shell kill -9 <pid>`): its `wpa_supplicant`, `hostapd` and `dnsmasq` also end (`adb shell ps`).

  Result: works (2026-12-20). In station mode `kill -9` of Pixelix also ended its `wpa_supplicant` (parent death signal); the next start connected normally. In AP mode `hostapd` and `dnsmasq` ended with a restart of Pixelix.

- Plugin slots and plugin configurations survive a change of `data/`: configure some slots and a plugin in the web interface, build another environment (so `data/` changes), build `ulanzi-tc002-LED-52x16` again and run the script; the data folder is pushed, the slots and the plugin configuration are kept.

  Result: works (2026-12-20). With three slots (SysMsg, IconText, DateTime) and their plugin configurations, a file was added to `data/` and the script run: the data folder was pushed, `slotConfig.json`, `19905.json` and `9798.json` were unchanged and all three plugins were installed again. After removing the file from `data/` the next run deleted exactly this file on the device and kept the slots.

- AP start recovers: start Pixelix in AP mode with `wlan0` down (`adb shell ifconfig wlan0 down` before the start) or with `dnsmasq` failing (e.g. port 53 taken); after `wlan0` is up again or the cause is gone, the access point comes up without a restart.

  Result: works (2026-12-20). With `wlan0` down before the start, Pixelix sets it up itself and the access point is enabled at the first attempt. `dnsmasq` was made to fail by a directory in place of its lease file (`cannot open or create lease file ... Is a directory`, exit code 3): it was restarted every 10 s and kept running after the directory was removed. A killed `hostapd` was restarted at once (`AP-DISABLED`, then `AP-ENABLED`).

## Milestone 3 acceptance checklist (partly run on a device, 2026-12-20)

Device MAC `cc:c4:b2:44:26:41`, installed with `python scripts/tc002_install.py install` over USB adb.

- First `install`: backup, flash and verify; the device reboots into Pixelix without the PC; USB adb is present after the boot.

  Result: works, with two findings fixed afterwards. Boot: bootstrap -> supervisor (4.7 s) -> Pixelix, USB reconnect at 9.8 s. Then `zkdaemon` stopped the app, reflashed `res` from `/mnt/storage/update.img` (an older stock app: `libzkgui.so` 7484524 bytes, Aug 21, instead of 8287376 bytes, Nov 13) and rebooted, because `sys.zkapp.state` was only set at the 60 s mark. Fix R23: the supervisor sets it at its start. Second finding: after a cold boot the MAC was the virtual `02:00:00:00:00:01` (hostname `pixelix-00000001`). Fix R24: `wlan0` is brought up before the MAC is read.

- `restore` of the original backup: the device boots the stock app, `res` has the backup's SHA-256.

  Result: works. Restored and verified (SHA-256 `85ec2e1027993467b6b8dc203a7c6c0befab998504b6adb808b3677ce0f89dd4`), the stock app of Nov 13 was back.

- Second `install` (with R23 and R24): RAM headroom, boot, `zkdaemon`, network.

  Result: works. MemAvailable 19384, 9112 and 19356 KiB at the three measuring points. Boot ok, healthy at 65 s, `zkdaemon` took no action, MAC and hostname `pixelix-B2442641` correct, Wi-Fi, NTP and MQTT ok, USB reconnect at 9.9 s.

- Restart from the web interface (REST) and `kill -9` of the program; a program that was healthy once keeps being restarted (no rollback).

  Result: works. REST restart: Pixelix started again 1 ms after the exit with code 0. `kill -9` of the healthy program with no pending update: restarted after 1 s, no rollback. A rollback needs `state/update-pending`, which the healthy mark removes. Repeated kills in a row were not run (the back-off is covered by the host tests of the supervisor policy).

- Web firmware update with a good program, and with a crashing one (a copy of the supervisor, which exits with 2).

  Result: works. Good update: healthy, `program.prev` kept. Crashing update: 3 failed starts within about 3 s, rollback, `program.failed` kept, web interface back.

- Web filesystem update with `data.tar` from the build.

  Result: works. Merged in about 2.3 s, new files present, plugin slots and runtime files kept. "Files removed from `data/` are gone" was not run on the device (the build had no removed file); it is covered by the host test `testMergeRemovesStaleFiles` only.

- Ulanzi fallback: `echo 3 > /data/pixelix/state/boot-attempts`, reboot.

  Result: works. The stock `zkgui` started through `/tmp/EasyUI.cfg` -> `/res/lib/libzkgui.so`, the panel showed the Ulanzi clock (confirmed by the owner). After the counter was reset, Pixelix came back.

- Cold boot by power cycle, and restart from Home Assistant.

  Result: works (owner). The cold boot comes up in Pixelix; the restart from Home Assistant brings Pixelix back.

- Reinstall with `install` over an existing installation: the Ulanzi fallback still loads the stock app.

  Result: works (2026-12-20). `install --dry-run` and then `install` on the installed device: the existing `EasyUI-ulanzi.cfg` was kept (still `/res/lib/libzkgui.so`), only `EasyUI.cfg` and `libpixelix-boot.so` were replaced, MemAvailable before/lowest during/after the build 18952/8496/18924 KiB (device-side `memwatch`). After the reboot: `sys.zkapp.state` set at 4.8 s, Pixelix started at 4.9 s, USB reconnected at 10.0 s, healthy at 65 s; a following web firmware update was accepted and installed. Note: the first dry runs on the installed device failed because the earlier adb-side memory watch could not open shells below about 8 MB (ruling R26 moved the watch onto the device).

- Supervisor removed: the Ulanzi app starts, adb reachable; `install` brings Pixelix back.

  Result: not run. Only the boot counter variant of the fallback was run (above). The bootstrap library takes the same fallback path for a missing supervisor (`bootPolicyStartPixelix`, host-tested); "`install` brings Pixelix back" from the fallback was not run.

- Reset button wipe (`/data` empty): the Ulanzi app starts.

  Result: not run, advised against: the stock reset wipes `/data` (all of Pixelix, the res partition keeps the bootstrap library) and may let `zkdaemon` reflash `res` from `/mnt/storage/update.img`, which is an older stock app on this device (see the first `install` above).

- `zkdaemon` long run: no reboot or rollback within 10 minutes with Pixelix running.

  Result: works (2026-12-20). After the reinstall the device ran 33 minutes without a reboot: `res` unchanged (`libzkgui.so` 8287376 bytes, `libpixelix-boot.so` present), `sys.zkapp.state` and `init.svc.zkdaemon` `running`, boot counter `0`.

Owner observations:

- The startup logo is the text fallback: there is no animated 52x16 logo in `doc/images/startup`. Open, it comes with the 52x16 views.
- A short black frame appeared during the version display. Cause: the empty "clear and wait" message after the text logo was never processed by the hidden text widget, so the version text first faded the old, invisible logo out (it flashed up, then one black frame). Fixed in the icon text views (an empty text clears the text widget); a frame log on the device showed the version display without the black frame afterwards.

## Consequences for later tasks

- Display driver (SPI plus GPIO 35 latch): use the numbers in section 2; the first frame test on the device decides about the 1 ms waits.
- MCU session: implement the framing of section 1 with a resynchronising parser (skip bytes until `FF 55`), send query version at start, ignore unsolicited command `01` frames, one outstanding request, 500 ms timeout.
- Input: read evdev, not raw GPIO. Buttons from `event67` (keycodes 108 left, 105 middle, 106 right, 103 knob push), knob from `event68` (`EV_ABS`, 8 then 1 = clockwise, 13 then 11 = counter-clockwise). Transitions per detent are two evdev events (one state pair). Find the nodes by name if possible.
- If a global constraint of the plan says GPIO 31-34 / 10 / 11 are read through sysfs, change it to evdev.
- Time: the stock app is the only NTP client, so Pixelix needs its own time source.
- Wi-Fi: stopping `zkswe` leaves `wpa_supplicant` and the lease in place but nothing renews the lease; Pixelix needs its own DHCP client (static busybox `udhcpc` is not on the stock rootfs).

## To verify on the device

Everything above comes from source code and documentation. The owner has to confirm it on a real TC002 with adb. Fill in each result line, then change the confidence tag of the matching fact to `verified on device`.

### Device inspection (adb)

```sh
adb shell cat /proc/mtd /proc/mounts
```

Result (2026-12-19): as in section 6. mtd2 rootfs squashfs ro on `/`, mtd3 res squashfs ro on `/res`, mtd4 config squashfs ro on `/config`, mtd6 data jffs2 rw on `/data` (7.8 MiB free), mtd7 UDISK vfat ro on `/mnt/storage`.

```sh
adb shell df -h /tmp
```

Result (2026-12-19): `/tmp` is a tmpfs of 16504 KiB (like `/dev`, `/mnt`, `/misc`). `df` prints the busybox format (`Filesystem 1024-blocks Used Available Use% Mounted on`), which the run script parses.

```sh
adb shell ls /sys/class/gpio /dev/gpiochip*
```

Result:

```sh
adb shell ps
```

Result:

```sh
adb shell which hostapd udhcpd udhcpc mksquashfs unsquashfs
```

Result (2026-12-19): `/bin` has `adbd busybox cat chmod chown cp date df dnsmasq echo fsync getevent getprop hostapd kill ln logcat logd ls mkdir mknod mksh mount mv ping ps pwd reboot rm rmdir setprop sh ssd_init.sh sync test_fb touch umount vold wpa_supplicant zkdaemon zkdisplay zkgui`, `/sbin` has `ifconfig init insmod lsmod rmmod ueventd`. No `which`, `grep`, `head`, `sed`, `sleep`, `udhcpc`, `udhcpd`, `mksquashfs`; the busybox has almost no applets.

```sh
adb shell date
```

Result:

Additional checks worth doing in the same session (not in the original brief):

```sh
adb shell cat /proc/bus/input/devices
adb shell getprop init.svc.wpa_supplicant
adb shell ls -l /dev/ttyS1 /dev/spidev0.0 /dev/input
```

Result (2026-12-19): buttons `N: Name="soc:gpio_keys_1"` (`P: Phys=gpio-keys-polled/input0`, `H: Handlers=event67`), knob `N: Name="knob_key"` (`H: Handlers=event68`). `init.svc.wpa_supplicant` is `running` while the stock app runs; `sys.usb.config=adb`, `service.adb.tcp.port=5555`, `persist.sys.zkdebug=1`. SPI, latch and `ttyS1` work (panel driven, MCU answers).

### MCU (stock app stopped)

```sh
adb shell setprop ctl.stop zkswe
# send FF 55 11 00 01 65 to /dev/ttyS1 at 1500000 baud and capture the reply
```

Result (raw reply bytes; expected `FF 55 11 07 56 31 2E 30 2E 31 37 02 E7` for MCU V1.0.17): confirmed indirectly (2026-12-19): the McuSession of Pixelix parses the reply as `V1.0.17` with a valid checksum on every start.

### Buttons and knob (stock app stopped, export GPIOs 31-34, 10, 11 via sysfs, read `value`)

```sh
adb shell setprop ctl.stop zkswe
adb shell 'for g in 31 32 33 34 10 11; do echo $g > /sys/class/gpio/export; done'
adb shell 'for g in 31 32 33 34 10 11; do echo gpio$g: $(cat /sys/class/gpio/gpio$g/value); done'
```

Result (does the export succeed or fail with `Device or resource busy`):

Active level of the buttons (value pressed versus released; GPIO 31 knob push, 32 left, 33 middle, 34 right):

Knob transitions per detent on GPIO 10 and 11 (only if the export works) and which direction is clockwise:

Knob through evdev (`getevent` on `/dev/input/event68`): values per detent, clockwise and counter-clockwise:

Does the stock app come back with `setprop ctl.start zkswe`:

Does Wi-Fi stay up after `ctl.stop zkswe`, and is the DHCP lease renewed:

Does the system time stay set after `ctl.stop zkswe`:

## Milestone 2 device checks (to run)

These checks of the milestone 2 design could not be run yet, because no device was available. The implementation uses the defaults of the plan until they are confirmed. Record the raw output of each command.

Is `/etc/resolv.conf` there at all (bind-mount target for the DNS server)? Is it a symlink, what is its target, is it writable? Record the symlink target (the part after `->` in the `ls -l` output).

```sh
adb shell ls -l /etc/resolv.conf
adb shell cat /etc/resolv.conf
adb shell touch /etc/resolv.conf
```

Result (2026-12-19): a regular file (no symlink) on the read-only rootfs, `-rwxrwxr-x 46 bytes`, content `nameserver 114.114.114.114` and `nameserver 8.8.8.8`. The stock app sets the DNS server through the property `net.wlan0.dns1` instead. Pixelix bind-mounts `/tmp/pixelix/resolv.conf` over it (log: "Bind-mounted /tmp/pixelix/resolv.conf over /etc/resolv.conf"), name lookups work.

Free space on `/data` and its usage.

```sh
adb shell df /data
adb shell 'du -s /data/*'
```

Result (2026-12-19): 8192 KiB, 368 KiB used, 7824 KiB free before Pixelix; `/data` holds `local`, `misc` (Wi-Fi configuration), `property`, `setting.ini`. No `du` on the device.

Versions of the stock network daemons.

```sh
adb shell /bin/wpa_supplicant -v
adb shell /bin/hostapd -v
adb shell /bin/dnsmasq --version
```

Result:

Options of the stock network daemons: are `-C`, `-B` (`wpa_supplicant`, `hostapd`) and `-k`, `--address`, `--dhcp-range`, `--dhcp-leasefile`, `--bind-interfaces` (`dnsmasq`) supported?

```sh
adb shell /bin/wpa_supplicant -h
adb shell /bin/hostapd -h
adb shell /bin/dnsmasq -h
```

Result (2026-12-19): the options used by Pixelix are accepted (`hostapd <conf>`, `wpa_supplicant -i -c`, `dnsmasq -k -C --interface --bind-interfaces --no-resolv --dhcp-range --address --dhcp-leasefile --user --pid-file`): all three daemons run with them. Versions not recorded.

`dnsmasq` runs as root: Pixelix starts it with `--user=root`, because by default it drops to `nobody`, which Android-like systems often lack. Start Pixelix in AP mode; `ps` shows `dnsmasq` running as root and the log of Pixelix has no "unknown user" error of `dnsmasq`.

```sh
adb shell ps
```

Result (2026-12-19): `dnsmasq` runs as root and serves DHCP and DNS. Without a pid file option it exited at once with `failed to open pidfile /var/run/dnsmasq.pid` (`/var/run` does not exist); fixed with `--pid-file=/tmp/pixelix/dnsmasq.pid`.

`wpa_supplicant` without `-D` picks the `nl80211` driver: Pixelix starts it without a driver option. Start Pixelix in station mode; the connection comes up and the log of `wpa_supplicant` shows no driver error. If it does not, record which driver (`-Dnl80211` or `-Dwext`) works.

```sh
adb shell ps
adb shell ip addr show wlan0
```

Result (2026-12-19): yes, `wpa_supplicant` without `-D` connects (`CTRL-EVENT-CONNECTED`, PTK/GTK CCMP). The stock service uses `-Dnl80211`. There is no `ip`, use `ifconfig wlan0`.

Wi-Fi driver module file names and loaded modules.

```sh
adb shell ls /lib/modules/4.9.84/
adb shell cat /proc/modules
```

Result (2026-12-19): `aic8800_bsp.ko`, `aic8800_fdrv.ko` in `/lib/modules/4.9.84/` (the defaults of NetBringUp), both loaded by the stock boot. `insmod`/`rmmod` exist in `/sbin`.

After stopping the stock app: are the stock `hostapd`, `dnsmasq` and `wpa_supplicant` still running? State of the stock `wpa_supplicant` service and the routing table.

```sh
adb shell setprop ctl.stop zkswe
adb shell ps
adb shell getprop init.svc.wpa_supplicant
adb shell cat /proc/net/route
```

Result:

Control socket and configuration location of the stock `wpa_supplicant`.

```sh
adb shell 'ls /var/run/wpa_supplicant /data/misc/wifi 2>/dev/null'
```

Result (2026-12-19): the stock service runs `wpa_supplicant -iwlan0 -Dnl80211 -c/data/misc/wifi/wpa_supplicant.conf -C/dev/socket/ -e/data/misc/wifi/entropy.bin` (from `/etc/init.rc`), control socket `/dev/socket/wlan0`. `/data/misc/wifi` holds `wpa_supplicant.conf`, `hostapd.conf`, `dnsmasq.leases`, `entropy.bin`. Pixelix stops the service with `setprop ctl.stop wpa_supplicant` and runs its own instance with `/tmp/pixelix/wpa_supplicant.conf`; afterwards only that instance runs.

RAM headroom after Pixelix started in station mode.

```sh
adb shell cat /proc/meminfo
```

Result (2026-12-19): MemTotal 36240 kB; MemAvailable 17.1 MB with the stock app running, 17.7 MB with Pixelix running (stock app stopped).

## Milestone 3 device findings

Device checks before any flash, run on 2026-12-20 over USB adb with Pixelix stopped. Nothing was written outside `/tmp`.

### zkdaemon and sys.zkapp.state

`zkdaemon` (`/bin/zkdaemon`) and `zkdisplay` run all the time (`init.svc.zkdaemon` is `running`). Start state: `init.svc.zkswe` `stopped`, `sys.zkapp.state` `running`, no `/tmp/EasyUI.cfg`.

```sh
adb shell 'setprop ctl.stop zkswe; setprop sys.zkapp.state stopped'
# getprop every 30 s plus a PC-side logcat capture for 5 min
```

Result (2026-12-20): with `sys.zkapp.state=stopped` nothing happened in 300 s. `init.svc.zkswe` stayed `stopped`, `sys.zkapp.state` stayed `stopped`, `/tmp` held only `pixelix` (no `EasyUI.cfg` written), the device did not reboot (uptime 46124 s to 46414 s, continuous) and logcat printed no new line (no `zkdaemon` message at all).

Repeated with `setprop sys.zkapp.state running` (zkswe still stopped): the same for 300 s. `zkswe` was not restarted, no cfg rewrite, no reboot (uptime 46452 s to 46755 s), no log line. So after the boot phase `zkdaemon` does not react to the property within 5 min in either state (this does not hold during the boot, see the result of the first real install below). Longer runs were not observed.

```text
t=0   46124.51  stopped  zkswe=stopped  zkdaemon=running  /tmp: pixelix
t=300 46414.74  stopped  zkswe=stopped  zkdaemon=running  /tmp: pixelix
t=0   46452.09  running  zkswe=stopped  zkdaemon=running  /tmp: pixelix
t=300 46755.18  running  zkswe=stopped  zkdaemon=running  /tmp: pixelix
```

Result (2026-12-20, first real install, ruling R23): the device booted bootstrap -> supervisor (4.7 s) -> Pixelix, and the USB reconnect at 9.8 s worked. Then `zkdaemon` stopped `zkswe`, reflashed `res` from `/mnt/storage/update.img` (an older stock app: `libzkgui.so` 7484524 bytes dated Aug 21 instead of 8287376 bytes dated Nov 13) and rebooted the device, because `sys.zkapp.state` was not yet `running`. The supervisor set the property only at the 60 s healthy mark. The earlier finding "`zkdaemon` does nothing" therefore holds only after the boot phase. Consequence R23: the supervisor sets `sys.zkapp.state running` immediately at its start, before it starts Pixelix, and again at the healthy mark (harmless).

### init restart of zkswe

```sh
adb shell setprop ctl.start zkswe
adb shell kill -9 <pid of /bin/zkgui>    # three times in a row
```

Result (2026-12-20): init restarts `zkswe` at once. After each `kill -9` the next poll 2 s later already showed a new `/bin/zkgui` pid (2578 -> 3715 -> 3793 -> 3879), `init.svc.zkswe` `running` all the time (never `restarting` in a 2 s poll), and no back-off between the three kills 12 s apart. `sys.zkapp.state` stayed `running`. Consequence: a Pixelix start must stop the service with `setprop ctl.stop zkswe` (a plain kill is undone within 2 s).

### Flash layout and USB gadget

```sh
adb shell 'cat /proc/mtd; ls -l /dev/mtd* /dev/block/mtdblock3; cat /sys/class/mtd/mtd3/erasesize; cat /sys/class/udc/soc:Sstar-udc/soft_connect; df /tmp /data'
```

Result (2026-12-20):

```text
dev:    size   erasesize  name
mtd0: 00050000 00010000 "BOOT0"
mtd1: 001f0000 00010000 "KERNEL"
mtd2: 00450000 00010000 "rootfs"
mtd3: 00800000 00010000 "res"
mtd4: 000b0000 00010000 "config"
mtd5: 00040000 00010000 "MISC"
mtd6: 00800000 00010000 "data"
mtd7: 00880000 00010000 "UDISK"
brw-------  1 0 0  31, 3 /dev/block/mtdblock3
crw-------  1 0 0  90, 0..15 /dev/mtd/mtd0 mtd0ro ... mtd7 mtd7ro   (only mtdblock3 exists as block device)
/sys/class/mtd/mtd3/erasesize: 65536
/sys/class/udc: soc:Sstar-udc
/sys/class/udc/soc:Sstar-udc/soft_connect: Permission denied
Filesystem           1024-blocks Used Available Use% Mounted on
tmpfs                    16504   1176  15328   7% /tmp
mtd:data                  8192    848   7344  10% /data
```

The erase size is 64 KiB on every partition (mtd3 `res` is 8 MiB = 128 erase blocks). `/dev/mtd/` holds the character devices (`mtdN`, `mtdNro`); the paths `/dev/mtd*` expand to the directory only. `soft_connect` of the UDC cannot be read, even as root (Permission denied), so the USB gadget cannot be toggled through it. `/tmp` is a tmpfs of 16504 KiB (15328 KiB free); the stock app writes no `/tmp/EasyUI.cfg` when it is running.

### Supervisor without autostart

`supervisor` and `program` pushed to `/data/pixelix/bin`, `res` untouched, stock app stopped, supervisor started over adb in the foreground:

```sh
adb shell setprop ctl.stop zkswe
adb shell "cd /data/pixelix && ./bin/supervisor"
```

Result (2026-12-20): Pixelix started 4 ms after the supervisor (supervisor RSS 512 KiB, binary 161244 bytes). The unconditional USB reconnect 5 s after the start (superseded by ruling R13: the supervisor now reconnects only if the host lost USB, see "Bootstrap library dry run") worked (`USB reconnected.`): writing to `soft_connect` is possible, only reading it is denied. It ends the running adb session; the supervisor ignores `SIGHUP` and Pixelix runs in its own session, so both kept running and adb was back at once.

```text
[ 49718.930] Started /data/pixelix/bin/program (pid 3996).
[ 49724.064] USB reconnected.
[ 49733.575] Process 3996 exited with 0.                    <- web restart (REST /restart)
[ 49733.576] Started /data/pixelix/bin/program (pid 4025).  <- web interface answers again about 10 s later
[ 49750.495] Process 4025 terminated by signal 9.           <- kill -9
[ 49750.495] Restart in 1000 ms.
[ 49751.497] Started /data/pixelix/bin/program (pid 4051).
[ 49811.562] Pixelix is healthy.                           <- 60 s: state/boot-attempts = "0\n"
[ 49811.727] Property sys.zkapp.state set to running.
```

Rollback: a copy of `supervisor` (a valid ARM ELF, which exits with 2 when it is started with the Pixelix arguments) was staged as `/tmp/pixelix/update/program`, then a restart was requested over the web interface. The supervisor installed it (`program` -> `program.prev`, `state/update-pending`), and after three failed starts (back-off 1 s, 2 s) it rolled back; `program.failed` existed, `program.prev` and `update-pending` were gone, Pixelix ran again.

```text
[ 49820.937] Process 4051 exited with 0.
[ 49820.937] Firmware update /tmp/pixelix/update/program found.
[ 49821.094] Firmware update installed.
[ 49821.095] Update pending: yes, previous program: yes.
[ 49821.197] Process 380 exited with 2.
[ 49822.299] Process 385 exited with 2.
[ 49824.403] Process 394 exited with 2.
[ 49824.403] The update failed 3 times.
[ 49824.403] Roll back to program.prev.
[ 49824.406] Started /data/pixelix/bin/program (pid 395).
```

`kill -TERM <supervisor>`: Pixelix ended with signal 15 within 0.2 s, the supervisor exited (`Supervisor stopped.`).

MTD commands (read only, nothing was written to flash): `supervisor flash-read /dev/mtd/mtd3 /tmp/res.bin` read 8388608 bytes (size and erase size 65536 from `MEMGETINFO`), `flash-verify /tmp/res.bin /dev/mtd/mtd3` reported identical (exit 0), `flash-verify` against the smaller mtd4 was rejected (exit 1), `flash-read /dev/null` was rejected as no MTD device (exit 1). `apply-data` merged a test archive into a work directory in `/tmp`, removed a file which a second archive no longer listed, and rejected a truncated archive without changing anything (exit 1).

### Bootstrap library dry run

Dry run of `libpixelix-boot.so` without flashing: the library and the configurations in `/tmp`, `res` untouched. Built with `-DPIXELIX_BOOT_FALLBACK_CFG="/tmp/EasyUI-ulanzi.cfg"`, the trace variant also with `-DPIXELIX_BOOT_TRACE` (one line per step in `/tmp/pixelix-boot.trace`).

```sh
adb shell setprop ctl.stop zkswe
adb push libpixelix-boot.so /tmp/libpixelix-boot.so
adb shell cp /res/etc/EasyUI.cfg /tmp/EasyUI-ulanzi.cfg
adb push EasyUI.cfg /tmp/EasyUI.cfg          # stock content with "startupLibPath":"/tmp/libpixelix-boot.so"
adb shell 'echo 0 > /data/pixelix/state/boot-attempts; setprop ctl.start zkswe'
```

Result (2026-12-20), configuration lookup: after a cold boot `/tmp` is empty and the stock `zkgui` maps `/res/lib/libzkgui.so`, so it reads `/res/etc/EasyUI.cfg` if there is no `/tmp/EasyUI.cfg`. If `/tmp/EasyUI.cfg` exists, it takes precedence: `zkgui` loaded the library named there.

Result (2026-12-20), first attempt with a USB reconnect in the library constructor (disconnect, 100 ms, connect, as planned): USB was lost for good and the device was unreachable (USB and Wi-Fi) until a power cycle. The panel kept the last frame of the stock app, the counter stayed `0`, so the constructor never got past the reconnect. The same happened with the supervisor's unconditional reconnect 5 s after its start. Both times a PC with an adb session was connected. Findings of the controller afterwards: `/sys/class/udc/soc:Sstar-udc/current_speed` reads `UNKNOWN` while the PC has lost USB and `high-speed` while it is connected; `state` stays `configured` in both cases. Restarting the stock app (`ctl.stop`/`ctl.start zkswe`) does not drop USB; the 2.5 s drop at power-on comes from somewhere else in the boot.

Consequence (ruling R13, deviates from the design "bootstrap reconnects USB"): the library does not touch USB at all and never blocks. The supervisor checks `current_speed` 5 s, 15 s and 30 s after its start and reconnects only if it reads `UNKNOWN`, in a detached child (own session, no inherited file descriptors) which it polls with `waitpid(WNOHANG)` and kills with `SIGKILL` after 2 s. The supervisor never waits on the sysfs write itself. If a reconnect child stays stuck in the sysfs write even after `SIGKILL`, the supervisor keeps polling it and skips the later checks (no second child is started).

Result (2026-12-20), library loaded with `LD_PRELOAD` into the glibc `/bin/ls` (stock app stopped): the constructor ran and exec'd the supervisor in place of `ls`. Trace: `constructor 2`, `read-attempts 0`, `supervisor-present 1`, `write-attempts 1`, `exec-supervisor 0`. Note: `LD_PRELOAD` is inherited, so the children of Pixelix (its `wpa_supplicant`) ran the constructor as well and were replaced; this test is only useful for the first process. The real start through `zkgui` has no `LD_PRELOAD`.

Result (2026-12-20), dry run through `zkgui` (trace variant first, then the normal one, USB adb connected all the time): `zkgui` loaded the library and the constructor replaced it by the supervisor in the same process. `ps` showed `supervisor` with no `zkgui` and `init.svc.zkswe` stayed `running` (no restart by init). The counter was `1` right after the start and `0` after the 60 s healthy mark. USB stayed connected (`current_speed` `high-speed`), the supervisor did nothing at the three USB checks, and Pixelix answered on `http://192.168.2.218/`.

```text
constructor 1 / read-attempts 0 / supervisor-present 1 / write-attempts 1 / exec-supervisor 0      (trace)
[   445.661] Supervisor started (pid 1569), work directory /data/pixelix.
[   445.662] Started /data/pixelix/bin/program (pid 1581).
[   450.668] USB check 1: host connected, nothing to do.
[   460.679] USB check 2: host connected, nothing to do.
[   475.695] USB check 3: host connected, nothing to do.
[   505.728] Pixelix is healthy.                                   <- boot-attempts "0"
[   505.742] Property sys.zkapp.state set to running.
```

Result (2026-12-20), Ulanzi fallback: with `boot-attempts` `3`, `setprop ctl.stop zkswe; setprop ctl.start zkswe` started the stock app. `/tmp/EasyUI.cfg` then pointed to `/res/lib/libzkgui.so` (copied from the fallback configuration), `zkgui` (pid stable for 10 s) mapped `/res/lib/libzkgui.so` and not the bootstrap library, and the counter stayed `3`. USB stayed connected.

If the copy of the fallback configuration fails, the library removes a partly written `/tmp/EasyUI.cfg` (otherwise `zkgui` would prefer the truncated one) and returns into `zkgui`, which then has the bootstrap library as startup library: no user interface until the configuration in `res` is fixed. It does not exec `zkgui` again, because that would loop.

Recovery notes (ruling R14): in the Ulanzi fallback the supervisor does not run. Without help nothing restores USB after a cold boot (the PC loses the device about 2.5 s after power-on, see "USB adb after boot"). Therefore the bootstrap library starts, if the supervisor is present, `supervisor usb-keeper` before it executes `zkgui`: a double fork with raw system calls (fork, the intermediate child forks the keeper and exits at once and is reaped with wait4, so no zombie stays with `zkgui`, which never waits for children); the keeper gets an own session (setsid) and the work directory `/`. A failed fork or execve does not stop the fallback. The keeper runs the USB checks of the supervisor (shared `UsbKeeper`/`UsbCheckSchedule`: 5/15/30 s, reconnect only on `UNKNOWN`) and exits after about 30 s; it does not set `sys.zkapp.state`, does not touch the boot counter or `/data` and logs to stderr only. Not yet verified on a device. Without the keeper (or if it does not help) the device is reached either over the stock app's Wi-Fi adb (`adb connect <device-ip>:5555`, then the `soft_connect` disconnect/connect from there brings USB back) or by catching the about 2.5 s USB window after power-on with a waiting adb command (e.g. `adb wait-for-device shell ...`).

Restored afterwards: zkswe stopped, `/tmp/EasyUI.cfg`, the libraries, `EasyUI-ulanzi.cfg`, the trace and `/tmp/pixelix` removed, `boot-attempts` `0`, zkswe started. The stock app runs with `libzkgui.so` and USB adb is present.

## Milestone 4 device findings

Spikes for the device jobs and the browser installer, run on 2026-12-21 over USB with the Milestone 3 installation of Pixelix on the device. Nothing was flashed.

### Background processes and the end of the adb shell

The adbd of the TC002 knows neither the shell protocol v2 nor `exec:`; every shell gets a pseudo terminal (`adb shell -T`: "device only supports allocating a pty"). There is no `setsid`, `nohup`, `sleep`, `grep` or `awk` on the device (`busybox` has no applets).

```sh
adb shell "sh -c '( ping -c 90 127.0.0.1 > /tmp/spike.log 2>&1; echo rc=\$? >> /tmp/spike.log ) &'"
```

Result (2026-12-21): the background subshell is killed when the adb shell ends. While the shell was kept open for 3 s the log got 3 ping lines; after its end `ping` was gone and the `rc=` line was never written. The cause is SIGHUP: with `trap '' HUP; ( ... ) &` or with `set -m; ( ... ) &` (own process group) the background part finished and wrote its marker after the shell had ended.

`supervisor job update /tmp/spike-job` (the double fork with `setsid` of the device jobs) returned at once, and the job kept running after the shell had ended (`job-status`: `state=running`, `step=wait-client`, `wait=package-pushed`). It also survived pulling the USB cable for about 10 s and plugging it in again: same pid, same status. The device has a battery and did not restart (uptime 75419 s).

### Delay with stock tools

`sh -c '( ping -c 5 127.0.0.1 > /dev/null; date +%s > /tmp/spike-delay ) &'`: the marker was written 4 s after the start.

### WebUSB on Windows

Spike page with `@yume-chan/adb` 2.6.4 and the transport of the installer, Chrome on Windows 11.

- Driver: Windows 11 had bound the TC002 ("Zkswe", `USB\VID_18D1&PID_D002`) by itself to the Microsoft driver `winusb.inf` (service `WINUSB`); the owner never installed a driver for it (no Zadig, no Google USB driver). WebUSB worked with it, so Zadig was not needed and not tested. Checked on one PC only.
- `ro.adb.secure` is empty: no authorization on the device. `ro.product.model` is `Zkswe_SSD21X_SPINOR`.
- With a running `adb` server the connect fails: "The device is already in used by another program" (the installer reports "busy"). After `adb kill-server` the connect took 1 to 3.4 s.
- Push 1 MiB: about 2.8 MB/s. Pull 8 MiB: about 2.4 MB/s, the SHA-256 in the browser was the same in two runs.
- **adbd restarts if a sync session is closed without `QUIT`.** `sync.dispose()` of the library only closes the socket. After a push, and even after a single `lstat`, the next request failed with "transferOut: A transfer error has occurred", and the adbd pid had changed (605 -> 1457, 1457 -> 1479). With `QUIT` (`51 55 49 54 00 00 00 00`) sent before closing, `lstat`, push and pull worked and the pid stayed. The adb command line client sends `QUIT` itself. Consequence: the installer sends `QUIT` before it closes a sync session.
- After the two adbd restarts and a pull of 8 MiB into `/tmp`, adbd refused every new shell ("Socket open failed"), also after a new connect, until a power cycle. It did not happen again after the power cycle (same pull, then a shell), and over the command line a shell started with 9 MiB in `/tmp` and 7 MB `MemAvailable`. Cause unknown; observed once.

### USB window after power-on

Ulanzi fallback (`boot-attempts` `3`, the Milestone 3 bootstrap library without the USB keeper). The spike page waited for the `connect` event of the allowed device, opened it and sent the rescue command.

```sh
trap '' HUP; ( ping -c 5 127.0.0.1 > /dev/null; echo disconnect > /sys/class/udc/soc:Sstar-udc/soft_connect; echo connect > /sys/class/udc/soc:Sstar-udc/soft_connect ) &
```

Result (2026-12-21): 5 of 5 attempts. The shell was accepted 66 to 75 ms after the `connect` event, the device dropped USB 1.4 s later (the drop of the stock boot) and was back on USB for good: `adb devices` listed it 23 to 32 s after the power-on, the stock app ran (`zkgui`), the counter stayed `3`, `current_speed` `high-speed`.

Controls: without the command the device stayed off USB after the power-on (not listed by Windows nor adb). The command without `trap '' HUP` (`sh -c '( ... ) &'`) also worked once: here the shell does not end before USB drops, so no SIGHUP arrives. The installer uses the variant with `trap '' HUP`, which also holds if the shell ends first.

Restored afterwards: `boot-attempts` `0`, reboot into Pixelix, `/tmp/spike-*` removed.

## Milestone 4 job acceptance (run on a device, 2026-12-21)

Tested with the PC script `scripts/tc002_install.py` (the browser path follows separately).

- [x] Jobs: `status`, `backup`, `install --dry-run`, `install` over an installed Pixelix, `update`.

  Result: `status` OK. `backup` done in 6 s (MemAvailable minimum 6944 KiB). `install --dry-run` 38 s (minimum during the build 6288 KiB). `install` over an installed Pixelix 53 s (minimum 6676 KiB). `update` 7 s. Found and fixed during the run: the res read required 16384 KiB MemAvailable (16152 available with the backup services stopped) and now needs res + 4096 KiB (12288); the push needed the sum of all parts (3510 KiB, 3464 free beside the new image) and now needs the largest step plus its reserve; every job raised the boot counter (each service restart counts as a boot attempt), so the job now writes the counter back before the services start (one less, the bootstrap counts the start). After the fix: update plus three backups in a row left the counter at 1.

- [x] USB pulled during `build-image` of an install.

  Result: the script reported that the device does not answer and the job keeps running. After the reconnect `status` showed the running job waiting for `package-pushed`; the restarted script pushed the package, the job installed and flashed, the device booted Pixelix. Found and fixed: the script reported "does not answer any more" after the flash, because the supervisor rebooted directly after the final status and the clients poll once per second. The supervisor now waits 3 s after the final status before the reboot; a reinstall afterwards ended with "Pixelix installed", exit code 0.

- [x] Ulanzi fallback: `boot-attempts` set to 3, power-cycled, then `install` from the fallback.

  Result: the Ulanzi app came up (`zkgui` and `supervisor usb-keeper` running, counter stays 3). The PC saw the device about 4 s after power-on, lost it shortly, and had it stable from about 12 s uptime (limit 35 s). `install` from the fallback: done; Pixelix runs, counter 0.

- [x] `restore` of the pristine backup, then `install` again.

  Result: `restore` done, Ulanzi app on the display, USB drops as usual with the stock app. USB came back with the rescue command sent from the PC in the power-on window (`adb wait-for-usb-device shell '<rescue command>'` while the clock is power-cycled, first attempt; free memory with the stock app 17680 KiB, above the 16384 KiB of the restore). `install` again: done, it recognized the existing backup.

- [x] Power loss during "Flashing res" (install, the backup was pulled before).

  Result: the owner switched the clock off hard as soon as "Flashing res" was shown. After power-on the display showed "Ulanzi" only for about a minute, USB was visible for about 1 s about 13 s after power-on; then the Ulanzi app ran (`zkdaemon` reflashed `res` from `/mnt/storage/update.img`). After the PC rescue: `res` stock, `/data/pixelix` intact (settings, state; the temporary `install/new.bin` was left, 3412 KiB free). A backup of this `res` is pristine but differs from the owner's original backup (SHA-256 `cf6ea73e…` instead of `85ec2e10…`): it is the reflash image inside the clock, not the owner's app. `install` again: done, Pixelix runs, counter 0, 6552 KiB free (the leftover image was removed). The script reported after the power cut that the device does not answer and the job keeps running (the job cannot report a power loss).

## Milestone 4 browser acceptance (run on a device, 2026-12-21)

Tested with Chrome on Windows 11. The installer page was built locally with a locally built TC002 package (`npm run build`, `scripts/package_tc002_release.py`, `scripts/prepare_usb_installer.py assemble`) and served from `http://127.0.0.1`.

- [x] Connect: WebUSB connect without a driver installation; the page showed the device (MAC `cc:c4:b2:44:26:41`).
- [x] Backup: the first run failed because the download offer sat in the job card below the visible part of the page. The owner did not see it, the job waited 10 minutes for the acknowledge and stopped without writing anything. Fixed: the page scrolls to the job card when a job starts and to the download button (focused) when the backup is offered. Afterwards: backup read, downloaded and done in 10 s.
- [x] Install: done (backup downloaded, Pixelix installed, the device rebooted).
- [x] Tab closed during `build-image`: a new tab connected, reported the running install job, continued it and ended with "Pixelix installed".
- [x] Restore with a backup taken while Pixelix was installed: refused by the device (not the original Ulanzi firmware), nothing written. Restore with the original backup: done in 16 s, the Ulanzi app came up and USB dropped.
- [x] Rescue: "Start rescue", the owner power-cycled the clock; the page sent the command in the USB window and the TC002 stayed connected over USB.
- [x] Install from the original firmware again: the offered backup was recognized as the original (same SHA-256 as the first backup), Pixelix installed.
- [x] The Ulanzi fallback was checked with the PC script (job acceptance above); connecting to it is the same as a normal connect.
