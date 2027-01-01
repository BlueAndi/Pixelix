"""Tests of the reload, the removal and the sessions of the firmware update of the Pixelix integration."""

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
from unittest.mock import patch

# Home Assistant and pytest are provided by the test environment only.
# pylint: disable=import-error
from homeassistant.config_entries import ConfigEntryState
from homeassistant.const import CONF_PASSWORD, CONF_USERNAME
from homeassistant.core import HomeAssistant
from homeassistant.data_entry_flow import FlowResultType
from homeassistant.helpers import issue_registry as ir
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from pytest_homeassistant_custom_component.test_util.aiohttp import (
    AiohttpClientMocker,
)

from custom_components.pixelix.const import CONF_INCLUDE_PRERELEASES, DOMAIN
from custom_components.pixelix.recovery import create_installer, get_install_lock

from .fake_device import ENTRY_ID, STORE_KEY, seed_backup
from .helpers import DEVICE_ID_A, HOST_A, mock_device_status, setup_entry

###############################################################################
# Variables
###############################################################################

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


async def test_reload_keeps_lock_and_skips_while_installing(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """An option change during an installation does not reload, a reload keeps the lock.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    mock_device_status(aioclient_mock, HOST_A, DEVICE_ID_A)
    entry = await setup_entry(hass, entry_id=ENTRY_ID)
    lock = get_install_lock(hass, ENTRY_ID)
    runtime_data = entry.runtime_data

    async with lock:
        hass.config_entries.async_update_entry(entry, options={CONF_INCLUDE_PRERELEASES: True})
        await hass.async_block_till_done()

        assert entry.runtime_data is runtime_data
        assert ConfigEntryState.LOADED == entry.state

    assert await hass.config_entries.async_reload(entry.entry_id)
    await hass.async_block_till_done()

    assert entry.runtime_data is not runtime_data
    assert get_install_lock(hass, ENTRY_ID) is lock


async def test_reload_only_on_options_change(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """Only a change of the options reloads the entry, not a new title.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    mock_device_status(aioclient_mock, HOST_A, DEVICE_ID_A)
    entry = await setup_entry(hass, entry_id=ENTRY_ID)
    runtime_data = entry.runtime_data

    hass.config_entries.async_update_entry(entry, title="Living room")
    await hass.async_block_till_done()

    assert entry.runtime_data is runtime_data

    hass.config_entries.async_update_entry(entry, options={CONF_INCLUDE_PRERELEASES: True})
    await hass.async_block_till_done()

    assert entry.runtime_data is not runtime_data
    assert ConfigEntryState.LOADED == entry.state


async def test_remove_entry_cleans_up(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """Removing a device removes its backup and its repair issues.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    seed_backup(hass_storage, {"/configuration/a.json": b"1"}, device_id=DEVICE_ID_A)
    mock_device_status(aioclient_mock, HOST_A, DEVICE_ID_A)
    entry = await setup_entry(hass, entry_id=ENTRY_ID)
    ir.async_create_issue(
        hass,
        DOMAIN,
        f"updater_unsupported_{ENTRY_ID}",
        is_fixable=False,
        severity=ir.IssueSeverity.ERROR,
        translation_key="updater_unsupported",
        translation_placeholders={"name": entry.title},
    )
    registry = ir.async_get(hass)
    assert registry.async_get_issue(DOMAIN, f"update_interrupted_{ENTRY_ID}") is not None

    assert await hass.config_entries.async_remove(entry.entry_id)
    await hass.async_block_till_done()

    assert STORE_KEY not in hass_storage
    assert registry.async_get_issue(DOMAIN, f"update_interrupted_{ENTRY_ID}") is None
    assert registry.async_get_issue(DOMAIN, f"updater_unsupported_{ENTRY_ID}") is None


async def test_remove_entry_waits_for_running_installation(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    hass_storage: dict[str, Any],
) -> None:
    """A device removed during an installation is cleaned up after the installation.

    The installation may still store its backup or create an issue after
    the removal.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        hass_storage: The storage of the Home Assistant test instance.

    Returns:
        None.
    """
    mock_device_status(aioclient_mock, HOST_A, DEVICE_ID_A)
    entry = await setup_entry(hass, entry_id=ENTRY_ID)
    lock = get_install_lock(hass, ENTRY_ID)
    await lock.acquire()

    assert await hass.config_entries.async_remove(entry.entry_id)
    await hass.async_block_till_done()
    # The running installation stores its backup and its issue.
    seed_backup(hass_storage, {"/configuration/a.json": b"1"}, device_id=DEVICE_ID_A)
    ir.async_create_issue(
        hass,
        DOMAIN,
        f"update_interrupted_{ENTRY_ID}",
        is_fixable=True,
        severity=ir.IssueSeverity.ERROR,
        translation_key="update_interrupted",
    )
    lock.release()
    await hass.async_block_till_done(wait_background_tasks=True)

    assert STORE_KEY not in hass_storage
    assert ir.async_get(hass).async_get_issue(DOMAIN, f"update_interrupted_{ENTRY_ID}") is None


async def test_reauthentication_during_installation(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """New credentials are stored at once, the reload waits for the running installation.

    Args:
        hass: Home Assistant test instance.
        aioclient_mock: Mock aiohttp client.

    Returns:
        None.
    """
    mock_device_status(aioclient_mock, HOST_A, DEVICE_ID_A)
    entry = await setup_entry(hass, entry_id=ENTRY_ID)
    runtime_data = entry.runtime_data
    result = await entry.start_reauth_flow(hass)
    lock = get_install_lock(hass, entry.entry_id)
    await lock.acquire()

    result = await hass.config_entries.flow.async_configure(
        result["flow_id"], {CONF_USERNAME: "han", CONF_PASSWORD: "solo"}
    )
    await hass.async_block_till_done()

    assert result["type"] is FlowResultType.ABORT
    assert result["reason"] == "reauth_successful"
    assert entry.data[CONF_PASSWORD] == "solo"
    assert entry.runtime_data is runtime_data

    lock.release()
    await hass.async_block_till_done(wait_background_tasks=True)

    assert entry.runtime_data is not runtime_data


async def test_downloads_use_verified_session(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """The images are downloaded with certificate check, the device is reached without.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    mock_device_status(aioclient_mock, HOST_A, DEVICE_ID_A)
    entry = await setup_entry(hass, entry_id=ENTRY_ID)

    with patch("custom_components.pixelix.recovery.FirmwareInstaller") as installer_class:
        create_installer(hass, entry, lambda percent: None)

    kwargs = installer_class.call_args.kwargs
    assert kwargs["download_session"] is async_get_clientsession(hass)
    assert kwargs["session"] is async_get_clientsession(hass, verify_ssl=False)
    assert kwargs["download_session"] is not kwargs["session"]
