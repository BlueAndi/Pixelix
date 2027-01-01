"""Tests of the options flow of the Pixelix integration."""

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
from unittest.mock import AsyncMock, patch

# Home Assistant is provided by the test environment only.
# pylint: disable=import-error
from homeassistant.data_entry_flow import FlowResultType
from homeassistant.core import HomeAssistant
from pytest_homeassistant_custom_component.test_util.aiohttp import (
    AiohttpClientMocker,
)

from custom_components.pixelix.const import CONF_INCLUDE_PRERELEASES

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


async def test_options_flow_include_prereleases(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
) -> None:
    """The option is stored and the entry is reloaded.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    mock_device_status(aioclient_mock, HOST_A, DEVICE_ID_A)
    entry = await setup_entry(hass)

    result = await hass.config_entries.options.async_init(entry.entry_id)

    assert FlowResultType.FORM == result["type"]
    assert "init" == result["step_id"]

    with patch.object(
        hass.config_entries, "async_reload", new=AsyncMock()
    ) as reload:
        result = await hass.config_entries.options.async_configure(
            result["flow_id"], {CONF_INCLUDE_PRERELEASES: True}
        )
        await hass.async_block_till_done()

    assert FlowResultType.CREATE_ENTRY == result["type"]
    assert {CONF_INCLUDE_PRERELEASES: True} == dict(entry.options)
    reload.assert_awaited_once_with(entry.entry_id)
