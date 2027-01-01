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
from collections.abc import Callable
from datetime import timedelta
from typing import TYPE_CHECKING, Any

# Home Assistant is provided by the HA runtime only.
# pylint: disable=import-error
from homeassistant.components.update import UpdateEntity, UpdateEntityFeature
from homeassistant.const import (
    CONF_HOST,
    CONF_PASSWORD,
    CONF_USERNAME,
    CONF_VERIFY_SSL,
)
from homeassistant.core import HomeAssistant
from homeassistant.exceptions import HomeAssistantError
from homeassistant.helpers import device_registry as dr
from homeassistant.helpers import issue_registry as ir
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from homeassistant.helpers.device_registry import DeviceInfo
from homeassistant.helpers.entity_platform import AddConfigEntryEntitiesCallback
from homeassistant.helpers.update_coordinator import CoordinatorEntity

from .api import PixelixAuthError, PixelixClient, PixelixError
from .catalog import Release, normalize_version
from .const import (
    CONF_INCLUDE_PRERELEASES,
    DOMAIN,
    ISSUE_INSTALL_FAILED,
    ISSUE_RESTORE_PENDING,
    RELEASE_URL,
)
from .coordinator import PixelixCatalogCoordinator, async_get_catalog_coordinator
from .installer import FirmwareInstaller, InstallStage, PixelixInstallError

if TYPE_CHECKING:
    from . import PixelixConfigEntry

###############################################################################
# Variables
###############################################################################
_LOGGER = logging.getLogger(__name__)

# How often the device is asked for its version. The catalog is refreshed by
# its own coordinator.
SCAN_INTERVAL = timedelta(minutes=30)

# A failure in one of these stages leaves the device in an uncertain state,
# even if the updater was not reached (again).
_ISSUE_STAGES = (InstallStage.ACTIVATE, InstallStage.VERIFY, InstallStage.RESTORE)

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
            the release has no images for the target of the device, so no
            update is offered. None without catalog or release.
        """
        release = self._selected_release()
        result: str | None = None

        if release is not None:
            if self._client.hw_version in release.targets:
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

        The catalog is not refreshed, its coordinator does that.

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

    async def async_install(self, version: str | None, backup: bool, **kwargs: Any) -> None:
        """Install the offered release on the device.

        Args:
            self: The entity instance.
            version: Not used, only the offered release can be installed.
            backup: Not used, the configuration is always backed up.
            **kwargs: Not used.

        Returns:
            None.

        Raises:
            HomeAssistantError: The device is not reachable, there are no
                images for it or the installation failed.
        """
        del version, backup, kwargs

        lock = self._entry.runtime_data.install_lock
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
                images for it or the installation failed.
        """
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
        if release is None or target is None or target not in release.targets:
            raise HomeAssistantError(f"No firmware images of this release for {target}.")

        await self._async_run_installer(release, target, device_id)

    @property
    def _client(self) -> PixelixClient:
        """Get the REST client of the device.

        Args:
            self: The entity instance.

        Returns:
            The client of the config entry.
        """
        return self._entry.runtime_data.client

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
        installer = create_installer(self.hass, self._entry, self._set_progress)

        try:
            await installer.async_install(release, target, device_id)
        except PixelixAuthError as err:
            self._entry.async_start_reauth(self.hass)
            raise HomeAssistantError("The web login was rejected.") from err
        except PixelixInstallError as err:
            if err.updater_url is not None or err.stage in _ISSUE_STAGES:
                self._create_issues(err)
            raise

        delete_issues(self.hass, self._entry)
        await self._async_refresh_device_version()

    def _create_issues(self, error: PixelixInstallError) -> None:
        """Tell the user that the device may need attention.

        Args:
            self: The entity instance.
            error: The failure of the installation.

        Returns:
            None.
        """
        ir.async_create_issue(
            self.hass,
            DOMAIN,
            f"{ISSUE_INSTALL_FAILED}_{self._entry.entry_id}",
            is_fixable=False,
            is_persistent=True,
            severity=ir.IssueSeverity.ERROR,
            translation_key=ISSUE_INSTALL_FAILED,
            translation_placeholders={
                "name": self._entry.title,
                "stage": str(error.stage),
                "url": error.updater_url or self._client.base_url,
            },
        )

        if InstallStage.RESTORE == error.stage:
            ir.async_create_issue(
                self.hass,
                DOMAIN,
                f"{ISSUE_RESTORE_PENDING}_{self._entry.entry_id}",
                is_fixable=True,
                is_persistent=True,
                severity=ir.IssueSeverity.ERROR,
                translation_key=ISSUE_RESTORE_PENDING,
                translation_placeholders={"name": self._entry.title},
                data={"entry_id": self._entry.entry_id},
            )

    async def _async_refresh_device_version(self) -> None:
        """Read the new version from the device and show it in the registry.

        Args:
            self: The entity instance.

        Returns:
            None.
        """
        client = self._client
        try:
            await client.async_get_device_id()
        except PixelixError as err:
            _LOGGER.debug(
                "Cannot read the new version of %s (%s).",
                self._entry.title,
                type(err).__name__,
            )

        registry = dr.async_get(self.hass)
        identifier = self._entry.unique_id or self._entry.entry_id
        device = registry.async_get_device_by_identifier((DOMAIN, identifier), self._entry.entry_id)
        if device is not None and client.sw_version is not None:
            registry.async_update_device(device.id, sw_version=client.sw_version)


###############################################################################
# Functions
###############################################################################


def create_installer(
    hass: HomeAssistant,
    entry: "PixelixConfigEntry",
    progress: Callable[[int], None],
) -> FirmwareInstaller:
    """Create the firmware installer of a device.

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
        host=entry.data[CONF_HOST],
        username=entry.data[CONF_USERNAME],
        password=entry.data[CONF_PASSWORD],
        progress=progress,
    )


def delete_issues(hass: HomeAssistant, entry: "PixelixConfigEntry") -> None:
    """Delete the repair issues of a failed installation.

    Args:
        hass: The Home Assistant instance.
        entry: The config entry of the device.

    Returns:
        None.
    """
    ir.async_delete_issue(hass, DOMAIN, f"{ISSUE_INSTALL_FAILED}_{entry.entry_id}")
    ir.async_delete_issue(hass, DOMAIN, f"{ISSUE_RESTORE_PENDING}_{entry.entry_id}")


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
