"""REST client of the PixelixUpdater of a Pixelix device."""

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
import socket
from enum import StrEnum
from http import HTTPStatus
from typing import Any

# Home Assistant and its libraries are provided by the HA runtime only.
# pylint: disable=import-error
import aiohttp
from yarl import URL

from .api import (
    PixelixConnectionError,
    PixelixError,
    PixelixResponseError,
    async_send,
    build_auth_headers,
)
from .const import REQUEST_TIMEOUT, UPLOAD_TIMEOUT

###############################################################################
# Variables
###############################################################################

###############################################################################
# Classes
###############################################################################


class ImageKind(StrEnum):
    """The kind of an image which is written to the flash of the device."""

    FIRMWARE = "firmware"
    FILESYSTEM = "filesystem"


# The request header which tells the updater the size of an image.
SIZE_HEADERS: dict[ImageKind, str] = {
    ImageKind.FIRMWARE: "X-File-Size-Firmware",
    ImageKind.FILESYSTEM: "X-File-Size-Filesystem",
}


class PixelixUpdaterError(PixelixError):
    """The PixelixUpdater reported an error."""

    def __init__(self, message: str, code: str) -> None:
        """Create the error.

        Args:
            self: The error instance.
            message: The reason, taken from the answer of the updater if it
                provides one.
            code: The error code of the updater, e.g. ``UPLOAD_END_FAILED``,
                or ``HTTP_<status>`` if the answer has no error object.

        Returns:
            None.
        """
        super().__init__(message)
        self.code = code


class PixelixUpdaterClient:
    """Client for the REST API of the PixelixUpdater of one device."""

    def __init__(
        self,
        session: aiohttp.ClientSession,
        ip_address: str,
        username: str,
        password: str,
    ) -> None:
        """Create the client.

        Args:
            self: The client instance.
            session: The HTTP session to use. It is owned by the caller.
            ip_address: The IPv4 address of the device. The updater has no
                mDNS name and listens on port 80 only.
            username: Web login user of the device.
            password: Web login password of the device.

        Returns:
            None.
        """
        self._session = session
        self._base_url = URL.build(scheme="http", host=ip_address)
        self._headers = build_auth_headers(username, password)

    @property
    def base_url(self) -> str:
        """Get the URL of the web interface of the updater.

        Args:
            self: The client instance.

        Returns:
            The URL, e.g. ``http://192.168.1.10``.
        """
        return str(self._base_url)

    async def async_get_hostname(self) -> str:
        """Read the hostname of the updater.

        Args:
            self: The client instance.

        Returns:
            The hostname, which is the configured hostname of the device
            followed by the last 8 characters of the chip id.

        Raises:
            PixelixConnectionError: The updater is not reachable.
            PixelixAuthError: The web login was rejected.
            PixelixUpdaterError: The updater reported an error.
            PixelixResponseError: The answer is invalid.
        """
        data = await self._async_request("GET", "/hostname")
        hostname = data.get("hostname")

        if not isinstance(hostname, str) or not hostname:
            raise PixelixResponseError("The updater reported no hostname.")

        return hostname

    async def async_get_partition_size(
        self, kind: ImageKind, image_size: int
    ) -> int:
        """Ask the updater for the size of the partition of an image.

        Args:
            self: The client instance.
            kind: The kind of the image.
            image_size: The size of the image in bytes.

        Returns:
            The size of the partition in bytes.

        Raises:
            PixelixConnectionError: The updater is not reachable.
            PixelixAuthError: The web login was rejected.
            PixelixUpdaterError: The updater reported an error.
            PixelixResponseError: The answer is invalid.
        """
        data = await self._async_request(
            "GET",
            "/partitionSize",
            headers={SIZE_HEADERS[kind]: str(image_size)},
        )
        size = data.get("size")

        if not isinstance(size, int) or isinstance(size, bool):
            raise PixelixResponseError("The updater reported no size.")

        return size

    async def async_upload(
        self, kind: ImageKind, file_name: str, content: bytes
    ) -> None:
        """Upload an image to the updater, which writes it to the flash.

        Args:
            self: The client instance.
            kind: The kind of the image.
            file_name: The name of the image file, e.g. ``firmware.bin``.
                The form field is named like it.
            content: The content of the image.

        Returns:
            None.

        Raises:
            PixelixConnectionError: The updater is not reachable.
            PixelixAuthError: The web login was rejected.
            PixelixUpdaterError: The updater reported an error.
            PixelixResponseError: The answer is invalid.
        """
        form = aiohttp.FormData()
        form.add_field(
            file_name,
            content,
            filename=file_name,
            content_type="application/octet-stream",
        )

        await self._async_request(
            "POST",
            "/upload.html",
            headers={SIZE_HEADERS[kind]: str(len(content))},
            data=form,
            timeout=UPLOAD_TIMEOUT,
        )

    async def async_activate_app_partition(self) -> None:
        """Make the device boot the application after the next restart.

        Args:
            self: The client instance.

        Returns:
            None.

        Raises:
            PixelixConnectionError: The updater is not reachable.
            PixelixAuthError: The web login was rejected.
            PixelixUpdaterError: The updater reported an error.
            PixelixResponseError: The answer is invalid.
        """
        await self._async_request("GET", "/activateAppPartition")

    async def async_change_partition_legacy(self) -> None:
        """Make an updater older than v2.0.0 boot the application.

        Such an updater has no ``/activateAppPartition``, it switches with
        ``/change-partition`` and answers with plain text instead of JSON.

        Args:
            self: The client instance.

        Returns:
            None.

        Raises:
            PixelixConnectionError: The updater is not reachable.
            PixelixAuthError: The web login was rejected.
            PixelixUpdaterError: The updater refused the switch.
        """
        status, _ = await async_send(
            self._session,
            "GET",
            self._base_url.with_path("/change-partition"),
            headers=self._headers,
            timeout=REQUEST_TIMEOUT,
        )

        if status != HTTPStatus.OK:
            raise PixelixUpdaterError(f"The updater answered with HTTP {status}.", f"HTTP_{status}")

    # pylint: disable-next=too-many-arguments
    async def _async_request(
        self,
        method: str,
        path: str,
        *,
        headers: dict[str, str] | None = None,
        data: aiohttp.FormData | None = None,
        timeout: float = REQUEST_TIMEOUT,
    ) -> dict[str, Any]:
        """Send a request to the updater and check its answer.

        Only the first answer is used. An older updater may send a second
        one after an upload, which is never read. Neither the body of the
        request nor the one of the response is logged.

        Args:
            self: The client instance.
            method: The HTTP method.
            path: The path of the request.
            headers: Additional request headers, if any.
            data: The multipart body, if any.
            timeout: The time limit of the whole request in seconds.

        Returns:
            The ``data`` object of the answer.

        Raises:
            PixelixConnectionError: The updater is not reachable.
            PixelixAuthError: The web login was rejected.
            PixelixUpdaterError: The updater reported an error.
            PixelixResponseError: The answer is invalid.
        """
        status, body = await async_send(
            self._session,
            method,
            self._base_url.with_path(path),
            headers={**self._headers, **(headers or {})},
            timeout=timeout,
            data=data,
        )

        return self._parse_response(
            status, body.decode("utf-8", errors="replace")
        )

    @staticmethod
    def _parse_response(status: int, body: str) -> dict[str, Any]:
        """Check the answer of the updater.

        Args:
            status: The HTTP status code.
            body: The response body, which is expected to be JSON.

        Returns:
            The ``data`` object of the answer.

        Raises:
            PixelixUpdaterError: The status is not 200 or the answer has an
                error object.
            PixelixResponseError: The answer has no data object.
        """
        try:
            payload = json.loads(body)
        except ValueError:
            payload = None

        error = payload.get("error") if isinstance(payload, dict) else None

        if status != HTTPStatus.OK or error is not None:
            code = error.get("code") if isinstance(error, dict) else None
            message = error.get("message") if isinstance(error, dict) else None
            raise PixelixUpdaterError(
                message
                if isinstance(message, str) and message
                else f"The updater answered with HTTP {status}.",
                code if isinstance(code, str) and code else f"HTTP_{status}",
            )

        data = payload.get("data") if isinstance(payload, dict) else None

        if not isinstance(data, dict):
            raise PixelixResponseError(
                "The answer is not a valid PixelixUpdater response."
            )

        return data


###############################################################################
# Functions
###############################################################################


def is_updater_of(hostname: str, device_id: str) -> bool:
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
