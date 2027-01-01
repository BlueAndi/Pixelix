"""Tests of the REST client of the Pixelix integration."""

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
import logging
from unittest.mock import AsyncMock, patch

# Home Assistant is provided by the test environment only.
# pylint: disable=import-error
import aiohttp
import pytest
from homeassistant.core import HomeAssistant
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from pytest_homeassistant_custom_component.test_util.aiohttp import (
    AiohttpClientMocker,
)

from custom_components.pixelix.api import (
    DirectUpdateKind,
    PixelixAuthError,
    PixelixClient,
    PixelixConnectionError,
    PixelixRequestError,
    PixelixResponseError,
)

from custom_components.pixelix.const import UPLOAD_TIMEOUT

from .helpers import (
    DEVICE_ID_A,
    HOST_A,
    HW_VERSION,
    INVALID_DATA_ANSWER,
    MAC_A,
    OK_RESPONSE,
    SW_VERSION,
    api_url,
    form_fields,
    mock_device_status,
    mock_fs_listing,
    mock_notify,
)

###############################################################################
# Variables
###############################################################################
SECRET = "s3cr3t-pa55word"

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


def create_client(hass: HomeAssistant) -> PixelixClient:
    """Create a client for the test device.

    Args:
        hass: The Home Assistant instance.

    Returns:
        The client, which uses a password that must never be logged.
    """
    return PixelixClient(
        async_get_clientsession(hass), HOST_A, 80, "luke", SECRET
    )


async def test_base_url_https(hass: HomeAssistant) -> None:
    """A client with SSL uses the https scheme and omits the default port.

    Args:
        hass: Home Assistant test instance.

    Returns:
        None.
    """
    session = async_get_clientsession(hass)

    https = PixelixClient(session, "h", 443, "luke", SECRET, use_ssl=True)
    other = PixelixClient(session, "h", 8443, "luke", SECRET, use_ssl=True)
    plain = PixelixClient(session, "h", 80, "luke", SECRET)

    assert https.base_url == "https://h"
    assert other.base_url == "https://h:8443"
    assert plain.base_url == "http://h"


async def test_device_id(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """The unique device id is read from the status of the device.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.

    Returns:
        None.
    """
    mock_device_status(aioclient_mock, HOST_A, DEVICE_ID_A)

    assert await create_client(hass).async_get_device_id() == DEVICE_ID_A


@pytest.mark.parametrize(
    "answer",
    [
        {"json": {"data": {}, "status": "ok"}},
        {"json": {"data": {"device": {}}, "status": "ok"}},
        {"json": {"data": {"device": {"id": ""}}, "status": "ok"}},
        {"json": {"data": {"device": {"id": 5}}, "status": "ok"}},
    ],
)
async def test_device_id_missing(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker, answer: dict
) -> None:
    """An answer without device.id is an incompatible response.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.
        answer: Simulated status response.

    Returns:
        None.
    """
    mock_device_status(aioclient_mock, HOST_A, DEVICE_ID_A, **answer)

    with pytest.raises(PixelixResponseError):
        await create_client(hass).async_get_device_id()


async def test_auth_error(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """HTTP 401 is the answer of the web server to a wrong login.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.

    Returns:
        None.
    """
    mock_notify(aioclient_mock, HOST_A, status=401, text="")

    with pytest.raises(PixelixAuthError):
        await create_client(hass).async_notify({"text": "Hello"})


async def test_forbidden_is_not_an_auth_error(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """The firmware never answers a login problem with HTTP 403.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.

    Returns:
        None.
    """
    mock_notify(aioclient_mock, HOST_A, status=403, text="Forbidden")

    with pytest.raises(PixelixRequestError) as err:
        await create_client(hass).async_notify({"text": "Hello"})

    assert err.value.status == 403


async def test_request_error_uses_message_of_device(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """The reason of the device is part of the error.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.

    Returns:
        None.
    """
    mock_notify(aioclient_mock, HOST_A, **INVALID_DATA_ANSWER)

    with pytest.raises(PixelixRequestError, match="Invalid data.") as err:
        await create_client(hass).async_notify({"text": "Hello"})

    assert err.value.status == 404


async def test_request_error_without_message(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """An unexpected HTTP status without a reason names the status.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.

    Returns:
        None.
    """
    mock_notify(aioclient_mock, HOST_A, status=500, text="<html></html>")

    with pytest.raises(PixelixRequestError, match="HTTP 500"):
        await create_client(hass).async_notify({"text": "Hello"})


@pytest.mark.parametrize(
    "answer",
    [
        {"text": "<html>not json</html>"},
        {"json": ["not", "an", "object"]},
        {"json": {"data": {}}},
        {"json": {"data": {}, "status": "error"}},
    ],
)
async def test_invalid_response(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker, answer: dict
) -> None:
    """HTTP 200 with another body than the REST API is incompatible.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.
        answer: Simulated notification response.

    Returns:
        None.
    """
    mock_notify(aioclient_mock, HOST_A, **answer)

    with pytest.raises(PixelixResponseError):
        await create_client(hass).async_notify({"text": "Hello"})


@pytest.mark.parametrize("exc", [aiohttp.ClientError, TimeoutError])
async def test_connection_error(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker, exc: type
) -> None:
    """A not reachable device and a timeout are connection errors.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.
        exc: Connection exception to simulate.

    Returns:
        None.
    """
    mock_notify(aioclient_mock, HOST_A, exc=exc)

    with pytest.raises(PixelixConnectionError, match=HOST_A):
        await create_client(hass).async_notify({"text": "Hello"})


async def test_json_body_keeps_types(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """Numbers are sent as numbers, which the firmware requires.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.

    Returns:
        None.
    """
    mock_notify(aioclient_mock, HOST_A, json=OK_RESPONSE)
    payload = {"text": "Hello", "duration": 5000, "volume": 3}

    await create_client(hass).async_notify(payload)

    assert aioclient_mock.mock_calls[0][2] == payload
    assert str(aioclient_mock.mock_calls[0][1]) == api_url(HOST_A, "/notify")


async def test_basic_auth_header(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """The web login is sent as HTTP basic authentication.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.

    Returns:
        None.
    """
    mock_notify(aioclient_mock, HOST_A, json=OK_RESPONSE)

    await create_client(hass).async_notify({"text": "Hello"})

    token = base64.b64encode(f"luke:{SECRET}".encode()).decode()
    assert aioclient_mock.mock_calls[0][3]["Authorization"] == f"Basic {token}"


async def test_secrets_are_not_logged(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    caplog: pytest.LogCaptureFixture,
) -> None:
    """Neither the password nor the notification text appears in a log.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.
        caplog: Captured application logs.

    Returns:
        None.
    """
    caplog.set_level(logging.DEBUG)
    mock_notify(aioclient_mock, HOST_A, status=401, text="")

    with pytest.raises(PixelixAuthError) as err:
        await create_client(hass).async_notify({"text": "Private text"})

    assert SECRET not in str(err.value)
    assert SECRET not in caplog.text
    assert "Private text" not in caplog.text


async def test_device_details_are_read_from_status(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """The firmware, the hardware and the MAC are taken from the status.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    mock_device_status(aioclient_mock, HOST_A, DEVICE_ID_A)
    client = create_client(hass)

    await client.async_get_device_id()

    assert SW_VERSION == client.sw_version
    assert HW_VERSION == client.hw_version
    assert MAC_A == client.mac


@pytest.mark.parametrize(
    "device",
    [
        {"id": DEVICE_ID_A},
        {"id": DEVICE_ID_A, "mac": "", "swVersion": "", "hwVersion": ""},
        {"id": DEVICE_ID_A, "mac": None, "swVersion": None},
        {"id": DEVICE_ID_A, "mac": 42, "swVersion": [], "hwVersion": {}},
    ],
)
async def test_missing_device_details_are_none(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    device: dict[str, object],
) -> None:
    """A detail which is absent, empty or not a string becomes None.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        device: The device block which the device reports.

    Returns:
        None.
    """
    mock_device_status(
        aioclient_mock,
        HOST_A,
        DEVICE_ID_A,
        json={"data": {"device": device}, "status": "ok"},
    )
    client = create_client(hass)

    await client.async_get_device_id()

    assert client.sw_version is None
    assert client.hw_version is None
    assert client.mac is None


def file_entry(name: str) -> dict[str, str | int]:
    """Create a file entry of a listing.

    Args:
        name: The absolute path of the file.

    Returns:
        The entry as the device reports it.
    """
    return {"name": name, "size": 3, "type": "file"}


async def test_list_files_pages_and_directories(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A listing reads all pages and descends into directories.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.

    Returns:
        None.
    """
    first = [file_entry(f"/configuration/f{i}.json") for i in range(15)]
    second = [
        file_entry("/configuration/f15.json"),
        {"name": "/configuration/sub", "size": 0, "type": "dir"},
    ]
    mock_fs_listing(aioclient_mock, HOST_A, "/configuration", [first, second])
    mock_fs_listing(
        aioclient_mock,
        HOST_A,
        "/configuration/sub",
        [[file_entry("/configuration/sub/x.json")]],
    )

    files = await create_client(hass).async_list_files("/configuration")

    assert files == [
        *(f"/configuration/f{i}.json" for i in range(16)),
        "/configuration/sub/x.json",
    ]
    queries = [dict(call[1].query) for call in aioclient_mock.mock_calls]
    assert queries == [
        {"dir": "/configuration", "page": "0"},
        {"dir": "/configuration", "page": "1"},
        {"dir": "/configuration", "page": "2"},
        {"dir": "/configuration/sub", "page": "0"},
        {"dir": "/configuration/sub", "page": "1"},
    ]


async def test_read_file_returns_bytes(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """The raw content of a file is returned unchanged.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.get(
        api_url(HOST_A, "/fs/file?path=/configuration/a.bmp"),
        content=b"BM\x00\xff",
    )

    content = await create_client(hass).async_read_file("/configuration/a.bmp")

    assert content == b"BM\x00\xff"


async def test_read_file_not_found(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A missing file is reported with the message of the device.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.get(
        api_url(HOST_A, "/fs/file?path=/configuration/a.json"),
        status=404,
        json={"status": "error", "error": {"msg": "File not found."}},
    )

    with pytest.raises(PixelixRequestError, match="File not found.") as err:
        await create_client(hass).async_read_file("/configuration/a.json")

    assert err.value.status == 404


async def test_write_file_multipart(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A file is uploaded as the multipart field file.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.post(api_url(HOST_A, "/fs/file"), json=OK_RESPONSE)

    await create_client(hass).async_write_file("/configuration/a.json", b"{}\n")

    data = aioclient_mock.mock_calls[0][2]
    assert isinstance(data, aiohttp.FormData)
    assert form_fields(data) == [("file", "/configuration/a.json", b"{}\n")]


async def test_delete_partition_change_restart(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """Delete, partition change and restart use their endpoints.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.delete(
        api_url(HOST_A, "/fs/file?path=/configuration/*.json"),
        json=OK_RESPONSE,
    )
    aioclient_mock.post(api_url(HOST_A, "/partitionChange"), json=OK_RESPONSE)
    aioclient_mock.post(api_url(HOST_A, "/restart"), json=OK_RESPONSE)
    client = create_client(hass)

    await client.async_delete_files("/configuration/*.json")
    await client.async_partition_change()
    await client.async_restart()

    calls = [
        (method.upper(), call_url.path, dict(call_url.query))
        for method, call_url, _, _ in aioclient_mock.mock_calls
    ]
    assert calls == [
        ("DELETE", "/rest/api/v1/fs/file", {"path": "/configuration/*.json"}),
        ("POST", "/rest/api/v1/partitionChange", {}),
        ("POST", "/rest/api/v1/restart", {}),
    ]


async def test_file_requests_auth_rejected(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A rejected web login is reported by a read and a write.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.get(
        api_url(HOST_A, "/fs/file?path=/configuration/a.json"),
        status=401,
        text="",
    )
    aioclient_mock.post(api_url(HOST_A, "/fs/file"), status=401, text="")
    client = create_client(hass)

    with pytest.raises(PixelixAuthError):
        await client.async_read_file("/configuration/a.json")

    with pytest.raises(PixelixAuthError):
        await client.async_write_file("/configuration/a.json", b"{}")


async def test_file_request_never_logs_content(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    caplog: pytest.LogCaptureFixture,
) -> None:
    """Neither the file content nor the password appears in a log.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.
        caplog: Captured application logs.

    Returns:
        None.
    """
    caplog.set_level(logging.DEBUG)
    aioclient_mock.get(
        api_url(HOST_A, "/fs/file?path=/configuration/a.json"),
        content=b"private-content",
    )
    aioclient_mock.post(api_url(HOST_A, "/fs/file"), json=OK_RESPONSE)
    client = create_client(hass)

    await client.async_read_file("/configuration/a.json")
    await client.async_write_file("/configuration/a.json", b"private-content")

    assert "private-content" not in caplog.text
    assert SECRET not in caplog.text


async def test_upload_update_posts_file(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """An update is uploaded as the multipart field file.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.post(api_url(HOST_A, "/update/filesystem"), json=OK_RESPONSE)

    await create_client(hass).async_upload_update(
        DirectUpdateKind.FILESYSTEM, b"tar-content"
    )

    data = aioclient_mock.mock_calls[0][2]
    assert isinstance(data, aiohttp.FormData)
    assert form_fields(data) == [("file", "data.tar", b"tar-content")]


async def test_upload_update_firmware_file_name(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A firmware image is uploaded as program.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.post(api_url(HOST_A, "/update/firmware"), json=OK_RESPONSE)

    await create_client(hass).async_upload_update(
        DirectUpdateKind.FIRMWARE, b"image"
    )

    data = aioclient_mock.mock_calls[0][2]
    assert form_fields(data) == [("file", "program", b"image")]


async def test_upload_update_unauthorized_message(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """The rejected login of the upload handler is an authentication error.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.post(
        api_url(HOST_A, "/update/filesystem"),
        status=400,
        json={"status": "error", "error": {"msg": "Unauthorized."}},
    )

    with pytest.raises(PixelixAuthError):
        await create_client(hass).async_upload_update(
            DirectUpdateKind.FILESYSTEM, b"x"
        )


async def test_upload_update_busy(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A running update is reported with the message of the device.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.post(
        api_url(HOST_A, "/update/firmware"),
        status=400,
        json={
            "status": "error",
            "error": {"msg": "Another update is in progress."},
        },
    )

    with pytest.raises(
        PixelixRequestError, match="Another update is in progress."
    ) as err:
        await create_client(hass).async_upload_update(
            DirectUpdateKind.FIRMWARE, b"x"
        )

    assert err.value.status == 400


async def test_upload_update_uses_upload_timeout(hass: HomeAssistant) -> None:
    """An update upload may take as long as the upload timeout.

    Args:
        hass: Home Assistant test instance.

    Returns:
        None.
    """
    send = AsyncMock(return_value=(200, b'{"status":"ok"}'))

    with patch("custom_components.pixelix.api.async_send", send):
        await create_client(hass).async_upload_update(
            DirectUpdateKind.FIRMWARE, b"x"
        )

    assert send.call_args.kwargs["timeout"] == UPLOAD_TIMEOUT


@pytest.mark.parametrize(
    ("answer", "expected"),
    [
        ({"json": {"version": "v11.0.0"}}, "11.0.0"),
        ({"text": "not json"}, None),
        ({"json": {"other": 1}}, None),
        ({"json": {"version": 11}}, None),
    ],
)
async def test_get_filesystem_version(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    answer: dict,
    expected: str | None,
) -> None:
    """The filesystem version is read from the version file.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.
        answer: Simulated content of the version file.
        expected: The expected version.

    Returns:
        None.
    """
    aioclient_mock.get(
        api_url(HOST_A, "/fs/file?path=/version.json"), **answer
    )

    version = await create_client(hass).async_get_filesystem_version()

    assert version == expected
