"""Stages, errors and transfers shared by the installers of a Pixelix device."""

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
import hashlib
import time
from collections.abc import Awaitable, Callable
from enum import StrEnum
from http import HTTPStatus
from typing import TypeVar

# Home Assistant and its libraries are provided by the HA runtime only.
# pylint: disable=import-error
import aiohttp
from homeassistant.exceptions import HomeAssistantError

from .api import PixelixAuthError, PixelixError
from .const import DOWNLOAD_TIMEOUT, POLL_INTERVAL

###############################################################################
# Variables
###############################################################################
# The result of a polled request.
_T = TypeVar("_T")

###############################################################################
# Classes
###############################################################################


class InstallStage(StrEnum):
    """The stage of an installation."""

    PREPARE = "prepare"
    BACKUP = "backup"
    SWITCH = "switch"
    FLASH = "flash"
    ACTIVATE = "activate"
    VERIFY = "verify"
    RESTORE = "restore"


# Its methods come from the Home Assistant base class, which the lint job of the CI does not install.
# pylint: disable-next=too-few-public-methods
class PixelixInstallError(HomeAssistantError):
    """The installation of a release failed."""

    def __init__(
        self, message: str, stage: InstallStage, updater_url: str | None = None
    ) -> None:
        """Create the error.

        Args:
            self: The error instance.
            message: The reason of the failure.
            stage: The stage in which the installation failed.
            updater_url: The URL of the web interface of the PixelixUpdater,
                if it was reached and the device may still run it.

        Returns:
            None.
        """
        super().__init__(message)
        self.stage = stage
        self.updater_url = updater_url


###############################################################################
# Functions
###############################################################################


async def async_download(
    session: aiohttp.ClientSession,
    url: str,
    sha256: str,
    updater_url: str | None = None,
) -> bytes:
    """Download an image and check its hash.

    Args:
        session: The HTTP session for the download, which verifies
            certificates.
        url: The URL of the image.
        sha256: The expected SHA-256 as hex string.
        updater_url: The URL of the web interface of the PixelixUpdater,
            which a failure reports, if the device may run it.

    Returns:
        The content of the image.

    Raises:
        PixelixInstallError: The download failed or the hash differs.
    """
    try:
        async with asyncio.timeout(DOWNLOAD_TIMEOUT):
            async with session.get(url) as response:
                status = response.status
                content = await response.read()
    except (aiohttp.ClientError, TimeoutError) as err:
        raise PixelixInstallError(
            f"The download of {url} failed.",
            InstallStage.PREPARE,
            updater_url,
        ) from err

    if status != HTTPStatus.OK:
        raise PixelixInstallError(
            f"The download of {url} failed with HTTP {status}.",
            InstallStage.PREPARE,
            updater_url,
        )

    if hashlib.sha256(content).hexdigest() != sha256.lower():
        raise PixelixInstallError(
            f"The image {url} does not match its checksum.",
            InstallStage.PREPARE,
            updater_url,
        )

    return content


async def async_poll(
    attempt: Callable[[], Awaitable[_T]],
    timeout: float,
    message: str,
    stage: InstallStage,
    updater_url: str | None = None,
) -> _T:
    """Repeat a request until it succeeds or the time is up.

    The device restarts meanwhile, therefore every error except a
    rejected web login is expected. An attempt which gets an answer, but
    not the expected one, raises a PixelixError to be repeated.

    Args:
        attempt: Sends the request.
        timeout: The time limit in seconds.
        message: The reason of the error after the time limit.
        stage: The stage of the installation, which the error reports.
        updater_url: The URL of the web interface of the PixelixUpdater,
            which the error reports, if the device may run it.

    Returns:
        The result of the first successful request.

    Raises:
        PixelixInstallError: The time is up.
        PixelixAuthError: The web login was rejected.
    """
    deadline = time.monotonic() + timeout

    while True:
        await asyncio.sleep(POLL_INTERVAL)
        try:
            return await attempt()
        except PixelixAuthError:
            raise
        except PixelixError as err:
            if deadline <= time.monotonic():
                raise PixelixInstallError(message, stage, updater_url) from err
