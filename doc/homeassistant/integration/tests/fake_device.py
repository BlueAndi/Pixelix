"""Simulated Pixelix device with its PixelixUpdater for the installer tests."""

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
import hashlib
from contextlib import AbstractContextManager
from fnmatch import fnmatch
from http import HTTPStatus
from posixpath import dirname
from typing import Any
from unittest.mock import AsyncMock, patch

# Home Assistant is provided by the test environment only.
# pylint: disable=import-error
import aiohttp
from homeassistant.core import HomeAssistant
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from homeassistant.util.file import WriteError
from pytest_homeassistant_custom_component.test_util.aiohttp import (
    AiohttpClientMocker,
    AiohttpClientMockResponse,
)
from yarl import URL

from custom_components.pixelix.api import PixelixClient
from custom_components.pixelix.catalog import FirmwareImages, Release
from custom_components.pixelix.const import CATALOG_URL, REST_API_PATH
from custom_components.pixelix.installer import FirmwareInstaller
from custom_components.pixelix.updater_api import ImageKind

from .helpers import HOST_A, PASSWORD, USERNAME, form_fields

###############################################################################
# Variables
###############################################################################
ENTRY_ID = "entry_a"
STORE_KEY = f"pixelix.backup.{ENTRY_ID}"

# The build target of the simulated device.
TARGET = "ulanzi-tc001-LED-32x8"

# Versions before and after the installation.
OLD_SW_VERSION = "v10.0.0"
NEW_SW_VERSION = "v11.0.0"

# The images of the release, which is installed.
FIRMWARE_IMAGE = bytes(range(256)) * 8
FILESYSTEM_IMAGE = b"\x00littlefs" * 256

# The configuration of a freshly flashed filesystem.
DEFAULT_FILES = {"/configuration/defaults.json": b"{}"}

# Entries per page of a file listing of the firmware.
_PAGE_SIZE = 15

# The routes of the Pixelix REST API and of the PixelixUpdater.
_APP_ROUTES = (
    ("get", "/device"),
    ("get", "/fs"),
    ("get", "/fs/file"),
    ("post", "/fs/file"),
    ("delete", "/fs/file"),
    ("post", "/partitionChange"),
    ("post", "/restart"),
)
_UPDATER_ROUTES = (
    ("get", "/hostname"),
    ("get", "/partitionSize"),
    ("post", "/upload.html"),
    ("get", "/activateAppPartition"),
    ("get", "/change-partition"),
)

###############################################################################
# Classes
###############################################################################


# The simulated device is a state holder, which the tests change directly.
# pylint: disable-next=too-many-instance-attributes,too-few-public-methods
class FakeDevice:
    """A Pixelix device, which runs either Pixelix, the updater or nothing."""

    def __init__(
        self,
        aioclient_mock: AiohttpClientMocker,
        app_base_url: str = "http://192.168.1.50",
        updater_base_url: str = "http://192.168.1.50",
    ) -> None:
        """Create the device and register its URLs at the HTTP mock.

        Args:
            self: The device instance.
            aioclient_mock: The HTTP client mock.
            app_base_url: The URL under which Pixelix answers.
            updater_base_url: The URL under which the PixelixUpdater answers.

        Returns:
            None.
        """
        self._mock = aioclient_mock
        self.mode = "app"
        self.files: dict[str, bytes] = {}
        self.sw_version = OLD_SW_VERSION
        self.activated_sw_version = NEW_SW_VERSION
        self.device_id = "112233445566"
        self.updater_hostname = "pixelix-AAAAAAAA-33445566"
        self.partition_sizes = {
            ImageKind.FIRMWARE: 0x1B0000,
            ImageKind.FILESYSTEM: 0x160000,
        }
        self.uploads: list[tuple[str, bytes]] = []
        self.restarts = 0
        self.fail_upload_code: str | None = None
        self.answers_in_updater = True
        self.boot_failures = 0
        # An updater older than v2.0.0 has neither /hostname nor /partitionSize.
        self.legacy_updater = False
        # False: the device does not come up after the activation.
        self.boots_after_activate = True
        # True: the activation switches, but its answer gets lost.
        self.activate_connection_error = False
        self._flashed_version: str | None = None
        self._refusals = 0
        self._same_server = URL(app_base_url).origin() == URL(updater_base_url).origin()

        for method, path in _APP_ROUTES:
            aioclient_mock.request(
                method,
                f"{app_base_url}{REST_API_PATH}{path}",
                side_effect=self._async_handle_app,
            )

        for method, path in _UPDATER_ROUTES:
            aioclient_mock.request(
                method,
                f"{updater_base_url}{path}",
                side_effect=self._async_handle_updater,
            )

    async def _async_handle_app(
        self, method: str, url: URL, data: Any
    ) -> AiohttpClientMockResponse:
        """Answer a request to the Pixelix REST API.

        Args:
            self: The device instance.
            method: The HTTP method.
            url: The requested URL including the URL parameters.
            data: The request body.

        Returns:
            The answer of Pixelix, or a connection error if Pixelix does not
            run.
        """
        route = (method.lower(), url.path.removeprefix(REST_API_PATH))
        result: Any = None

        if self._is_booting():
            return _unreachable(method, url)

        # The updater redirects every unknown path to its HTML start page.
        if self.mode == "updater" and self.answers_in_updater and self._same_server:
            return AiohttpClientMockResponse(
                method,
                url,
                text="<!DOCTYPE html><html><body>PixelixUpdater</body></html>",
                headers={"Content-Type": "text/html"},
            )

        if self.mode != "app":
            return _unreachable(method, url)

        if route == ("get", "/device"):
            result = {
                "device": {
                    "id": self.device_id,
                    "name": "pixelix-AAAAAAAA",
                    "swVersion": self.sw_version,
                    "hwVersion": TARGET,
                }
            }
        elif route == ("get", "/fs"):
            result = self._list(url.query["dir"], int(url.query["page"]))
        elif route == ("get", "/fs/file"):
            return AiohttpClientMockResponse(
                method, url, response=self.files[url.query["path"]]
            )
        elif route == ("post", "/fs/file"):
            _, path, content = form_fields(data)[0]
            assert path is not None
            self.files[path] = content
        elif route == ("delete", "/fs/file"):
            pattern = url.query["path"]
            self.files = {
                path: content
                for path, content in self.files.items()
                if not fnmatch(path, pattern)
            }
        elif route == ("post", "/partitionChange"):
            self.mode = "updater"
            self._refusals = self.boot_failures
        else:
            self.restarts += 1

        return AiohttpClientMockResponse(
            method, url, json={"status": "ok", "data": {} if result is None else result}
        )

    async def _async_handle_updater(
        self, method: str, url: URL, data: Any
    ) -> AiohttpClientMockResponse:
        """Answer a request to the PixelixUpdater.

        Args:
            self: The device instance.
            method: The HTTP method.
            url: The requested URL.
            data: The request body.

        Returns:
            The answer of the updater, or a connection error if the updater
            does not run or does not answer.
        """
        headers = self._mock.mock_calls[-1][3]
        result: dict[str, Any] = {"message": "Done."}

        if self._is_booting() or self.mode != "updater" or not self.answers_in_updater:
            return _unreachable(method, url)

        # An updater older than v2.0.0 returns to the application with
        # /change-partition and answers it with plain text.
        if self.legacy_updater and url.path == "/change-partition":
            self._activate()
            return AiohttpClientMockResponse(method, url, text="Partition switched. Restarting...")

        # The updater redirects every unknown path to its HTML start page.
        legacy_unknown = ("/hostname", "/partitionSize", "/activateAppPartition")
        if url.path == "/change-partition" or (self.legacy_updater and url.path in legacy_unknown):
            return AiohttpClientMockResponse(
                method,
                url,
                text="<!DOCTYPE html><html><body>PixelixUpdater</body></html>",
                headers={"Content-Type": "text/html"},
            )

        if url.path == "/hostname":
            result["hostname"] = self.updater_hostname
        elif url.path == "/partitionSize":
            kind = (
                ImageKind.FIRMWARE
                if "X-File-Size-Firmware" in headers
                else ImageKind.FILESYSTEM
            )
            result["size"] = self.partition_sizes[kind]
        elif url.path == "/upload.html":
            if self.fail_upload_code is not None:
                return AiohttpClientMockResponse(
                    method,
                    url,
                    status=HTTPStatus.INTERNAL_SERVER_ERROR,
                    json={
                        "error": {
                            "code": self.fail_upload_code,
                            "message": "Upload failed.",
                        }
                    },
                )
            name, _, content = form_fields(data)[0]
            self.uploads.append((name, content))
            # Writing the filesystem image replaces the configuration.
            if name == "firmware.bin":
                self._flashed_version = self.activated_sw_version
            else:
                self.files = dict(DEFAULT_FILES)
        else:
            self._activate()
            if self.activate_connection_error:
                return _unreachable(method, url)

        return AiohttpClientMockResponse(method, url, json={"data": result})

    def _activate(self) -> None:
        """Boot the application partition, with the new firmware if one was written.

        Args:
            self: The device instance.

        Returns:
            None.
        """
        self.mode = "app" if self.boots_after_activate else "off"
        self._refusals = self.boot_failures

        if self._flashed_version is not None:
            self.sw_version = self._flashed_version
            self._flashed_version = None

    def _is_booting(self) -> bool:
        """Refuse a request while the device restarts.

        After each switch of the partition, the device refuses the number
        of requests given by ``boot_failures``.

        Args:
            self: The device instance.

        Returns:
            True if the request is refused.
        """
        booting = self.mode == "off" or 0 < self._refusals

        if 0 < self._refusals:
            self._refusals -= 1

        return booting

    def _list(self, directory: str, page: int) -> list[dict[str, Any]]:
        """List one page of the files in a directory.

        Args:
            self: The device instance.
            directory: The absolute path of the directory.
            page: The number of the page, beginning with 0.

        Returns:
            The entries of the page, empty after the last one.
        """
        names = sorted(
            path for path in self.files if dirname(path) == directory
        )
        start = page * _PAGE_SIZE

        return [
            {"name": name, "size": len(self.files[name]), "type": "file"}
            for name in names[start:start + _PAGE_SIZE]
        ]


###############################################################################
# Functions
###############################################################################


def _unreachable(method: str, url: URL) -> AiohttpClientMockResponse:
    """Create the answer of a device which does not listen.

    Args:
        method: The HTTP method.
        url: The requested URL.

    Returns:
        A mocked response, which raises a connection error.
    """
    return AiohttpClientMockResponse(
        method, url, exc=aiohttp.ClientConnectionError("Connection refused.")
    )


def _sha256(content: bytes) -> str:
    """Calculate the hash of an image.

    Args:
        content: The content of the image.

    Returns:
        The SHA-256 as lower case hex string.
    """
    return hashlib.sha256(content).hexdigest()


def make_release(version: str = "11.0.0", target: str = TARGET) -> Release:
    """Create a release with the test images for one target.

    Args:
        version: The version of the release without a leading ``v``.
        target: The build target which the release provides images for.

    Returns:
        The release.
    """
    base_url = f"{CATALOG_URL}firmware/v{version}/{target}/"

    return Release(
        version,
        f"v{version}",
        False,
        {
            target: FirmwareImages(
                f"{base_url}firmware.bin",
                _sha256(FIRMWARE_IMAGE),
                "littlefs.bin",
                f"{base_url}littlefs.bin",
                _sha256(FILESYSTEM_IMAGE),
            )
        },
    )


def mock_catalog_images(
    aioclient_mock: AiohttpClientMocker,
    release: Release,
    firmware: bytes = FIRMWARE_IMAGE,
    filesystem: bytes = FILESYSTEM_IMAGE,
) -> None:
    """Serve the images of all targets of a release.

    Args:
        aioclient_mock: The HTTP client mock.
        release: The release whose images are served.
        firmware: The served content of the firmware images. Content other
            than the test image does not match the hash of the release.
        filesystem: The served content of the filesystem images.

    Returns:
        None.
    """
    for images in release.targets.values():
        aioclient_mock.get(images.firmware_url, content=firmware)
        aioclient_mock.get(images.filesystem_url, content=filesystem)


def create_installer(
    hass: HomeAssistant,
    progress: list[int],
    client: PixelixClient | None = None,
    host: str = HOST_A,
) -> FirmwareInstaller:
    """Create an installer for the test device.

    Args:
        hass: The Home Assistant instance.
        progress: The list which collects the reported progress.
        client: The client of the device, or None for one which talks plain
            HTTP to the test address.
        host: The host of the device, as the config entry holds it.

    Returns:
        The installer.
    """
    session = async_get_clientsession(hass)

    if client is None:
        client = PixelixClient(session, HOST_A, 80, USERNAME, PASSWORD)

    return FirmwareInstaller(
        hass,
        ENTRY_ID,
        client,
        session,
        session,
        host,
        USERNAME,
        PASSWORD,
        progress.append,
    )


# The backup mirrors the storage format, therefore it has many fields.
# pylint: disable-next=too-many-arguments
def backup_data(
    files: dict[str, bytes],
    ip_address: str = HOST_A,
    device_id: str = "112233445566",
    *,
    flash_started: bool = True,
    release: Release | None = None,
    target: str = TARGET,
) -> dict[str, Any]:
    """Build the stored data of a configuration backup.

    Args:
        files: The content of the backed up files by path.
        ip_address: The stored IPv4 address of the device.
        device_id: The id of the device which the backup belongs to.
        flash_started: Whether the switch to the updater was requested.
        release: The release which is installed, the test release if None.
        target: The build target of the device.

    Returns:
        The data of the storage.
    """
    release = release or make_release()
    images = release.targets[target]

    return {
        "files": {
            path: base64.b64encode(content).decode("ascii")
            for path, content in files.items()
        },
        "ip_address": ip_address,
        "device_id": device_id,
        "target": target,
        "release": {
            "version": release.version,
            "tag": release.tag,
            "firmware_url": images.firmware_url,
            "firmware_sha256": images.firmware_sha256,
            "filesystem_file": images.filesystem_file,
            "filesystem_url": images.filesystem_url,
            "filesystem_sha256": images.filesystem_sha256,
        },
        "flash_started": flash_started,
    }


# The backup mirrors the storage format, therefore it has many fields.
# pylint: disable-next=too-many-arguments
def seed_backup(
    hass_storage: dict[str, Any],
    files: dict[str, bytes],
    ip_address: str = HOST_A,
    device_id: str = "112233445566",
    *,
    flash_started: bool = True,
    entry_id: str = ENTRY_ID,
) -> None:
    """Store a configuration backup of an earlier installation.

    Args:
        hass_storage: The storage of the Home Assistant test instance.
        files: The content of the backed up files by path.
        ip_address: The stored IPv4 address of the device.
        device_id: The id of the device which the backup belongs to.
        flash_started: Whether the switch to the updater was requested.
        entry_id: The id of the config entry which owns the backup.

    Returns:
        None.
    """
    seed_store(
        hass_storage,
        backup_data(files, ip_address, device_id, flash_started=flash_started),
        entry_id,
    )


def seed_store(
    hass_storage: dict[str, Any], data: Any, entry_id: str = ENTRY_ID
) -> None:
    """Put raw data into the storage of the configuration backup.

    Args:
        hass_storage: The storage of the Home Assistant test instance.
        data: The data of the storage.
        entry_id: The id of the config entry which owns the backup.

    Returns:
        None.
    """
    key = f"pixelix.backup.{entry_id}"
    hass_storage[key] = {
        "version": 1,
        "minor_version": 1,
        "key": key,
        "data": data,
    }


def stored_backup(hass_storage: dict[str, Any]) -> dict[str, Any] | None:
    """Read the raw data of the configuration backup.

    Args:
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        The data of the storage, or None if no backup is stored.
    """
    entry = hass_storage.get(STORE_KEY)

    return None if entry is None else dict(entry["data"])


def stored_files(hass_storage: dict[str, Any]) -> dict[str, bytes] | None:
    """Read the configuration backup from the storage.

    Args:
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        The content of the backed up files by path, or None if no backup is
        stored.
    """
    entry = hass_storage.get(STORE_KEY)

    if entry is None:
        return None

    return {
        path: base64.b64decode(content)
        for path, content in entry["data"]["files"].items()
    }


def requested(
    aioclient_mock: AiohttpClientMocker, method: str, path: str
) -> bool:
    """Check whether a request was sent.

    Args:
        aioclient_mock: The HTTP client mock.
        method: The HTTP method.
        path: The path of the URL, without URL parameters.

    Returns:
        True if at least one request with the method and path was sent.
    """
    return any(
        call_method.lower() == method and url.path == path
        for call_method, url, _, _ in aioclient_mock.mock_calls
    )


def failing_store_write() -> AbstractContextManager[Any]:
    """Make every write of a Home Assistant storage fail.

    The storage logs the error and returns normally, as on a full disk.

    Returns:
        The patch, to be used as context manager.
    """
    return patch(
        "homeassistant.helpers.storage.Store._async_write_data",
        new=AsyncMock(side_effect=WriteError("Disk full.")),
    )
