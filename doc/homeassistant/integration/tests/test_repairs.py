"""Tests of the repair flow of an interrupted update of the Pixelix integration."""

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
from unittest.mock import AsyncMock, MagicMock, patch

# Home Assistant and pytest are provided by the test environment only.
# pylint: disable=import-error
import pytest
from homeassistant.components.repairs import RepairsFlowManager, repairs_flow_manager
from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant
from homeassistant.data_entry_flow import FlowResultType
from homeassistant.helpers import issue_registry as ir
from homeassistant.setup import async_setup_component
from pytest_homeassistant_custom_component.test_util.aiohttp import (
    AiohttpClientMocker,
)

from custom_components.pixelix.api import PixelixAuthError
from custom_components.pixelix.const import DOMAIN
from custom_components.pixelix.installer import InstallStage, PixelixInstallError
from custom_components.pixelix.recovery import get_install_lock
from custom_components.pixelix.repairs import PixelixRecoveryFlow

from .fake_device import ENTRY_ID, STORE_KEY, TARGET, make_release, seed_backup
from .helpers import DEVICE_ID_A, HOST_A, mock_device_status, setup_entry

###############################################################################
# Variables
###############################################################################
ISSUE_ID = f"update_interrupted_{ENTRY_ID}"

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


@pytest.fixture(name="installer")
def fixture_installer() -> Iterator[MagicMock]:
    """Replace the firmware installer of the recovery.

    Yields:
        The mocked installer instance.
    """
    instance = MagicMock()
    instance.async_install = AsyncMock()

    with patch(
        "custom_components.pixelix.recovery.FirmwareInstaller",
        return_value=instance,
    ):
        yield instance


async def setup_interrupted(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> tuple[ConfigEntry, RepairsFlowManager]:
    """Set up a device whose update was interrupted, and the repairs.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        The config entry and the flow manager of the repairs.
    """
    seed_backup(hass_storage, {"/configuration/a.json": b"1"}, device_id=DEVICE_ID_A)
    mock_device_status(aioclient_mock, HOST_A, DEVICE_ID_A)
    entry = await setup_entry(hass, entry_id=ENTRY_ID)
    assert await async_setup_component(hass, "repairs", {})
    manager = repairs_flow_manager(hass)
    assert manager is not None

    return entry, manager


async def test_recovery_flow_uses_stored_backup(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
    installer: MagicMock,
) -> None:
    """The repair installs the release of the backup and removes the issue.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.
        installer: The mocked installer.

    Returns:
        None.
    """
    entry, manager = await setup_interrupted(hass, aioclient_mock, hass_storage)

    form = await manager.async_init(DOMAIN, context={"issue_id": ISSUE_ID})

    assert FlowResultType.FORM == form["type"]
    assert "confirm" == form["step_id"]
    assert {"name": entry.title, "version": "11.0.0", "url": f"http://{HOST_A}"} == form["description_placeholders"]

    result = await manager.async_configure(form["flow_id"], {})

    installer.async_install.assert_awaited_once_with(make_release(), TARGET, DEVICE_ID_A)
    assert FlowResultType.CREATE_ENTRY == result["type"]
    assert ir.async_get(hass).async_get_issue(DOMAIN, ISSUE_ID) is None


async def test_recovery_flow_failure_keeps_issue(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
    installer: MagicMock,
) -> None:
    """A failed repair aborts and keeps the issue.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.
        installer: The mocked installer.

    Returns:
        None.
    """
    _, manager = await setup_interrupted(hass, aioclient_mock, hass_storage)
    installer.async_install.side_effect = PixelixInstallError("offline", InstallStage.PREPARE)

    form = await manager.async_init(DOMAIN, context={"issue_id": ISSUE_ID})
    result = await manager.async_configure(form["flow_id"], {})

    assert FlowResultType.ABORT == result["type"]
    assert "recovery_failed" == result["reason"]
    assert ir.async_get(hass).async_get_issue(DOMAIN, ISSUE_ID) is not None


async def test_recovery_flow_auth_failure_starts_reauth(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
    installer: MagicMock,
) -> None:
    """A rejected web login aborts the repair and starts the reauthentication.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.
        installer: The mocked installer.

    Returns:
        None.
    """
    entry, manager = await setup_interrupted(hass, aioclient_mock, hass_storage)
    installer.async_install.side_effect = PixelixAuthError("no")

    form = await manager.async_init(DOMAIN, context={"issue_id": ISSUE_ID})
    result = await manager.async_configure(form["flow_id"], {})
    await hass.async_block_till_done()

    assert "recovery_failed" == result["reason"]
    assert ir.async_get(hass).async_get_issue(DOMAIN, ISSUE_ID) is not None
    flows = hass.config_entries.flow.async_progress()
    assert [(entry.entry_id, "reauth")] == [(flow["context"]["entry_id"], flow["context"]["source"]) for flow in flows]


async def test_recovery_flow_is_busy(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
    installer: MagicMock,
) -> None:
    """The repair aborts while an installation or repair runs.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.
        installer: The mocked installer.

    Returns:
        None.
    """
    _, manager = await setup_interrupted(hass, aioclient_mock, hass_storage)
    form = await manager.async_init(DOMAIN, context={"issue_id": ISSUE_ID})

    async with get_install_lock(hass, ENTRY_ID):
        result = await manager.async_configure(form["flow_id"], {})

    assert FlowResultType.ABORT == result["type"]
    assert "busy" == result["reason"]
    installer.async_install.assert_not_awaited()
    assert ir.async_get(hass).async_get_issue(DOMAIN, ISSUE_ID) is not None


async def test_recovery_flow_confirm_without_issue_uses_backup(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """The confirmation takes its placeholders from the backup, if the issue is already gone.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    entry, _ = await setup_interrupted(hass, aioclient_mock, hass_storage)
    ir.async_delete_issue(hass, DOMAIN, ISSUE_ID)
    flow = PixelixRecoveryFlow(ENTRY_ID)
    flow.hass = hass

    form = await flow.async_step_confirm()

    assert FlowResultType.FORM == form["type"]
    assert {"name": entry.title, "version": "11.0.0", "url": f"http://{HOST_A}"} == form["description_placeholders"]


async def test_recovery_flow_confirm_without_issue_and_backup(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """Without issue and backup the confirmation aborts, there is nothing to finish.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    await setup_interrupted(hass, aioclient_mock, hass_storage)
    ir.async_delete_issue(hass, DOMAIN, ISSUE_ID)
    del hass_storage[STORE_KEY]
    flow = PixelixRecoveryFlow(ENTRY_ID)
    flow.hass = hass

    result = await flow.async_step_confirm()

    assert FlowResultType.ABORT == result["type"]
    assert "no_backup" == result["reason"]


async def test_recovery_flow_without_backup(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
    installer: MagicMock,
) -> None:
    """Without a stored backup the repair aborts and removes the obsolete issue.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.
        installer: The mocked installer.

    Returns:
        None.
    """
    _, manager = await setup_interrupted(hass, aioclient_mock, hass_storage)
    form = await manager.async_init(DOMAIN, context={"issue_id": ISSUE_ID})
    del hass_storage[STORE_KEY]

    result = await manager.async_configure(form["flow_id"], {})

    assert FlowResultType.ABORT == result["type"]
    assert "no_backup" == result["reason"]
    installer.async_install.assert_not_awaited()
    assert ir.async_get(hass).async_get_issue(DOMAIN, ISSUE_ID) is None


async def test_recovery_flow_without_loaded_entry(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
    installer: MagicMock,
) -> None:
    """The repair aborts if the entry is not loaded.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.
        installer: The mocked installer.

    Returns:
        None.
    """
    entry, manager = await setup_interrupted(hass, aioclient_mock, hass_storage)
    form = await manager.async_init(DOMAIN, context={"issue_id": ISSUE_ID})
    assert await hass.config_entries.async_unload(entry.entry_id)
    await hass.async_block_till_done()

    result = await manager.async_configure(form["flow_id"], {})

    assert FlowResultType.ABORT == result["type"]
    assert "recovery_failed" == result["reason"]
    installer.async_install.assert_not_awaited()
    assert ir.async_get(hass).async_get_issue(DOMAIN, ISSUE_ID) is not None
