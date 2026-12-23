# PIXELIX <!-- omit in toc -->

![PIXELIX](../images/LogoBlack.png)

[![License](https://img.shields.io/badge/license-MIT-blue.svg)](http://choosealicense.com/licenses/mit/)

## Update The Software <!-- omit in toc -->

- [Purpose](#purpose)
- [Native application](#native-application)
- [Recommendations](#recommendations)
  - [Non-Developer](#non-developer)
  - [Developer](#developer)
- [Update possibilities](#update-possibilities)
  - [Use the web USB installer (Chromium based browser)](#use-the-web-usb-installer-chromium-based-browser)
  - [Use Espressif Flash Download Tool (Windows only)](#use-espressif-flash-download-tool-windows-only)
  - [Use esptool](#use-esptool)
    - [Debian Linux](#debian-linux)
    - [Windows](#windows)
    - [Common after python and esptool are installed](#common-after-python-and-esptool-are-installed)
  - [Use VSCode and PlatformIO](#use-vscode-and-platformio)
  - [Use the browser (PIXELIX Updater)](#use-the-browser-pixelix-updater)
  - [Ulanzi TC002 (web update and rollback)](#ulanzi-tc002-web-update-and-rollback)
- [Flash Layout Information](#flash-layout-information)
  - [esp32 / esp32-s2](#esp32--esp32-s2)
  - [esp32-s3](#esp32-s3)
  - [Filesystem](#filesystem)
- [Issues, Ideas And Bugs](#issues-ideas-and-bugs)
- [License](#license)
- [Contribution](#contribution)

## Purpose

The software can be uploaded/updated to the development board in several different ways. Not all of them can be used in any case. Which one fits you depends on two questions:

1. Do you use the **prebuilt binaries of a release** or did you **build the software yourself**? See the [installation chapter](../../README.md#installation) to find out which one applies to you.
2. Is PIXELIX **already running** on the board with an accessible web interface, or is this the **first installation**?

Note, that the web USB installer always installs the prebuilt binaries of the latest release. All other ways work with the release binaries as well as with binaries you built yourself.

Take a look to the recommendations which variant might be the best for you.

## Native application

The [releases](https://github.com/BlueAndi/Pixelix/releases) provide native
archives for running PIXELIX without a development board:

- Linux x86-64: `Pixelix-<version>-native-linux-x86_64.tar.gz`
- Windows x86-64: `Pixelix-<version>-native-windows-x86_64.zip`

Extract the appropriate archive to a writable directory and run
`pixelix/start.sh` on Linux or `pixelix\start.cmd` on Windows. The launchers
work from any current directory. The web interface is available at
http://localhost:8080.

The bundled `data` directory contains the generated web interface and initial
configuration files. Settings and other runtime files are stored in the
extracted `pixelix` directory, so back up this directory before replacing it
with a newer release.

The archives include SDL3 and non-system runtime libraries. Linux requires a
compatible x86-64 system with standard graphical, audio, and C runtime
libraries; the archive is built on Ubuntu 24.04. Windows requires 64-bit
Windows with the Universal C Runtime. Other CPU architectures and macOS are
not provided.

The native application serves plain HTTP by default. To serve the web
interface over HTTPS, build it yourself and uncomment the lines
`-D CONFIG_WEB_HTTPS=1` and `-D CONFIG_WEBSERVER_HTTPS_PORT=8443U` in the
section `[board:native_common]` of `config/board.ini`. The web interface is then
available at https://localhost:8443 and http://localhost:8080 redirects to it.
At the first start a self-signed certificate is generated and stored in
`data/tls/` (below the working directory of the application, for a build from
source `.pio/build/<environment>/fs/data/tls/`); the browser warns about it once.
The REST API does not give access to this folder, delete it in the filesystem of
the host to get a new certificate.

For development boards, the release asset
`Pixelix-<version>-usb-flash-packages.zip` contains the firmware images. They
are also available through the web USB installer described below.

## Recommendations

The recommended way to install the software depends on your experience and the available tools. The following table can help you choose the right method.

### Non-Developer

| Use Case                                                                             | Recommended To Use                                                                                |
| ------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------- |
| Brand new development board, with only the preinstalled software on it.              | Web USB installer<br>Alternatively **Windows:** Espressif Flash Download Tool, **Linux:** esptool |
| A development board already used by you.                                             | Web USB installer<br>Alternatively **Windows:** Espressif Flash Download Tool, **Linux:** esptool |
| Pixelix is already running on the development board, and its web interface is accessible. | Browser                                                                                           |

### Developer

| Use Case                                                                                    | Recommended To Use                                                                                |
| ------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------- |
| Development board, not running Pixelix and you don't like to install VSCode and PlatformIO. | Web USB installer<br>Alternatively **Windows:** Espressif Flash Download Tool, **Linux:** esptool |
| Development board, not running Pixelix and you like to go the developers way.               | VSCode and PlatformIO                                                                             |
| You like to develop a plugin or change code for a pull request.                             | VSCode and PlatformIO                                                                             |
| Pixelix is already running on the development board.                                        | Browser                                                                                           |

## Update possibilities

### Use the web USB installer (Chromium based browser)

Preconditions:

- A Chromium based desktop browser, like Chrome, Edge, Opera or Brave. The installer uses the Web Serial API, which is not available in Firefox, Safari or on mobile devices.
- A data capable USB cable.

Steps:

1. Open the [PIXELIX USB installer](https://blueandi.github.io/Pixelix/).
2. Choose the build environment which matches your development board and display configuration, e.g. ```esp32doit-devkit-v1-LED-32x8```.
3. Connect the development board with the PC and select its serial device in the browser dialog.
4. Click on _Erase and install_. The complete flash is erased, which includes all settings of a previous installation. Bootloader, partition table, factory image, firmware and filesystem are written in one step, therefore no separate filesystem update is necessary.
    - Enable _Keep settings_ to update an already installed Pixelix without losing its configuration. The flash erase is skipped, therefore the NVS partition and its device settings survive: WiFi credentials, hostname, web login, brightness, timezone and so on. The slot configuration, MQTT, sensor calibration, timers and the plugin configuration are stored in the filesystem, which is written in any case and therefore reset. Don't use it for the first installation on a board, where leftovers of a foreign software may remain in the flash.
5. Keep the USB cable connected and optionally configure the WiFi credentials on the same page.

If the board does not enter the download mode automatically, follow the BOOT/RESET sequence shown on the page.

### Use Espressif Flash Download Tool (Windows only)

1. Download binaries from the [latest release](https://github.com/BlueAndi/Pixelix/releases).
2. Unzip to a local folder.
3. Download the [Espressif Flash Download Tool](https://www.espressif.com/en/support/download/other-tools).
4. Unzip to a local folder.
5. Connect your development board with the PC.
6. Start the Espressif Flash Download Tool with the executable ```flash_download_tool_<version>.exe```.
7. Choose _ChipType_ based on your development board.
8. Choose _WorkMode_ "Develop".
9. Choose _LoadMode_ "UART".
10. Click on OK.
11. Select binaries in the order and with the addresses of the [flash layout table](#flash-layout-information).
12. Choose _SPI SPEED_: 40 MHz.
13. Choose _SPI MODE_:
    - esp32: DIO
    - esp32-s3: QIO
14. Choose the _COM_ port, e.g. COM4. The port depends on how the connected development board's virtual COM port was assigned.
15. Start flashing by clicking on _START_ in the DownloadPanel 1.
16. The state will change from _IDLE_ to _SYNC_.
17. Keep _BOOT_ button on the development board pressed, until the state changes to _DOWNLOAD_.
18. Now wait until state changes to _FINISH_.
19. Its complete, close the tool.

### Use esptool

#### Debian Linux

1. Update system packages: ```sudo apt-get update```
2. Install python toolchain: ```sudo apt-get install python3-pip```
3. Verify successful installation: ```pip3 --version```
4. Install esptool: ```sudo pip3 install esptool```

#### Windows

1. Download and install latest [Python](https://www.python.org/) version.
2. During the installation ensure that Python will be set on the path.
3. Install esptool: ```pip install esptool```

#### Common after python and esptool are installed

1. Verify successful esptool installation: ```esptool --version```
2. Erase flash: ```esptool -c <chip-type> -p <port> erase_flash```
    - Note: Replace &lt;chip-type&gt; with the chip type of your development board, e.g. esp32. Replace &lt;port&gt; with the serial port the development board is connected too, e.g. ```COM4``` on Windows or ```/dev/ttyUSB0``` on Linux.
3. After the "Connecting" message appears, keep _BOOT_ button on the development board pressed until procedure starts.
4. Write binaries to flash and choose the addresses from the [flash layout table](#flash-layout-information): ```esptool -p <port> write_flash --flash_mode <spi-mode> --flash_size <flash-size> <bootloader-address> bootloader.bin <partitions-address> partitions.bin <firmware-address> firmware.bin <littlefs-address> littlefs.bin```
    - Replace &lt;port&gt; with the serial port the development board is connected too, e.g. ```COM4``` on Windows or ```/dev/ttyUSB0``` on Linux.
    - Use _DIO_ for &lt;spi-mode&gt; in case of esp32, except esp32-s3 use _QIO_.

### Use VSCode and PlatformIO

Preconditions:

- The [toolchain](./TOOLCHAIN-INSTALLATION.md) is installed.

If your board is not available out of the box, have a look for the [supported boards by platformio](https://docs.platformio.org/en/latest/platforms/espressif32.html#boards). Copy a board configuration block in the ```platformio.ini``` and overwrite the board configuration (```board = ...```) by using the right board id from [supported boards by platformio](https://docs.platformio.org/en/latest/platforms/espressif32.html#boards).

The update consists of two parts and both of them have to be written to the target:

- The software.
- The filesystem.

Steps:

1. Load workspace in VSCode.
2. Change to PlatformIO toolbar (click on the head of the ant in the left column).
3. Software:
   1. _Project Tasks -> env:```<choose-your-board>``` -> General -> Build_
   2. _Project Tasks -> env:```<choose-your-board>``` -> General -> Upload_
4. Filesystem:
   1. _Project Tasks -> env:```<choose-your-board>``` -> Platform -> Build Filesystem Image_
   2. _Project Tasks -> env:```<choose-your-board>``` -> Platform -> Upload Filesystem Image_

Example:

![VSCodeUpdate](../images/VSCodeUpdate.png)

Note: Sometimes it happens that the _Platform_ sub-menu in the PlatformIO Project Tasks is missing. In this case restart VSCode and it should appear.

### Use the browser (PIXELIX Updater)

Preconditions:

- PIXELIX runs already on the target and its web interface is accessible.

This way updates the software and the filesystem over WiFi. It can not change the display configuration, because width, height and panel topology are compiled into the firmware.

Steps:

1. Provide the binaries, either by downloading them from the [latest release](https://github.com/BlueAndi/Pixelix/releases) and unzipping them to a local folder, or by building them yourself:
   1. Build the software via _Project Tasks -> env:```<choose-your-board>``` -> General -> Build_.
   2. Build the filesystem via _Project Tasks -> env:```<choose-your-board>``` -> Platform -> Build Filesystem Image_.
   3. Now in the ```.pio/build/<choose-your-board>``` folder there are two important files:
      1. The software for the device: ```firmware.bin```
      2. The prebuilt filesystem for the device: ```littlefs.bin``` (or ```spiffs.bin``` for Pixelix &lt; 6.x.x)
2. Open browser and enter the ip address of the device.
3. Open the "Update" submenu of the web interface.
4. Go to [PIXELIX Updater](https://github.com/BlueAndi/PixelixUpdater).
5. Select firmware binary (```firmware.bin```) or filesystem binary (```spiffs.bin```/```littlefs.bin```) and click on the respective upload button.

### Ulanzi TC002 (web update and rollback)

The TC002 runs Pixelix as a Linux program, there is no `firmware.bin` or `littlefs.bin`. The first installation is done in the browser with the [PIXELIX USB installer](https://blueandi.github.io/Pixelix/) (Chrome or Edge, adb over WebUSB; it backs up the Ulanzi app first), developers can use `scripts/tc002_install.py`; both are described in [Ulanzi TC002](../boards/ulanzi-tc002/README.md). After that the update works over WiFi from the "Update" submenu of the web interface, with the files `program` and `data.tar` from the release package `pixelix-<version>-ulanzi-tc002.zip` (or from `.pio/build/ulanzi-tc002-LED-52x16` of your own build):

1. Get the files: unpack the release package, or build the software yourself with `platformio run --environment ulanzi-tc002-LED-52x16`, which also creates `data.tar`, the content of the data folder.
2. Open the "Update" submenu of the web interface.
3. Upload `program` as firmware. Pixelix restarts and the supervisor installs it. The old program is kept as `program.prev`; if the new one fails 3 times at start, the supervisor rolls back to it and keeps the bad one as `program.failed`.
4. Upload `data.tar` as filesystem. It is merged into the data folder: new and changed files are replaced, removed files are deleted, plugin slots and runtime files are kept.

The supervisor and the bootstrap library are not part of the web update, install again with the USB installer (or `python scripts/tc002_install.py update` or `install`) for them. To go back to the Ulanzi app, restore your backup with the USB installer.

## Flash Layout Information

### esp32 / esp32-s2

| Binary                             | Address (hex)        |
| ---------------------------------- | -------------------- |
| bootloader.bin                     | 0x1000               |
| partitions.bin                     | 0x8000               |
| ```<BOARD-ENV-NAME>```-factory.bin | 0x10000 (factory)    |
| firmware.bin                       | 0xE0000 (ota_0)      |
| littlefs.bin                       | see filesystem table |

### esp32-s3

| Binary                             | Address (hex)        |
| ---------------------------------- | -------------------- |
| bootloader.bin                     | 0x0000               |
| partitions.bin                     | 0x8000               |
| ```<BOARD-ENV-NAME>```-factory.bin | 0x10000 (factory)    |
| firmware.bin                       | 0xE0000 (ota_0)      |
| littlefs.bin                       | see filesystem table |

### Filesystem

| Development Board         | Flash size in MByte | Address (hex) of littlefs.bin | Partition table |
| ------------------------- | ------------------- | ----------------------------- | --------------- |
| adafruit_feather_esp32_v2 | 8                   | 0x5F0000                      | 8MB.csv         |
| adafruit_matrixportal_s3  | 8                   | 0x5F0000                      | 8MB.csv         |
| az-delivery-devkit-v4     | 4                   | 0x290000                      | 4MB.csv         |
| esp32doit-devkit-v1       | 4                   | 0x290000                      | 4MB.csv         |
| esp32-s3-devkitc-1-n16r8v | 16                  | 0xc90000                      | 16MB.csv        |
| esp32-nodemcu             | 4                   | 0x290000                      | 4MB.csv         |
| lilygo-ttgo-t-display     | 8                   | 0x5F0000                      | 8MB.csv         |
| lilygo-t-display-s3       | 16                  | 0xc90000                      | 16MB.csv        |
| m5stack_core              | 16                  | 0xc90000                      | 16MB.csv        |
| ulanzi-tc001              | 4                   | 0x290000                      | 4MB.csv         |
| wemos_lolin_s2_mini       | 4                   | 0x290000                      | 4MB.csv         |

## Issues, Ideas And Bugs

If you have ideas or found a bug, create an [issue](https://github.com/BlueAndi/Pixelix/issues). If you want to fix it yourself, clone the repository and open a pull request.

## License

The whole source code is published under the [MIT license](http://choosealicense.com/licenses/mit/).
Consider the different licenses of the used third party libraries too!

## Contribution

Unless you explicitly state otherwise, any contribution intentionally submitted for inclusion in the work by you, shall be licensed as above, without any
additional terms or conditions.
