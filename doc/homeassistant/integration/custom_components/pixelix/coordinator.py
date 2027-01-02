"""Coordinator which reads the release catalog of Pixelix."""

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
import logging

# Home Assistant is provided by the HA runtime only.
# pylint: disable=import-error
from homeassistant.core import HomeAssistant
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from homeassistant.helpers.update_coordinator import (
    DataUpdateCoordinator,
    UpdateFailed,
)
from homeassistant.util.hass_dict import HassKey

from .catalog import Catalog, CatalogError, async_fetch_catalog
from .const import CATALOG_UPDATE_INTERVAL

###############################################################################
# Variables
###############################################################################
_LOGGER = logging.getLogger(__name__)

# Key of the coordinator in hass.data. The class is defined below.
CATALOG_KEY: HassKey["PixelixCatalogCoordinator"] = HassKey("pixelix_catalog")

###############################################################################
# Classes
###############################################################################


# Its methods come from the Home Assistant base class, which the lint job of the CI does not install.
# pylint: disable-next=too-few-public-methods
class PixelixCatalogCoordinator(DataUpdateCoordinator[Catalog]):
    """Read the release catalog, which all Pixelix devices share."""

    def __init__(self, hass: HomeAssistant) -> None:
        """Create the coordinator.

        Args:
            self: The coordinator instance.
            hass: The Home Assistant instance.

        Returns:
            None.
        """
        super().__init__(
            hass,
            _LOGGER,
            config_entry=None,
            name="pixelix catalog",
            update_interval=CATALOG_UPDATE_INTERVAL,
        )

    async def _async_update_data(self) -> Catalog:
        """Download the release catalog.

        Args:
            self: The coordinator instance.

        Returns:
            The newest stable release and the newest release of all.

        Raises:
            UpdateFailed: The catalog is not reachable or not valid.
        """
        try:
            return await async_fetch_catalog(
                async_get_clientsession(self.hass)
            )
        except CatalogError as err:
            raise UpdateFailed(
                f"The release catalog can not be read: {err}"
            ) from err


###############################################################################
# Functions
###############################################################################


def async_get_catalog_coordinator(
    hass: HomeAssistant,
) -> PixelixCatalogCoordinator:
    """Get the catalog coordinator and create it on first use.

    Args:
        hass: The Home Assistant instance.

    Returns:
        The coordinator, which all config entries share.
    """
    coordinator = hass.data.get(CATALOG_KEY)

    if coordinator is None:
        coordinator = PixelixCatalogCoordinator(hass)
        hass.data[CATALOG_KEY] = coordinator

    return coordinator
