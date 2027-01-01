# Pixelix – Home Assistant custom integration

A Home Assistant integration which finds Pixelix devices in the network by mDNS and registers the action `pixelix.notify` to show notifications on them. When Home Assistant's MQTT integration is connected and the Pixelix device reports itself online, notifications are sent via MQTT. Otherwise, the integration uses the REST API, so devices without MQTT continue to work.

- Automatic discovery of Pixelix devices by mDNS
- Manual setup by host name or IP address
- Any number of Pixelix devices
- Notifications with text, duration, icon, RTTTL melody and volume
- Update of the web login without removing the device (reauthentication)
- Firmware update of the device from Home Assistant (`update` entity), see [Firmware update](#firmware-update)

For MQTT delivery, enable MQTT on the Pixelix device and connect it to the same broker used by Home Assistant. The integration monitors the device availability topic and publishes notifications to its MQTT command topic. If the device is offline or MQTT is unavailable, notifications use REST instead. MQTT does not provide a device-side acknowledgement, so only REST responses can confirm that a notification was accepted.

## Installation

The integration needs a Pixelix firmware **v11.0.0 or newer**, because it identifies a device by the REST `GET /rest/api/v1/device` response, which older firmware does not provide (see [Device identity](#device-identity)).

1. Copy the folder `custom_components/pixelix` (the inner one, containing `manifest.json`) to `<HA configuration directory>/custom_components/pixelix` (create the directory if necessary). The `<HA configuration directory>` is the one which contains `configuration.yaml`.
2. Restart Home Assistant.
3. Add the devices, see below.

A configuration in `configuration.yaml` is not required. A `pixelix:` section of an earlier version has to be removed.

### Automatic discovery

Pixelix devices announce themselves by mDNS (`_pixelix._tcp`). Home Assistant shows them as discovered devices under **Settings → Devices & services**. Select *Add* and enter the web login of the device, which is set in the settings of the device. The default is `luke` / `skywalker`.

### Manual configuration

If a device is not found, e.g. because mDNS is not forwarded to Home Assistant, add it manually: **Settings → Devices & services → Add integration → Pixelix**. Enter the host name or IP address, the port (default 80) and the web login. An IP address is more reliable than a host name. A pasted address of the web interface such as `http://192.168.1.10:80/` is accepted too: the path is removed, the scheme selects HTTP or HTTPS (see [HTTPS](#https)) and a port which is part of it replaces the port field.

### HTTPS

A device which serves its web interface over HTTPS (the Ulanzi TC002) is reached over HTTPS:

- Enter the address with the scheme, e.g. `https://192.168.1.10`. The scheme selects HTTPS and the port becomes 443, unless the address contains a port or the port field was changed.
- A host with port 443 implies HTTPS too, e.g. `192.168.1.10:443` or the port field set to 443.
- A discovered device which announces port 443 by mDNS is added with HTTPS.
- **Verify SSL certificate** (default off): the device uses a self-signed certificate, which Home Assistant can not verify. Keep the option off, unless you installed a certificate on the device which Home Assistant trusts. The connection is encrypted in both cases, only the identity of the device is not checked without it.

#### Update of a device to a firmware with HTTPS

An entry which was added before the device served HTTPS still uses HTTP. After the firmware update the device answers HTTP only with a redirect to HTTPS and the web login is not sent along a redirect to another port, so REST requests fail: the device appears *not reachable* or Home Assistant asks for the web login again. Neither a reauthentication nor a rediscovery changes the scheme of the entry (a discovery of an already configured address is ignored). Add the device again manually with `https://<IP-ADDRESS>` and the web login: the integration recognises the existing entry by its device id, switches it to HTTPS and keeps it, no second device is created.

### Device identity

A device is identified by its unique device id (the ESP chip id) which it reports in the REST `/device` response (`device.id`). Manual setup and mDNS discovery therefore lead to the same device, and it is added only once. The IP address and host name are never used as the unique id.

The `/device` endpoint exists since firmware v11.0.0. An older firmware (e.g. v10.0.0) answers `404`, the integration reports *The device answered unexpectedly* and the device can not be added.

If the IP address of a device changes, it is not updated on its own: the mDNS discovery knows a device only by its host name, while the entry is identified by the chip id. Therefore a device which is discovered again at a new address appears as a **new discovery card**. Confirm it with the web login: the integration then reads the chip id, recognises the existing entry, updates its address and keeps it, no second device is created. A fixed IP address (DHCP reservation) avoids this.

The device and its entry are named by the host name which the device reports, e.g. `pixelix-FFFFFFFF`, not by the address which was entered. The MQTT discovery of the firmware names its device the same, so the merged device has one name, and the MQTT blueprints build their topics from the device name. An entry which an older version of the integration titled by its address gets the host name as soon as the device answers. A title which you chose yourself is kept.

### Device information

The device page under **Settings → Devices & services → Pixelix** shows what the device reports in its REST `/device` response:

| Shown as    | Source (`device.*`) | Example               |
| ----------- | ------------------- | --------------------- |
| Firmware    | `swVersion`         | `11.0.0`              |
| Hardware    | `hwVersion`         | `ulanzi-TC001`        |
| MAC address | `mac`               | `a1:b2:c3:d4:e5:f6`   |

The hardware is the PlatformIO target name of the firmware, which identifies the board.

The MAC address is registered as a device connection. Home Assistant treats two devices which share a connection as one, so the device of this integration and the device created by the MQTT discovery of the firmware are merged into a single device instead of appearing twice.

All of them are part of the `/device` response since firmware v11.0.0, the minimum firmware version of the integration. A detail is only updated while the device is reachable — if it is offline during a restart of Home Assistant, the last known values are kept.

Besides the device information the device has one entity, the [firmware update](#firmware-update).

### Several devices

Every device is an own entry with an own device in Home Assistant. Select one or more of them as target of the action, or an area, a floor or a label which contains them. Without a target, all configured devices show the notification. The devices are contacted in parallel. An unreachable device only delays itself, its request ends after 10 s at the latest.

## Action `pixelix.notify`

| Field            | Required | Description                                                                                                                                                       |
| ---------------- | -------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `message`        | yes      | Text to show. At most 256 bytes in UTF-8 (an umlaut needs 2 bytes). A longer text is rejected.                                                                    |
| `duration`       | no       | Display time in ms. Without it or with `0`, the firmware uses its default of 10 s. The firmware limits it to 60 s.                                                |
| `icon_file_name` | no       | Icon path on the device, e.g. `/configuration/smiley.bmp`. A leading slash is added automatically if omitted. An unknown file does not suppress the notification. |
| `melody`         | no       | Melody in RTTTL format, at most 256 bytes. A longer melody is rejected, it is never cut. Only played by devices with a buzzer.                                    |
| `volume`         | no       | Volume of the melody from 0 to 10 (the firmware's `MAX_VOLUME` is 10). Only used together with a melody.                                                          |

Only fields which are given are sent. Everything else stays at the defaults of the firmware.

### Example

```yaml
action: pixelix.notify
data:
  message: "Hello world!"
  duration: 10000
  icon_file_name: "/configuration/smiley.bmp"
  melody: "Finished:d=4,o=5,b=120:8c,8e,8g,c6"
  volume: 5
```

The action sends a JSON body to every selected device (or to all devices if no target is specified):

```text
POST http://<HOST>/rest/api/v1/notify          (https://<HOST>/... for a device with HTTPS)
{"text": "Hello world!", "duration": 10000, "iconFileName": "/washing_machine.gif", "melody": "Finished:d=4,o=5,b=120:8c,8e,8g,c6", "volume": 5}
```

The values are sent as JSON on purpose. The REST API turns URL parameters into strings, and the notification handler of the firmware does not accept a string for `duration` and `volume`.

### Example automation

```yaml
automation:
  - alias: Greet the world
    triggers:
      - trigger: state
        entity_id: sensor.washing_machine
        to: "finished"
    actions:
      - action: pixelix.notify
        target:
          device_id: <DEVICE-ID>
        data:
          message: "Hello world!"
          duration: 15000
          icon_file_name: "/configuration/smiley.bmp"
          melody: "Finished:d=4,o=5,b=120:8c,8e,8g,c6"
          volume: 5
```

The target may also be an area, a floor or a label (`area_id`, `floor_id`, `label_id`), which stands for the Pixelix devices in it, or an entity of a Pixelix device (`entity_id`), e.g. one of its MQTT discovery entities. Other devices in such a group are skipped. A device which is selected directly but is not a loaded Pixelix device is an error, as is a target without any Pixelix device, nothing is sent then. The action never falls back to all devices.

If a device is not reachable or rejects the notification, the action fails with a message which names the device. The other devices still show the notification.

## Firmware update

Every device gets an `update` entity named *Firmware*. It shows the installed firmware version, the latest release and a link to its release notes on GitHub. Updates are offered under **Settings → Updates** and on the device page, the installation is started with *Install*.

The latest release is read from the release catalog on GitHub Pages (`https://blueandi.github.io/Pixelix/`) every 6 hours. By default only stable releases are offered. To get release candidates as well, open **Settings → Devices & services → Pixelix → Configure** and enable *Include pre-releases*. The entries are reloaded on a change.

A device is only offered an update if the release contains installable images for its hardware. The native application is not updated this way and shows no update. The Ulanzi TC002 is updated directly, see [Ulanzi TC002](#ulanzi-tc002).

The update of an ESP32 device requires **PixelixUpdater v2.0.0 or newer** on the device. The PixelixUpdater can not be updated over the air; flash a newer one via USB. An older PixelixUpdater is detected during the switch: the device is returned to Pixelix unchanged, the repair issue *PixelixUpdater of ... is too old* is shown and no update is offered until the device reports another firmware version. This also applies to the repair of an interrupted update: it replaces the issue *Pixelix update of ... interrupted* with this issue.

### What the installation does (ESP32)

The installation of an ESP32 device does the following, for the Ulanzi TC002 see [Ulanzi TC002](#ulanzi-tc002).

1. Downloads the firmware and filesystem image and verifies their SHA-256 checksum.
2. Saves the configuration (`/configuration`) of the device in the Home Assistant storage and verifies the copy.
3. Switches the device into the PixelixUpdater and uploads the firmware and the filesystem image.
4. Switches back to Pixelix and checks that the new version runs.
5. Restores the configuration and restarts the device.

The entity shows the progress as a percentage. The whole procedure takes a few minutes. **The device restarts several times, and the PixelixUpdater has no display output: the display stays dark or frozen meanwhile.** Do not power the device off during the installation.

The filesystem image replaces the configuration of the device, that is why the backup is restored at the end. Right before the device is switched into the PixelixUpdater, the backup is marked as the record of an update in progress. From then on it is kept until it was restored successfully and is never overwritten. A backup of an attempt which never switched the device is obsolete and replaced by a fresh one.

### If the installation fails (ESP32)

This section applies to ESP32 devices. A failure before the switch to the PixelixUpdater leaves the device unchanged; start the installation again later.

Once the device was switched, a failure (in the PixelixUpdater, while Pixelix starts again, or while the configuration is written back) creates the repair issue *Pixelix update of ... interrupted* under **Settings → System → Repairs**. The same issue appears when Home Assistant is restarted during an installation. The device may still run the PixelixUpdater (no display output, web interface at `http://<IP-ADDRESS>`) or may already run Pixelix, possibly without its configuration. The configuration backup stays in Home Assistant.

Select the issue and *Submit* to repair it. The repair continues where the device is: in the PixelixUpdater it uploads the images again, on the new version it only restores the configuration, on another version it runs the update again. It can be repeated until it succeeds, and the issue disappears then. While the issue exists, *Install* refuses to start a second update.

Use the web interface of the PixelixUpdater only as a last resort, if the repair keeps failing.

Removing the device from Home Assistant removes its backup and its repair issues as well.

The installation can be automated, e.g. at night, with the blueprint [pixelix_auto_update.yaml](../../blueprint/pixelix_auto_update.yaml). It installs the updates of the selected devices at the given time.

### Ulanzi TC002

The Ulanzi TC002 has no PixelixUpdater. It is updated directly over its REST API, and its supervisor applies the new firmware at the next start. The device is matched by its board `ulanzi-tc002` (`hwVersion` `ulanzi-tc002` or starting with `ulanzi-tc002-`). The entry must use HTTPS, see [HTTPS](#https).

1. Downloads `program` and `data.tar` and verifies their size and SHA-256 checksum.
2. Reads `/version.json` of the device. If it differs from the release or is missing, uploads `data.tar` and waits until `/version.json` reports the release.
3. Uploads `program` and waits until the device reports the release as `swVersion` with an unchanged device id.

The configuration (plugin configurations, uploaded files and `/tls/`) is kept, nothing is backed up and no repair issue is created. A failure is reported by the installation only. If the firmware did not arrive, the update is still offered; a retry skips a filesystem which is already updated.

The supervisor rolls back a program which fails to start 3 times in a row. The installation then fails with a message that the supervisor may have rolled the firmware back. A device which never answers after the firmware upload fails with *The device did not answer after the firmware update.* The device refuses a second update while one is in progress (*Another update is in progress.*); the integration does not retry, start the installation again later. The supervisor and the bootstrap library are not updated this way, they come with the USB installer.

## Troubleshooting

| Problem                                  | Cause and solution                                                                                                                           |
| ---------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------- |
| `Integration 'pixelix' not found`        | The folder is not in `<HA configuration directory>/custom_components/pixelix`, or Home Assistant was not restarted.                          |
| The device is not discovered             | mDNS is not forwarded to Home Assistant (e.g. other network, container). Add the device manually by its IP address.                          |
| *The device is not reachable*            | Wrong host, port or the device is off. Check `http://<HOST>/` (`https://<HOST>/` for a TC002) in a browser. A host name needs working name resolution, use the IP address. |
| A TC002 fails after a firmware update    | Not reachable or the web login is requested again: the firmware serves HTTPS now and the entry still uses HTTP. Add the device again with `https://<IP-ADDRESS>`, see [HTTPS](#https). |
| *The web login was rejected*             | The user or password differ from the settings of the device. Enter them again. For a configured device Home Assistant offers to update them. |
| *The device answered unexpectedly*       | The address belongs to another device, or the firmware is older than v11.0.0 and has no `/rest/api/v1/device` endpoint. Update it.           |
| Reauthentication says *another device*   | The device now reports another host name. Remove the device and add it again.                                                                |
| A notification is rejected by the device | Text and melody together exceed the memory which the firmware reserves for a request (about 500 bytes). Shorten them.                        |
| The same device exists twice             | It was added with an earlier version and was not reachable during the update. Remove the entry which uses the IP address.                    |

Set `custom_components.pixelix: debug` in the `logger` configuration for details. The web login and the content of notifications are never logged.

## Tests

The tests mock all HTTP requests. No hardware is required. Home Assistant needs a POSIX system and the Python version of its current release (Linux, macOS or WSL).

```bash
cd doc/homeassistant/integration
pip install -r requirements_test.txt
pytest
```

## Issues, Ideas And Bugs

If you have ideas or found a bug, create an [issue](https://github.com/BlueAndi/Pixelix/issues). If you want to fix it yourself, clone the repository and open a pull request.

## License

The whole source code is published under the [MIT license](http://choosealicense.com/licenses/mit/).
Consider the different licenses of the used third party libraries too!

## Contribution

Unless you explicitly state otherwise, any contribution intentionally submitted for inclusion in the work by you, shall be licensed as above, without any
additional terms or conditions.
