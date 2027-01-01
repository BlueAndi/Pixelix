"""Tests of the firmware installer of the Pixelix integration."""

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
import socket
from collections.abc import Iterator
from typing import Any
from unittest.mock import AsyncMock, patch

# Home Assistant and pytest are provided by the test environment only.
# pylint: disable=import-error
import pytest
from homeassistant.core import HomeAssistant
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from homeassistant.util.file import WriteError
from pytest_homeassistant_custom_component.test_util.aiohttp import (
    AiohttpClientMocker,
)

from custom_components.pixelix import installer
from custom_components.pixelix.api import (
    PixelixAuthError,
    PixelixClient,
    PixelixConnectionError,
)
from custom_components.pixelix.installer import (
    InstallStage,
    PixelixInstallError,
    async_resolve_ipv4,
)
from custom_components.pixelix.updater_api import ImageKind

from .fake_device import (
    DEFAULT_FILES,
    FILESYSTEM_IMAGE,
    FIRMWARE_IMAGE,
    OLD_SW_VERSION,
    STORE_KEY,
    TARGET,
    FakeDevice,
    create_installer,
    make_release,
    mock_catalog_images,
    requested,
    seed_backup,
    seed_store,
    stored_files,
)
from .helpers import HOST_A, PASSWORD, USERNAME, api_url

###############################################################################
# Variables
###############################################################################
DEVICE_ID = "112233445566"
UPDATER_URL = f"http://{HOST_A}"

NO_BACKUP_MESSAGE = (
    "The device is in the PixelixUpdater and no configuration backup exists. "
    "Return to Pixelix in the updater web interface first."
)

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


@pytest.fixture(autouse=True)
def fast_polling(monkeypatch: pytest.MonkeyPatch) -> None:
    """Poll the device without waiting between the attempts.

    Args:
        monkeypatch: The pytest monkeypatch fixture.

    Returns:
        None.
    """
    monkeypatch.setattr(installer, "POLL_INTERVAL", 0)


@pytest.fixture(name="resolver", autouse=True)
def fixture_resolver() -> Iterator[AsyncMock]:
    """Resolve every host of a device to the test address.

    Yields:
        The mocked resolver.
    """
    with patch(
        "custom_components.pixelix.installer.async_resolve_ipv4",
        new=AsyncMock(return_value=HOST_A),
    ) as resolver:
        yield resolver


async def test_install_success(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A complete installation flashes both images and keeps the configuration.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    device = FakeDevice(aioclient_mock)
    device.files = {
        "/configuration/a.json": b"1",
        "/configuration/icon.bmp": b"\x00",
    }
    release = make_release()
    mock_catalog_images(aioclient_mock, release)
    progress: list[int] = []

    await create_installer(hass, progress).async_install(
        release, TARGET, DEVICE_ID
    )

    assert device.uploads == [
        ("firmware.bin", FIRMWARE_IMAGE),
        ("littlefs.bin", FILESYSTEM_IMAGE),
    ]
    assert device.sw_version == "v11.0.0"
    assert device.files == {
        "/configuration/a.json": b"1",
        "/configuration/icon.bmp": b"\x00",
    }
    assert device.restarts == 1
    assert stored_files(hass_storage) is None
    assert progress == [10, 20, 30, 60, 85, 90, 95, 100]


async def test_checksum_mismatch_leaves_device_untouched(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """An image with a wrong hash stops the installation before any change.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    device = FakeDevice(aioclient_mock)
    device.files = {"/configuration/a.json": b"1"}
    release = make_release()
    mock_catalog_images(aioclient_mock, release, firmware=b"tampered")

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_install(
            release, TARGET, DEVICE_ID
        )

    assert error.value.stage is InstallStage.PREPARE
    assert error.value.updater_url is None
    assert not requested(
        aioclient_mock, "post", "/rest/api/v1/partitionChange"
    )
    assert stored_files(hass_storage) is None


async def test_unknown_target_fails_before_download(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A release without images for the target is rejected before a download.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    FakeDevice(aioclient_mock)
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_install(
            release, "unknown-env", DEVICE_ID
        )

    assert error.value.stage is InstallStage.PREPARE
    assert not any(
        url.path.endswith(".bin") for _, url, _, _ in aioclient_mock.mock_calls
    )


async def test_image_too_large_aborts_before_upload(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """An image larger than its partition is never uploaded.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    device = FakeDevice(aioclient_mock)
    device.files = {"/configuration/a.json": b"1"}
    device.partition_sizes[ImageKind.FILESYSTEM] = 1000
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_install(
            release, TARGET, DEVICE_ID
        )

    assert error.value.stage is InstallStage.FLASH
    assert error.value.updater_url == UPDATER_URL
    assert not device.uploads
    assert stored_files(hass_storage) == {"/configuration/a.json": b"1"}
    assert hass_storage[STORE_KEY]["data"]["ip_address"] == HOST_A


async def test_foreign_updater_aborts_before_upload(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """An updater with the hostname of another device gets no image.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeDevice(aioclient_mock)
    device.updater_hostname = "pixelix-BBBBBBBB-99999999"
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_install(
            release, TARGET, DEVICE_ID
        )

    assert error.value.stage is InstallStage.SWITCH
    assert error.value.updater_url is None
    assert not device.uploads


async def test_updater_never_answers(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    """An updater which does not answer in time fails the switch.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        monkeypatch: The pytest monkeypatch fixture.

    Returns:
        None.
    """
    monkeypatch.setattr(installer, "UPDATER_TIMEOUT", 0.01)
    device = FakeDevice(aioclient_mock)
    device.answers_in_updater = False
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_install(
            release, TARGET, DEVICE_ID
        )

    assert error.value.stage is InstallStage.SWITCH
    assert error.value.updater_url == UPDATER_URL
    assert requested(aioclient_mock, "get", "/hostname")
    assert not device.uploads


async def test_upload_error_keeps_device_in_updater(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A failed upload does not activate the incomplete app partition.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeDevice(aioclient_mock)
    device.fail_upload_code = "UPLOAD_WRITE_FAILED"
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_install(
            release, TARGET, DEVICE_ID
        )

    assert error.value.stage is InstallStage.FLASH
    assert error.value.updater_url == UPDATER_URL
    assert not requested(aioclient_mock, "get", "/activateAppPartition")
    assert device.mode == "updater"


async def test_wrong_version_after_activate(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A device which reports another version fails the verification.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    device = FakeDevice(aioclient_mock)
    device.files = {"/configuration/a.json": b"1"}
    device.activated_sw_version = OLD_SW_VERSION
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_install(
            release, TARGET, DEVICE_ID
        )

    assert error.value.stage is InstallStage.VERIFY
    assert error.value.updater_url is None
    assert stored_files(hass_storage) == {"/configuration/a.json": b"1"}
    assert device.restarts == 0


async def test_resume_in_updater_reuses_backup(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A device left in the updater is flashed and gets the stored backup.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    seed_backup(hass_storage, {"/configuration/a.json": b"1"})
    device = FakeDevice(aioclient_mock)
    device.mode = "updater"
    release = make_release()
    mock_catalog_images(aioclient_mock, release)
    progress: list[int] = []

    await create_installer(hass, progress).async_install(
        release, TARGET, DEVICE_ID
    )

    assert not requested(aioclient_mock, "get", "/rest/api/v1/fs")
    assert not requested(
        aioclient_mock, "post", "/rest/api/v1/partitionChange"
    )
    assert [name for name, _ in device.uploads] == [
        "firmware.bin",
        "littlefs.bin",
    ]
    assert device.files == {"/configuration/a.json": b"1"}
    assert stored_files(hass_storage) is None
    assert progress == [60, 85, 90, 95, 100]


async def test_resume_in_updater_without_backup_refuses(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A device left in the updater is not flashed without a backup.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeDevice(aioclient_mock)
    device.mode = "updater"
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_install(
            release, TARGET, DEVICE_ID
        )

    assert error.value.stage is InstallStage.SWITCH
    assert str(error.value) == NO_BACKUP_MESSAGE
    assert error.value.updater_url == UPDATER_URL
    assert not device.uploads


async def test_unreachable_device_fails_in_prepare(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A device which runs neither Pixelix nor its updater is left alone.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeDevice(aioclient_mock)
    device.mode = "off"
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_install(
            release, TARGET, DEVICE_ID
        )

    assert error.value.stage is InstallStage.PREPARE
    assert error.value.updater_url is None


async def test_existing_backup_is_not_overwritten(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A stored backup is restored instead of the current configuration.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    seed_backup(hass_storage, {"/configuration/a.json": b"1"})
    device = FakeDevice(aioclient_mock)
    device.files = {"/configuration/defaults.json": b"{}"}
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    await create_installer(hass, []).async_install(release, TARGET, DEVICE_ID)

    assert device.files == {"/configuration/a.json": b"1"}
    assert not requested(aioclient_mock, "get", "/rest/api/v1/fs")


async def test_other_device_at_host_is_not_touched(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A different Pixelix at the address of the device is not updated.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    device = FakeDevice(aioclient_mock)
    device.device_id = "AABBCCDDEEFF"
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_install(
            release, TARGET, DEVICE_ID
        )

    assert error.value.stage is InstallStage.PREPARE
    assert not requested(
        aioclient_mock, "post", "/rest/api/v1/partitionChange"
    )
    assert stored_files(hass_storage) is None


async def test_updater_addressed_by_ipv4_over_http(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    resolver: AsyncMock,
) -> None:
    """The updater is reached by the IPv4 address over plain HTTP.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        resolver: The mocked resolver of the IPv4 address.

    Returns:
        None.
    """
    device = FakeDevice(
        aioclient_mock,
        app_base_url="https://pixelix-aaaaaaaa.local",
        updater_base_url="http://192.168.1.50",
    )
    release = make_release()
    mock_catalog_images(aioclient_mock, release)
    client = PixelixClient(
        async_get_clientsession(hass),
        "pixelix-aaaaaaaa.local",
        443,
        USERNAME,
        PASSWORD,
        use_ssl=True,
    )
    paths_at_resolve: list[list[str]] = []

    async def resolve(host: str) -> str:
        """Record the requests sent before the address is resolved.

        Args:
            host: The host to resolve.

        Returns:
            The IPv4 address of the test device.
        """
        assert host == "pixelix-aaaaaaaa.local"
        paths_at_resolve.append(
            [url.path for _, url, _, _ in aioclient_mock.mock_calls]
        )
        return "192.168.1.50"

    resolver.side_effect = resolve

    await create_installer(
        hass, [], client=client, host="pixelix-aaaaaaaa.local"
    ).async_install(release, TARGET, DEVICE_ID)

    updater_calls = [
        url
        for _, url, _, _ in aioclient_mock.mock_calls
        if not url.path.startswith("/rest/") and not url.path.endswith(".bin")
    ]
    assert updater_calls
    assert all(
        str(url.origin()) == "http://192.168.1.50" for url in updater_calls
    )
    assert paths_at_resolve
    assert "/rest/api/v1/partitionChange" not in paths_at_resolve[0]
    assert device.uploads


async def test_auth_error_is_reraised(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A rejected web login is passed through unchanged.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    aioclient_mock.get(api_url(HOST_A, "/device"), status=401)
    FakeDevice(aioclient_mock)
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixAuthError):
        await create_installer(hass, []).async_install(
            release, TARGET, DEVICE_ID
        )


async def test_backup_write_failure_aborts_before_switch(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A backup which Home Assistant can not write stops the installation.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    device = FakeDevice(aioclient_mock)
    device.files = {"/configuration/a.json": b"1"}
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with (
        patch(
            "homeassistant.helpers.storage.Store._async_write_data",
            new=AsyncMock(side_effect=WriteError("Disk full.")),
        ),
        pytest.raises(PixelixInstallError) as error,
    ):
        await create_installer(hass, []).async_install(
            release, TARGET, DEVICE_ID
        )

    assert error.value.stage is InstallStage.BACKUP
    assert not requested(
        aioclient_mock, "post", "/rest/api/v1/partitionChange"
    )
    assert stored_files(hass_storage) is None
    assert device.files == {"/configuration/a.json": b"1"}


@pytest.mark.parametrize(
    "data",
    [
        {"files": {"/configuration/a.json": "not base64!"}},
        {"files": ["/configuration/a.json"]},
        {"files": {"/configuration/a.json": 1}},
        {"files": {}, "ip_address": 7},
        ["files"],
    ],
)
async def test_corrupt_backup_is_kept(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
    data: Any,
) -> None:
    """An unreadable backup stops the installation and is not overwritten.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.
        data: The corrupt content of the storage.

    Returns:
        None.
    """
    seed_store(hass_storage, data)
    device = FakeDevice(aioclient_mock)
    device.files = dict(DEFAULT_FILES)
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_install(
            release, TARGET, DEVICE_ID
        )

    assert error.value.stage is InstallStage.PREPARE
    assert "backup is unreadable" in str(error.value)
    assert hass_storage[STORE_KEY]["data"] == data
    assert not requested(
        aioclient_mock, "post", "/rest/api/v1/partitionChange"
    )


async def test_polling_waits_for_the_restart(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """Refused requests while the device restarts are repeated.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeDevice(aioclient_mock)
    device.files = {"/configuration/a.json": b"1"}
    device.boot_failures = 2
    release = make_release()
    mock_catalog_images(aioclient_mock, release)
    progress: list[int] = []

    await create_installer(hass, progress).async_install(
        release, TARGET, DEVICE_ID
    )

    hostname_requests = [
        url for _, url, _, _ in aioclient_mock.mock_calls if url.path == "/hostname"
    ]
    device_requests = [
        url
        for _, url, _, _ in aioclient_mock.mock_calls
        if url.path == "/rest/api/v1/device"
    ]
    assert len(hostname_requests) == 3
    # One request before the installation, three after the activation.
    assert len(device_requests) == 4
    assert device.files == {"/configuration/a.json": b"1"}
    assert progress[-1] == 100


async def test_resume_mdns_host_uses_stored_address(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
    resolver: AsyncMock,
) -> None:
    """A device with an mDNS host is found in the updater by its stored address.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.
        resolver: The mocked resolver of the IPv4 address.

    Returns:
        None.
    """
    seed_backup(hass_storage, {"/configuration/a.json": b"1"}, HOST_A)
    resolver.side_effect = PixelixConnectionError("No mDNS in the updater.")
    device = FakeDevice(
        aioclient_mock,
        app_base_url="https://pixelix-aaaaaaaa.local",
        updater_base_url=UPDATER_URL,
    )
    device.mode = "updater"
    release = make_release()
    mock_catalog_images(aioclient_mock, release)
    client = PixelixClient(
        async_get_clientsession(hass),
        "pixelix-aaaaaaaa.local",
        443,
        USERNAME,
        PASSWORD,
        use_ssl=True,
    )

    await create_installer(
        hass, [], client=client, host="pixelix-aaaaaaaa.local"
    ).async_install(release, TARGET, DEVICE_ID)

    resolver.assert_not_awaited()
    assert [name for name, _ in device.uploads] == [
        "firmware.bin",
        "littlefs.bin",
    ]
    assert device.files == {"/configuration/a.json": b"1"}
    assert stored_files(hass_storage) is None


async def test_resolve_ipv4_returns_first_address() -> None:
    """The first IPv4 address of the host is used.

    Returns:
        None.
    """
    addresses = [
        (socket.AF_INET, socket.SOCK_STREAM, 6, "", ("192.168.1.50", 0)),
        (socket.AF_INET, socket.SOCK_DGRAM, 17, "", ("192.168.1.51", 0)),
    ]

    with patch.object(
        asyncio.get_running_loop(),
        "getaddrinfo",
        AsyncMock(return_value=addresses),
    ) as getaddrinfo:
        address = await async_resolve_ipv4("pixelix.local")

    assert address == "192.168.1.50"
    assert getaddrinfo.call_args.kwargs["family"] == socket.AF_INET


async def test_resolve_ipv4_failure() -> None:
    """A host which can not be resolved is reported as connection error.

    Returns:
        None.
    """
    with (
        patch.object(
            asyncio.get_running_loop(),
            "getaddrinfo",
            AsyncMock(side_effect=socket.gaierror("Name not known.")),
        ),
        pytest.raises(PixelixConnectionError),
    ):
        await async_resolve_ipv4("pixelix.local")
