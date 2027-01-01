"""Release catalog of Pixelix, published on GitHub Pages."""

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
import logging
import re
from dataclasses import dataclass, field
from http import HTTPStatus
from typing import Any
from urllib.parse import urljoin

# Home Assistant and its libraries are provided by the HA runtime only.
# pylint: disable=import-error
import aiohttp

from .const import CATALOG_SCHEMA, CATALOG_URL, REQUEST_TIMEOUT

###############################################################################
# Variables
###############################################################################
_LOGGER = logging.getLogger(__name__)

# File name of the firmware image and the possible filesystem images.
_FIRMWARE_FILE = "firmware.bin"
_FILESYSTEM_FILES = ("littlefs.bin", "spiffs.bin")

# Kind of a manifest target, which is installed directly on the device, and
# the names of its files to install.
_DIRECT_KIND = "tc002-adb"
_PROGRAM_FILE = "program"
_DATA_FILE = "data.tar"

_SHA256_PATTERN = re.compile(r"[0-9a-fA-F]{64}")

###############################################################################
# Classes
###############################################################################


class CatalogError(Exception):
    """The release catalog is not reachable or has an unexpected content."""


@dataclass(frozen=True)
class FirmwareImages:
    """The images of a release, which are needed to update one target."""

    firmware_url: str
    firmware_sha256: str
    filesystem_file: str
    filesystem_url: str
    filesystem_sha256: str


@dataclass(frozen=True)
class DirectImages:
    """The images of a release, which are uploaded directly to the device."""

    program_url: str
    program_sha256: str
    program_size: int
    data_url: str
    data_sha256: str
    data_size: int


@dataclass(frozen=True)
class Release:
    """A Pixelix release with the installable targets."""

    version: str
    tag: str
    prerelease: bool
    targets: dict[str, FirmwareImages]
    direct_targets: dict[str, DirectImages] = field(default_factory=dict)


@dataclass(frozen=True)
class Catalog:
    """The newest stable release and the newest release of all."""

    stable: Release | None
    latest: Release | None


###############################################################################
# Functions
###############################################################################


def normalize_version(sw_version: str | None) -> str | None:
    """Reduce the software version of a device to the plain version number.

    Args:
        sw_version: The swVersion of the device, e.g. "v11.0.0" or
            "v11.0.0:uc:lc:b", or None.

    Returns:
        The version without the leading "v" and without the suffix starting
        at the first colon, or None if nothing is left.
    """
    result: str | None = None

    if sw_version is not None:
        version = sw_version.strip().split(":", 1)[0].strip()
        version = version.removeprefix("v")
        if 0 < len(version):
            result = version

    return result


def _parse_images(images: Any, base_url: str) -> dict[str, tuple[str, str]]:
    """Read the image entries of a target.

    Args:
        images: The decoded images of a target.
        base_url: The base url, to which the image urls are relative.

    Returns:
        The absolute url and the lower case hash by file name. Entries with
        an invalid hash are left out.
    """
    result: dict[str, tuple[str, str]] = {}

    if isinstance(images, list):
        for entry in images:
            if not isinstance(entry, dict):
                continue
            name = entry.get("file")
            url = entry.get("url")
            sha256 = entry.get("sha256")
            if not isinstance(name, str) or not isinstance(url, str):
                continue
            if not isinstance(sha256, str) or _SHA256_PATTERN.fullmatch(sha256) is None:
                continue
            result[name] = (urljoin(base_url, url), sha256.lower())

    return result


def _parse_target(target: Any, base_url: str) -> tuple[str, FirmwareImages] | None:
    """Read one target of a manifest.

    Args:
        target: The decoded target.
        base_url: The base url, to which the image urls are relative.

    Returns:
        The environment and its images, or None if the target is not
        installable.
    """
    result: tuple[str, FirmwareImages] | None = None

    if isinstance(target, dict):
        environment = target.get("environment")
        images = _parse_images(target.get("images"), base_url)
        filesystem_file = next(
            (name for name in _FILESYSTEM_FILES if name in images), None
        )
        if (
            isinstance(environment, str)
            and 0 < len(environment)
            and _FIRMWARE_FILE in images
            and filesystem_file is not None
        ):
            firmware_url, firmware_sha256 = images[_FIRMWARE_FILE]
            filesystem_url, filesystem_sha256 = images[filesystem_file]
            result = (
                environment,
                FirmwareImages(
                    firmware_url,
                    firmware_sha256,
                    filesystem_file,
                    filesystem_url,
                    filesystem_sha256,
                ),
            )

    return result


def _parse_files(files: Any, base_url: str) -> dict[str, tuple[str, str, int]]:
    """Read the file entries of a direct target.

    Args:
        files: The decoded files of a target.
        base_url: The base url, to which the file urls are relative.

    Returns:
        The absolute url, the lower case hash and the size by file name.
        Entries with an invalid hash or size are left out.
    """
    result: dict[str, tuple[str, str, int]] = {}

    if isinstance(files, list):
        for entry in files:
            if not isinstance(entry, dict):
                continue
            name = entry.get("name")
            url = entry.get("url")
            sha256 = entry.get("sha256")
            size = entry.get("size")
            if not isinstance(name, str) or not isinstance(url, str):
                continue
            if not isinstance(sha256, str) or _SHA256_PATTERN.fullmatch(sha256) is None:
                continue
            if not isinstance(size, int) or isinstance(size, bool) or 0 > size:
                continue
            result[name] = (urljoin(base_url, url), sha256.lower(), size)

    return result


def _parse_direct_target(target: Any, base_url: str) -> tuple[str, DirectImages] | None:
    """Read one target of a manifest, which is installed directly.

    Args:
        target: The decoded target.
        base_url: The base url, to which the file urls are relative.

    Returns:
        The board and its images, or None if the target is not installable.
    """
    result: tuple[str, DirectImages] | None = None

    if isinstance(target, dict):
        board = target.get("board")
        files = _parse_files(target.get("files"), base_url)
        if isinstance(board, str) and 0 < len(board) and _PROGRAM_FILE in files and _DATA_FILE in files:
            program_url, program_sha256, program_size = files[_PROGRAM_FILE]
            data_url, data_sha256, data_size = files[_DATA_FILE]
            result = (
                board,
                DirectImages(
                    program_url,
                    program_sha256,
                    program_size,
                    data_url,
                    data_sha256,
                    data_size,
                ),
            )

    return result


def parse_manifest(payload: Any, base_url: str) -> tuple[dict[str, FirmwareImages], dict[str, DirectImages]]:
    """Read the installable targets of a release manifest.

    Args:
        payload: The decoded manifest.
        base_url: The base url, to which the image urls are relative.

    Returns:
        The images by environment and the direct images by board. Targets
        without the required images, or with an invalid hash or size, are
        left out.

    Raises:
        CatalogError: The manifest has no list of targets.
    """
    targets = payload.get("targets") if isinstance(payload, dict) else None
    if not isinstance(targets, list):
        raise CatalogError("The manifest has no list of targets")

    result: dict[str, FirmwareImages] = {}
    direct: dict[str, DirectImages] = {}
    for target in targets:
        if isinstance(target, dict) and _DIRECT_KIND == target.get("kind"):
            parsed_direct = _parse_direct_target(target, base_url)
            if parsed_direct is not None:
                direct[parsed_direct[0]] = parsed_direct[1]
        else:
            parsed = _parse_target(target, base_url)
            if parsed is not None:
                result[parsed[0]] = parsed[1]

    return result, direct


def find_direct_target(release: Release, hw_version: str | None) -> tuple[str, DirectImages] | None:
    """Find the direct target of a release, which matches a device.

    Args:
        release: The release.
        hw_version: The hwVersion of the device, or None.

    Returns:
        The board and the images of the first target, whose board is the
        hwVersion or a prefix of it followed by a dash, or None.
    """
    result: tuple[str, DirectImages] | None = None

    if hw_version is not None:
        for board, images in release.direct_targets.items():
            if hw_version == board or hw_version.startswith(board + "-"):
                result = (board, images)
                break

    return result


def has_target(release: Release, hw_version: str | None) -> bool:
    """Check if a release can be installed on a device.

    Args:
        release: The release.
        hw_version: The hwVersion of the device, or None.

    Returns:
        True if an ESP32 target matches the hwVersion exactly or a direct
        target matches it.
    """
    esp32 = hw_version is not None and hw_version in release.targets

    return esp32 or find_direct_target(release, hw_version) is not None


async def _async_get_json(session: aiohttp.ClientSession, url: str) -> Any:
    """Read a JSON document.

    Args:
        session: The HTTP session.
        url: The absolute url of the document.

    Returns:
        The decoded document.

    Raises:
        CatalogError: The server is not reachable, does not answer in time,
            answers with an HTTP error or sends no valid JSON.
    """
    try:
        async with asyncio.timeout(REQUEST_TIMEOUT):
            async with session.get(url) as response:
                if HTTPStatus.OK != response.status:
                    raise CatalogError(f"HTTP status {response.status}")
                return await response.json(content_type=None)
    except TimeoutError as err:
        raise CatalogError("Timeout") from err
    except (aiohttp.ClientError, ValueError) as err:
        raise CatalogError(type(err).__name__) from err


async def _async_fetch_release(
    session: aiohttp.ClientSession, base_url: str, entry: dict[str, Any]
) -> Release:
    """Read a release with its manifest.

    Args:
        session: The HTTP session.
        base_url: The base url of the catalog.
        entry: The release entry of releases.json.

    Returns:
        The release.

    Raises:
        CatalogError: The entry is invalid or the manifest can not be read.
    """
    version = entry.get("version")
    tag = entry.get("tag")
    manifest = entry.get("manifest")
    if not isinstance(version, str) or not isinstance(tag, str) or not isinstance(manifest, str):
        raise CatalogError("Invalid release entry")

    manifest_url = urljoin(base_url, manifest)
    payload = await _async_get_json(session, manifest_url)

    targets, direct_targets = parse_manifest(payload, base_url)

    return Release(version, tag, entry.get("prerelease") is True, targets, direct_targets)


async def async_fetch_catalog(
    session: aiohttp.ClientSession, base_url: str = CATALOG_URL
) -> Catalog:
    """Read the release catalog and the manifests of the newest releases.

    Args:
        session: The HTTP session.
        base_url: The base url of the catalog.

    Returns:
        The newest stable release and the newest release of all, both None
        if the catalog has no release.

    Raises:
        CatalogError: The catalog or a manifest can not be read or has an
            unexpected content.
    """
    payload = await _async_get_json(session, urljoin(base_url, "releases.json"))
    if not isinstance(payload, dict) or CATALOG_SCHEMA != payload.get("schema"):
        raise CatalogError("Unsupported catalog schema")

    releases = payload.get("releases")
    if not isinstance(releases, list) or not all(isinstance(entry, dict) for entry in releases):
        raise CatalogError("The catalog has no list of releases")

    latest_entry = releases[0] if 0 < len(releases) else None
    stable_entry = next((entry for entry in releases if entry.get("prerelease") is not True), None)

    latest: Release | None = None
    stable: Release | None = None
    if latest_entry is not None:
        latest = await _async_fetch_release(session, base_url, latest_entry)
    if stable_entry is not None:
        if stable_entry is latest_entry:
            stable = latest
        else:
            stable = await _async_fetch_release(session, base_url, stable_entry)

    _LOGGER.debug(
        "Catalog read, latest %s, stable %s",
        latest.version if latest is not None else None,
        stable.version if stable is not None else None,
    )

    return Catalog(stable, latest)
