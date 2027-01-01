"""Update platform of the Pixelix integration."""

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
import logging
from datetime import timedelta
from typing import TYPE_CHECKING, Any

# Home Assistant is provided by the HA runtime only.
# pylint: disable=import-error
from homeassistant.components.update import UpdateEntity, UpdateEntityFeature
from homeassistant.core import HomeAssistant
from homeassistant.exceptions import HomeAssistantError
from homeassistant.helpers import issue_registry as ir
from homeassistant.helpers.device_registry import DeviceInfo
from homeassistant.helpers.entity_platform import AddConfigEntryEntitiesCallback
from homeassistant.helpers.update_coordinator import CoordinatorEntity

from .api import PixelixAuthError, PixelixClient, PixelixError
from .catalog import Release, find_direct_target, has_target, normalize_version
from .const import (
    CONF_INCLUDE_PRERELEASES,
    DOMAIN,
    ISSUE_UPDATER_UNSUPPORTED,
    RELEASE_URL,
)
from .coordinator import PixelixCatalogCoordinator, async_get_catalog_coordinator
from .installer import PixelixInstallError, PixelixUpdaterUnsupportedError
from .recovery import (
    async_refresh_device_version,
    async_sync_interrupted_issue,
    create_direct_installer,
    create_installer,
    delete_issues,
    get_install_lock,
    unsupported_issue_id,
)

if TYPE_CHECKING:
    from . import PixelixConfigEntry

###############################################################################
# Variables
###############################################################################
_LOGGER = logging.getLogger(__name__)

# How often the device is asked for its version. The catalog is refreshed by
# its own coordinator.
SCAN_INTERVAL = timedelta(minutes=30)

###############################################################################
# Classes
###############################################################################


# The synchronous install and release_notes of the base class are replaced by the
# asynchronous ones, or are optional.
# pylint: disable-next=abstract-method
class PixelixFirmwareUpdate(CoordinatorEntity[PixelixCatalogCoordinator], UpdateEntity):
    """The firmware of a Pixelix device, which can be updated from the release catalog."""

    _attr_has_entity_name = True
    _attr_translation_key = "firmware"
    _attr_title = "Pixelix"
    _attr_supported_features = UpdateEntityFeature.INSTALL | UpdateEntityFeature.PROGRESS

    def __init__(self, coordinator: PixelixCatalogCoordinator, entry: "PixelixConfigEntry") -> None:
        """Create the entity.

        Args:
            self: The entity instance.
            coordinator: The coordinator of the release catalog.
            entry: The config entry of the device.

        Returns:
            None.
        """
        super().__init__(coordinator)
        self._entry = entry
        identifier = entry.unique_id or entry.entry_id
        self._attr_unique_id = f"{identifier}_firmware"
        self._attr_device_info = DeviceInfo(identifiers={(DOMAIN, identifier)})

    @property
    def should_poll(self) -> bool:
        """Poll the device for its version, although the catalog is pushed.

        Args:
            self: The entity instance.

        Returns:
            True.
        """
        return True

    @property
    def available(self) -> bool:
        """Tell that the entity is always available.

        An offline device or catalog does not make the firmware unknown, the
        last known versions are shown.

        Args:
            self: The entity instance.

        Returns:
            True.
        """
        return True

    @property
    def installed_version(self) -> str | None:
        """Get the version which the device runs.

        Args:
            self: The entity instance.

        Returns:
            The version without prefix and suffix, None if unknown.
        """
        return normalize_version(self._client.sw_version)

    @property
    def latest_version(self) -> str | None:
        """Get the version which is offered for this device.

        Args:
            self: The entity instance.

        Returns:
            The version of the selected release. The installed version, if
            the release has no images for the target of the device or its
            PixelixUpdater is too old, so no update is offered. None without
            catalog or release.
        """
        release = self._selected_release()
        result: str | None = None

        if release is not None:
            if has_target(release, self._client.hw_version) and not self._updater_unsupported():
                result = release.version
            else:
                result = self.installed_version

        return result

    @property
    def release_url(self) -> str | None:
        """Get the release page of the offered version.

        Args:
            self: The entity instance.

        Returns:
            The URL, None without release.
        """
        release = self._selected_release()

        return None if release is None else RELEASE_URL + release.tag

    async def async_update(self) -> None:
        """Read the version of the device again.

        The catalog is not refreshed, its coordinator does that. Another
        version than the one with the too old PixelixUpdater, e.g. after a
        flash via USB, removes its repair issue.

        Args:
            self: The entity instance.

        Returns:
            None.
        """
        try:
            await self._client.async_get_device_id()
        except PixelixError as err:
            _LOGGER.debug(
                "Cannot read the version of %s (%s).",
                self._entry.title,
                type(err).__name__,
            )

        issue = self._unsupported_issue()
        sw_version = self._client.sw_version
        if issue is not None and sw_version is not None and (issue.data or {}).get("sw_version") != sw_version:
            ir.async_delete_issue(self.hass, DOMAIN, unsupported_issue_id(self._entry.entry_id))

    async def async_install(self, version: str | None, backup: bool, **kwargs: Any) -> None:
        """Install the offered release on the device.

        Args:
            self: The entity instance.
            version: Not used, only the offered release can be installed.
            backup: Not used, the configuration is backed up on ESP32 devices and kept on the Ulanzi TC002.
            **kwargs: Not used.

        Returns:
            None.

        Raises:
            HomeAssistantError: The device is not reachable, there are no
                images for it, an interrupted update waits for its repair or
                the installation failed.
        """
        del version, backup, kwargs

        lock = get_install_lock(self.hass, self._entry.entry_id)
        if self._attr_in_progress or lock.locked():
            raise HomeAssistantError("Another installation or restore is running on this device.")

        # Claim the device before the first await, so a second call is refused.
        self._attr_in_progress = True
        self._attr_update_percentage = None
        self.async_write_ha_state()
        try:
            async with lock:
                await self._async_prepare_and_install()
        finally:
            self._attr_in_progress = False
            self._attr_update_percentage = None
            self.async_write_ha_state()

    async def _async_prepare_and_install(self) -> None:
        """Read the device, select the images and run the installer.

        Args:
            self: The entity instance.

        Returns:
            None.

        Raises:
            HomeAssistantError: The device is not reachable, there are no
                images for it, an interrupted update waits for its repair or
                the installation failed.
        """
        entry = self._entry
        if await async_sync_interrupted_issue(self.hass, entry.entry_id, entry.title):
            raise HomeAssistantError(
                "An earlier update of this device was interrupted. Finish it with its repair under Settings - System - Repairs first."
            )

        client = self._client
        try:
            device_id = await client.async_get_device_id()
        except PixelixAuthError as err:
            self._entry.async_start_reauth(self.hass)
            raise HomeAssistantError("The web login was rejected.") from err
        except PixelixError as err:
            raise HomeAssistantError(f"The device is not reachable ({type(err).__name__}).") from err

        release = self._selected_release()
        target = client.hw_version
        direct = None if release is None else find_direct_target(release, target)
        if release is not None and target is not None and target in release.targets:
            await self._async_run_installer(release, target, device_id)
        elif release is not None and direct is not None:
            await self._async_run_direct_installer(release, direct[0], device_id)
        else:
            raise HomeAssistantError(f"No firmware images of this release for {target}.")

    @property
    def _client(self) -> PixelixClient:
        """Get the REST client of the device.

        Args:
            self: The entity instance.

        Returns:
            The client of the config entry.
        """
        return self._entry.runtime_data.client

    def _unsupported_issue(self) -> ir.IssueEntry | None:
        """Get the repair issue of a too old PixelixUpdater.

        Args:
            self: The entity instance.

        Returns:
            The issue, None if there is none.
        """
        return ir.async_get(self.hass).async_get_issue(DOMAIN, unsupported_issue_id(self._entry.entry_id))

    def _updater_unsupported(self) -> bool:
        """Check whether the device still runs the firmware with the too old PixelixUpdater.

        Args:
            self: The entity instance.

        Returns:
            True while the issue exists and the device reports the version
            which is recorded in it.
        """
        issue = self._unsupported_issue()

        return issue is not None and (issue.data or {}).get("sw_version") == (self._client.sw_version or "")

    def _selected_release(self) -> Release | None:
        """Select the release which is offered, depending on the option.

        Args:
            self: The entity instance.

        Returns:
            The newest release of all with the option to include
            pre-releases, else the newest stable release. None without
            catalog or release.
        """
        catalog = self.coordinator.data
        result: Release | None = None

        if catalog is not None:
            if self._entry.options.get(CONF_INCLUDE_PRERELEASES, False):
                result = catalog.latest
            else:
                result = catalog.stable

        return result

    def _set_progress(self, percent: int) -> None:
        """Show the progress of the installation.

        Args:
            self: The entity instance.
            percent: The progress in percent.

        Returns:
            None.
        """
        self._attr_update_percentage = percent
        self.async_write_ha_state()

    async def _async_run_installer(self, release: Release, target: str, device_id: str) -> None:
        """Run the installer and keep the repair issues up to date.

        Args:
            self: The entity instance.
            release: The release to install.
            target: The build target of the device.
            device_id: The device id, which the device reported.

        Returns:
            None.

        Raises:
            HomeAssistantError: The installation failed.
        """
        entry = self._entry
        installer = create_installer(self.hass, entry, self._set_progress)

        try:
            await installer.async_install(release, target, device_id)
        except PixelixAuthError as err:
            await async_sync_interrupted_issue(self.hass, entry.entry_id, entry.title)
            entry.async_start_reauth(self.hass)
            raise HomeAssistantError("The web login was rejected.") from err
        except PixelixUpdaterUnsupportedError:
            self._create_unsupported_issue()
            await async_sync_interrupted_issue(self.hass, entry.entry_id, entry.title)
            raise
        except PixelixInstallError:
            await async_sync_interrupted_issue(self.hass, entry.entry_id, entry.title)
            raise

        delete_issues(self.hass, entry.entry_id)
        await async_refresh_device_version(self.hass, entry)

    async def _async_run_direct_installer(self, release: Release, board: str, device_id: str) -> None:
        """Run the installer of a device, which updates itself through the REST API.

        An interrupted update leaves no backup and no repair issue, the
        installation is simply repeated.

        Args:
            self: The entity instance.
            release: The release to install.
            board: The board of the catalog target.
            device_id: The device id, which the device reported.

        Returns:
            None.

        Raises:
            HomeAssistantError: The web login was rejected.
            PixelixInstallError: The installation failed.
        """
        entry = self._entry
        installer = create_direct_installer(self.hass, entry, self._set_progress)

        try:
            await installer.async_install(release, board, device_id)
        except PixelixAuthError as err:
            entry.async_start_reauth(self.hass)
            raise HomeAssistantError("The web login was rejected.") from err

        await async_refresh_device_version(self.hass, entry)

    def _create_unsupported_issue(self) -> None:
        """Tell the user that the PixelixUpdater of the device is too old.

        The issue records the version of the device, so no update is offered
        until the device runs another version.

        Args:
            self: The entity instance.

        Returns:
            None.
        """
        ir.async_create_issue(
            self.hass,
            DOMAIN,
            unsupported_issue_id(self._entry.entry_id),
            is_fixable=False,
            is_persistent=True,
            severity=ir.IssueSeverity.ERROR,
            translation_key=ISSUE_UPDATER_UNSUPPORTED,
            translation_placeholders={"name": self._entry.title},
            data={"entry_id": self._entry.entry_id, "sw_version": self._client.sw_version or ""},
        )


###############################################################################
# Functions
###############################################################################


async def async_setup_entry(
    hass: HomeAssistant,
    entry: "PixelixConfigEntry",
    async_add_entities: AddConfigEntryEntitiesCallback,
) -> None:
    """Set up the update entities of a Pixelix device.

    Args:
        hass: The Home Assistant instance.
        entry: The config entry of the device.
        async_add_entities: The callback to add entities.

    Returns:
        None.
    """
    async_add_entities([PixelixFirmwareUpdate(async_get_catalog_coordinator(hass), entry)])
