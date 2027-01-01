"""Installation of a Pixelix release directly through the Pixelix REST API."""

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
from collections.abc import Callable
from http import HTTPStatus

# Home Assistant and its libraries are provided by the HA runtime only.
# pylint: disable=import-error
import aiohttp
from yarl import URL

from .api import (
    DirectUpdateKind,
    PixelixAuthError,
    PixelixClient,
    PixelixError,
    PixelixRequestError,
    PixelixResponseError,
)
from .catalog import DirectImages, Release, normalize_version
from .const import APP_TIMEOUT
from .installer import InstallStage, PixelixInstallError, async_download, async_poll

###############################################################################
# Variables
###############################################################################
# Neither the web login nor a file or image content is ever logged.
_LOGGER = logging.getLogger(__name__)

# Progress in percent after each stage.
_PROGRESS_DOWNLOADED = 10
_PROGRESS_FILESYSTEM_UPLOADED = 30
_PROGRESS_FILESYSTEM_VERIFIED = 50
_PROGRESS_FIRMWARE_UPLOADED = 70
_PROGRESS_VERIFIED = 100

_FILESYSTEM_NOT_APPLIED_MESSAGE = "The filesystem update was not applied."

_NO_ANSWER_MESSAGE = "The device did not answer after the firmware update."

_ROLLBACK_MESSAGE = (
    "The device runs version {version} instead of {release}. "
    "The supervisor may have rolled the firmware back."
)

###############################################################################
# Classes
###############################################################################


# The installer holds the state of one installation and has a single entry point.
# pylint: disable-next=too-few-public-methods
class DirectInstaller:
    """Installs one release on a device, which receives its updates itself.

    The device keeps its configuration, therefore nothing is backed up.
    """

    def __init__(
        self,
        client: PixelixClient,
        download_session: aiohttp.ClientSession,
        progress: Callable[[int], None],
    ) -> None:
        """Create the installer.

        Args:
            self: The installer instance.
            client: The client of the Pixelix REST API of the device.
            download_session: The HTTP session for the downloads of the
                images, which verifies certificates.
            progress: Called with the progress in percent after each stage.

        Returns:
            None.
        """
        self._client = client
        self._download_session = download_session
        self._progress = progress
        self._host = URL(client.base_url).host or client.base_url
        self._stage = InstallStage.PREPARE

    async def async_install(
        self, release: Release, board: str, device_id: str
    ) -> None:
        """Install a release on the device.

        The filesystem is updated first, unless it has the release version
        already, then the firmware.

        Args:
            self: The installer instance.
            release: The release to install.
            board: The board of the device, under which the release lists
                its images.
            device_id: The device id, which Pixelix reported before.

        Returns:
            None.

        Raises:
            PixelixInstallError: The installation failed.
            PixelixAuthError: The web login was rejected.
        """
        self._stage = InstallStage.PREPARE

        try:
            await self._async_run(release, board, device_id)
        except PixelixAuthError:
            _LOGGER.warning("The web login of %s was rejected in stage %s.", self._host, self._stage)
            raise
        except PixelixError as err:
            _LOGGER.warning("Installation on %s failed in stage %s (%s).", self._host, self._stage, type(err).__name__)
            raise PixelixInstallError(f"The installation failed in stage {self._stage}: {err}", self._stage) from err
        except PixelixInstallError as err:
            _LOGGER.warning("Installation on %s failed in stage %s: %s", self._host, err.stage, err)
            raise

        _LOGGER.info("Installed version %s on %s.", release.version, self._host)

    async def _async_run(
        self, release: Release, board: str, device_id: str
    ) -> None:
        """Run all stages of the installation.

        Args:
            self: The installer instance.
            release: The release to install.
            board: The board of the device.
            device_id: The device id, which Pixelix reported before.

        Returns:
            None.

        Raises:
            PixelixInstallError: A stage failed.
            PixelixError: A request failed.
        """
        images = release.direct_targets.get(board)

        if images is None:
            raise PixelixInstallError(
                f"Version {release.version} provides no images for {board}.",
                InstallStage.PREPARE,
            )

        program, data = await self._async_download_images(images)
        self._progress(_PROGRESS_DOWNLOADED)

        self._stage = InstallStage.FLASH
        if await self._async_read_filesystem_version() != release.version:
            await self._async_upload(DirectUpdateKind.FILESYSTEM, data)
            self._progress(_PROGRESS_FILESYSTEM_UPLOADED)
            self._stage = InstallStage.VERIFY
            await self._async_verify_filesystem(release)
        else:
            _LOGGER.debug(
                "The filesystem of %s has version %s already.",
                self._host,
                release.version,
            )
            self._progress(_PROGRESS_FILESYSTEM_UPLOADED)
        self._progress(_PROGRESS_FILESYSTEM_VERIFIED)

        self._stage = InstallStage.FLASH
        await self._async_upload(DirectUpdateKind.FIRMWARE, program)
        self._progress(_PROGRESS_FIRMWARE_UPLOADED)

        self._stage = InstallStage.VERIFY
        await self._async_verify_firmware(release, device_id)
        self._progress(_PROGRESS_VERIFIED)

    async def _async_download_images(
        self, images: DirectImages
    ) -> tuple[bytes, bytes]:
        """Download the program and the filesystem archive and check them.

        Args:
            self: The installer instance.
            images: The images of the board.

        Returns:
            The content of the program and of the filesystem archive.

        Raises:
            PixelixInstallError: A download failed, or an image differs in
                its hash or size.
        """
        result: list[bytes] = []

        for url, sha256, size in (
            (images.program_url, images.program_sha256, images.program_size),
            (images.data_url, images.data_sha256, images.data_size),
        ):
            content = await async_download(self._download_session, url, sha256)
            if len(content) != size:
                raise PixelixInstallError(
                    f"The image {url} does not match its size.",
                    InstallStage.PREPARE,
                )
            result.append(content)

        return result[0], result[1]

    async def _async_read_filesystem_version(self) -> str | None:
        """Read the version of the filesystem of the device.

        A device without a version file has an unknown filesystem version,
        therefore its filesystem is updated.

        Args:
            self: The installer instance.

        Returns:
            The version without a leading ``v``, or None if it is unknown.

        Raises:
            PixelixError: The request failed.
        """
        try:
            return await self._client.async_get_filesystem_version()
        except PixelixRequestError as err:
            if err.status != HTTPStatus.NOT_FOUND:
                raise
            _LOGGER.debug("%s has no filesystem version.", self._host)
            return None

    async def _async_upload(self, kind: DirectUpdateKind, content: bytes) -> None:
        """Upload an image to the device.

        Args:
            self: The installer instance.
            kind: The kind of the image.
            content: The content of the image.

        Returns:
            None.

        Raises:
            PixelixInstallError: The device rejected the image or did not
                answer.
            PixelixAuthError: The web login was rejected.
        """
        try:
            await self._client.async_upload_update(kind, content)
        except PixelixAuthError:
            raise
        except PixelixError as err:
            raise PixelixInstallError(str(err), InstallStage.FLASH) from err

        _LOGGER.debug("Uploaded the %s image to %s.", kind, self._host)

    async def _async_verify_filesystem(self, release: Release) -> None:
        """Wait until the device reports the release version of its filesystem.

        Args:
            self: The installer instance.
            release: The installed release.

        Returns:
            None.

        Raises:
            PixelixInstallError: The filesystem has not the release version
                in time.
            PixelixAuthError: The web login was rejected.
        """

        async def read_version() -> str:
            """Read the filesystem version and accept only the release version.

            Returns:
                The filesystem version.

            Raises:
                PixelixResponseError: The filesystem has another version.
                PixelixError: The request failed.
            """
            version = await self._client.async_get_filesystem_version()
            if version != release.version:
                raise PixelixResponseError(f"The filesystem has version {version}.")
            return version

        await async_poll(
            read_version,
            APP_TIMEOUT,
            _FILESYSTEM_NOT_APPLIED_MESSAGE,
            InstallStage.VERIFY,
        )

    async def _async_verify_firmware(self, release: Release, device_id: str) -> None:
        """Wait until the device runs the release version and check its id.

        Args:
            self: The installer instance.
            release: The installed release.
            device_id: The device id, which Pixelix reported before.

        Returns:
            None.

        Raises:
            PixelixInstallError: The device does not answer or does not run
                the release version in time, or it is another device.
            PixelixAuthError: The web login was rejected.
        """

        answered = False
        answered_version: str | None = None

        async def read_device_id() -> str:
            """Read the device id and accept only the release version.

            Returns:
                The device id.

            Raises:
                PixelixResponseError: The device runs another version.
                PixelixError: The request failed.
            """
            nonlocal answered, answered_version
            answered = False
            reported_id = await self._client.async_get_device_id()
            answered = True
            answered_version = normalize_version(self._client.sw_version)
            if answered_version != release.version:
                raise PixelixResponseError(f"The device runs version {answered_version}.")
            return reported_id

        try:
            reported_id = await async_poll(
                read_device_id, APP_TIMEOUT, _NO_ANSWER_MESSAGE, InstallStage.VERIFY
            )
        except PixelixInstallError as err:
            if not answered:
                raise
            raise PixelixInstallError(
                _ROLLBACK_MESSAGE.format(
                    version=answered_version or "unknown",
                    release=release.version,
                ),
                InstallStage.VERIFY,
            ) from err

        if reported_id != device_id:
            raise PixelixInstallError(
                f"{self._host} is another device than the updated one.",
                InstallStage.VERIFY,
            )


###############################################################################
# Functions
###############################################################################
