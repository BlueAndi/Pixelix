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
import base64
import hashlib
import logging
import socket
import time
from collections.abc import Awaitable, Callable
from dataclasses import dataclass
from enum import StrEnum
from http import HTTPStatus
from typing import Any

# Home Assistant and its libraries are provided by the HA runtime only.
# pylint: disable=import-error
import aiohttp
from homeassistant.core import HomeAssistant
from homeassistant.exceptions import HomeAssistantError
from homeassistant.helpers.storage import Store

from .api import (
    PixelixAuthError,
    PixelixClient,
    PixelixConnectionError,
    PixelixError,
)
from .catalog import FirmwareImages, Release, normalize_version
from .const import (
    APP_TIMEOUT,
    DOWNLOAD_TIMEOUT,
    POLL_INTERVAL,
    UPDATER_TIMEOUT,
)
from .updater_api import ImageKind, PixelixUpdaterClient

###############################################################################
# Variables
###############################################################################
# Neither the web login nor a file or image content is ever logged.
_LOGGER = logging.getLogger(__name__)

_STORAGE_VERSION = 1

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
    "The device is in the PixelixUpdater and no configuration backup exists. "
    "Return to Pixelix in the updater web interface first."
)

_CORRUPT_BACKUP_MESSAGE = (
    "The stored configuration backup is unreadable. It is kept unchanged, "
    "check the Home Assistant storage or restore the configuration manually."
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


@dataclass
class _Backup:
    """The configuration of a device, stored during an installation.

    The storage holds ``{"files": {<path>: <base64>}, "device_id": <id>,
    "ip_address": <ipv4>}``; the address is stored before the switch to the
    updater.
    """

    files: dict[str, bytes]
    device_id: str
    ip_address: str | None = None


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
            session: The HTTP session for the downloads and the updater.
            host: The host name or IP address of the device.
            username: Web login user of the device.
            password: Web login password of the device.
            progress: Called with the progress in percent after each stage.

        Returns:
            None.
        """
        self._client = client
        self._session = session
        self._host = host
        self._username = username
        self._password = password
        self._progress = progress
        self._store: Store[dict[str, Any]] = Store(
            hass, _STORAGE_VERSION, f"pixelix.backup.{entry_id}"
        )
        self._stage = InstallStage.PREPARE
        self._updater_url: str | None = None
        self._backup_created = False
        self._switch_requested = False

    async def async_install(
        self, release: Release, target: str, device_id: str
    ) -> None:
        """Install a release on the device.

        A backup which this attempt created is removed again if the attempt
        fails before the switch to the updater was requested, because the
        device still runs with its configuration. An older backup is kept.

        Args:
            self: The installer instance.
            release: The release to install.
            target: The build target of the device (its hwVersion).
            device_id: The device id, which Pixelix reported before.

        Returns:
            None.

        Raises:
            PixelixInstallError: The installation failed.
            PixelixAuthError: The web login was rejected.
        """
        self._stage = InstallStage.PREPARE
        self._updater_url = None
        self._backup_created = False
        self._switch_requested = False

        try:
            await self._async_guard(self._async_run(release, target, device_id))
        except (PixelixInstallError, PixelixAuthError):
            if self._backup_created and not self._switch_requested:
                await self._store.async_remove()
                _LOGGER.debug("Removed the unused backup of %s.", self._host)
            raise

        _LOGGER.info(
            "Installed version %s on %s.", release.version, self._host
        )

    async def async_restore_backup(self) -> bool:
        """Restore a stored configuration backup, e.g. after a failed restore.

        Args:
            self: The installer instance.

        Returns:
            True if a backup was restored, False if none is stored.

        Raises:
            PixelixInstallError: The backup is unreadable or the restore
                failed.
            PixelixAuthError: The web login was rejected.
        """
        self._stage = InstallStage.RESTORE
        self._updater_url = None

        return await self._async_guard(self._async_restore_stored())

    async def _async_guard(self, work: Awaitable[bool]) -> bool:
        """Run a step and report its failure with the stage.

        Args:
            self: The installer instance.
            work: The step to run.

        Returns:
            The result of the step.

        Raises:
            PixelixInstallError: The step failed.
            PixelixAuthError: The web login was rejected.
        """
        try:
            return await work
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

    async def _async_restore_stored(self) -> bool:
        """Restore the stored configuration backup, if there is one.

        Args:
            self: The installer instance.

        Returns:
            True if a backup was restored, False if none is stored.

        Raises:
            PixelixInstallError: The backup is unreadable.
            PixelixError: A request failed.
        """
        backup = await self._async_load_backup()

        if backup is None:
            return False

        if await self._client.async_get_device_id() != backup.device_id:
            raise PixelixInstallError(
                f"The configuration backup belongs to another device than {self._host}.",
                InstallStage.RESTORE,
            )

        await self._async_restore(backup.files)

        return True

    async def _async_run(
        self, release: Release, target: str, device_id: str
    ) -> bool:
        """Run all stages of the installation.

        Args:
            self: The installer instance.
            release: The release to install.
            target: The build target of the device.
            device_id: The device id, which Pixelix reported before.

        Returns:
            True.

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

        # An earlier installation failed in the restore, finish it.
        if (
            updater is None
            and backup is not None
            and normalize_version(self._client.sw_version) == release.version
        ):
            self._stage = InstallStage.RESTORE
            await self._async_restore(backup.files)
            self._progress(_PROGRESS_RESTORED)
            return True

        images = release.targets.get(target)

        if images is None:
            raise PixelixInstallError(
                f"Version {release.version} provides no images for {target}.",
                InstallStage.PREPARE,
                self._updater_url,
            )

        firmware = await self._async_download(
            images.firmware_url, images.firmware_sha256
        )
        filesystem = await self._async_download(
            images.filesystem_url, images.filesystem_sha256
        )

        if updater is None or backup is None:
            self._progress(_PROGRESS_PREPARED)
            self._stage = InstallStage.BACKUP
            if backup is None:
                backup = await self._async_backup(device_id)
            self._progress(_PROGRESS_BACKED_UP)
            self._stage = InstallStage.SWITCH
            updater = await self._async_switch_to_updater(device_id, backup)
            self._progress(_PROGRESS_IN_UPDATER)

        await self._async_flash(updater, images, firmware, filesystem)

        self._stage = InstallStage.ACTIVATE
        await updater.async_activate_app_partition()
        self._progress(_PROGRESS_ACTIVATED)

        self._stage = InstallStage.VERIFY
        await self._async_verify(release, device_id)
        self._progress(_PROGRESS_VERIFIED)

        self._stage = InstallStage.RESTORE
        await self._async_restore(backup.files)
        self._progress(_PROGRESS_RESTORED)

        return True

    async def _async_find_updater(
        self, device_id: str, backup: _Backup | None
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
            device, where the installation continues with flashing.

        Raises:
            PixelixInstallError: Neither runs, Pixelix runs on another
                device, or the updater runs and no backup is stored.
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
            if backup is None:
                raise PixelixInstallError(
                    _NO_BACKUP_MESSAGE, InstallStage.SWITCH, updater.base_url
                ) from err
            _LOGGER.info(
                "%s is in the PixelixUpdater, the installation continues.",
                self._host,
            )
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

        return updater if _is_updater_of(hostname, device_id) else None

    async def _async_download(self, url: str, sha256: str) -> bytes:
        """Download an image and check its hash.

        Args:
            self: The installer instance.
            url: The URL of the image.
            sha256: The expected SHA-256 as hex string.

        Returns:
            The content of the image.

        Raises:
            PixelixInstallError: The download failed or the hash differs.
        """
        try:
            async with asyncio.timeout(DOWNLOAD_TIMEOUT):
                async with self._session.get(url) as response:
                    status = response.status
                    content = await response.read()
        except (aiohttp.ClientError, TimeoutError) as err:
            raise PixelixInstallError(
                f"The download of {url} failed.",
                InstallStage.PREPARE,
                self._updater_url,
            ) from err

        if status != HTTPStatus.OK:
            raise PixelixInstallError(
                f"The download of {url} failed with HTTP {status}.",
                InstallStage.PREPARE,
                self._updater_url,
            )

        if hashlib.sha256(content).hexdigest() != sha256.lower():
            raise PixelixInstallError(
                f"The image {url} does not match its checksum.",
                InstallStage.PREPARE,
                self._updater_url,
            )

        return content

    async def _async_load_backup(self) -> _Backup | None:
        """Read the configuration backup of an earlier installation.

        Args:
            self: The installer instance.

        Returns:
            The backup, or None if no backup is stored.

        Raises:
            PixelixInstallError: The stored backup is unreadable. It is kept
                and never overwritten.
        """
        data = await self._store.async_load()

        if data is None:
            return None

        files = data.get("files") if isinstance(data, dict) else None
        device_id = data.get("device_id") if isinstance(data, dict) else None
        ip_address = data.get("ip_address") if isinstance(data, dict) else None

        try:
            if (
                not isinstance(files, dict)
                or not isinstance(device_id, str)
                or not device_id
                or not isinstance(ip_address, str | None)
            ):
                raise ValueError("The backup has an invalid format.")
            return _Backup(
                {
                    str(path): base64.b64decode(content, validate=True)
                    for path, content in files.items()
                },
                device_id,
                ip_address,
            )
        except (ValueError, TypeError) as err:
            raise PixelixInstallError(
                _CORRUPT_BACKUP_MESSAGE, self._stage, self._updater_url
            ) from err

    async def _async_save_backup(self, backup: _Backup) -> None:
        """Store the configuration backup and check that it was written.

        The storage only logs a failed write, therefore the backup is read
        back.

        Args:
            self: The installer instance.
            backup: The backup to store.

        Returns:
            None.

        Raises:
            PixelixInstallError: The backup was not stored.
        """
        data: dict[str, Any] = {
            "files": {
                path: base64.b64encode(content).decode("ascii")
                for path, content in backup.files.items()
            },
            "device_id": backup.device_id,
        }

        if backup.ip_address is not None:
            data["ip_address"] = backup.ip_address

        await self._store.async_save(data)

        if await self._store.async_load() != data:
            raise PixelixInstallError(
                "The configuration backup could not be stored in Home Assistant.",
                self._stage,
            )

    async def _async_backup(self, device_id: str) -> _Backup:
        """Read the configuration of the device and store it.

        Args:
            self: The installer instance.
            device_id: The device id, which Pixelix reported before.

        Returns:
            The backup.

        Raises:
            PixelixInstallError: The backup was not stored.
            PixelixError: A request failed.
        """
        backup = _Backup({}, device_id)

        for path in await self._client.async_list_files(_CONFIG_DIRECTORY):
            backup.files[path] = await self._client.async_read_file(path)

        # From here on the store may hold a backup of this attempt.
        self._backup_created = True
        await self._async_save_backup(backup)
        _LOGGER.debug(
            "Backed up %d files of %s.", len(backup.files), self._host
        )

        return backup

    async def _async_switch_to_updater(
        self, device_id: str, backup: _Backup
    ) -> PixelixUpdaterClient:
        """Restart the device into its updater and wait until it answers.

        The IPv4 address is stored with the backup first, because the
        updater can not be found by the host name of an mDNS host.

        Args:
            self: The installer instance.
            device_id: The device id, which Pixelix reported before.
            backup: The stored configuration backup.

        Returns:
            The client of the updater.

        Raises:
            PixelixInstallError: The backup could not be stored, the updater
                did not answer in time or it belongs to another device.
            PixelixError: A request failed.
        """
        ip_address = await async_resolve_ipv4(self._host)
        updater = self._create_updater(ip_address)

        if backup.ip_address != ip_address:
            self._stage = InstallStage.BACKUP
            backup.ip_address = ip_address
            await self._async_save_backup(backup)
            self._stage = InstallStage.SWITCH

        # A failed request may still have switched the device.
        self._switch_requested = True
        await self._client.async_partition_change()
        # The device most likely runs the updater from now on.
        self._updater_url = updater.base_url
        hostname = await self._async_poll(
            updater.async_get_hostname,
            UPDATER_TIMEOUT,
            "The PixelixUpdater did not answer in time.",
        )

        if not _is_updater_of(hostname, device_id):
            self._updater_url = None
            raise PixelixInstallError(
                f"The PixelixUpdater at {updater.base_url} belongs to another device.",
                InstallStage.SWITCH,
            )

        return updater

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
        reported_id = await self._async_poll(
            self._client.async_get_device_id,
            APP_TIMEOUT,
            "Pixelix did not start after the installation.",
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

    async def _async_poll(
        self,
        attempt: Callable[[], Awaitable[str]],
        timeout: float,
        message: str,
    ) -> str:
        """Repeat a request until it succeeds or the time is up.

        The device restarts meanwhile, therefore every error except a
        rejected web login is expected.

        Args:
            self: The installer instance.
            attempt: Sends the request.
            timeout: The time limit in seconds.
            message: The reason of the error after the time limit.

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
                    raise PixelixInstallError(
                        message, self._stage, self._updater_url
                    ) from err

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


def _is_updater_of(hostname: str, device_id: str) -> bool:
    """Check whether an updater runs on the device with the device id.

    Args:
        hostname: The hostname of the updater.
        device_id: The device id, which Pixelix reported before.

    Returns:
        True if the hostname ends with the last 8 characters of the id.
    """
    return hostname.lower().endswith(f"-{device_id[-8:].lower()}")


async def async_resolve_ipv4(host: str) -> str:
    """Resolve the host of a device to its IPv4 address.

    The PixelixUpdater does not announce itself via mDNS, therefore the
    address is resolved while Pixelix still runs.

    Args:
        host: The host name or IP address of the device.

    Returns:
        The first IPv4 address of the host.

    Raises:
        PixelixConnectionError: The host can not be resolved.
    """
    try:
        addresses = await asyncio.get_running_loop().getaddrinfo(
            host, None, family=socket.AF_INET
        )
    except OSError as err:
        raise PixelixConnectionError(f"Cannot resolve {host}.") from err

    if not addresses:
        raise PixelixConnectionError(f"Cannot resolve {host}.")

    return str(addresses[0][4][0])
