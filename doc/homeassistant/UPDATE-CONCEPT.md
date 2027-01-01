# PIXELIX <!-- omit in toc -->

![PIXELIX](../images/LogoBlack.png)

## Concept: Firmware Update From Home Assistant <!-- omit in toc -->

**Status:** ESP32 implemented in integration 0.4.0, Ulanzi TC002 in 0.5.0.

- [Goal](#goal)
- [Constraints](#constraints)
  - [Single App Partition And PixelixUpdater](#single-app-partition-and-pixelixupdater)
  - [Filesystem Update Erases The Configuration](#filesystem-update-erases-the-configuration)
- [Approaches](#approaches)
- [Building Blocks Which Already Exist](#building-blocks-which-already-exist)
- [Update Flow](#update-flow)
- [Error Handling](#error-handling)
- [User Experience In Home Assistant](#user-experience-in-home-assistant)
  - [Update Entity](#update-entity)
  - [Automatic Installation](#automatic-installation)
- [Ulanzi TC002](#ulanzi-tc002)
- [Required Changes](#required-changes)
- [Open Points](#open-points)
- [Out Of Scope](#out-of-scope)

## Goal

Home Assistant users expect firmware updates of their devices under **Settings → Updates**, with release notes and an *Install* button, and optionally installed automatically by an automation. Today a Pixelix update is a manual procedure in the web interface: back up the configuration, switch to the PixelixUpdater, upload the firmware and the filesystem image, switch back and restore the configuration.

This concept describes how the [Pixelix custom integration](./integration/README.md) provides a Home Assistant `update` entity, which performs exactly this procedure without user interaction.

## Constraints

### Single App Partition And PixelixUpdater

Pixelix uses one application partition and a small factory partition with the [PixelixUpdater](https://github.com/BlueAndi/PixelixUpdater) instead of the two OTA partitions defined by Espressif. Consequences:

- **Pixelix can not update itself.** It runs from the only application partition and the filesystem has no room for an image.
- **The PixelixUpdater can not download images.** The factory partition of the 4 MB layout is 832 KB (`0xD0000`), the updater images are 750–793 KB already. A HTTPS client with a certificate bundle and support for the GitHub redirects does not fit into the remainder.
- **The PixelixUpdater is passive.** It only accepts uploads via its REST API. It reads the WiFi credentials and the web login from the same settings as Pixelix.

Therefore a third party has to download the images and push them to the updater. Home Assistant is that party.

### Filesystem Update Erases The Configuration

The firmware checks at startup whether the version of the filesystem (`/version.json`) matches its own version. Therefore the firmware and the filesystem are always updated together. Writing the filesystem image through the PixelixUpdater replaces the whole filesystem including `/configuration`, where the slot, plugin and service configurations and uploaded files such as icons are stored. The configuration must be backed up before and restored afterwards, as the *Backup* and *Restore* tabs of the web interface do it manually.

## Approaches

| Approach | Install possible | Verdict |
| - | - | - |
| PixelixUpdater downloads the images itself | No, does not fit into the factory partition | Rejected |
| Pixelix downloads the images and stores them temporarily | No, no second app partition and not enough filesystem space | Rejected |
| MQTT discovery `update` entity, Pixelix reports the available version | No, nobody transfers the images to the updater | Could only notify, not install |
| **Pixelix integration orchestrates the whole update** | **Yes** | **Chosen** |

The integration already has everything it needs: HTTP client (aiohttp), the web login of the device and device discovery by mDNS.

## Building Blocks Which Already Exist

| Building block | Source |
| - | - |
| Installed version (`swVersion`), build target (`hwVersion`), hostname (`name`), MAC address | REST `GET /rest/api/v1/device` |
| Catalog of all releases including the pre-release flag | GitHub Pages `releases.json`, see [prepare_usb_installer.py](../../scripts/prepare_usb_installer.py) |
| Images per release and target with SHA-256 | GitHub Pages `firmware/<tag>/manifest.json`, `firmware/<tag>/<environment>/firmware.bin` and `littlefs.bin` (`spiffs.bin` for SPIFFS targets) |
| Backup and restore of the configuration | REST `/rest/api/v1/fs` and `/rest/api/v1/fs/file` |
| Switch to the updater | REST `POST /rest/api/v1/partitionChange` |
| Identify the updater, check partition size, upload, switch back | PixelixUpdater `GET /hostname`, `GET /partitionSize`, `POST /upload.html`, `GET /activateAppPartition` |

## Update Flow

![Update sequence](./svg/ha_update_sequence.svg)

[PlantUML source](./uml/ha_update_sequence.wsd)

1. **Check.** Periodically (e.g. every 6 hours, one request for all devices) the integration reads `releases.json`. The latest version of the selected channel (stable or including pre-releases) becomes `latest_version`, `swVersion` becomes `installed_version`.
2. **Prepare.** On *Install* the integration reads the manifest of the selected release and looks up the target from `hwVersion`. It downloads `firmware.bin` and `littlefs.bin` and verifies their SHA-256. Until here the device is unchanged.
3. **Back up.** All files in `/configuration` are downloaded and persisted in the Home Assistant storage, so that a restart of Home Assistant during the update does not lose them.
4. **Switch to the updater.** The host of the device is resolved to its IPv4 address first, because the PixelixUpdater does not announce itself by mDNS. Then `POST /partitionChange`, the device restarts into the factory partition. The updater always serves plain HTTP on port 80, even if Pixelix uses HTTPS.
5. **Identify the updater.** `GET /hostname` is polled until it answers (timeout about 90 s). The updater appends `-` and the last 8 characters of the chip id to the configured host name, therefore the hostname must end with `-` plus the last 8 characters of the device id (`device.id`), which Pixelix reported before. Otherwise the update aborts. This prevents flashing a different device if the IP address was assigned anew.
6. **Flash.** `GET /partitionSize` checks whether the image fits, then `POST /upload.html` with the firmware, then the same for the filesystem. The progress is derived from the transferred bytes.
7. **Switch back.** `GET /activateAppPartition`. The updater checks whether the new filesystem is mountable before it restarts.
8. **Verify.** `GET /device` is polled until it answers and `swVersion` is compared to the target version.
9. **Restore.** `/configuration/*.json` is deleted, all backed-up files are written and the device is restarted to apply them.

## Error Handling

The stored backup is the record of an update in progress. Besides the configuration files it holds the device id, the IPv4 address, the target, the release and the marker `flash_started`, which is saved right before `partitionChange` is sent.

| Fails in step | State of the device | Reaction |
| - | - | - |
| 1–3 | Unchanged, Pixelix running | Installation fails. A backup taken by this attempt is removed, the device still has its configuration. |
| 4 | Pixelix refused the switch | The marker is reset, the backup of this attempt is removed. |
| 4–5 | Updater of this device, another device or nothing answers | The fixable repair issue *update interrupted* is created. Nothing is uploaded to an updater whose hostname does not match. |
| 5, updater older than v2.0.0 | Legacy updater without `/hostname` | The device is sent back with `GET /change-partition`, the request of updaters before v2.0.0, nothing is flashed. Such an updater can not be identified, the request only makes a device in its updater boot its application. If the updater refuses, the error names its web interface. The issue *updater unsupported* is created and no update is offered until the firmware version changes (PixelixUpdater v2.0.0 or newer has to be flashed via USB). The same applies if the repair of an interrupted update finds it: the backup is obsolete, because such an updater never got an image, and the issue *update interrupted* is removed. |
| 6 | Updater running, app partition possibly incomplete | `activateAppPartition` is **not** called. Issue *update interrupted*. |
| 7–8 | New firmware not up within the timeout | Issue *update interrupted*. Recovery from a firmware which never starts depends on [open point 1](#open-points). |
| 9 | New firmware running with default configuration | Issue *update interrupted*. |

The repair flow of *update interrupted* runs the installation again with the release, target and device id stored in the backup. Depending on what answers it resumes in the updater, only restores the configuration, or switches and flashes again. The issue is also created at setup if such a backup exists, so an interrupted update survives a restart of Home Assistant. While it exists, no new installation is started. The backup is kept until the restore succeeded.

## User Experience In Home Assistant

### Update Entity

The integration adds an `update` entity per device with the features `INSTALL` and `PROGRESS` (the release notes are reachable through `release_url`):

- `installed_version`: `swVersion` of the device
- `latest_version`: from `releases.json`, channel selectable in the integration options (*stable* or *including pre-releases*)
- `release_url`: the GitHub release
- `in_progress` and `update_percentage` during the installation

While the device runs the PixelixUpdater, MQTT entities of the same device are unavailable. This is expected.

### Automatic Installation

By default nothing is installed automatically. Users who want it use an automation, e.g. "when `update.pixelix_*` changes to `on`, call `update.install` at 03:00". A blueprint for this fits into the [existing blueprints](./blueprint/), which are published on GitHub Pages. A built-in option *Install automatically* can follow later.

## Ulanzi TC002

The Ulanzi TC002 runs Pixelix as a Linux program. It has no PixelixUpdater: Pixelix receives the update itself and its supervisor applies it at the next start. Therefore the integration updates it directly, as a second strategy beside the ESP32 flow.

| Aspect | ESP32 | Ulanzi TC002 |
| - | - | - |
| Catalog target | `environment`, equal to `hwVersion` | `kind` `tc002-adb`, `board` `ulanzi-tc002`; `hwVersion` is `board` or starts with `board` plus `-` (e.g. `ulanzi-tc002-LED-52x16`) |
| Images | `firmware.bin`, `littlefs.bin`/`spiffs.bin` in `images` | `program` and `data.tar` in `files` with `size` and SHA-256 (the other files of the package are for the USB installer) |
| Upload | PixelixUpdater `POST /upload.html` | Pixelix `POST /rest/api/v1/update/filesystem` and `/update/firmware`, one file in the form field `file`, over the URL of the entry (HTTPS) |
| Configuration | Erased by the filesystem image, backed up and restored | Kept: `data.tar` is merged, plugin configurations, uploaded files and `/tls/` stay |
| Rollback | None (see [open point 1](#open-points)) | The supervisor returns to the previous program after 3 failed starts |

Flow:

1. **Prepare.** Download `program` and `data.tar`, check size and SHA-256. Until here the device is unchanged.
2. **Filesystem.** Read `/version.json` over `/rest/api/v1/fs/file`. If its version differs from the release, upload `data.tar`. The device restarts and the supervisor merges the archive. Poll `/version.json` until it reports the release version (timeout as for the ESP32 verify). A firmware with another filesystem version only shows a warning, so the old program runs with the new filesystem meanwhile.
3. **Firmware.** Upload `program`. The device restarts and the supervisor installs it. Poll `/device` until `swVersion` is the release version and the device id is unchanged.

The filesystem goes first, because the firmware version is what Home Assistant shows as installed. If the firmware step fails, or the supervisor rolls a crashing program back, the device reports the old version and the update is offered again; the retry skips the filesystem, which already has the release version. Nothing is backed up and no repair issue is created, a failure is reported by the installation only. The device refuses a second upload while one is in progress (*Another update is in progress.*); the integration reports it as failure, it does not retry.

## Required Changes

| Repository | Change |
| - | - |
| Pixelix integration | New platform `update.py`, updater client in `api.py`, catalog coordinator, translations, tests for every step including the error paths |
| PixelixUpdater | Optional: `GET /info` with updater version and board (`PIO_ENV`), so that the integration can verify the board before uploading |
| Pixelix firmware | Optional: show *Update…* on the display before the partition change, because the updater has no display driver |
| Documentation | [HOMEASSISTANT.md](../HOMEASSISTANT.md): the section *What It Does Not Provide* and the comparison table |
| GitHub Pages | `releases.json` and the manifests become a public interface. Keep the `schema` field stable and increase it on incompatible changes. |

## Open Points

1. **Rollback.** With a single app partition there is no way back if the new firmware does not start, except USB. A bootloader which falls back to the factory partition (app rollback) would keep the device reachable in the updater. It is not verified whether the bootloader of the used platform supports it.
2. **Static IP address.** It is not verified whether the PixelixUpdater applies a static IP address configured in Pixelix. With DHCP the address normally stays the same, because the MAC address is the same.
3. **Configuration of an older version.** Restoring the configuration of an older version on a newer firmware has the same risk as a manual restore. For major version jumps the integration should warn before the installation.
4. **Duration and timeouts.** Upload times of firmware (up to 1.7 MB, the app partition of the 4 MB layout) and filesystem (1.4 MB image in the 4 MB layout) over WiFi need to be measured to choose the timeouts.

## Out Of Scope

- **Supervisor and bootstrap library of the Ulanzi TC002:** They come with the USB installer only; the web update does not replace them.
- **Native application:** Not updated by Home Assistant.
- **Updating the PixelixUpdater itself:** Not possible over the air.
