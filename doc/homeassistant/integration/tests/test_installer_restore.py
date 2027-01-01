"""Tests of the restore of the configuration backup of the Pixelix integration."""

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
from typing import Any

# Home Assistant and pytest are provided by the test environment only.
# pylint: disable=import-error
import pytest
from homeassistant.core import HomeAssistant
from pytest_homeassistant_custom_component.test_util.aiohttp import (
    AiohttpClientMocker,
)

from custom_components.pixelix.api import PixelixAuthError
from custom_components.pixelix.installer import (
    InstallStage,
    PixelixInstallError,
)

from .fake_device import (
    DEFAULT_FILES,
    NEW_SW_VERSION,
    TARGET,
    FakeDevice,
    create_installer,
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

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


async def test_install_resumes_restore_on_new_version(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A device which already runs the release only gets the stored backup.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    seed_backup(hass_storage, {"/configuration/a.json": b"1"})
    device = FakeDevice(aioclient_mock)
    device.sw_version = NEW_SW_VERSION
    device.files = dict(DEFAULT_FILES)
    release = make_release()
    mock_catalog_images(aioclient_mock, release)
    progress: list[int] = []

    await create_installer(hass, progress).async_install(
        release, TARGET, DEVICE_ID
    )

    assert progress == [100]
    assert device.files == {"/configuration/a.json": b"1"}
    assert device.restarts == 1
    assert not device.uploads
    assert not requested(
        aioclient_mock, "post", "/rest/api/v1/partitionChange"
    )
    assert stored_files(hass_storage) is None


async def test_restore_backup_retry(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A stored backup is restored on request.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    seed_backup(hass_storage, {"/configuration/a.json": b"1"})
    device = FakeDevice(aioclient_mock)
    device.sw_version = NEW_SW_VERSION
    device.files = dict(DEFAULT_FILES)

    assert await create_installer(hass, []).async_restore_backup() is True

    assert device.files == {"/configuration/a.json": b"1"}
    assert device.restarts == 1
    assert stored_files(hass_storage) is None


async def test_restore_backup_without_backup(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """Without a stored backup nothing is restored.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    FakeDevice(aioclient_mock)

    assert await create_installer(hass, []).async_restore_backup() is False

    assert not aioclient_mock.mock_calls


async def test_restore_backup_failure(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A failed restore keeps the backup and reports the restore stage.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    seed_backup(hass_storage, {"/configuration/a.json": b"1"})
    device = FakeDevice(aioclient_mock)
    device.mode = "off"

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_restore_backup()

    assert error.value.stage is InstallStage.RESTORE
    assert stored_files(hass_storage) == {"/configuration/a.json": b"1"}


async def test_restore_backup_auth_error_is_reraised(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A rejected web login during a restore is passed through unchanged.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    seed_backup(hass_storage, {"/configuration/a.json": b"1"})
    aioclient_mock.delete(api_url(HOST_A, "/fs/file"), status=401)
    FakeDevice(aioclient_mock)

    with pytest.raises(PixelixAuthError):
        await create_installer(hass, []).async_restore_backup()

    assert stored_files(hass_storage) == {"/configuration/a.json": b"1"}


async def test_restore_backup_other_device_refused(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A backup of another device is not written to this device.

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
    device = FakeDevice(aioclient_mock)
    device.files = dict(DEFAULT_FILES)

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_restore_backup()

    assert error.value.stage is InstallStage.RESTORE
    assert device.files == DEFAULT_FILES
    assert not requested(aioclient_mock, "delete", "/rest/api/v1/fs/file")
    assert stored_files(hass_storage) == {"/configuration/a.json": b"1"}
