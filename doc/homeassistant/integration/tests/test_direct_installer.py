"""Tests of the installer of the Pixelix integration for the Ulanzi TC002."""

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

# Home Assistant and pytest are provided by the test environment only.
# pylint: disable=import-error
import pytest
from homeassistant.core import HomeAssistant
from pytest_homeassistant_custom_component.test_util.aiohttp import (
    AiohttpClientMocker,
)

from custom_components.pixelix import direct_installer, install_common
from custom_components.pixelix.api import PixelixAuthError
from custom_components.pixelix.install_common import InstallStage, PixelixInstallError

from .fake_device import NEW_SW_VERSION, OLD_SW_VERSION, requested
from .fake_tc002 import (
    BOARD,
    BUSY_MESSAGE,
    DATA_IMAGE,
    PROGRAM_IMAGE,
    TC002_DEVICE_ID,
    TC002_HOST,
    FakeTc002Device,
    create_direct_installer,
    make_direct_release,
    mock_direct_images,
    upload_requests,
)

###############################################################################
# Variables
###############################################################################

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


@pytest.fixture(autouse=True)
def fast_polling(monkeypatch: pytest.MonkeyPatch) -> None:
    """Poll the device without waiting and give up after a short time.

    Args:
        monkeypatch: The pytest monkeypatch fixture.

    Returns:
        None.
    """
    monkeypatch.setattr(install_common, "POLL_INTERVAL", 0)
    monkeypatch.setattr(direct_installer, "APP_TIMEOUT", 0.05)


async def test_install_uploads_filesystem_then_firmware(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """The filesystem is updated first, then the firmware.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeTc002Device(aioclient_mock)
    release = make_direct_release()
    mock_direct_images(aioclient_mock, release)
    progress: list[int] = []

    await create_direct_installer(hass, progress).async_install(
        release, BOARD, TC002_DEVICE_ID
    )

    assert device.uploads == [
        ("filesystem", DATA_IMAGE),
        ("firmware", PROGRAM_IMAGE),
    ]
    assert device.sw_version == NEW_SW_VERSION
    assert device.fs_version == NEW_SW_VERSION
    assert progress == [10, 30, 50, 70, 100]


async def test_install_skips_filesystem_at_release_version(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A filesystem which has the release version is not uploaded again.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeTc002Device(aioclient_mock)
    device.fs_version = NEW_SW_VERSION
    release = make_direct_release()
    mock_direct_images(aioclient_mock, release)
    progress: list[int] = []

    await create_direct_installer(hass, progress).async_install(
        release, BOARD, TC002_DEVICE_ID
    )

    assert device.uploads == [("firmware", PROGRAM_IMAGE)]
    assert device.sw_version == NEW_SW_VERSION
    assert progress == [10, 30, 50, 70, 100]


async def test_install_missing_version_file_uploads_filesystem(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A device without a filesystem version gets the filesystem uploaded.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeTc002Device(aioclient_mock)
    device.fs_version = None
    release = make_direct_release()
    mock_direct_images(aioclient_mock, release)
    progress: list[int] = []

    await create_direct_installer(hass, progress).async_install(
        release, BOARD, TC002_DEVICE_ID
    )

    assert device.uploads == [
        ("filesystem", DATA_IMAGE),
        ("firmware", PROGRAM_IMAGE),
    ]
    assert device.fs_version == NEW_SW_VERSION
    assert device.sw_version == NEW_SW_VERSION
    assert progress == [10, 30, 50, 70, 100]


async def test_install_without_images_for_board_uploads_nothing(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A release without images for the board stops the installation before any download.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeTc002Device(aioclient_mock)
    release = make_direct_release(board="other-board")

    with pytest.raises(PixelixInstallError, match="provides no images for") as error:
        await create_direct_installer(hass, []).async_install(release, BOARD, TC002_DEVICE_ID)

    assert error.value.stage is InstallStage.PREPARE
    assert not device.uploads
    assert upload_requests(aioclient_mock) == 0


async def test_install_download_failure_uploads_nothing(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A failed download stops the installation before any upload.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeTc002Device(aioclient_mock)
    release = make_direct_release()
    images = release.direct_targets[BOARD]
    aioclient_mock.get(images.program_url, status=404)
    aioclient_mock.get(images.data_url, content=DATA_IMAGE)

    with pytest.raises(PixelixInstallError, match="HTTP 404") as error:
        await create_direct_installer(hass, []).async_install(release, BOARD, TC002_DEVICE_ID)

    assert error.value.stage is InstallStage.PREPARE
    assert not device.uploads
    assert upload_requests(aioclient_mock) == 0


async def test_install_checksum_mismatch_uploads_nothing(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """An image with a wrong hash stops the installation before any upload.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeTc002Device(aioclient_mock)
    release = make_direct_release()
    mock_direct_images(aioclient_mock, release, data=b"tampered")

    with pytest.raises(PixelixInstallError) as error:
        await create_direct_installer(hass, []).async_install(
            release, BOARD, TC002_DEVICE_ID
        )

    assert error.value.stage is InstallStage.PREPARE
    assert error.value.updater_url is None
    assert not device.uploads
    assert upload_requests(aioclient_mock) == 0


async def test_install_size_mismatch_uploads_nothing(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """An image with another size than the manifest states is rejected.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeTc002Device(aioclient_mock)
    release = make_direct_release(program_size=len(PROGRAM_IMAGE) + 1)
    mock_direct_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_direct_installer(hass, []).async_install(
            release, BOARD, TC002_DEVICE_ID
        )

    assert error.value.stage is InstallStage.PREPARE
    assert error.value.updater_url is None
    assert not device.uploads
    assert upload_requests(aioclient_mock) == 0


async def test_install_busy_fails_in_flash(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A device with another update in progress is not retried.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeTc002Device(aioclient_mock)
    device.busy = True
    release = make_direct_release()
    mock_direct_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_direct_installer(hass, []).async_install(
            release, BOARD, TC002_DEVICE_ID
        )

    assert error.value.stage is InstallStage.FLASH
    assert error.value.updater_url is None
    assert BUSY_MESSAGE in str(error.value)
    assert upload_requests(aioclient_mock) == 1
    assert not requested(aioclient_mock, "get", "/rest/api/v1/device")


async def test_install_busy_on_firmware_fails_in_flash(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A refused firmware upload is not retried.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeTc002Device(aioclient_mock)
    device.fs_version = NEW_SW_VERSION
    device.busy = True
    release = make_direct_release()
    mock_direct_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_direct_installer(hass, []).async_install(
            release, BOARD, TC002_DEVICE_ID
        )

    assert error.value.stage is InstallStage.FLASH
    assert error.value.updater_url is None
    assert str(error.value) == BUSY_MESSAGE
    assert upload_requests(aioclient_mock) == 1
    assert not requested(aioclient_mock, "get", "/rest/api/v1/device")


async def test_install_no_answer_after_firmware_fails_in_verify(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A device which does not answer after the firmware upload is reported as such.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeTc002Device(aioclient_mock)
    device.fs_version = NEW_SW_VERSION
    device.restart_refusals = 10**9
    release = make_direct_release()
    mock_direct_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_direct_installer(hass, []).async_install(
            release, BOARD, TC002_DEVICE_ID
        )

    assert error.value.stage is InstallStage.VERIFY
    assert error.value.updater_url is None
    assert str(error.value) == "The device did not answer after the firmware update."
    assert device.uploads == [("firmware", PROGRAM_IMAGE)]


async def test_install_answer_then_silence_fails_with_no_answer(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A device which answered once with the old version and then never again did not answer.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeTc002Device(aioclient_mock)
    device.fs_version = NEW_SW_VERSION
    device.restart_refusals = 0
    device.rollback = True
    device.silent_after_answer = True
    release = make_direct_release()
    mock_direct_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_direct_installer(hass, []).async_install(
            release, BOARD, TC002_DEVICE_ID
        )

    assert error.value.stage is InstallStage.VERIFY
    assert str(error.value) == "The device did not answer after the firmware update."


async def test_install_rollback_fails_in_verify(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A firmware which the supervisor rolls back fails the verification.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeTc002Device(aioclient_mock)
    device.rollback = True
    release = make_direct_release()
    mock_direct_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_direct_installer(hass, []).async_install(
            release, BOARD, TC002_DEVICE_ID
        )

    assert error.value.stage is InstallStage.VERIFY
    assert error.value.updater_url is None
    assert str(error.value) == (
        f"The device runs version {OLD_SW_VERSION.removeprefix('v')} instead of 11.0.0. "
        "The supervisor may have rolled the firmware back."
    )
    assert device.sw_version == OLD_SW_VERSION


async def test_install_filesystem_not_applied_fails_in_verify(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A filesystem which keeps its version fails before the firmware upload.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeTc002Device(aioclient_mock)
    device.filesystem_rollback = True
    release = make_direct_release()
    mock_direct_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_direct_installer(hass, []).async_install(
            release, BOARD, TC002_DEVICE_ID
        )

    assert error.value.stage is InstallStage.VERIFY
    assert error.value.updater_url is None
    assert str(error.value) == "The filesystem update was not applied."
    assert device.uploads == [("filesystem", DATA_IMAGE)]


async def test_install_other_device_fails_in_verify(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """Another device which answers after the firmware upload is reported.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeTc002Device(aioclient_mock)
    device.device_id_after_firmware = "AABBCCDDEEFF"
    release = make_direct_release()
    mock_direct_images(aioclient_mock, release)

    with pytest.raises(PixelixInstallError) as error:
        await create_direct_installer(hass, []).async_install(
            release, BOARD, TC002_DEVICE_ID
        )

    assert error.value.stage is InstallStage.VERIFY
    assert str(error.value) == f"{TC002_HOST} is another device than the updated one."


async def test_install_auth_error_propagates(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A rejected web login of an upload is reported as such.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    device = FakeTc002Device(aioclient_mock)
    device.unauthorized = True
    release = make_direct_release()
    mock_direct_images(aioclient_mock, release)

    with pytest.raises(PixelixAuthError):
        await create_direct_installer(hass, []).async_install(
            release, BOARD, TC002_DEVICE_ID
        )

    assert not device.uploads
