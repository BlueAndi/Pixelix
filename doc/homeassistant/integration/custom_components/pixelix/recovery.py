"""Recovery of an interrupted firmware update of a Pixelix device."""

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
import logging
from collections.abc import Callable
from typing import TYPE_CHECKING

# Home Assistant is provided by the HA runtime only.
# pylint: disable=import-error
from homeassistant.const import (
    CONF_HOST,
    CONF_PASSWORD,
    CONF_USERNAME,
    CONF_VERIFY_SSL,
)
from homeassistant.core import HomeAssistant
from homeassistant.helpers import device_registry as dr
from homeassistant.helpers import issue_registry as ir
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from homeassistant.util.hass_dict import HassKey

from .api import PixelixError
from .backup import Backup, BackupCorruptError, BackupStore
from .const import DOMAIN, ISSUE_UPDATE_INTERRUPTED, ISSUE_UPDATER_UNSUPPORTED
from .direct_installer import DirectInstaller
from .installer import FirmwareInstaller

if TYPE_CHECKING:
    from . import PixelixConfigEntry

###############################################################################
# Variables
###############################################################################
_LOGGER = logging.getLogger(__name__)

# Key of the install locks by config entry id in hass.data. They live longer
# than the runtime data of an entry, so a reload does not replace them.
INSTALL_LOCKS_KEY: HassKey[dict[str, asyncio.Lock]] = HassKey("pixelix_install_locks")

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


def get_install_lock(hass: HomeAssistant, entry_id: str) -> asyncio.Lock:
    """Get the lock which allows one installation or repair per device at a time.

    Args:
        hass: The Home Assistant instance.
        entry_id: The id of the config entry of the device.

    Returns:
        The lock of the entry, which is created on first use.
    """
    return hass.data.setdefault(INSTALL_LOCKS_KEY, {}).setdefault(entry_id, asyncio.Lock())


def create_installer(
    hass: HomeAssistant,
    entry: "PixelixConfigEntry",
    progress: Callable[[int], None],
) -> FirmwareInstaller:
    """Create the firmware installer of a device.

    The device and its updater are reached with the session of the entry,
    which may skip the certificate check. The images are downloaded with the
    default session of Home Assistant, which verifies certificates.

    Args:
        hass: The Home Assistant instance.
        entry: The config entry of the device.
        progress: Called with the progress in percent after each stage.

    Returns:
        The installer.
    """
    return FirmwareInstaller(
        hass=hass,
        entry_id=entry.entry_id,
        client=entry.runtime_data.client,
        session=async_get_clientsession(hass, verify_ssl=entry.data.get(CONF_VERIFY_SSL, False)),
        download_session=async_get_clientsession(hass),
        host=entry.data[CONF_HOST],
        username=entry.data[CONF_USERNAME],
        password=entry.data[CONF_PASSWORD],
        progress=progress,
    )


def create_direct_installer(
    hass: HomeAssistant,
    entry: "PixelixConfigEntry",
    progress: Callable[[int], None],
) -> DirectInstaller:
    """Create the installer of a device, which receives its updates through the REST API.

    The device is reached with the client of the entry. The images are
    downloaded with the default session of Home Assistant, which verifies
    certificates.

    Args:
        hass: The Home Assistant instance.
        entry: The config entry of the device.
        progress: Called with the progress in percent after each stage.

    Returns:
        The installer.
    """
    return DirectInstaller(entry.runtime_data.client, async_get_clientsession(hass), progress)


async def async_reload_after_install(hass: HomeAssistant, entry_id: str) -> None:
    """Reload a config entry once no installation or repair runs on the device.

    A reload during an installation would replace the client which the
    installation uses.

    Args:
        hass: The Home Assistant instance.
        entry_id: The id of the config entry of the device.

    Returns:
        None.
    """
    async with get_install_lock(hass, entry_id):
        await hass.config_entries.async_reload(entry_id)


def interrupted_issue_id(entry_id: str) -> str:
    """Get the id of the repair issue of an interrupted update.

    Args:
        entry_id: The id of the config entry of the device.

    Returns:
        The issue id.
    """
    return f"{ISSUE_UPDATE_INTERRUPTED}_{entry_id}"


def unsupported_issue_id(entry_id: str) -> str:
    """Get the id of the repair issue of a too old PixelixUpdater.

    Args:
        entry_id: The id of the config entry of the device.

    Returns:
        The issue id.
    """
    return f"{ISSUE_UPDATER_UNSUPPORTED}_{entry_id}"


def interrupted_placeholders(title: str, backup: Backup) -> dict[str, str]:
    """Get the placeholders of the texts of an interrupted update.

    Args:
        title: The title of the config entry of the device.
        backup: The backup of the interrupted update.

    Returns:
        The name of the device, the version of the update and the URL of
        the updater.
    """
    return {
        "name": title,
        "version": backup.release.version,
        "url": f"http://{backup.ip_address}",
    }


def create_interrupted_issue(hass: HomeAssistant, entry_id: str, title: str, backup: Backup) -> None:
    """Create or update the fixable repair issue of an interrupted update.

    Args:
        hass: The Home Assistant instance.
        entry_id: The id of the config entry of the device.
        title: The title of the config entry of the device.
        backup: The backup of the interrupted update.

    Returns:
        None.
    """
    ir.async_create_issue(
        hass,
        DOMAIN,
        interrupted_issue_id(entry_id),
        is_fixable=True,
        is_persistent=True,
        severity=ir.IssueSeverity.ERROR,
        translation_key=ISSUE_UPDATE_INTERRUPTED,
        translation_placeholders=interrupted_placeholders(title, backup),
        data={"entry_id": entry_id},
    )


def create_unsupported_issue(hass: HomeAssistant, entry: "PixelixConfigEntry") -> None:
    """Tell the user that the PixelixUpdater of the device is too old.

    The issue records the version of the device, so no update is offered
    until the device runs another version.

    Args:
        hass: The Home Assistant instance.
        entry: The config entry of the device.

    Returns:
        None.
    """
    ir.async_create_issue(
        hass,
        DOMAIN,
        unsupported_issue_id(entry.entry_id),
        is_fixable=False,
        is_persistent=True,
        severity=ir.IssueSeverity.ERROR,
        translation_key=ISSUE_UPDATER_UNSUPPORTED,
        translation_placeholders={"name": entry.title},
        data={"entry_id": entry.entry_id, "sw_version": entry.runtime_data.client.sw_version or ""},
    )


async def async_sync_interrupted_issue(hass: HomeAssistant, entry_id: str, title: str) -> bool:
    """Show the repair issue exactly while an interrupted update is stored.

    Args:
        hass: The Home Assistant instance.
        entry_id: The id of the config entry of the device.
        title: The title of the config entry of the device.

    Returns:
        True if an interrupted update is stored. An unreadable backup is
        logged and leaves the issue unchanged.
    """
    try:
        backup = await BackupStore(hass, entry_id).async_load_pending()
    except BackupCorruptError:
        _LOGGER.warning("The configuration backup of %s is unreadable, it is kept unchanged.", title)
        return False

    if backup is None:
        ir.async_delete_issue(hass, DOMAIN, interrupted_issue_id(entry_id))
    else:
        create_interrupted_issue(hass, entry_id, title, backup)

    return backup is not None


def delete_issues(hass: HomeAssistant, entry_id: str) -> None:
    """Delete all repair issues of the firmware update of a device.

    Args:
        hass: The Home Assistant instance.
        entry_id: The id of the config entry of the device.

    Returns:
        None.
    """
    ir.async_delete_issue(hass, DOMAIN, interrupted_issue_id(entry_id))
    ir.async_delete_issue(hass, DOMAIN, unsupported_issue_id(entry_id))


async def async_refresh_device_version(hass: HomeAssistant, entry: "PixelixConfigEntry") -> None:
    """Read the version from the device and show it in the device registry.

    Args:
        hass: The Home Assistant instance.
        entry: The config entry of the device.

    Returns:
        None.
    """
    client = entry.runtime_data.client
    try:
        await client.async_get_device_id()
    except PixelixError as err:
        _LOGGER.debug(
            "Cannot read the new version of %s (%s).",
            entry.title,
            type(err).__name__,
        )

    registry = dr.async_get(hass)
    identifier = entry.unique_id or entry.entry_id
    device = registry.async_get_device_by_identifier((DOMAIN, identifier), entry.entry_id)
    if device is not None and client.sw_version is not None:
        registry.async_update_device(device.id, sw_version=client.sw_version)
