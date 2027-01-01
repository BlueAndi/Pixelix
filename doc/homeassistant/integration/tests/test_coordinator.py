"""Tests of the release catalog coordinator of the Pixelix integration."""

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
from unittest.mock import AsyncMock

# Home Assistant is provided by the test environment only.
# pylint: disable=import-error
from homeassistant.config_entries import ConfigEntryState
from homeassistant.const import STATE_UNAVAILABLE
from homeassistant.core import HomeAssistant
from homeassistant.helpers import entity_registry as er
from pytest_homeassistant_custom_component.test_util.aiohttp import (
    AiohttpClientMocker,
)

from custom_components.pixelix.catalog import Catalog, CatalogError, Release
from custom_components.pixelix.const import DOMAIN
from custom_components.pixelix.coordinator import (
    async_get_catalog_coordinator,
)

from .helpers import (
    DEVICE_ID_A,
    DEVICE_ID_B,
    HOST_A,
    HOST_B,
    HOSTNAME_B,
    mock_device_status,
    setup_entry,
)

###############################################################################
# Variables
###############################################################################
STABLE = Release("11.0.0", "v11.0.0", False, {})

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


async def test_coordinator_refresh(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """The catalog is read once and shared by all devices.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    catalog_fetch.return_value = Catalog(STABLE, STABLE)
    mock_device_status(aioclient_mock, HOST_A, DEVICE_ID_A)
    mock_device_status(aioclient_mock, HOST_B, DEVICE_ID_B)

    await setup_entry(hass)
    coordinator = async_get_catalog_coordinator(hass)

    assert coordinator.data is not None
    assert coordinator.data.stable is not None
    assert "11.0.0" == coordinator.data.stable.version
    assert 1 == catalog_fetch.await_count

    await setup_entry(hass, HOST_B, DEVICE_ID_B, HOSTNAME_B)

    assert coordinator is async_get_catalog_coordinator(hass)
    assert 1 == catalog_fetch.await_count


async def test_coordinator_failure_does_not_block_setup(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    catalog_fetch: AsyncMock,
) -> None:
    """A catalog which can not be read does not block the setup.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        catalog_fetch: The mock of the catalog download.

    Returns:
        None.
    """
    catalog_fetch.side_effect = CatalogError("x")
    mock_device_status(aioclient_mock, HOST_A, DEVICE_ID_A)

    entry = await setup_entry(hass)

    assert ConfigEntryState.LOADED == entry.state
    assert not async_get_catalog_coordinator(hass).last_update_success


async def test_unload_entry_unloads_update_platform(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
) -> None:
    """Unloading the entry unloads the update platform, too.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    mock_device_status(aioclient_mock, HOST_A, DEVICE_ID_A)
    entry = await setup_entry(hass)
    entity_id = er.async_get(hass).async_get_entity_id("update", DOMAIN, f"{entry.unique_id}_firmware")

    assert entity_id is not None
    assert STATE_UNAVAILABLE != hass.states.get(entity_id).state

    assert await hass.config_entries.async_unload(entry.entry_id)
    await hass.async_block_till_done()

    assert ConfigEntryState.NOT_LOADED == entry.state
    assert STATE_UNAVAILABLE == hass.states.get(entity_id).state
