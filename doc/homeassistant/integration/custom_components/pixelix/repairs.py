"""Repair flow of an interrupted firmware update of the Pixelix integration."""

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
from homeassistant.helpers import issue_registry as ir

from .api import PixelixAuthError, PixelixError
from .backup import BackupCorruptError, BackupStore
from .const import DOMAIN
from .installer import PixelixUpdaterUnsupportedError
from .recovery import (
    async_refresh_device_version,
    async_sync_interrupted_issue,
    create_installer,
    create_unsupported_issue,
    delete_issues,
    get_install_lock,
    interrupted_issue_id,
    interrupted_placeholders,
)

if TYPE_CHECKING:
    from . import PixelixConfigEntry

###############################################################################
# Variables
###############################################################################
_LOGGER = logging.getLogger(__name__)

###############################################################################
# Classes
###############################################################################


class PixelixRecoveryFlow(RepairsFlow):
    """Finish an interrupted firmware update with the stored backup.

    The installer continues in the state in which the device is found: in
    its updater it flashes again, on the version of the update it restores
    the configuration only, on another version it switches and flashes.
    """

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
        """Ask for the confirmation and finish the update.

        Args:
            self: The flow instance.
            user_input: The submitted form, None before the user confirmed.

        Returns:
            The form, the end of the flow or the abort, if the update could
            not be finished.
        """
        entry = self.hass.config_entries.async_get_entry(self._entry_id)
        if entry is None or ConfigEntryState.LOADED != entry.state:
            return self.async_abort(reason="recovery_failed")

        if user_input is None:
            return await self._async_show_confirm(entry)

        lock = get_install_lock(self.hass, self._entry_id)
        if lock.locked():
            return self.async_abort(reason="busy")

        async with lock:
            return await self._async_recover(entry)

    async def _async_show_confirm(self, entry: "PixelixConfigEntry") -> FlowResult:
        """Show the confirmation with the placeholders of the issue.

        If the issue is already gone, the placeholders are taken from the
        stored backup, because the text needs the version and the URL.

        Args:
            self: The flow instance.
            entry: The config entry of the device.

        Returns:
            The form, or the abort if nothing is left to finish.
        """
        issue = ir.async_get(self.hass).async_get_issue(DOMAIN, interrupted_issue_id(self._entry_id))
        placeholders = dict(issue.translation_placeholders or {}) if issue is not None else {}

        reason = "no_backup"

        if not placeholders:
            try:
                backup = await BackupStore(self.hass, entry.entry_id).async_load_pending()
            except BackupCorruptError:
                backup = None
                reason = "recovery_failed"
            if backup is not None:
                placeholders = interrupted_placeholders(entry.title, backup)

        if not placeholders:
            result = self.async_abort(reason=reason)
        else:
            result = self.async_show_form(step_id="confirm", data_schema=vol.Schema({}), description_placeholders=placeholders)

        return result

    async def _async_recover(self, entry: "PixelixConfigEntry") -> FlowResult:
        """Finish the interrupted update of a device with its stored backup.

        Args:
            self: The flow instance.
            entry: The config entry of the device.

        Returns:
            The end of the flow, which is an abort if nothing was done.
        """
        try:
            backup = await BackupStore(self.hass, entry.entry_id).async_load()
        except BackupCorruptError:
            _LOGGER.warning("The configuration backup of %s is unreadable, it is kept unchanged.", entry.title)
            return self.async_abort(reason="recovery_failed")

        if backup is None:
            # There is nothing left to recover, the issue is obsolete.
            ir.async_delete_issue(self.hass, DOMAIN, interrupted_issue_id(entry.entry_id))
            return self.async_abort(reason="no_backup")

        installer = create_installer(self.hass, entry, _ignore_progress)
        try:
            await installer.async_install(backup.release, backup.target, backup.device_id)
        except (PixelixError, HomeAssistantError) as err:
            _LOGGER.warning(
                "The repair of the update of %s failed (%s).",
                entry.title,
                type(err).__name__,
            )
            if isinstance(err, PixelixUpdaterUnsupportedError):
                create_unsupported_issue(self.hass, entry)
            await async_sync_interrupted_issue(self.hass, entry.entry_id, entry.title)
            if isinstance(err, PixelixAuthError):
                entry.async_start_reauth(self.hass)
            return self.async_abort(
                reason="recovery_failed",
                description_placeholders=interrupted_placeholders(entry.title, backup),
            )

        delete_issues(self.hass, entry.entry_id)
        await async_refresh_device_version(self.hass, entry)

        return self.async_create_entry(data={})


###############################################################################
# Functions
###############################################################################


def _ignore_progress(percent: int) -> None:
    """Ignore the progress of the repair, the flow has no progress display.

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
        The flow which finishes the interrupted update.
    """
    del hass, issue_id

    return PixelixRecoveryFlow(str((data or {}).get("entry_id", "")))
