"""Installation of a Pixelix release through the PixelixUpdater."""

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
import hashlib
import logging
import time
from collections.abc import Awaitable, Callable
from enum import StrEnum
from http import HTTPStatus
from typing import TypeVar

# Home Assistant and its libraries are provided by the HA runtime only.
# pylint: disable=import-error
import aiohttp
from homeassistant.core import HomeAssistant
from homeassistant.exceptions import HomeAssistantError

from .api import (
    PixelixAuthError,
    PixelixClient,
    PixelixConnectionError,
    PixelixError,
    PixelixRequestError,
    PixelixResponseError,
)
from .backup import Backup, BackupCorruptError, BackupStore, BackupWriteError
from .catalog import FirmwareImages, Release, normalize_version
from .const import (
    APP_TIMEOUT,
    DOWNLOAD_TIMEOUT,
    POLL_INTERVAL,
    UPDATER_TIMEOUT,
)
from .updater_api import ImageKind, PixelixUpdaterClient, async_resolve_ipv4, is_updater_of

###############################################################################
# Variables
###############################################################################
# Neither the web login nor a file or image content is ever logged.
_LOGGER = logging.getLogger(__name__)

# The result of a polled request.
_T = TypeVar("_T")

# The directory of the device configuration, and the files which are
# deleted before the backup is written back.
_CONFIG_DIRECTORY = "/configuration"
_CONFIG_DELETE_PATTERN = "/configuration/*.json"

_FIRMWARE_FILE = "firmware.bin"

# Progress in percent after each stage.
_PROGRESS_PREPARED = 10
_PROGRESS_BACKED_UP = 20
_PROGRESS_IN_UPDATER = 30
_PROGRESS_FIRMWARE_UPLOADED = 60
_PROGRESS_FILESYSTEM_UPLOADED = 85
_PROGRESS_ACTIVATED = 90
_PROGRESS_VERIFIED = 95
_PROGRESS_RESTORED = 100

_NO_BACKUP_MESSAGE = (
    "The device is in the PixelixUpdater and no configuration backup of an "
    "interrupted update exists. Return to Pixelix in the updater web interface first."
)

_CORRUPT_BACKUP_MESSAGE = (
    "The stored configuration backup is unreadable. It is kept unchanged, "
    "check the Home Assistant storage or restore the configuration manually."
)

_UNSUPPORTED_UPDATER_MESSAGE = (
    "The PixelixUpdater of {host} is too old, the device was returned to Pixelix unchanged. "
    "The update requires PixelixUpdater v2.0.0 or newer (flash it via USB)."
)

###############################################################################
# Classes
###############################################################################


class InstallStage(StrEnum):
    """The stage of an installation."""

    PREPARE = "prepare"
    BACKUP = "backup"
    SWITCH = "switch"
    FLASH = "flash"
    ACTIVATE = "activate"
    VERIFY = "verify"
    RESTORE = "restore"


class PixelixInstallError(HomeAssistantError):
    """The installation of a release failed."""

    def __init__(
        self, message: str, stage: InstallStage, updater_url: str | None = None
    ) -> None:
        """Create the error.

        Args:
            self: The error instance.
            message: The reason of the failure.
            stage: The stage in which the installation failed.
            updater_url: The URL of the web interface of the PixelixUpdater,
                if it was reached and the device may still run it.

        Returns:
            None.
        """
        super().__init__(message)
        self.stage = stage
        self.updater_url = updater_url


class PixelixUpdaterUnsupportedError(PixelixInstallError):
    """The PixelixUpdater of the device is older than v2.0.0.

    The device was returned to Pixelix and nothing was flashed.
    """

    def __init__(self, message: str) -> None:
        """Create the error.

        Args:
            self: The error instance.
            message: The reason of the failure.

        Returns:
            None.
        """
        super().__init__(message, InstallStage.SWITCH)


# The installer holds the state of one installation and has a single entry point.
# pylint: disable-next=too-many-instance-attributes,too-few-public-methods
class FirmwareInstaller:
    """Installs one release on one device and keeps its configuration."""

    # pylint: disable-next=too-many-arguments,too-many-positional-arguments
    def __init__(
        self,
        hass: HomeAssistant,
        entry_id: str,
        client: PixelixClient,
        session: aiohttp.ClientSession,
        download_session: aiohttp.ClientSession,
        host: str,
        username: str,
        password: str,
        progress: Callable[[int], None],
    ) -> None:
        """Create the installer.

        Args:
            self: The installer instance.
            hass: The Home Assistant instance.
            entry_id: The id of the config entry of the device. It names the
                storage of the configuration backup.
            client: The client of the Pixelix REST API of the device.
            session: The HTTP session for the updater of the device.
            download_session: The HTTP session for the downloads of the
                images, which verifies certificates.
            host: The host name or IP address of the device.
            username: Web login user of the device.
            password: Web login password of the device.
            progress: Called with the progress in percent after each stage.

        Returns:
            None.
        """
        self._client = client
        self._session = session
        self._download_session = download_session
        self._host = host
        self._username = username
        self._password = password
        self._progress = progress
        self._store = BackupStore(hass, entry_id)
        self._stage = InstallStage.PREPARE
        self._updater_url: str | None = None
        self._backup_created = False
        self._switch_requested = False

    async def async_install(
        self, release: Release, target: str, device_id: str
    ) -> None:
        """Install a release on the device, or finish an interrupted update.

        The device may run Pixelix, then the update starts or, with the
        version of the release and a backup of an interrupted update, only
        the configuration is restored. The device may still run its updater
        after an interrupted update, then the installation continues with
        flashing.

        A backup which this attempt created is removed again if the attempt
        ends, even by cancellation, before the switch to the updater was
        requested, because the device still runs with its configuration.

        Args:
            self: The installer instance.
            release: The release to install.
            target: The build target of the device (its hwVersion).
            device_id: The device id, which Pixelix reported before.

        Returns:
            None.

        Raises:
            PixelixInstallError: The installation failed.
            PixelixUpdaterUnsupportedError: The updater of the device is too
                old, the device was returned to Pixelix.
            PixelixAuthError: The web login was rejected.
        """
        self._stage = InstallStage.PREPARE
        self._updater_url = None
        self._backup_created = False
        self._switch_requested = False
        succeeded = False

        try:
            await self._async_guard(self._async_run(release, target, device_id))
            succeeded = True
        finally:
            if not succeeded and self._backup_created and not self._switch_requested:
                await self._async_remove_unused_backup()

        _LOGGER.info(
            "Installed version %s on %s.", release.version, self._host
        )

    async def _async_remove_unused_backup(self) -> None:
        """Remove the backup of this attempt, which is not needed.

        A failure is logged only, it must not hide the error of the
        installation.

        Args:
            self: The installer instance.

        Returns:
            None.
        """
        try:
            await self._store.async_remove()
        except (OSError, HomeAssistantError) as err:
            _LOGGER.warning(
                "Cannot remove the unused backup of %s (%s).",
                self._host,
                type(err).__name__,
            )
        else:
            _LOGGER.debug("Removed the unused backup of %s.", self._host)

    async def _async_guard(self, work: Awaitable[None]) -> None:
        """Run the installation and report its failure with the stage.

        Args:
            self: The installer instance.
            work: The installation.

        Returns:
            None.

        Raises:
            PixelixInstallError: The installation failed.
            PixelixAuthError: The web login was rejected.
        """
        try:
            await work
        except PixelixAuthError:
            _LOGGER.warning(
                "Installation on %s failed in stage %s: the web login was rejected.",
                self._host,
                self._stage,
            )
            raise
        except PixelixError as err:
            _LOGGER.warning(
                "Installation on %s failed in stage %s (%s).",
                self._host,
                self._stage,
                type(err).__name__,
            )
            raise PixelixInstallError(
                f"The installation failed in stage {self._stage}: {err}",
                self._stage,
                self._updater_url,
            ) from err
        except PixelixInstallError as err:
            _LOGGER.warning(
                "Installation on %s failed in stage %s: %s",
                self._host,
                err.stage,
                err,
            )
            raise

    async def _async_run(
        self, release: Release, target: str, device_id: str
    ) -> None:
        """Run all stages of the installation.

        Args:
            self: The installer instance.
            release: The release to install.
            target: The build target of the device.
            device_id: The device id, which Pixelix reported before.

        Returns:
            None.

        Raises:
            PixelixInstallError: A stage failed.
            PixelixError: A request failed.
        """
        backup = await self._async_load_backup()

        if backup is not None and backup.device_id != device_id:
            raise PixelixInstallError(
                "The stored configuration backup belongs to another device.",
                InstallStage.PREPARE,
            )

        updater = await self._async_find_updater(device_id, backup)

        if updater is not None:
            if backup is None or not backup.flash_started:
                raise PixelixInstallError(
                    _NO_BACKUP_MESSAGE, InstallStage.SWITCH, updater.base_url
                )
            _LOGGER.info(
                "%s is in the PixelixUpdater, the installation continues.",
                self._host,
            )
        elif backup is not None and not backup.flash_started:
            # The device was never switched, its configuration is current.
            await self._store.async_remove()
            backup = None
            _LOGGER.debug("Removed the obsolete backup of %s.", self._host)

        # An earlier installation was interrupted after the new version started.
        if (
            updater is None
            and backup is not None
            and normalize_version(self._client.sw_version) == release.version
        ):
            self._stage = InstallStage.RESTORE
            await self._async_restore(backup.files)
            self._progress(_PROGRESS_RESTORED)
            return

        images = release.targets.get(target)

        if images is None:
            raise PixelixInstallError(
                f"Version {release.version} provides no images for {target}.",
                InstallStage.PREPARE,
                self._updater_url,
            )

        firmware = await async_download(
            self._download_session,
            images.firmware_url,
            images.firmware_sha256,
            self._updater_url,
        )
        filesystem = await async_download(
            self._download_session,
            images.filesystem_url,
            images.filesystem_sha256,
            self._updater_url,
        )

        if updater is None:
            self._progress(_PROGRESS_PREPARED)
            self._stage = InstallStage.BACKUP
            backup = await self._async_prepare_backup(backup, release, target, device_id)
            self._progress(_PROGRESS_BACKED_UP)
            self._stage = InstallStage.SWITCH
            updater = await self._async_switch_to_updater(device_id, backup)
            self._progress(_PROGRESS_IN_UPDATER)

        await self._async_flash(updater, images, firmware, filesystem)

        self._stage = InstallStage.ACTIVATE
        try:
            await updater.async_activate_app_partition()
        except PixelixConnectionError:
            # The updater may restart before its answer is sent.
            _LOGGER.info(
                "%s did not answer the activation, it is verified next.",
                self._host,
            )
        self._progress(_PROGRESS_ACTIVATED)

        self._stage = InstallStage.VERIFY
        await self._async_verify(release, device_id)
        self._progress(_PROGRESS_VERIFIED)

        self._stage = InstallStage.RESTORE
        await self._async_restore(backup.files)
        self._progress(_PROGRESS_RESTORED)

    async def _async_find_updater(
        self, device_id: str, backup: Backup | None
    ) -> PixelixUpdaterClient | None:
        """Find out whether the device runs Pixelix or is left in its updater.

        The updater answers every unknown path, therefore Pixelix requests
        may get an invalid answer instead of a connection error.

        Args:
            self: The installer instance.
            device_id: The device id, which Pixelix reported before.
            backup: The stored configuration backup, if any.

        Returns:
            None if Pixelix runs, or the client of the PixelixUpdater of the
            device.

        Raises:
            PixelixInstallError: Neither runs, or Pixelix runs on another
                device.
            PixelixError: A request failed.
        """
        try:
            reported_id = await self._client.async_get_device_id()
        except PixelixAuthError:
            raise
        except PixelixError as err:
            ip_address = backup.ip_address if backup is not None else None
            if ip_address is None:
                ip_address = await async_resolve_ipv4(self._host)
            updater = await self._async_probe_updater(ip_address, device_id)
            if updater is None:
                raise PixelixInstallError(
                    f"The device {self._host} is not reachable.",
                    InstallStage.PREPARE,
                ) from err
            self._updater_url = updater.base_url
            return updater

        if reported_id != device_id:
            raise PixelixInstallError(
                f"{self._host} is another device than the one to update.",
                InstallStage.PREPARE,
            )

        return None

    async def _async_probe_updater(
        self, ip_address: str, device_id: str
    ) -> PixelixUpdaterClient | None:
        """Check once whether the updater of the device answers.

        Args:
            self: The installer instance.
            ip_address: The IPv4 address of the device.
            device_id: The device id, which Pixelix reported before.

        Returns:
            The client of the updater, or None if no updater of this device
            answers.

        Raises:
            PixelixAuthError: The web login was rejected.
        """
        updater = self._create_updater(ip_address)

        try:
            hostname = await updater.async_get_hostname()
        except PixelixAuthError:
            raise
        except PixelixError:
            return None

        return updater if is_updater_of(hostname, device_id) else None

    async def _async_load_backup(self) -> Backup | None:
        """Read the configuration backup of an earlier installation.

        Args:
            self: The installer instance.

        Returns:
            The backup, or None if no backup is stored.

        Raises:
            PixelixInstallError: The stored backup is unreadable. It is kept
                and never overwritten.
        """
        try:
            return await self._store.async_load()
        except BackupCorruptError as err:
            raise PixelixInstallError(
                _CORRUPT_BACKUP_MESSAGE, self._stage, self._updater_url
            ) from err

    async def _async_save_backup(self, backup: Backup) -> None:
        """Store the configuration backup and check that it was written.

        Args:
            self: The installer instance.
            backup: The backup to store.

        Returns:
            None.

        Raises:
            PixelixInstallError: The backup was not stored.
        """
        try:
            await self._store.async_save(backup)
        except BackupWriteError as err:
            raise PixelixInstallError(str(err), self._stage) from err

    async def _async_prepare_backup(
        self,
        backup: Backup | None,
        release: Release,
        target: str,
        device_id: str,
    ) -> Backup:
        """Store the configuration of the device and the update, before the switch.

        The IPv4 address is stored with the backup, because the updater can
        not be found by the host name of an mDNS host. A backup of an
        interrupted update is kept, the device may already have lost its
        configuration; only its address and release are brought up to date.

        Args:
            self: The installer instance.
            backup: The backup of an interrupted update, None for a new one.
            release: The release to install.
            target: The build target of the device.
            device_id: The device id, which Pixelix reported before.

        Returns:
            The stored backup.

        Raises:
            PixelixInstallError: The backup was not stored.
            PixelixError: A request failed or the host can not be resolved.
        """
        ip_address = await async_resolve_ipv4(self._host)

        if backup is None:
            backup = Backup({}, device_id, ip_address, target, release)
            for path in await self._client.async_list_files(_CONFIG_DIRECTORY):
                backup.files[path] = await self._client.async_read_file(path)
            # From here on the store may hold a backup of this attempt.
            self._backup_created = True
            await self._async_save_backup(backup)
            _LOGGER.debug(
                "Backed up %d files of %s.", len(backup.files), self._host
            )
        elif (backup.ip_address, backup.target, backup.release) != (ip_address, target, release):
            backup.ip_address = ip_address
            backup.target = target
            backup.release = release
            await self._async_save_backup(backup)

        return backup

    async def _async_set_flash_started(self, backup: Backup, started: bool) -> None:
        """Store whether the switch to the updater was requested.

        Args:
            self: The installer instance.
            backup: The stored backup.
            started: The new value of the marker.

        Returns:
            None.

        Raises:
            PixelixInstallError: The backup was not stored.
        """
        backup.flash_started = started
        await self._async_save_backup(backup)

    async def _async_reset_flash_started(self, backup: Backup) -> None:
        """Mark the backup as obsolete again, the device was not switched.

        A failure is logged only, it must not hide the error of the
        installation. The backup then stays the record of an interrupted
        update, which the repair resolves.

        Args:
            self: The installer instance.
            backup: The stored backup.

        Returns:
            None.
        """
        try:
            await self._async_set_flash_started(backup, False)
        except PixelixInstallError:
            _LOGGER.warning(
                "Cannot reset the backup of %s, it stays marked as interrupted update.",
                self._host,
            )

    async def _async_switch_to_updater(
        self, device_id: str, backup: Backup
    ) -> PixelixUpdaterClient:
        """Restart the device into its updater and wait until it answers.

        The backup is marked before the request, because from then on the
        configuration of the device may be lost. The mark is taken back if
        Pixelix refuses the request or if the updater is too old, unless an
        earlier attempt set it.

        Args:
            self: The installer instance.
            device_id: The device id, which Pixelix reported before.
            backup: The stored configuration backup.

        Returns:
            The client of the updater.

        Raises:
            PixelixInstallError: The backup could not be stored, the updater
                did not answer in time or it belongs to another device.
            PixelixUpdaterUnsupportedError: The updater is older than v2.0.0.
            PixelixError: A request failed.
        """
        updater = self._create_updater(backup.ip_address)
        marked_before = backup.flash_started

        if not marked_before:
            await self._async_set_flash_started(backup, True)

        # A request without answer may still have switched the device.
        self._switch_requested = True
        try:
            await self._client.async_partition_change()
        except (PixelixRequestError, PixelixResponseError):
            # Pixelix answered, so it refused the switch and still runs.
            self._switch_requested = False
            if not marked_before:
                await self._async_reset_flash_started(backup)
            raise

        # The device most likely runs the updater from now on.
        self._updater_url = updater.base_url
        hostname = await self._async_poll_updater(updater, backup, marked_before)

        if not is_updater_of(hostname, device_id):
            self._updater_url = None
            raise PixelixInstallError(
                f"The PixelixUpdater at {updater.base_url} belongs to another device.",
                InstallStage.SWITCH,
            )

        return updater

    async def _async_poll_updater(
        self, updater: PixelixUpdaterClient, backup: Backup, marked_before: bool
    ) -> str:
        """Wait until the updater answers with its hostname.

        An updater older than v2.0.0 has no ``/hostname`` and answers it
        with its HTML start page. If that was the last answer when the time
        is up, the device is returned to Pixelix.

        Args:
            self: The installer instance.
            updater: The client of the updater.
            backup: The stored configuration backup.
            marked_before: Whether an earlier attempt marked the backup.

        Returns:
            The hostname of the updater.

        Raises:
            PixelixInstallError: The updater did not answer in time.
            PixelixUpdaterUnsupportedError: The updater is older than v2.0.0.
            PixelixAuthError: The web login was rejected.
        """
        legacy = False

        async def read_hostname() -> str:
            """Read the hostname and remember whether the answer was no JSON.

            Returns:
                The hostname.

            Raises:
                PixelixError: The request failed.
            """
            nonlocal legacy
            try:
                hostname = await updater.async_get_hostname()
            except PixelixResponseError:
                legacy = True
                raise
            except PixelixError:
                legacy = False
                raise
            return hostname

        try:
            return await async_poll(
                read_hostname,
                UPDATER_TIMEOUT,
                "The PixelixUpdater did not answer in time.",
                self._stage,
                self._updater_url,
            )
        except PixelixInstallError:
            if legacy:
                await self._async_leave_legacy_updater(updater, backup, marked_before)
            raise

    async def _async_leave_legacy_updater(
        self, updater: PixelixUpdaterClient, backup: Backup, marked_before: bool
    ) -> None:
        """Return the device from an updater older than v2.0.0 to Pixelix.

        Nothing was flashed, therefore the device boots its unchanged
        Pixelix with its configuration.

        Args:
            self: The installer instance.
            updater: The client of the updater.
            backup: The stored configuration backup.
            marked_before: Whether an earlier attempt marked the backup.

        Returns:
            None.

        Raises:
            PixelixUpdaterUnsupportedError: Always.
        """
        try:
            await updater.async_activate_app_partition()
        except PixelixError as err:
            _LOGGER.debug(
                "%s did not confirm the return to Pixelix (%s).",
                self._host,
                type(err).__name__,
            )

        if not marked_before:
            self._switch_requested = False
            await self._async_reset_flash_started(backup)

        self._updater_url = None
        raise PixelixUpdaterUnsupportedError(_UNSUPPORTED_UPDATER_MESSAGE.format(host=self._host))

    async def _async_flash(
        self,
        updater: PixelixUpdaterClient,
        images: FirmwareImages,
        firmware: bytes,
        filesystem: bytes,
    ) -> None:
        """Write the firmware and the filesystem image.

        Args:
            self: The installer instance.
            updater: The client of the updater.
            images: The images of the target.
            firmware: The content of the firmware image.
            filesystem: The content of the filesystem image.

        Returns:
            None.

        Raises:
            PixelixInstallError: An image does not fit into its partition.
            PixelixError: A request failed.
        """
        self._stage = InstallStage.FLASH

        for kind, content in (
            (ImageKind.FIRMWARE, firmware),
            (ImageKind.FILESYSTEM, filesystem),
        ):
            size = await updater.async_get_partition_size(kind, len(content))
            if size < len(content):
                raise PixelixInstallError(
                    f"The {kind} image ({len(content)} bytes) does not fit into its partition ({size} bytes).",
                    InstallStage.FLASH,
                    self._updater_url,
                )

        await updater.async_upload(ImageKind.FIRMWARE, _FIRMWARE_FILE, firmware)
        self._progress(_PROGRESS_FIRMWARE_UPLOADED)
        await updater.async_upload(
            ImageKind.FILESYSTEM, images.filesystem_file, filesystem
        )
        self._progress(_PROGRESS_FILESYSTEM_UPLOADED)

    async def _async_verify(self, release: Release, device_id: str) -> None:
        """Wait until the new firmware answers and check its version.

        Args:
            self: The installer instance.
            release: The installed release.
            device_id: The device id, which Pixelix reported before.

        Returns:
            None.

        Raises:
            PixelixInstallError: Pixelix did not start in time, or it runs
                on another device or with another version.
            PixelixAuthError: The web login was rejected.
        """
        reported_id = await async_poll(
            self._client.async_get_device_id,
            APP_TIMEOUT,
            "Pixelix did not start after the installation.",
            self._stage,
            self._updater_url,
        )
        version = normalize_version(self._client.sw_version)

        # Pixelix answers, therefore the device no longer runs the updater.
        self._updater_url = None

        if reported_id != device_id:
            raise PixelixInstallError(
                f"{self._host} is another device than the updated one.",
                InstallStage.VERIFY,
            )

        if version != release.version:
            raise PixelixInstallError(
                f"The device runs version {version} instead of {release.version}.",
                InstallStage.VERIFY,
            )

    async def _async_restore(self, backup: dict[str, bytes]) -> None:
        """Write the backed up configuration and restart the device.

        The backup is removed from the storage afterwards.

        Args:
            self: The installer instance.
            backup: The content of the backed up files by path.

        Returns:
            None.

        Raises:
            PixelixError: A request failed.
        """
        await self._client.async_delete_files(_CONFIG_DELETE_PATTERN)

        for path, content in backup.items():
            await self._client.async_write_file(path, content)

        await self._client.async_restart()
        await self._store.async_remove()
        _LOGGER.debug("Restored %d files of %s.", len(backup), self._host)

    def _create_updater(self, ip_address: str) -> PixelixUpdaterClient:
        """Create the client of the updater of the device.

        Args:
            self: The installer instance.
            ip_address: The IPv4 address of the device.

        Returns:
            The client.
        """
        return PixelixUpdaterClient(
            self._session, ip_address, self._username, self._password
        )


###############################################################################
# Functions
###############################################################################


async def async_download(
    session: aiohttp.ClientSession,
    url: str,
    sha256: str,
    updater_url: str | None = None,
) -> bytes:
    """Download an image and check its hash.

    Args:
        session: The HTTP session for the download, which verifies
            certificates.
        url: The URL of the image.
        sha256: The expected SHA-256 as hex string.
        updater_url: The URL of the web interface of the PixelixUpdater,
            which a failure reports, if the device may run it.

    Returns:
        The content of the image.

    Raises:
        PixelixInstallError: The download failed or the hash differs.
    """
    try:
        async with asyncio.timeout(DOWNLOAD_TIMEOUT):
            async with session.get(url) as response:
                status = response.status
                content = await response.read()
    except (aiohttp.ClientError, TimeoutError) as err:
        raise PixelixInstallError(
            f"The download of {url} failed.",
            InstallStage.PREPARE,
            updater_url,
        ) from err

    if status != HTTPStatus.OK:
        raise PixelixInstallError(
            f"The download of {url} failed with HTTP {status}.",
            InstallStage.PREPARE,
            updater_url,
        )

    if hashlib.sha256(content).hexdigest() != sha256.lower():
        raise PixelixInstallError(
            f"The image {url} does not match its checksum.",
            InstallStage.PREPARE,
            updater_url,
        )

    return content


async def async_poll(
    attempt: Callable[[], Awaitable[_T]],
    timeout: float,
    message: str,
    stage: InstallStage,
    updater_url: str | None = None,
) -> _T:
    """Repeat a request until it succeeds or the time is up.

    The device restarts meanwhile, therefore every error except a
    rejected web login is expected. An attempt which gets an answer, but
    not the expected one, raises a PixelixError to be repeated.

    Args:
        attempt: Sends the request.
        timeout: The time limit in seconds.
        message: The reason of the error after the time limit.
        stage: The stage of the installation, which the error reports.
        updater_url: The URL of the web interface of the PixelixUpdater,
            which the error reports, if the device may run it.

    Returns:
        The result of the first successful request.

    Raises:
        PixelixInstallError: The time is up.
        PixelixAuthError: The web login was rejected.
    """
    deadline = time.monotonic() + timeout

    while True:
        await asyncio.sleep(POLL_INTERVAL)
        try:
            return await attempt()
        except PixelixAuthError:
            raise
        except PixelixError as err:
            if deadline <= time.monotonic():
                raise PixelixInstallError(message, stage, updater_url) from err
