"""Tests of the configuration backup of the firmware installer of the Pixelix integration."""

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
from collections.abc import Iterator
from typing import Any
from unittest.mock import AsyncMock, patch

# Home Assistant and pytest are provided by the test environment only.
# pylint: disable=import-error
import aiohttp
import pytest
from homeassistant.core import HomeAssistant
from pytest_homeassistant_custom_component.test_util.aiohttp import (
    AiohttpClientMocker,
)

from custom_components.pixelix import install_common, installer
from custom_components.pixelix.api import PixelixConnectionError
from custom_components.pixelix.installer import (
    InstallStage,
    PixelixInstallError,
)
from custom_components.pixelix.updater_api import ImageKind

from .fake_device import (
    DEFAULT_FILES,
    STORE_KEY,
    TARGET,
    FakeDevice,
    create_installer,
    failing_store_write,
    make_release,
    mock_catalog_images,
    requested,
    seed_backup,
    stored_files,
)
from .helpers import HOST_A, api_url

###############################################################################
# Variables
###############################################################################
DEVICE_ID = "112233445566"
OLD_ADDRESS = "192.168.1.99"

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
    monkeypatch.setattr(install_common, "POLL_INTERVAL", 0)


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


async def test_unresolvable_host_stores_no_backup(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
    resolver: AsyncMock,
) -> None:
    """A host without IPv4 address fails before a backup is stored.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.
        resolver: The mocked resolver of the IPv4 address.

    Returns:
        None.
    """
    resolver.side_effect = PixelixConnectionError("Cannot resolve.")
    device = FakeDevice(aioclient_mock)
    device.files = {"/configuration/a.json": b"1"}
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_install(
            release, TARGET, DEVICE_ID
        )

    assert error.value.stage is InstallStage.BACKUP
    assert STORE_KEY not in hass_storage
    assert device.files == {"/configuration/a.json": b"1"}
    assert not requested(
        aioclient_mock, "post", "/rest/api/v1/partitionChange"
    )


async def test_failure_before_switch_keeps_existing_backup(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
    resolver: AsyncMock,
) -> None:
    """A backup of an earlier attempt survives a failure before the switch.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.
        resolver: The mocked resolver of the IPv4 address.

    Returns:
        None.
    """
    seed_backup(hass_storage, {"/configuration/a.json": b"1"}, HOST_A)
    stored = dict(hass_storage[STORE_KEY]["data"])
    resolver.side_effect = PixelixConnectionError("Cannot resolve.")
    device = FakeDevice(aioclient_mock)
    device.files = dict(DEFAULT_FILES)
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_install(
            release, TARGET, DEVICE_ID
        )

    assert error.value.stage is InstallStage.BACKUP
    assert hass_storage[STORE_KEY]["data"] == stored


async def test_partition_change_connection_error_keeps_backup(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    """A switch request without answer may have switched the device, the backup stays.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.
        monkeypatch: The pytest monkeypatch fixture.

    Returns:
        None.
    """
    monkeypatch.setattr(installer, "UPDATER_TIMEOUT", 0.01)
    aioclient_mock.post(
        api_url(HOST_A, "/partitionChange"),
        exc=aiohttp.ClientConnectionError("Connection reset."),
    )
    device = FakeDevice(aioclient_mock)
    device.files = {"/configuration/a.json": b"1"}
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_install(
            release, TARGET, DEVICE_ID
        )

    assert error.value.stage is InstallStage.SWITCH
    assert stored_files(hass_storage) == {"/configuration/a.json": b"1"}
    assert hass_storage[STORE_KEY]["data"]["flash_started"] is True


async def test_changed_address_is_saved_with_the_backup(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A stored backup gets the new address of the device, its files stay.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    seed_backup(hass_storage, {"/configuration/a.json": b"1"}, OLD_ADDRESS)
    device = FakeDevice(aioclient_mock)
    device.files = dict(DEFAULT_FILES)
    # Stop the installation in the updater, where the backup is kept.
    device.partition_sizes[ImageKind.FILESYSTEM] = 1000
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_install(
            release, TARGET, DEVICE_ID
        )

    assert error.value.stage is InstallStage.FLASH
    assert hass_storage[STORE_KEY]["data"]["ip_address"] == HOST_A
    assert hass_storage[STORE_KEY]["data"]["device_id"] == DEVICE_ID
    assert stored_files(hass_storage) == {"/configuration/a.json": b"1"}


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
        failing_store_write(),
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


async def test_failed_address_save_aborts_in_backup(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A new address which can not be stored stops before the switch.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    seed_backup(hass_storage, {"/configuration/a.json": b"1"}, OLD_ADDRESS)
    device = FakeDevice(aioclient_mock)
    device.files = dict(DEFAULT_FILES)
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with (
        failing_store_write(),
        pytest.raises(PixelixInstallError) as error,
    ):
        await create_installer(hass, []).async_install(
            release, TARGET, DEVICE_ID
        )

    assert error.value.stage is InstallStage.BACKUP
    assert not requested(
        aioclient_mock, "post", "/rest/api/v1/partitionChange"
    )
    assert stored_files(hass_storage) == {"/configuration/a.json": b"1"}
    assert device.files == DEFAULT_FILES


async def test_backup_of_other_device_is_refused(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A stored backup of another device stops the installation unchanged.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    seed_backup(
        hass_storage, {"/configuration/a.json": b"1"}, device_id="AABBCCDDEEFF"
    )
    FakeDevice(aioclient_mock)
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_install(
            release, TARGET, DEVICE_ID
        )

    assert error.value.stage is InstallStage.PREPARE
    assert stored_files(hass_storage) == {"/configuration/a.json": b"1"}
    assert not aioclient_mock.mock_calls
