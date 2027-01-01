"""Tests of the recovery record of an interrupted installation of the Pixelix integration."""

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
from collections.abc import Iterator
from typing import Any
from unittest.mock import AsyncMock, patch

# Home Assistant and pytest are provided by the test environment only.
# pylint: disable=import-error
import pytest
from homeassistant.core import HomeAssistant
from homeassistant.helpers.storage import Store
from pytest_homeassistant_custom_component.test_util.aiohttp import (
    AiohttpClientMocker,
    AiohttpClientMockResponse,
)
from yarl import URL

from custom_components.pixelix import install_common, installer
from custom_components.pixelix.backup import BackupStore
from custom_components.pixelix.installer import (
    InstallStage,
    PixelixInstallError,
    PixelixUpdaterUnsupportedError,
)
from custom_components.pixelix.updater_api import ImageKind, PixelixUpdaterClient, PixelixUpdaterError

from .fake_device import (
    DEFAULT_FILES,
    NEW_SW_VERSION,
    OLD_SW_VERSION,
    STORE_KEY,
    TARGET,
    FakeDevice,
    create_installer,
    make_release,
    mock_catalog_images,
    requested,
    seed_backup,
    stored_backup,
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


async def test_backup_records_the_update(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """The backup holds the release, the target and the started flash.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    device = FakeDevice(aioclient_mock)
    device.files = {"/configuration/a.json": b"1"}
    # Stop the installation in the updater, where the backup is kept.
    device.partition_sizes[ImageKind.FILESYSTEM] = 1000
    release = make_release()
    mock_catalog_images(aioclient_mock, release)
    images = release.targets[TARGET]

    with pytest.raises(PixelixInstallError):
        await create_installer(hass, []).async_install(release, TARGET, DEVICE_ID)

    data = stored_backup(hass_storage)
    assert data is not None
    assert data["ip_address"] == HOST_A
    assert data["device_id"] == DEVICE_ID
    assert data["target"] == TARGET
    assert data["flash_started"] is True
    assert data["release"] == {
        "version": release.version,
        "tag": release.tag,
        "firmware_url": images.firmware_url,
        "firmware_sha256": images.firmware_sha256,
        "filesystem_file": images.filesystem_file,
        "filesystem_url": images.filesystem_url,
        "filesystem_sha256": images.filesystem_sha256,
    }


async def test_stale_backup_replaced(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A backup of an attempt which never switched is replaced by a fresh one.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    seed_backup(hass_storage, {"/configuration/old.json": b"0"}, flash_started=False)
    device = FakeDevice(aioclient_mock)
    device.files = {"/configuration/a.json": b"1"}
    device.partition_sizes[ImageKind.FILESYSTEM] = 1000
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_install(release, TARGET, DEVICE_ID)

    assert error.value.stage is InstallStage.FLASH
    assert stored_files(hass_storage) == {"/configuration/a.json": b"1"}
    data = stored_backup(hass_storage)
    assert data is not None
    assert data["flash_started"] is True


async def test_stale_backup_is_not_used_in_updater(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A backup of an attempt which never switched does not resume the updater.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    seed_backup(hass_storage, {"/configuration/old.json": b"0"}, flash_started=False)
    device = FakeDevice(aioclient_mock)
    device.mode = "updater"
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_install(release, TARGET, DEVICE_ID)

    assert error.value.stage is InstallStage.SWITCH
    assert not device.uploads
    assert stored_files(hass_storage) == {"/configuration/old.json": b"0"}


async def test_cancel_before_switch_removes_new_backup(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A cancelled installation removes its backup if the switch was not requested.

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
    original_save = Store.async_save
    blocked = asyncio.Event()
    saves: list[Any] = []

    async def save(store: Store[Any], data: Any) -> None:
        """Save the backup, but block the save which marks the started flash.

        Args:
            store: The storage instance.
            data: The data to save.

        Returns:
            None.
        """
        saves.append(data)
        if 1 < len(saves):
            blocked.set()
            await asyncio.Event().wait()
        await original_save(store, data)

    with patch.object(Store, "async_save", new=save):
        task = hass.async_create_task(
            create_installer(hass, []).async_install(release, TARGET, DEVICE_ID)
        )
        await blocked.wait()
        assert stored_files(hass_storage) == {"/configuration/a.json": b"1"}
        task.cancel()
        with pytest.raises(asyncio.CancelledError):
            await task

    assert STORE_KEY not in hass_storage
    assert not requested(aioclient_mock, "post", "/rest/api/v1/partitionChange")


async def test_partition_change_http_error_resets_marker(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A refused switch resets the marker and a failing cleanup does not hide the error.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    markers: list[bool] = []

    async def refuse(method: str, url: URL, data: Any) -> AiohttpClientMockResponse:
        """Record the marker when the switch is requested and refuse it.

        Args:
            method: The HTTP method.
            url: The requested URL.
            data: The request body.

        Returns:
            An HTTP error answer of Pixelix.
        """
        del data
        backup = stored_backup(hass_storage)
        assert backup is not None
        markers.append(backup["flash_started"])

        return AiohttpClientMockResponse(method, url, status=500)

    aioclient_mock.post(api_url(HOST_A, "/partitionChange"), side_effect=refuse)
    device = FakeDevice(aioclient_mock)
    device.files = {"/configuration/a.json": b"1"}
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with (
        patch.object(Store, "async_remove", AsyncMock(side_effect=OSError("Busy."))),
        pytest.raises(PixelixInstallError) as error,
    ):
        await create_installer(hass, []).async_install(release, TARGET, DEVICE_ID)

    assert error.value.stage is InstallStage.SWITCH
    assert markers == [True]
    data = stored_backup(hass_storage)
    assert data is not None
    assert data["flash_started"] is False
    assert device.mode == "app"


async def test_partition_change_http_error_removes_new_backup(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A refused switch removes the backup of this attempt.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    aioclient_mock.post(api_url(HOST_A, "/partitionChange"), status=500)
    FakeDevice(aioclient_mock).files = {"/configuration/a.json": b"1"}
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_installer(hass, []).async_install(release, TARGET, DEVICE_ID)

    assert error.value.stage is InstallStage.SWITCH
    assert STORE_KEY not in hass_storage


async def test_partition_change_http_error_keeps_earlier_marker(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A refused switch keeps the marker which an earlier attempt set.

    The earlier attempt may have replaced the configuration of the device
    already, therefore its backup must stay the one which is restored.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    seed_backup(hass_storage, {"/configuration/a.json": b"1"})
    aioclient_mock.post(api_url(HOST_A, "/partitionChange"), status=500)
    FakeDevice(aioclient_mock).files = dict(DEFAULT_FILES)
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError):
        await create_installer(hass, []).async_install(release, TARGET, DEVICE_ID)

    data = stored_backup(hass_storage)
    assert data is not None
    assert data["flash_started"] is True
    assert stored_files(hass_storage) == {"/configuration/a.json": b"1"}


async def test_legacy_updater_is_left_unchanged(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    """An updater older than v2.0.0 gets no image and the device returns to Pixelix.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.
        monkeypatch: The pytest monkeypatch fixture.

    Returns:
        None.
    """
    monkeypatch.setattr(installer, "UPDATER_TIMEOUT", 0.01)
    device = FakeDevice(aioclient_mock)
    device.files = {"/configuration/a.json": b"1"}
    device.legacy_updater = True
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixUpdaterUnsupportedError) as error:
        await create_installer(hass, []).async_install(release, TARGET, DEVICE_ID)

    assert error.value.stage is InstallStage.SWITCH
    assert "PixelixUpdater v2.0.0 or newer (flash it via USB)" in str(error.value)
    assert requested(aioclient_mock, "get", "/change-partition")
    assert not requested(aioclient_mock, "get", "/activateAppPartition")
    assert not device.uploads
    assert device.mode == "app"
    assert device.sw_version == OLD_SW_VERSION
    assert device.files == {"/configuration/a.json": b"1"}
    assert STORE_KEY not in hass_storage


async def test_legacy_updater_resets_earlier_marker(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    """An updater older than v2.0.0 makes the backup of an earlier attempt obsolete.

    Such an updater never got an image, so the configuration of the device
    is unchanged and the backup is no record of an interrupted update.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.
        monkeypatch: The pytest monkeypatch fixture.

    Returns:
        None.
    """
    monkeypatch.setattr(installer, "UPDATER_TIMEOUT", 0.01)
    seed_backup(hass_storage, {"/configuration/a.json": b"1"})
    device = FakeDevice(aioclient_mock)
    device.files = {"/configuration/a.json": b"1"}
    device.legacy_updater = True
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixUpdaterUnsupportedError):
        await create_installer(hass, []).async_install(release, TARGET, DEVICE_ID)

    assert not device.uploads
    assert device.mode == "app"
    assert device.files == {"/configuration/a.json": b"1"}
    data = stored_backup(hass_storage)
    assert data is not None
    assert data["flash_started"] is False


async def test_legacy_updater_refusing_return_names_web_interface(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    """An updater older than v2.0.0 which refuses the return points to its web interface.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.
        monkeypatch: The pytest monkeypatch fixture.

    Returns:
        None.
    """
    monkeypatch.setattr(installer, "UPDATER_TIMEOUT", 0.01)
    monkeypatch.setattr(
        PixelixUpdaterClient,
        "async_change_partition_legacy",
        AsyncMock(side_effect=PixelixUpdaterError("Refused.", "HTTP_500")),
    )
    device = FakeDevice(aioclient_mock)
    device.legacy_updater = True
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixUpdaterUnsupportedError) as error:
        await create_installer(hass, []).async_install(release, TARGET, DEVICE_ID)

    assert "did not return the device to Pixelix" in str(error.value)
    assert f"updater web interface at http://{HOST_A}" in str(error.value)
    assert not device.uploads
    assert STORE_KEY not in hass_storage


async def test_obsolete_backup_of_another_device_is_replaced(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A backup of another device, which was never switched, does not block the installation.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    seed_backup(hass_storage, {"/configuration/old.json": b"0"}, device_id="AABBCCDDEEFF", flash_started=False)
    device = FakeDevice(aioclient_mock)
    device.files = {"/configuration/a.json": b"1"}
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    await create_installer(hass, []).async_install(release, TARGET, DEVICE_ID)

    assert device.sw_version == NEW_SW_VERSION
    assert device.files == {"/configuration/a.json": b"1"}
    assert STORE_KEY not in hass_storage


async def test_marked_backup_of_another_device_blocks_installation(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A backup of an interrupted update of another device is kept and stops the installation.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    seed_backup(hass_storage, {"/configuration/old.json": b"0"}, device_id="AABBCCDDEEFF")
    device = FakeDevice(aioclient_mock)
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError, match="another device"):
        await create_installer(hass, []).async_install(release, TARGET, DEVICE_ID)

    assert not device.uploads
    assert stored_files(hass_storage) == {"/configuration/old.json": b"0"}


async def test_failed_backup_removal_does_not_fail_installation(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    """A backup which can not be removed is logged only, the installation succeeds.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.
        monkeypatch: The pytest monkeypatch fixture.

    Returns:
        None.
    """
    seed_backup(hass_storage, {"/configuration/a.json": b"1"}, flash_started=False)
    remove = AsyncMock(side_effect=OSError("Read-only file system"))
    monkeypatch.setattr(BackupStore, "async_remove", remove)
    device = FakeDevice(aioclient_mock)
    device.files = {"/configuration/a.json": b"1"}
    release = make_release()
    mock_catalog_images(aioclient_mock, release)

    await create_installer(hass, []).async_install(release, TARGET, DEVICE_ID)

    assert device.sw_version == NEW_SW_VERSION
    assert device.files == {"/configuration/a.json": b"1"}
    assert 2 == remove.await_count


async def test_activate_connection_error_continues_to_verify(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A lost answer of the activation is taken as activated and verified.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    device = FakeDevice(aioclient_mock)
    device.files = {"/configuration/a.json": b"1"}
    device.activate_connection_error = True
    release = make_release()
    mock_catalog_images(aioclient_mock, release)
    progress: list[int] = []

    await create_installer(hass, progress).async_install(release, TARGET, DEVICE_ID)

    assert device.sw_version == NEW_SW_VERSION
    assert device.files == {"/configuration/a.json": b"1"}
    assert progress[-4:] == [85, 90, 95, 100]
    assert STORE_KEY not in hass_storage
