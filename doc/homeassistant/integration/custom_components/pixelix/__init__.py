"""Pixelix integration, which shows notifications on Pixelix devices."""

# MIT License
#
# Copyright (c) 2019 - 2027 Andreas Merkle (web@blue-andi.de)
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.

###############################################################################
# Imports
###############################################################################
import asyncio
import json
import logging
from collections.abc import Callable
from dataclasses import dataclass
from dataclasses import field as dataclass_field
from typing import Any

# Home Assistant and voluptuous are provided by the HA runtime only.
# pylint: disable=import-error
import voluptuous as vol

from homeassistant.components import mqtt
from homeassistant.config_entries import ConfigEntry
from homeassistant.const import (
    ATTR_AREA_ID,
    ATTR_DEVICE_ID,
    ATTR_ENTITY_ID,
    ATTR_FLOOR_ID,
    ATTR_LABEL_ID,
    CONF_HOST,
    CONF_PASSWORD,
    CONF_PORT,
    CONF_SSL,
    CONF_USERNAME,
    CONF_VERIFY_SSL,
    Platform,
)
from homeassistant.core import HomeAssistant, ServiceCall
from homeassistant.exceptions import (
    ConfigEntryAuthFailed,
    HomeAssistantError,
    ServiceValidationError,
)
from homeassistant.helpers import config_validation as cv
from homeassistant.helpers import device_registry as dr
from homeassistant.helpers import entity_registry as er
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from homeassistant.helpers.target import (
    TargetSelection,
    async_extract_referenced_entity_ids,
)
from homeassistant.helpers.typing import ConfigType

from .api import PixelixAuthError, PixelixClient, PixelixError
from .const import (
    ATTR_DURATION,
    ATTR_ICON_FILE_NAME,
    ATTR_MELODY,
    ATTR_MESSAGE,
    ATTR_VOLUME,
    DOMAIN,
    MANUFACTURER,
    MAX_MELODY_BYTES,
    MAX_TEXT_BYTES,
    MAX_UINT32,
    MAX_VOLUME,
    MODEL,
    SERVICE_NOTIFY,
)
from .backup import BackupStore
from .coordinator import async_get_catalog_coordinator
from .recovery import (
    INSTALL_LOCKS_KEY,
    async_sync_interrupted_issue,
    delete_issues,
    get_install_lock,
)
from .validation import max_bytes, normalize_name

###############################################################################
# Variables
###############################################################################
_LOGGER = logging.getLogger(__name__)

PLATFORMS = [Platform.UPDATE]


@dataclass
class PixelixRuntimeData:
    """Runtime state of one Pixelix device."""

    client: PixelixClient
    hostname: str | None = None
    mqtt_online: bool = False
    mqtt_unsubscribe: Callable[[], None] | None = None
    # The options with which the entry was set up. Only a change of them
    # reloads the entry.
    options: dict[str, Any] = dataclass_field(default_factory=dict)


type PixelixConfigEntry = ConfigEntry[PixelixRuntimeData]

# Pixelix devices are only set up by config entries. Home Assistant requires
# this name.
# pylint: disable-next=invalid-name
CONFIG_SCHEMA = cv.config_entry_only_config_schema(DOMAIN)

# Service field name and the matching field of the REST API.
NOTIFY_PARAMS = (
    (ATTR_MESSAGE, "text"),
    (ATTR_DURATION, "duration"),
    (ATTR_ICON_FILE_NAME, "iconFileName"),
    (ATTR_MELODY, "melody"),
    (ATTR_VOLUME, "volume"),
)

# The fields which the target picker of the action merges into the data of
# a service call. Any of them means that the user selected a target.
TARGET_FIELDS = (
    ATTR_ENTITY_ID,
    ATTR_DEVICE_ID,
    ATTR_AREA_ID,
    ATTR_FLOOR_ID,
    ATTR_LABEL_ID,
)

# The ranges match what the Pixelix firmware accepts. A duration of 0 is
# handled by the firmware (defaults to 10 s). The target fields are the
# standard ones of Home Assistant, see TARGET_FIELDS.
NOTIFY_SCHEMA = vol.Schema(
    {
        **cv.TARGET_SERVICE_FIELDS,
        vol.Required(ATTR_MESSAGE): vol.All(
            cv.string, vol.Length(min=1), max_bytes(MAX_TEXT_BYTES)
        ),
        vol.Optional(ATTR_DURATION): vol.All(
            vol.Coerce(int), vol.Range(min=0, max=MAX_UINT32)
        ),
        vol.Optional(ATTR_ICON_FILE_NAME): cv.string,
        vol.Optional(ATTR_MELODY): vol.All(
            cv.string, max_bytes(MAX_MELODY_BYTES)
        ),
        vol.Optional(ATTR_VOLUME): vol.All(
            vol.Coerce(int), vol.Range(min=0, max=MAX_VOLUME)
        ),
    },
    extra=vol.PREVENT_EXTRA,
)

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


async def async_setup(hass: HomeAssistant, config: ConfigType) -> bool:
    """Register the notify service.

    Args:
        hass: The Home Assistant instance.
        config: The complete Home Assistant configuration, which is not
            used because devices are set up by config entries.

    Returns:
        True, because the setup can not fail.
    """
    del config

    hass.services.async_register(
        DOMAIN, SERVICE_NOTIFY, _async_notify, schema=NOTIFY_SCHEMA
    )
    return True


async def async_setup_entry(
    hass: HomeAssistant, entry: PixelixConfigEntry
) -> bool:
    """Set up a Pixelix device.

    Args:
        hass: The Home Assistant instance.
        entry: The config entry of the device.

    Returns:
        True, because an offline device during startup does not block setup.

    Raises:
        ConfigEntryAuthFailed: The web login was rejected.
    """
    client = _create_client(hass, entry)
    runtime_data = PixelixRuntimeData(client=client, options=dict(entry.options))
    entry.runtime_data = runtime_data

    # Verify authentication if the device is reachable. If rejected, request
    # reauthentication right at startup. An offline device does not block.
    try:
        device_id = await client.async_get_device_id()
    except PixelixAuthError as err:
        raise ConfigEntryAuthFailed("The web login was rejected.") from err
    except PixelixError as err:
        _LOGGER.debug(
            "Device %s not reachable during startup (%s), setup continues.",
            entry.title,
            type(err).__name__,
        )
    else:
        new_unique_id = normalize_name(device_id)
        if entry.unique_id != new_unique_id:
            old_unique_id = entry.unique_id
            if not any(
                other.entry_id != entry.entry_id
                and other.unique_id == new_unique_id
                for other in hass.config_entries.async_entries(DOMAIN)
            ):
                hass.config_entries.async_update_entry(
                    entry, unique_id=new_unique_id
                )
                _migrate_device_identifier(
                    hass, entry, old_unique_id, new_unique_id
                )

    runtime_data.hostname = client.hostname or entry.title
    await _async_subscribe_to_availability(hass, runtime_data)

    # An entry of an older version is titled by the address which the user
    # entered. It follows the host name. A title which the user chose stays.
    if client.hostname is not None and entry.title == entry.data[CONF_HOST]:
        hass.config_entries.async_update_entry(entry, title=client.hostname)

    registry = dr.async_get(hass)
    identifiers = {(DOMAIN, entry.unique_id or entry.entry_id)}
    registry.async_get_or_create(
        config_entry_id=entry.entry_id,
        identifiers=identifiers,
        manufacturer=MANUFACTURER,
        model=MODEL,
        configuration_url=client.base_url,
        **_device_name(registry, identifiers, client, entry),
        **_device_details(client),
    )

    # An update which was interrupted, e.g. by a restart of Home Assistant,
    # is offered for repair.
    await async_sync_interrupted_issue(hass, entry.entry_id, entry.title)

    # The catalog is shared by all devices. An unreachable catalog does not
    # block the setup, the next scheduled refresh retries.
    coordinator = async_get_catalog_coordinator(hass)
    if coordinator.data is None:
        await coordinator.async_refresh()

    await hass.config_entries.async_forward_entry_setups(entry, PLATFORMS)
    entry.async_on_unload(entry.add_update_listener(_async_options_updated))

    return True


async def async_unload_entry(
    hass: HomeAssistant, entry: PixelixConfigEntry
) -> bool:
    """Unload a Pixelix device.

    Args:
        hass: The Home Assistant instance.
        entry: The config entry of the device.

    Returns:
        True if the platforms were unloaded.
    """
    if entry.runtime_data.mqtt_unsubscribe is not None:
        entry.runtime_data.mqtt_unsubscribe()

    return await hass.config_entries.async_unload_platforms(entry, PLATFORMS)


async def async_remove_entry(
    hass: HomeAssistant, entry: PixelixConfigEntry
) -> None:
    """Remove the configuration backup and the repair issues of a device.

    A running installation or repair may still store the backup or create
    an issue, therefore it is waited for in the background.

    Args:
        hass: The Home Assistant instance.
        entry: The removed config entry of the device.

    Returns:
        None.
    """
    lock = get_install_lock(hass, entry.entry_id)

    if lock.locked():
        _LOGGER.info("%s is removed after its running firmware update.", entry.title)
        hass.async_create_background_task(
            _async_remove_update_data(hass, entry.entry_id, lock),
            f"pixelix remove {entry.entry_id}",
        )
    else:
        await _async_remove_update_data(hass, entry.entry_id, lock)


async def _async_remove_update_data(hass: HomeAssistant, entry_id: str, lock: asyncio.Lock) -> None:
    """Remove the configuration backup, the repair issues and the install lock of a device.

    Args:
        hass: The Home Assistant instance.
        entry_id: The id of the removed config entry.
        lock: The install lock of the device, which is held meanwhile.

    Returns:
        None.
    """
    async with lock:
        await BackupStore(hass, entry_id).async_remove()
        delete_issues(hass, entry_id)

    hass.data.get(INSTALL_LOCKS_KEY, {}).pop(entry_id, None)


async def _async_options_updated(
    hass: HomeAssistant, entry: PixelixConfigEntry
) -> None:
    """Reload the config entry after its options were changed.

    The listener is called for every change of the entry, e.g. of its title
    or unique id during the setup, which needs no reload. A reload during
    an installation or repair is skipped, the options apply at the next
    reload.

    Args:
        hass: The Home Assistant instance.
        entry: The config entry of the device.

    Returns:
        None.
    """
    if dict(entry.options) == entry.runtime_data.options:
        return

    if get_install_lock(hass, entry.entry_id).locked():
        _LOGGER.info(
            "The options of %s apply after the running firmware update.",
            entry.title,
        )
        return

    await hass.config_entries.async_reload(entry.entry_id)


async def async_migrate_entry(
    hass: HomeAssistant, entry: PixelixConfigEntry
) -> bool:
    """Migrate a config entry to the current version.

    Version 1 used the address which the user entered as unique id, if the
    device was not added by discovery. Version 2 uses the host name which the
    device reports. The device of the entry keeps its id, therefore
    automations and the device assignment stay intact.

    If the device is not reachable, the old unique id is kept. It is already
    correct, if the device was discovered or added by its host name.

    Args:
        hass: The Home Assistant instance.
        entry: The config entry to migrate.

    Returns:
        True if the entry is on the current version, False for an entry of a
        newer version which can not be used.
    """
    if entry.version > 2:
        return False

    if entry.version == 1:
        old_unique_id = entry.unique_id
        new_unique_id = old_unique_id

        try:
            device_id = await _create_client(hass, entry).async_get_device_id()
        except PixelixError as err:
            _LOGGER.warning(
                "Cannot read the device id of %s (%s), its unique id is not "
                "migrated.",
                entry.title,
                type(err).__name__,
            )
        else:
            candidate = normalize_name(device_id)
            if any(
                other.entry_id != entry.entry_id
                and other.unique_id == candidate
                for other in hass.config_entries.async_entries(DOMAIN)
            ):
                _LOGGER.warning(
                    "%s is configured twice. Remove the duplicate entry.",
                    device_id,
                )
            else:
                new_unique_id = candidate

        hass.config_entries.async_update_entry(
            entry, unique_id=new_unique_id, version=2
        )
        if new_unique_id != old_unique_id:
            _migrate_device_identifier(
                hass, entry, old_unique_id, new_unique_id
            )

    return True


def _create_client(
    hass: HomeAssistant, entry: PixelixConfigEntry
) -> PixelixClient:
    """Create the REST client of a config entry.

    Args:
        hass: The Home Assistant instance.
        entry: The config entry of the device.

    Returns:
        The client, which uses the HTTP session of Home Assistant.
    """
    # An entry of an older version has neither option: plain HTTP.
    return PixelixClient(
        async_get_clientsession(
            hass, verify_ssl=entry.data.get(CONF_VERIFY_SSL, False)
        ),
        entry.data[CONF_HOST],
        entry.data[CONF_PORT],
        entry.data[CONF_USERNAME],
        entry.data[CONF_PASSWORD],
        entry.data.get(CONF_SSL, False),
    )


def _device_name(
    registry: dr.DeviceRegistry,
    identifiers: set[tuple[str, str]],
    client: PixelixClient,
    entry: PixelixConfigEntry,
) -> dict[str, str]:
    """Select the name of the device for the device registry.

    The host name which the device reports is its name. The MQTT discovery
    of the firmware names its device the same, so the device which both
    share has one name, and the MQTT blueprints build their topics from
    the device name. While the device is offline, a known device keeps its
    name and a new one is named by the title of its entry.

    Args:
        registry: The device registry.
        identifiers: The identifiers of the device in the registry.
        client: The client of the device, after its status was read.
        entry: The config entry of the device.

    Returns:
        The keyword argument ``name`` for the device registry, or no
        argument at all if a known name must not be overwritten.
    """
    if client.hostname is not None:
        return {"name": client.hostname}

    if registry.async_get_device(identifiers=identifiers) is None:
        return {"name": entry.title}

    return {}


def _device_details(client: PixelixClient) -> dict[str, Any]:
    """Collect the device details which the device reported, if any.

    Only details which the device actually reported are returned. Passing
    None to the device registry would clear a value which an earlier, online
    setup had stored, so a device which is offline or runs an older firmware
    keeps what is already known about it.

    The MAC address is reported as a connection. Home Assistant merges
    devices which share a connection, so the device of this integration and
    the one created by the MQTT discovery of the firmware become one device.

    Args:
        client: The client of the device, after its status was read.

    Returns:
        The keyword arguments for the device registry, which may be empty.
    """
    details: dict[str, Any] = {}

    if client.sw_version is not None:
        details["sw_version"] = client.sw_version

    if client.hw_version is not None:
        details["hw_version"] = client.hw_version

    if client.mac is not None:
        details["connections"] = {
            (dr.CONNECTION_NETWORK_MAC, dr.format_mac(client.mac))
        }

    return details


async def _async_subscribe_to_availability(
    hass: HomeAssistant, runtime_data: PixelixRuntimeData
) -> None:
    """Track the retained MQTT availability state of the device.

    Args:
        hass: The Home Assistant instance.
        runtime_data: The runtime state of the device, which receives the
            availability and the unsubscribe callback.

    Returns:
        None.
    """
    if (
        runtime_data.hostname is not None
        and "mqtt" in hass.config.components
    ):
        async def _async_handle_message(message: Any) -> None:
            """Store whether the device reports itself as online.

            Args:
                message: The received MQTT message.

            Returns:
                None.
            """
            runtime_data.mqtt_online = message.payload == "online"

        try:
            runtime_data.mqtt_unsubscribe = await mqtt.async_subscribe(
                hass,
                f"{runtime_data.hostname}/status",
                _async_handle_message,
                qos=0,
            )
        except HomeAssistantError as err:
            _LOGGER.debug(
                "Cannot subscribe to MQTT availability of %s (%s).",
                runtime_data.hostname,
                type(err).__name__,
            )


def _migrate_device_identifier(
    hass: HomeAssistant,
    entry: PixelixConfigEntry,
    old_unique_id: str | None,
    new_unique_id: str | None,
) -> None:
    """Let the device follow the new unique id of its config entry.

    Args:
        hass: The Home Assistant instance.
        entry: The config entry of the device.
        old_unique_id: The unique id before the migration.
        new_unique_id: The unique id after the migration.

    Returns:
        None.
    """
    registry = dr.async_get(hass)
    identifier = (DOMAIN, old_unique_id or entry.entry_id)
    device = next(
        (
            candidate
            for candidate in dr.async_entries_for_config_entry(
                registry, entry.entry_id
            )
            if identifier in candidate.identifiers
        ),
        None,
    )

    if device is not None:
        try:
            registry.async_update_device(
                device.id,
                new_identifiers={(DOMAIN, new_unique_id or entry.entry_id)},
            )
        except HomeAssistantError:
            _LOGGER.warning(
                "The device of %s keeps its old identifier.", entry.title
            )


async def _async_notify(call: ServiceCall) -> None:
    """Show a notification on the selected Pixelix devices.

    Only the fields given in the service call are sent. Without a target
    device, all configured devices show the notification. The requests run
    in parallel, an unreachable device delays only its own request, which
    ends after the request timeout at the latest.

    Args:
        call: The service call, validated by ``NOTIFY_SCHEMA``. It provides
            ``message`` and optionally the target (``device_id``,
            ``area_id``, ``floor_id``, ``label_id`` or ``entity_id``),
            ``duration`` in ms, ``icon_file_name``, ``melody`` in RTTTL
            format and ``volume``.

    Returns:
        None.

    Raises:
        ServiceValidationError: The target is empty, contains a device
            which is not a loaded Pixelix device or does not lead to any
            Pixelix device. Nothing is sent then.
        HomeAssistantError: At least one device did not show the
            notification. The message names every failed device. A device
            which rejected the web login starts the reauthentication.
    """
    entries = _select_entries(call)
    payload = {}
    for field, field_name in NOTIFY_PARAMS:
        if field in call.data:
            val = call.data[field]
            if (
                field == ATTR_ICON_FILE_NAME
                and isinstance(val, str)
                and val
                and not val.startswith("/")
            ):
                val = f"/{val}"
            payload[field_name] = val

    requests = []
    for entry in entries:
        runtime_data = entry.runtime_data
        if (
            runtime_data.hostname is not None
            and runtime_data.mqtt_online
            and "mqtt" in call.hass.config.components
            and mqtt.is_connected(call.hass)
        ):
            requests.append(
                mqtt.async_publish(
                    call.hass,
                    f"{runtime_data.hostname}/notify/set",
                    json.dumps(payload),
                    qos=0,
                    retain=False,
                )
            )
        else:
            requests.append(runtime_data.client.async_notify(payload))

    results = await asyncio.gather(*requests, return_exceptions=True)

    errors = []
    for entry, result in zip(entries, results):
        if isinstance(result, PixelixAuthError):
            entry.async_start_reauth(call.hass)
            errors.append(
                f"{entry.title}: {result} Update the web login of the device."
            )
        elif isinstance(result, Exception):
            if not isinstance(result, PixelixError):
                _LOGGER.error(
                    "Unexpected error while notifying %s.",
                    entry.title,
                    exc_info=result,
                )
            errors.append(f"{entry.title}: {result}")

    if errors:
        raise HomeAssistantError("; ".join(errors))


def _select_entries(call: ServiceCall) -> list[PixelixConfigEntry]:
    """Get the config entries which a service call addresses.

    The target picker of Home Assistant selects devices, areas, floors,
    labels and entities. An area, a floor or a label stands for the devices
    in it, an entity for its device. A device which is not a Pixelix device
    is skipped if it is only part of such a group, because a group usually
    contains other devices too. A device which is selected directly must be
    a Pixelix device.

    Args:
        call: The service call, which may contain a target.

    Returns:
        The loaded entries of the target devices, or of all devices if the
        call has no target at all.

    Raises:
        ServiceValidationError: There is no device, the target is empty,
            one of the directly selected devices is unknown or the target
            does not lead to any Pixelix device. It never falls back to all
            devices in these cases.
    """
    loaded = {
        entry.entry_id: entry
        for entry in call.hass.config_entries.async_loaded_entries(DOMAIN)
    }

    if not any(field in call.data for field in TARGET_FIELDS):
        entries = list(loaded.values())
        if not entries:
            raise ServiceValidationError("No Pixelix device is configured.")
        return entries

    selection = TargetSelection(call.data)
    if not selection.has_any_target:
        raise ServiceValidationError("No target device is selected.")

    selected = async_extract_referenced_entity_ids(
        call.hass, selection, expand_group=False
    )
    entity_registry = er.async_get(call.hass)
    device_ids = set(selection.device_ids) | selected.referenced_devices

    for entity_id in selected.referenced:
        entity = entity_registry.async_get(entity_id)
        if entity is not None and entity.device_id is not None:
            device_ids.add(entity.device_id)

    device_registry = dr.async_get(call.hass)
    entries: list[PixelixConfigEntry] = []
    unknown: list[str] = []

    for device_id in sorted(device_ids):
        device = device_registry.async_get(device_id)
        entry = None
        if device is not None:
            entry = next(
                (
                    loaded[entry_id]
                    for entry_id in device.config_entries
                    if entry_id in loaded
                ),
                None,
            )

        if entry is None:
            if device_id in selection.device_ids:
                unknown.append(device_id)
        elif entry not in entries:
            entries.append(entry)

    if unknown:
        raise ServiceValidationError(
            "Not a Pixelix device or the device is not loaded: "
            + ", ".join(unknown)
        )

    if not entries:
        raise ServiceValidationError(
            "The selected target does not contain a Pixelix device."
        )

    return entries
