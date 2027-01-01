"""Simulated Ulanzi TC002, which Pixelix updates directly, for the installer tests."""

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
import json
from http import HTTPStatus
from typing import Any

# Home Assistant is provided by the test environment only.
# pylint: disable=import-error
from homeassistant.core import HomeAssistant
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from pytest_homeassistant_custom_component.test_util.aiohttp import (
    AiohttpClientMocker,
    AiohttpClientMockResponse,
)
from yarl import URL

from custom_components.pixelix.api import PixelixClient
from custom_components.pixelix.catalog import DirectImages, Release
from custom_components.pixelix.const import CATALOG_URL, REST_API_PATH
from custom_components.pixelix.direct_installer import DirectInstaller

from .fake_device import NEW_SW_VERSION, OLD_SW_VERSION, _sha256, _unreachable
from .helpers import PASSWORD, USERNAME, form_fields

###############################################################################
# Variables
###############################################################################
# The address of the simulated device, which is reached over HTTPS.
TC002_HOST = "192.168.1.60"
TC002_BASE_URL = f"https://{TC002_HOST}"

# The board of the catalog target and the build target of the device.
BOARD = "ulanzi-tc002"
HW_VERSION = "ulanzi-tc002-LED-52x16"

TC002_DEVICE_ID = "665544332211"

# The images of the release, which is installed.
PROGRAM_IMAGE = b"\x7fELF" + bytes(range(256)) * 8
DATA_IMAGE = b"data.tar" * 512

# The answer of the device to an upload while another update runs.
BUSY_MESSAGE = "Another update is in progress."

###############################################################################
# Classes
###############################################################################


# The simulated device is a state holder, which the tests change directly.
# pylint: disable-next=too-many-instance-attributes,too-few-public-methods
class FakeTc002Device:
    """An Ulanzi TC002, which receives its updates through the Pixelix REST API."""

    def __init__(
        self, aioclient_mock: AiohttpClientMocker, base_url: str = TC002_BASE_URL
    ) -> None:
        """Create the device and register its URLs at the HTTP mock.

        Args:
            self: The device instance.
            aioclient_mock: The HTTP client mock.
            base_url: The URL under which Pixelix answers.

        Returns:
            None.
        """
        self.sw_version = OLD_SW_VERSION
        # None: the device has no /version.json.
        self.fs_version: str | None = OLD_SW_VERSION
        self.hw_version = HW_VERSION
        self.device_id = TC002_DEVICE_ID
        self.uploads: list[tuple[str, bytes]] = []
        # Requests refused with a connection error after each upload, while
        # the device restarts.
        self.restart_refusals = 2
        # True: every upload is refused, because another update runs.
        self.busy = False
        # True: every upload answers that the web login was rejected.
        self.unauthorized = False
        # True: the supervisor rolls a firmware upload back.
        self.rollback = False
        # True: a filesystem upload does not change the filesystem version.
        self.filesystem_rollback = False
        # The device id which the device reports after a firmware upload, as
        # if another device took over its address. None keeps the id.
        self.device_id_after_firmware: str | None = None
        # True: the device answers the first device request after a firmware
        # upload and is unreachable from then on.
        self.silent_after_answer = False
        self._refusals = 0
        self._staged: dict[str, str] = {}

        for method, path in (
            ("get", "/device"),
            ("get", "/fs/file"),
            ("post", "/update/firmware"),
            ("post", "/update/filesystem"),
        ):
            aioclient_mock.request(
                method,
                f"{base_url}{REST_API_PATH}{path}",
                side_effect=self._async_handle,
            )

    async def _async_handle(
        self, method: str, url: URL, data: Any
    ) -> AiohttpClientMockResponse:
        """Answer a request to the Pixelix REST API.

        Args:
            self: The device instance.
            method: The HTTP method.
            url: The requested URL including the URL parameters.
            data: The request body.

        Returns:
            The answer of Pixelix, or a connection error while the device
            restarts.
        """
        route = (method.lower(), url.path.removeprefix(REST_API_PATH))
        response: AiohttpClientMockResponse

        if self._is_restarting():
            response = _unreachable(method, url)
        elif route == ("get", "/device"):
            if self.silent_after_answer and any(kind == "firmware" for kind, _ in self.uploads):
                self._refusals = 10**9
            response = _ok(
                method,
                url,
                {
                    "device": {
                        "id": self.device_id,
                        "name": "pixelix-CCCCCCCC",
                        "swVersion": self.sw_version,
                        "hwVersion": self.hw_version,
                    }
                },
            )
        elif route == ("get", "/fs/file"):
            if url.query.get("path") == "/version.json" and self.fs_version is not None:
                response = AiohttpClientMockResponse(
                    method,
                    url,
                    response=json.dumps({"version": self.fs_version}).encode(),
                )
            else:
                response = _error(method, url, HTTPStatus.NOT_FOUND, "File not found.")
        elif self.unauthorized:
            response = _error(method, url, HTTPStatus.BAD_REQUEST, "Unauthorized.")
        elif self.busy:
            response = _error(method, url, HTTPStatus.BAD_REQUEST, BUSY_MESSAGE)
        else:
            self._upload(route[1].removeprefix("/update/"), form_fields(data)[0][2])
            response = _ok(method, url, {})

        return response

    def _upload(self, kind: str, content: bytes) -> None:
        """Receive an image and restart the device to apply it.

        Args:
            self: The device instance.
            kind: The kind of the image, ``firmware`` or ``filesystem``.
            content: The content of the image.

        Returns:
            None.
        """
        self.uploads.append((kind, content))

        if kind == "firmware":
            if not self.rollback:
                self._staged["sw_version"] = NEW_SW_VERSION
            if self.device_id_after_firmware is not None:
                self._staged["device_id"] = self.device_id_after_firmware
        elif not self.filesystem_rollback:
            self._staged["fs_version"] = NEW_SW_VERSION

        self._refusals = self.restart_refusals

        if self._refusals == 0:
            self._apply()

    def _apply(self) -> None:
        """Apply the staged changes, the device started again.

        Args:
            self: The device instance.

        Returns:
            None.
        """
        for name, value in self._staged.items():
            setattr(self, name, value)

        self._staged = {}

    def _is_restarting(self) -> bool:
        """Refuse a request while the device restarts after an upload.

        Args:
            self: The device instance.

        Returns:
            True if the request is refused.
        """
        restarting = 0 < self._refusals

        if restarting:
            self._refusals -= 1
            if self._refusals == 0:
                self._apply()

        return restarting


###############################################################################
# Functions
###############################################################################


def _ok(method: str, url: URL, data: dict[str, Any]) -> AiohttpClientMockResponse:
    """Create a positive answer of the REST API.

    Args:
        method: The HTTP method.
        url: The requested URL.
        data: The data of the answer.

    Returns:
        The mocked response.
    """
    return AiohttpClientMockResponse(method, url, json={"status": "ok", "data": data})


def _error(
    method: str, url: URL, status: HTTPStatus, message: str
) -> AiohttpClientMockResponse:
    """Create an error answer of the REST API.

    Args:
        method: The HTTP method.
        url: The requested URL.
        status: The HTTP status code.
        message: The error message of the device.

    Returns:
        The mocked response.
    """
    return AiohttpClientMockResponse(
        method,
        url,
        status=status,
        json={"status": "error", "error": {"msg": message}},
    )


def make_direct_release(
    version: str = "11.0.0", board: str = BOARD, program_size: int | None = None
) -> Release:
    """Create a release with the test images for one directly updated board.

    Args:
        version: The version of the release without a leading ``v``.
        board: The board which the release provides images for.
        program_size: The size of the program, which the manifest states, or
            None for the size of the test image.

    Returns:
        The release.
    """
    base_url = f"{CATALOG_URL}firmware/v{version}/{board}/"

    return Release(
        version,
        f"v{version}",
        False,
        {},
        {
            board: DirectImages(
                f"{base_url}program",
                _sha256(PROGRAM_IMAGE),
                len(PROGRAM_IMAGE) if program_size is None else program_size,
                f"{base_url}data.tar",
                _sha256(DATA_IMAGE),
                len(DATA_IMAGE),
            )
        },
    )


def mock_direct_images(
    aioclient_mock: AiohttpClientMocker,
    release: Release,
    program: bytes = PROGRAM_IMAGE,
    data: bytes = DATA_IMAGE,
) -> None:
    """Serve the images of all directly updated boards of a release.

    Args:
        aioclient_mock: The HTTP client mock.
        release: The release whose images are served.
        program: The served content of the programs. Content other than the
            test image does not match the hash of the release.
        data: The served content of the filesystem archives.

    Returns:
        None.
    """
    for images in release.direct_targets.values():
        aioclient_mock.get(images.program_url, content=program)
        aioclient_mock.get(images.data_url, content=data)


def create_direct_installer(
    hass: HomeAssistant, progress: list[int]
) -> DirectInstaller:
    """Create an installer for the simulated device.

    Args:
        hass: The Home Assistant instance.
        progress: The list which collects the reported progress.

    Returns:
        The installer.
    """
    session = async_get_clientsession(hass)
    client = PixelixClient(session, TC002_HOST, 443, USERNAME, PASSWORD, use_ssl=True)

    return DirectInstaller(client, session, progress.append)


def upload_requests(aioclient_mock: AiohttpClientMocker) -> int:
    """Count the upload requests, accepted or not.

    Args:
        aioclient_mock: The HTTP client mock.

    Returns:
        The number of requests to an update endpoint.
    """
    return sum(
        1
        for method, url, _, _ in aioclient_mock.mock_calls
        if method.lower() == "post" and url.path.startswith(f"{REST_API_PATH}/update/")
    )
