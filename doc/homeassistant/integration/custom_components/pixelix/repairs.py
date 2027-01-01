"""Repair flows of the Pixelix integration."""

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
from typing import TYPE_CHECKING

# Home Assistant and voluptuous are provided by the HA runtime only.
# pylint: disable=import-error
import voluptuous as vol
from homeassistant.components.repairs import RepairsFlow
from homeassistant.config_entries import ConfigEntryState
from homeassistant.core import HomeAssistant
from homeassistant.data_entry_flow import FlowResult
from homeassistant.exceptions import HomeAssistantError

from .api import PixelixAuthError, PixelixError
from .update import create_installer, delete_issues

if TYPE_CHECKING:
    from . import PixelixConfigEntry

###############################################################################
# Variables
###############################################################################
_LOGGER = logging.getLogger(__name__)

###############################################################################
# Classes
###############################################################################


class PixelixRestoreFlow(RepairsFlow):
    """Restore the configuration backup after a failed restore."""

    def __init__(self, entry_id: str) -> None:
        """Create the flow.

        Args:
            self: The flow instance.
            entry_id: The id of the config entry of the device.

        Returns:
            None.
        """
        super().__init__()
        self._entry_id = entry_id

    async def async_step_init(self, user_input: dict[str, str] | None = None) -> FlowResult:
        """Start the flow with the confirmation.

        Args:
            self: The flow instance.
            user_input: Not used.

        Returns:
            The confirmation form.
        """
        del user_input

        return await self.async_step_confirm()

    async def async_step_confirm(self, user_input: dict[str, str] | None = None) -> FlowResult:
        """Ask for the confirmation and restore the backup.

        Args:
            self: The flow instance.
            user_input: The submitted form, None before the user confirmed.

        Returns:
            The form, the end of the flow or the abort, if the backup could
            not be restored.
        """
        entry = self.hass.config_entries.async_get_entry(self._entry_id)
        if entry is None or ConfigEntryState.LOADED != entry.state:
            return self.async_abort(reason="restore_failed")

        if user_input is None:
            return self.async_show_form(
                step_id="confirm",
                data_schema=vol.Schema({}),
                description_placeholders={"name": entry.title},
            )

        lock = entry.runtime_data.install_lock
        if lock.locked():
            return self.async_abort(reason="busy")

        async with lock:
            return await self._async_restore(entry)

    async def _async_restore(self, entry: "PixelixConfigEntry") -> FlowResult:
        """Restore the backup of a device.

        Args:
            self: The flow instance.
            entry: The config entry of the device.

        Returns:
            The end of the flow, which is an abort if nothing was restored.
        """
        installer = create_installer(self.hass, entry, _ignore_progress)
        try:
            restored = await installer.async_restore_backup()
        except PixelixAuthError:
            entry.async_start_reauth(self.hass)
            return self.async_abort(reason="restore_failed")
        except (PixelixError, HomeAssistantError) as err:
            _LOGGER.debug(
                "The restore of %s failed (%s).",
                entry.title,
                type(err).__name__,
            )
            return self.async_abort(reason="restore_failed")

        delete_issues(self.hass, entry)

        if not restored:
            # There is nothing left to restore, the issues are obsolete.
            return self.async_abort(reason="no_backup")

        return self.async_create_entry(data={})


###############################################################################
# Functions
###############################################################################


def _ignore_progress(percent: int) -> None:
    """Ignore the progress of the restore, the flow has no progress display.

    Args:
        percent: The progress in percent.

    Returns:
        None.
    """
    del percent


async def async_create_fix_flow(
    hass: HomeAssistant,
    issue_id: str,
    data: dict[str, str | int | float | None] | None,
) -> RepairsFlow:
    """Create the fix flow of a fixable issue.

    Args:
        hass: The Home Assistant instance.
        issue_id: The id of the issue.
        data: The data of the issue, which holds the id of the config entry.

    Returns:
        The flow which restores the configuration backup.
    """
    del hass, issue_id

    return PixelixRestoreFlow(str((data or {}).get("entry_id", "")))
