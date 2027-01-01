"""Fixtures of the Pixelix tests."""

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
from unittest.mock import AsyncMock, patch

import pytest

from custom_components.pixelix.catalog import Catalog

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
def auto_enable_custom_integrations(enable_custom_integrations: object) -> Iterator[None]:
    """Load the integration from the custom_components folder.

    Args:
        enable_custom_integrations: The fixture of the Home Assistant test
            plugin, which enables custom integrations.

    Yields:
        None, while the integration is enabled.
    """
    del enable_custom_integrations

    yield


@pytest.fixture(autouse=True)
def catalog_fetch() -> Iterator[AsyncMock]:
    """Replace the download of the release catalog by an empty catalog.

    A test which needs a catalog sets ``return_value`` or ``side_effect`` of
    the mock.

    Yields:
        The mock, which replaces async_fetch_catalog of the coordinator.
    """
    with patch(
        "custom_components.pixelix.coordinator.async_fetch_catalog",
        new=AsyncMock(return_value=Catalog(None, None)),
    ) as mock:
        yield mock
