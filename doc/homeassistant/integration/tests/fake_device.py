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
import hashlib
from fnmatch import fnmatch
from http import HTTPStatus
from posixpath import dirname
from typing import Any

# Home Assistant is provided by the test environment only.
# pylint: disable=import-error
import aiohttp
from pytest_homeassistant_custom_component.test_util.aiohttp import (
    AiohttpClientMocker,
    AiohttpClientMockResponse,
)
from yarl import URL

from custom_components.pixelix.catalog import FirmwareImages, Release
from custom_components.pixelix.const import CATALOG_URL, REST_API_PATH
from custom_components.pixelix.updater_api import ImageKind

from .helpers import form_fields

###############################################################################
# Variables
###############################################################################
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

        if self.mode != "updater" or not self.answers_in_updater:
            return _unreachable(method, url)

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
        else:
            self.mode = "app"
            self.sw_version = self.activated_sw_version
            self.files = dict(DEFAULT_FILES)

        return AiohttpClientMockResponse(method, url, json={"data": result})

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
