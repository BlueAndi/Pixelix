"""Tests of the PixelixUpdater client of the pixelix integration."""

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

# Home Assistant and pytest are provided by the test environment only.
# pylint: disable=import-error
import aiohttp
import pytest
from homeassistant.core import HomeAssistant
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from pytest_homeassistant_custom_component.test_util.aiohttp import (
    AiohttpClientMocker,
)

from custom_components.pixelix import api
from custom_components.pixelix.api import (
    PixelixAuthError,
    PixelixConnectionError,
    PixelixResponseError,
)
from custom_components.pixelix.const import REQUEST_TIMEOUT, UPLOAD_TIMEOUT
from custom_components.pixelix.updater_api import (
    ImageKind,
    PixelixUpdaterClient,
    PixelixUpdaterError,
)

from .helpers import HOST_A, form_fields

###############################################################################
# Variables
###############################################################################
SECRET = "top-secret-password"
UPDATER_URL = f"http://{HOST_A}"

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


def create_client(hass: HomeAssistant) -> PixelixUpdaterClient:
    """Create a client for the test updater.

    Args:
        hass: The Home Assistant instance.

    Returns:
        The client.
    """
    return PixelixUpdaterClient(
        async_get_clientsession(hass), HOST_A, "luke", SECRET
    )


async def test_base_url(hass: HomeAssistant) -> None:
    """The updater is always reached over plain HTTP on port 80.

    Args:
        hass: Home Assistant test instance.

    Returns:
        None.
    """
    assert create_client(hass).base_url == UPDATER_URL


async def test_get_hostname(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """The hostname is read and the web login is sent as basic auth.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.get(
        f"{UPDATER_URL}/hostname",
        json={
            "data": {
                "message": "Hostname.",
                "hostname": "pixelix-AAAAAAAA-33445566",
            }
        },
    )

    hostname = await create_client(hass).async_get_hostname()

    assert hostname == "pixelix-AAAAAAAA-33445566"
    token = base64.b64encode(f"luke:{SECRET}".encode()).decode()
    assert aioclient_mock.mock_calls[0][3]["Authorization"] == f"Basic {token}"


async def test_partition_size_sends_size_header(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """The partition size request carries the size header of the image kind.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.get(
        f"{UPDATER_URL}/partitionSize",
        json={"data": {"message": "Size.", "size": 1507328}},
    )

    size = await create_client(hass).async_get_partition_size(
        ImageKind.FILESYSTEM, 1441792
    )

    assert size == 1507328
    headers = aioclient_mock.mock_calls[0][3]
    assert headers["X-File-Size-Filesystem"] == "1441792"
    assert "X-File-Size-Firmware" not in headers


async def test_upload_firmware_multipart(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """The upload is one multipart field named like the file plus a size header.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.post(
        f"{UPDATER_URL}/upload.html",
        json={"data": {"message": "Upload done."}},
    )
    content = b"\xe9\x00\x01firmware"

    await create_client(hass).async_upload(
        ImageKind.FIRMWARE, "firmware.bin", content
    )

    call = aioclient_mock.mock_calls[0]
    assert isinstance(call[2], aiohttp.FormData)
    assert form_fields(call[2]) == [("firmware.bin", "firmware.bin", content)]
    assert call[3]["X-File-Size-Firmware"] == str(len(content))


async def test_activate_app_partition(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """The app partition is activated with a plain GET request.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.get(
        f"{UPDATER_URL}/activateAppPartition",
        json={"data": {"message": "Activated."}},
    )

    await create_client(hass).async_activate_app_partition()

    assert len(aioclient_mock.mock_calls) == 1


async def test_change_partition_legacy(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """An updater older than v2.0.0 returns to the application with /change-partition.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.get(f"{UPDATER_URL}/change-partition", text="Partition switched. Restarting...")

    await create_client(hass).async_change_partition_legacy()

    assert len(aioclient_mock.mock_calls) == 1


async def test_change_partition_legacy_refused(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A refused switch of an updater older than v2.0.0 is an updater error.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.get(f"{UPDATER_URL}/change-partition", status=500, text="App0 partition not found!")

    with pytest.raises(PixelixUpdaterError) as excinfo:
        await create_client(hass).async_change_partition_legacy()

    assert excinfo.value.code == "HTTP_500"


async def test_updater_error_code(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """The error code of the updater is kept in the exception.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.post(
        f"{UPDATER_URL}/upload.html",
        status=500,
        json={
            "error": {
                "code": "UPLOAD_END_FAILED",
                "message": "Failed to end file upload.",
            }
        },
    )

    with pytest.raises(PixelixUpdaterError) as excinfo:
        await create_client(hass).async_upload(
            ImageKind.FIRMWARE, "firmware.bin", b"x"
        )

    assert excinfo.value.code == "UPLOAD_END_FAILED"
    assert "Failed to end file upload." in str(excinfo.value)


async def test_updater_error_object_with_status_200(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """An error object is a failure, even if the status is 200.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.get(
        f"{UPDATER_URL}/activateAppPartition",
        json={"error": {"code": "FS_NOT_MOUNTABLE", "message": "Bad."}},
    )

    with pytest.raises(PixelixUpdaterError) as excinfo:
        await create_client(hass).async_activate_app_partition()

    assert excinfo.value.code == "FS_NOT_MOUNTABLE"


async def test_updater_error_without_body(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """An error status without an error object gets a code from the status.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.get(f"{UPDATER_URL}/hostname", status=503, text="busy")

    with pytest.raises(PixelixUpdaterError) as excinfo:
        await create_client(hass).async_get_hostname()

    assert excinfo.value.code == "HTTP_503"


async def test_updater_auth_and_connection(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A rejected login and a missing updater are reported as such.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    client = create_client(hass)
    aioclient_mock.get(f"{UPDATER_URL}/hostname", status=401)

    with pytest.raises(PixelixAuthError):
        await client.async_get_hostname()

    aioclient_mock.clear_requests()
    aioclient_mock.get(
        f"{UPDATER_URL}/hostname", exc=aiohttp.ClientConnectionError()
    )

    with pytest.raises(PixelixConnectionError):
        await client.async_get_hostname()


@pytest.mark.parametrize(
    "body",
    [{"status": "ok"}, {"data": "text"}, ["data"]],
)
async def test_updater_invalid_answer(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    body: object,
) -> None:
    """A success answer without a data object is invalid.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        body: The JSON body which the updater answers with.

    Returns:
        None.
    """
    aioclient_mock.get(f"{UPDATER_URL}/hostname", json=body)

    with pytest.raises(PixelixResponseError):
        await create_client(hass).async_get_hostname()


async def test_updater_missing_hostname_and_size(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A data object without the expected value is invalid.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.get(
        f"{UPDATER_URL}/hostname", json={"data": {"message": "x"}}
    )
    aioclient_mock.get(
        f"{UPDATER_URL}/partitionSize", json={"data": {"size": "big"}}
    )
    client = create_client(hass)

    with pytest.raises(PixelixResponseError):
        await client.async_get_hostname()

    with pytest.raises(PixelixResponseError):
        await client.async_get_partition_size(ImageKind.FIRMWARE, 10)


async def test_updater_timeout(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A request which runs into its time limit is a connection error.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.get(f"{UPDATER_URL}/hostname", exc=TimeoutError())

    with pytest.raises(PixelixConnectionError):
        await create_client(hass).async_get_hostname()


async def test_request_and_upload_timeouts(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    """Requests use the short time limit and the upload the long one.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        monkeypatch: The pytest monkeypatch fixture.

    Returns:
        None.
    """
    limits: list[float | None] = []
    real_timeout = asyncio.timeout

    def recording_timeout(delay: float | None) -> asyncio.Timeout:
        """Record the time limit and create the real timeout.

        Args:
            delay: The time limit in seconds.

        Returns:
            The timeout context manager.
        """
        limits.append(delay)

        return real_timeout(delay)

    monkeypatch.setattr(api.asyncio, "timeout", recording_timeout)
    aioclient_mock.get(
        f"{UPDATER_URL}/hostname", json={"data": {"hostname": "x-1"}}
    )
    aioclient_mock.post(f"{UPDATER_URL}/upload.html", json={"data": {}})
    client = create_client(hass)

    await client.async_get_hostname()
    await client.async_upload(ImageKind.FIRMWARE, "firmware.bin", b"x")

    assert limits == [REQUEST_TIMEOUT, UPLOAD_TIMEOUT]
