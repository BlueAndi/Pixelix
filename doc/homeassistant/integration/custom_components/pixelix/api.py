"""REST client of a Pixelix device."""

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
import json
import logging
from enum import StrEnum
from http import HTTPStatus
from typing import Any

# Home Assistant and its libraries are provided by the HA runtime only.
# pylint: disable=import-error
import aiohttp
from yarl import URL

from .catalog import normalize_version
from .const import REQUEST_TIMEOUT, REST_API_PATH, UPLOAD_TIMEOUT

###############################################################################
# Variables
###############################################################################
# Neither the web login nor the content of a notification is ever logged.
_LOGGER = logging.getLogger(__name__)

# The message of an HTTP 400 answer, with which some devices reject the web
# login of an upload instead of HTTP 401.
_UNAUTHORIZED_MESSAGE = "Unauthorized."

###############################################################################
# Classes
###############################################################################


class PixelixError(Exception):
    """Base class of all errors of the Pixelix client."""


class PixelixConnectionError(PixelixError):
    """The device is not reachable, or it did not answer in time."""


class PixelixAuthError(PixelixError):
    """The web login was rejected by the device (HTTP 401)."""


class PixelixRequestError(PixelixError):
    """The device answered with an HTTP error status."""

    def __init__(self, message: str, status: int) -> None:
        """Create the error.

        Args:
            self: The error instance.
            message: The reason, taken from the answer of the device if it
                provides one.
            status: The HTTP status code of the answer.

        Returns:
            None.
        """
        super().__init__(message)
        self.status = status


class PixelixResponseError(PixelixError):
    """The answer of the device is invalid or not compatible."""


class DirectUpdateKind(StrEnum):
    """Kind of an update which is uploaded to the device directly."""

    FIRMWARE = "firmware"
    FILESYSTEM = "filesystem"


class PixelixClient:
    """Client for the REST API of one Pixelix device."""

    # pylint: disable-next=too-many-arguments,too-many-positional-arguments
    def __init__(
        self,
        session: aiohttp.ClientSession,
        host: str,
        port: int,
        username: str,
        password: str,
        use_ssl: bool = False,
    ) -> None:
        """Create the client.

        Args:
            self: The client instance.
            session: The HTTP session to use. It is owned by the caller.
            host: Host name or IP address of the device.
            port: Port of the web server of the device.
            username: Web login user of the device.
            password: Web login password of the device.
            use_ssl: True to talk to the device over HTTPS. The certificate
                check is a property of the session.

        Returns:
            None.
        """
        self._session = session
        self._base_url = URL.build(
            scheme="https" if use_ssl else "http", host=host, port=port
        )
        self._hostname: str | None = None
        self._sw_version: str | None = None
        self._hw_version: str | None = None
        self._mac: str | None = None
        self._headers = build_auth_headers(username, password)

    @property
    def base_url(self) -> str:
        """Get the URL of the web interface of the device.

        Args:
            self: The client instance.

        Returns:
            The URL, e.g. ``http://192.168.1.10`` or
            ``https://192.168.1.10``.
        """
        return str(self._base_url)

    @property
    def hostname(self) -> str | None:
        """Get the device hostname reported by its device endpoint.

        Args:
            self: The client instance.

        Returns:
            The hostname, or None if the device did not report one.
        """
        return self._hostname

    @property
    def sw_version(self) -> str | None:
        """Get the firmware version reported by the device.

        Args:
            self: The client instance.

        Returns:
            The firmware version, e.g. ``"7.4.0"``, or None if the device
            did not report one. It is read by async_get_device_id().
        """
        return self._sw_version

    @property
    def hw_version(self) -> str | None:
        """Get the hardware of the device.

        The firmware reports the PlatformIO target name here, which
        identifies the board, e.g. ``"ulanzi-TC001"``.

        Args:
            self: The client instance.

        Returns:
            The hardware name, or None if the device did not report one.
            It is read by async_get_device_id().
        """
        return self._hw_version

    @property
    def mac(self) -> str | None:
        """Get the WiFi MAC address of the device.

        Older firmware versions do not report it.

        Args:
            self: The client instance.

        Returns:
            The MAC address as the device spells it, e.g.
            ``"A1:B2:C3:D4:E5:F6"``, or None if the device did not report
            one. It is read by async_get_device_id().
        """
        return self._mac

    async def async_get_device(self) -> dict[str, Any]:
        """Read the device information of the device.

        Args:
            self: The client instance.

        Returns:
            The JSON response of the device.

        Raises:
            PixelixConnectionError: The device is not reachable.
            PixelixAuthError: The web login was rejected.
            PixelixRequestError: The device answered with an HTTP error.
            PixelixResponseError: The answer is invalid or incompatible.
        """
        return await self._async_request("GET", "/device")

    async def async_get_device_id(self) -> str:
        """Read the unique device id from the device information.

        The device endpoint returns the chip id under ``device.id``, which
        uniquely identifies the physical device. It also verifies host, port
        and web login.

        Args:
            self: The client instance.

        Returns:
            The device id (chip id as hex string, e.g. ``"1a2b3c4d5e6f"``).

        Raises:
            PixelixConnectionError: The device is not reachable.
            PixelixAuthError: The web login was rejected.
            PixelixRequestError: The device answered with an HTTP error.
            PixelixResponseError: The answer is invalid or incompatible.
        """
        payload = await self.async_get_device()
        data = payload.get("data")
        device = data.get("device") if isinstance(data, dict) else None
        device_id = device.get("id") if isinstance(device, dict) else None

        if not isinstance(device, dict):
            device = {}

        self._hostname = _text_or_none(device.get("name"))
        self._sw_version = _text_or_none(device.get("swVersion"))
        self._hw_version = _text_or_none(device.get("hwVersion"))
        self._mac = _text_or_none(device.get("mac"))

        if not isinstance(device_id, str) or not device_id.strip():
            raise PixelixResponseError(
                "The device status did not contain a device id."
            )

        return device_id.strip()

    async def async_notify(self, payload: dict[str, str | int]) -> None:
        """Show a notification on the device.

        The payload is sent as JSON. The REST API converts values of URL
        parameters to strings, which the notification handler does not
        accept for ``duration`` and ``volume``. JSON keeps the types.

        Args:
            self: The client instance.
            payload: The notification, which is ``text`` and optionally
                ``duration``, ``iconFileName``, ``melody`` and ``volume``.

        Returns:
            None.

        Raises:
            PixelixConnectionError: The device is not reachable.
            PixelixAuthError: The web login was rejected.
            PixelixRequestError: The device rejected the notification.
            PixelixResponseError: The answer is invalid or incompatible.
        """
        await self._async_request("POST", "/notify", payload=payload)

    async def async_list_files(self, directory: str) -> list[str]:
        """List all files below a directory of the device filesystem.

        The listing is paged and ends with an empty page. Subdirectories are
        listed recursively, after the files of the directory itself.

        Args:
            self: The client instance.
            directory: The absolute path of the directory, e.g.
                ``/configuration``.

        Returns:
            The absolute paths of all files, in the order of the listing.

        Raises:
            PixelixConnectionError: The device is not reachable.
            PixelixAuthError: The web login was rejected.
            PixelixRequestError: The device answered with an HTTP error.
            PixelixResponseError: The answer is invalid or incompatible.
        """
        files: list[str] = []
        directories: list[str] = []
        page = 0

        while True:
            payload = await self._async_request(
                "GET", "/fs", params={"dir": directory, "page": str(page)}
            )
            entries = payload.get("data")

            if not isinstance(entries, list):
                raise PixelixResponseError(
                    "The file listing is not a list."
                )

            if not entries:
                break

            for entry in entries:
                name = entry.get("name") if isinstance(entry, dict) else None

                if not isinstance(name, str):
                    raise PixelixResponseError(
                        "A file listing entry has no name."
                    )

                if entry.get("type") == "dir":
                    directories.append(name)
                else:
                    files.append(name)

            page += 1

        for subdirectory in directories:
            files.extend(await self.async_list_files(subdirectory))

        return files

    async def async_read_file(self, path: str) -> bytes:
        """Read a file of the device filesystem.

        Args:
            self: The client instance.
            path: The absolute path of the file.

        Returns:
            The raw content of the file.

        Raises:
            PixelixConnectionError: The device is not reachable.
            PixelixAuthError: The web login was rejected.
            PixelixRequestError: The device answered with an HTTP error,
                e.g. because the file does not exist.
        """
        status, body = await self._async_send(
            "GET", "/fs/file", params={"path": path}
        )

        if status != HTTPStatus.OK:
            # Raises the error of the device.
            self._parse_response(status, body.decode("utf-8", errors="replace"))

        return body

    async def async_write_file(self, path: str, content: bytes) -> None:
        """Write a file to the device filesystem.

        Args:
            self: The client instance.
            path: The absolute path of the file.
            content: The new content of the file.

        Returns:
            None.

        Raises:
            PixelixConnectionError: The device is not reachable.
            PixelixAuthError: The web login was rejected.
            PixelixRequestError: The device rejected the file.
            PixelixResponseError: The answer is invalid or incompatible.
        """
        data = aiohttp.FormData()
        data.add_field(
            "file",
            content,
            filename=path,
            content_type="application/octet-stream",
        )

        status, body = await self._async_send("POST", "/fs/file", data=data)
        self._parse_response(status, body.decode("utf-8", errors="replace"))

    async def async_upload_update(
        self, kind: DirectUpdateKind, content: bytes
    ) -> None:
        """Upload a firmware or filesystem image to the device.

        The device installs the image while it receives it. Some devices
        answer a rejected web login with HTTP 400 and the message
        ``Unauthorized.`` instead of HTTP 401, which is reported as an
        authentication error as well.

        Args:
            self: The client instance.
            kind: The kind of the image.
            content: The image, which is ``program`` for the firmware and
                ``data.tar`` for the filesystem.

        Returns:
            None.

        Raises:
            PixelixConnectionError: The device is not reachable.
            PixelixAuthError: The web login was rejected.
            PixelixRequestError: The device rejected the image, e.g.
                because another update is in progress.
            PixelixResponseError: The answer is invalid or incompatible.
        """
        data = aiohttp.FormData()
        data.add_field(
            "file",
            content,
            filename=(
                "program" if kind == DirectUpdateKind.FIRMWARE else "data.tar"
            ),
            content_type="application/octet-stream",
        )

        status, body = await self._async_send(
            "POST", f"/update/{kind.value}", data=data, timeout=UPLOAD_TIMEOUT
        )

        try:
            self._parse_response(status, body.decode("utf-8", errors="replace"))
        except PixelixRequestError as err:
            if str(err) == _UNAUTHORIZED_MESSAGE:
                raise PixelixAuthError("The web login was rejected.") from err

            raise

    async def async_get_filesystem_version(self) -> str | None:
        """Read the version of the filesystem image of the device.

        Args:
            self: The client instance.

        Returns:
            The version without a leading ``v``, e.g. ``"11.0.0"``, or None
            if the version file is not valid JSON or has no version.

        Raises:
            PixelixConnectionError: The device is not reachable.
            PixelixAuthError: The web login was rejected.
            PixelixRequestError: The device answered with an HTTP error,
                e.g. because the file does not exist.
        """
        content = await self.async_read_file("/version.json")

        try:
            payload = json.loads(content.decode("utf-8", errors="replace"))
        except ValueError:
            return None

        version = payload.get("version") if isinstance(payload, dict) else None

        if not isinstance(version, str):
            return None

        return normalize_version(version)

    async def async_delete_files(self, path_pattern: str) -> None:
        """Delete files of the device filesystem.

        Args:
            self: The client instance.
            path_pattern: The absolute path of the file. The file name may
                contain a wildcard, e.g. ``/configuration/*.json``.

        Returns:
            None.

        Raises:
            PixelixConnectionError: The device is not reachable.
            PixelixAuthError: The web login was rejected.
            PixelixRequestError: The device rejected the request.
            PixelixResponseError: The answer is invalid or incompatible.
        """
        await self._async_request(
            "DELETE", "/fs/file", params={"path": path_pattern}
        )

    async def async_partition_change(self) -> None:
        """Make the device switch to its update partition on the next boot.

        Args:
            self: The client instance.

        Returns:
            None.

        Raises:
            PixelixConnectionError: The device is not reachable.
            PixelixAuthError: The web login was rejected.
            PixelixRequestError: The device rejected the request.
            PixelixResponseError: The answer is invalid or incompatible.
        """
        await self._async_request("POST", "/partitionChange")

    async def async_restart(self) -> None:
        """Restart the device.

        Args:
            self: The client instance.

        Returns:
            None.

        Raises:
            PixelixConnectionError: The device is not reachable.
            PixelixAuthError: The web login was rejected.
            PixelixRequestError: The device rejected the request.
            PixelixResponseError: The answer is invalid or incompatible.
        """
        await self._async_request("POST", "/restart")

    async def _async_request(
        self,
        method: str,
        path: str,
        params: dict[str, str] | None = None,
        payload: dict[str, str | int] | None = None,
    ) -> dict[str, Any]:
        """Send a request to the REST API of the device.

        Args:
            self: The client instance.
            method: The HTTP method.
            path: The path below the REST API base path.
            params: The URL parameters, if any.
            payload: The JSON body, if any.

        Returns:
            The JSON response of the device.

        Raises:
            PixelixConnectionError: The device is not reachable.
            PixelixAuthError: The web login was rejected.
            PixelixRequestError: The device answered with an HTTP error.
            PixelixResponseError: The answer is invalid or incompatible.
        """
        status, body = await self._async_send(
            method, path, params=params, payload=payload
        )

        return self._parse_response(
            status, body.decode("utf-8", errors="replace")
        )

    # pylint: disable-next=too-many-arguments
    async def _async_send(
        self,
        method: str,
        path: str,
        *,
        params: dict[str, str] | None = None,
        payload: dict[str, str | int] | None = None,
        data: aiohttp.FormData | None = None,
        timeout: float = REQUEST_TIMEOUT,
    ) -> tuple[int, bytes]:
        """Send a request to the REST API of the device.

        Neither the body of the request nor the one of the response is
        logged.

        Args:
            self: The client instance.
            method: The HTTP method.
            path: The path below the REST API base path.
            params: The URL parameters, if any.
            payload: The JSON body, if any.
            data: The multipart body, if any.
            timeout: The time limit of the whole request in seconds.

        Returns:
            The HTTP status code and the raw response body.

        Raises:
            PixelixConnectionError: The device is not reachable.
            PixelixAuthError: The web login was rejected.
        """
        return await async_send(
            self._session,
            method,
            self._base_url.with_path(REST_API_PATH + path),
            headers=self._headers,
            timeout=timeout,
            params=params,
            payload=payload,
            data=data,
        )

    @staticmethod
    def _parse_response(status: int, body: str) -> dict[str, Any]:
        """Check the response of the device.

        Args:
            status: The HTTP status code.
            body: The response body, which is expected to be JSON.

        Returns:
            The decoded JSON response.

        Raises:
            PixelixRequestError: The device answered with an HTTP error
                status.
            PixelixResponseError: The answer is not a valid positive answer
                of the Pixelix REST API.
        """
        try:
            payload = json.loads(body)
        except ValueError:
            payload = None

        if status != HTTPStatus.OK:
            error = payload.get("error") if isinstance(payload, dict) else None
            message = error.get("msg") if isinstance(error, dict) else None
            raise PixelixRequestError(
                message
                if isinstance(message, str) and message
                else f"The device answered with HTTP {status}.",
                status,
            )

        if not isinstance(payload, dict) or payload.get("status") != "ok":
            raise PixelixResponseError(
                "The answer is not a valid Pixelix REST API response."
            )

        return payload


###############################################################################
# Functions
###############################################################################


def _text_or_none(value: Any) -> str | None:
    """Reduce a value of the device status to a non-empty string.

    The device may omit a field, report it as null or as an empty string.
    All of them mean that the information is not available.

    Args:
        value: The value as it was decoded from the JSON answer.

    Returns:
        The stripped text, or None if it is not a non-empty string.
    """
    if not isinstance(value, str) or not value.strip():
        return None

    return value.strip()


# pylint: disable-next=too-many-arguments
async def async_send(
    session: aiohttp.ClientSession,
    method: str,
    url: URL,
    *,
    headers: dict[str, str],
    timeout: float,
    params: dict[str, str] | None = None,
    payload: dict[str, str | int] | None = None,
    data: aiohttp.FormData | None = None,
) -> tuple[int, bytes]:
    """Send a request to a device and read the whole answer.

    Shared by the clients of the Pixelix application and of the
    PixelixUpdater. Neither the body of the request nor the one of the
    response is logged.

    Args:
        session: The HTTP session to use.
        method: The HTTP method.
        url: The URL of the request, without URL parameters.
        headers: The request headers, including the authorization.
        timeout: The time limit of the whole request in seconds.
        params: The URL parameters, if any.
        payload: The JSON body, if any.
        data: The multipart body, if any.

    Returns:
        The HTTP status code and the raw response body.

    Raises:
        PixelixConnectionError: The device is not reachable.
        PixelixAuthError: The web login was rejected (HTTP 401).
    """
    try:
        async with asyncio.timeout(timeout):
            async with session.request(
                method,
                url,
                params=params,
                json=payload,
                data=data,
                headers=headers,
            ) as response:
                status = response.status
                body = await response.read()
    except (aiohttp.ClientError, TimeoutError) as err:
        _LOGGER.debug(
            "%s %s: connection failed (%s).", method, url, type(err).__name__
        )
        raise PixelixConnectionError(
            f"Cannot connect to {url.origin()}."
        ) from err

    _LOGGER.debug("%s %s: HTTP %s", method, url, status)

    # The web servers reject a wrong login with 401 only.
    if status == HTTPStatus.UNAUTHORIZED:
        raise PixelixAuthError("The web login was rejected.")

    return status, body


def build_auth_headers(username: str, password: str) -> dict[str, str]:
    """Build the HTTP basic authentication header of the web login.

    It is built by hand, because aiohttp deprecates its BasicAuth class. The
    header is never logged.

    Args:
        username: Web login user of the device.
        password: Web login password of the device.

    Returns:
        The request headers with the authorization.
    """
    token = base64.b64encode(f"{username}:{password}".encode("utf-8"))

    return {"Authorization": f"Basic {token.decode('ascii')}"}
