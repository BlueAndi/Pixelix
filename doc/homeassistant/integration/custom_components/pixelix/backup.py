"""Configuration backup, which records a firmware update in progress."""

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
import base64
from dataclasses import dataclass
from typing import Any

# Home Assistant is provided by the HA runtime only.
# pylint: disable=import-error
from homeassistant.core import HomeAssistant
from homeassistant.exceptions import HomeAssistantError
from homeassistant.helpers.storage import Store

from .catalog import FirmwareImages, Release

###############################################################################
# Variables
###############################################################################
_STORAGE_VERSION = 1

# The fields of the release in the storage, all of them are strings.
_RELEASE_FIELDS = (
    "version",
    "tag",
    "firmware_url",
    "firmware_sha256",
    "filesystem_file",
    "filesystem_url",
    "filesystem_sha256",
)

###############################################################################
# Classes
###############################################################################


# Its methods come from the Home Assistant base class, which the lint job of the CI does not install.
# pylint: disable-next=too-few-public-methods
class BackupCorruptError(HomeAssistantError):
    """The stored backup has an invalid format. It is kept unchanged."""


# Its methods come from the Home Assistant base class, which the lint job of the CI does not install.
# pylint: disable-next=too-few-public-methods
class BackupWriteError(HomeAssistantError):
    """The backup could not be stored."""


# The backup is the persistent record of one update, it has one field per fact.
# pylint: disable-next=too-many-instance-attributes
@dataclass
class Backup:
    """The configuration of a device and the update which it belongs to.

    A backup with ``flash_started`` is the record of an interrupted update:
    the switch to the PixelixUpdater was requested, so the configuration of
    the device may be lost and only this backup holds it.
    """

    files: dict[str, bytes]
    device_id: str
    ip_address: str
    target: str
    release: Release
    flash_started: bool = False

    @property
    def images(self) -> FirmwareImages:
        """Get the images of the release for the target of the device.

        Args:
            self: The backup instance.

        Returns:
            The images.
        """
        return self.release.targets[self.target]


class BackupStore:
    """The storage of the configuration backup of one config entry."""

    def __init__(self, hass: HomeAssistant, entry_id: str) -> None:
        """Create the storage.

        Args:
            self: The storage instance.
            hass: The Home Assistant instance.
            entry_id: The id of the config entry, which names the storage.

        Returns:
            None.
        """
        self._store: Store[dict[str, Any]] = Store(
            hass, _STORAGE_VERSION, f"pixelix.backup.{entry_id}"
        )

    async def async_load(self) -> Backup | None:
        """Read the backup.

        Args:
            self: The storage instance.

        Returns:
            The backup, or None if no backup is stored.

        Raises:
            BackupCorruptError: The stored backup is unreadable. It is kept
                and never overwritten.
        """
        data = await self._store.async_load()

        if data is None:
            return None

        try:
            return _from_storage(data)
        except (ValueError, TypeError, KeyError) as err:
            raise BackupCorruptError("The stored configuration backup is unreadable.") from err

    async def async_load_pending(self) -> Backup | None:
        """Read the backup of an interrupted update.

        Args:
            self: The storage instance.

        Returns:
            The backup if the switch to the updater was requested, None
            without backup or if the backup is obsolete.

        Raises:
            BackupCorruptError: The stored backup is unreadable.
        """
        backup = await self.async_load()

        return backup if backup is not None and backup.flash_started else None

    async def async_save(self, backup: Backup) -> None:
        """Store the backup and check that it was written.

        The storage only logs a failed write, therefore the backup is read
        back.

        Args:
            self: The storage instance.
            backup: The backup to store.

        Returns:
            None.

        Raises:
            BackupWriteError: The backup was not stored.
        """
        data = _to_storage(backup)

        await self._store.async_save(data)

        if await self._store.async_load() != data:
            raise BackupWriteError("The configuration backup could not be stored in Home Assistant.")

    async def async_remove(self) -> None:
        """Remove the backup.

        Args:
            self: The storage instance.

        Returns:
            None.
        """
        await self._store.async_remove()


###############################################################################
# Functions
###############################################################################


def _to_storage(backup: Backup) -> dict[str, Any]:
    """Convert a backup into the format of the storage.

    Args:
        backup: The backup.

    Returns:
        The data of the storage.
    """
    images = backup.images

    return {
        "files": {
            path: base64.b64encode(content).decode("ascii")
            for path, content in backup.files.items()
        },
        "ip_address": backup.ip_address,
        "device_id": backup.device_id,
        "target": backup.target,
        "release": {
            "version": backup.release.version,
            "tag": backup.release.tag,
            "firmware_url": images.firmware_url,
            "firmware_sha256": images.firmware_sha256,
            "filesystem_file": images.filesystem_file,
            "filesystem_url": images.filesystem_url,
            "filesystem_sha256": images.filesystem_sha256,
        },
        "flash_started": backup.flash_started,
    }


def _from_storage(data: Any) -> Backup:
    """Read a backup from the format of the storage.

    A backup without the release, the target or the marker of the started
    flash is of an earlier development version and counts as corrupt.

    Args:
        data: The data of the storage.

    Returns:
        The backup.

    Raises:
        ValueError: The data has an invalid format or content.
        TypeError: A value has an invalid type.
    """
    if not isinstance(data, dict):
        raise ValueError("The backup is no object.")

    files = data.get("files")
    release = data.get("release")
    texts = [data.get(name) for name in ("device_id", "ip_address", "target")]

    if not isinstance(files, dict) or not isinstance(release, dict):
        raise ValueError("The backup has no files or no release.")

    texts += [release.get(name) for name in _RELEASE_FIELDS]

    if not all(isinstance(text, str) and text for text in texts):
        raise ValueError("The backup misses a text field.")

    if not isinstance(data.get("flash_started"), bool):
        raise ValueError("The backup has no marker of the started flash.")

    target = data["target"]

    return Backup(
        files={
            str(path): base64.b64decode(content, validate=True)
            for path, content in files.items()
        },
        device_id=data["device_id"],
        ip_address=data["ip_address"],
        target=target,
        release=Release(
            release["version"],
            release["tag"],
            False,
            {
                target: FirmwareImages(
                    release["firmware_url"],
                    release["firmware_sha256"],
                    release["filesystem_file"],
                    release["filesystem_url"],
                    release["filesystem_sha256"],
                )
            },
        ),
        flash_started=data["flash_started"],
    )
