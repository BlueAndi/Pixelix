"""Tests of the release catalog of the Pixelix integration."""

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

# Home Assistant is provided by the test environment only.
# pylint: disable=import-error
import pytest
from homeassistant.core import HomeAssistant
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from pytest_homeassistant_custom_component.test_util.aiohttp import (
    AiohttpClientMocker,
)

from custom_components.pixelix.catalog import (
    CatalogError,
    DirectImages,
    Release,
    async_fetch_catalog,
    find_direct_target,
    has_target,
    normalize_version,
    parse_manifest,
)
from custom_components.pixelix.const import CATALOG_URL

###############################################################################
# Variables
###############################################################################
ENVIRONMENT = "esp32doit-devkit-v1-LED-32x8"
HASH = "AB" * 32
BASE = "firmware/v11.0.0/" + ENVIRONMENT + "/"
BOARD = "ulanzi-tc002"
DIRECT_BASE = "firmware/v11.0.0/" + BOARD + "/"

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


def image(name: str, sha256: str = HASH) -> dict[str, Any]:
    """Create the manifest entry of an image file.

    Args:
        name: The file name of the image.
        sha256: The hash of the image.

    Returns:
        The image entry of a manifest.
    """
    return {"file": name, "sha256": sha256, "offset": "0x0", "url": BASE + name}


def target(
    environment: str | None = ENVIRONMENT,
    images: list[dict[str, Any]] | None = None,
) -> dict[str, Any]:
    """Create a manifest target.

    Args:
        environment: The environment, or None to leave it out.
        images: The image entries, or None for a complete set.

    Returns:
        The target entry of a manifest.
    """
    if images is None:
        images = [
            image("bootloader.bin"),
            image("partitions.bin"),
            image("factory.bin"),
            image("firmware.bin"),
            image("littlefs.bin"),
        ]
    entry: dict[str, Any] = {"images": images}
    if environment is not None:
        entry["environment"] = environment
    return entry


def direct_file(name: str, size: Any = 1234, sha256: Any = HASH) -> dict[str, Any]:
    """Create the manifest entry of a file of a direct target.

    Args:
        name: The file name.
        size: The size of the file.
        sha256: The hash of the file.

    Returns:
        The file entry of a manifest.
    """
    return {"name": name, "size": size, "sha256": sha256, "url": DIRECT_BASE + name}


def direct_target(
    board: Any = BOARD,
    files: list[dict[str, Any]] | None = None,
    kind: str = "tc002-adb",
) -> dict[str, Any]:
    """Create a manifest target, which is installed directly.

    Args:
        board: The board.
        files: The file entries, or None for a complete set.
        kind: The kind of the target.

    Returns:
        The target entry of a manifest.
    """
    if files is None:
        files = [
            direct_file("program", 100),
            direct_file("supervisor", 200),
            direct_file("data.tar", 300, "cd" * 32),
            direct_file("libpixelix-boot.so", 400),
        ]
    return {"kind": kind, "board": board, "files": files}


def release(version: str, prerelease: bool = False) -> dict[str, Any]:
    """Create an entry of releases.json.

    Args:
        version: The version without a leading v.
        prerelease: True if the release is a prerelease.

    Returns:
        The release entry.
    """
    return {
        "version": version,
        "tag": "v" + version,
        "prerelease": prerelease,
        "manifest": f"firmware/v{version}/manifest.json",
    }


def mock_release(aioclient_mock: AiohttpClientMocker, version: str) -> None:
    """Serve the manifest of a release.

    Args:
        aioclient_mock: The mock of the aiohttp client.
        version: The version without a leading v.

    Returns:
        None.
    """
    aioclient_mock.get(
        f"{CATALOG_URL}firmware/v{version}/manifest.json",
        json={"version": version, "targets": [target(), direct_target()]},
    )


def mock_releases(
    aioclient_mock: AiohttpClientMocker,
    releases: list[dict[str, Any]],
    answer: dict[str, Any] | None = None,
) -> None:
    """Serve releases.json.

    Args:
        aioclient_mock: The mock of the aiohttp client.
        releases: The release entries, newest first.
        answer: Keyword arguments of the mocked answer, or None for a valid
            catalog of the given releases.

    Returns:
        None.
    """
    if answer is None:
        answer = {"json": {"schema": 1, "releases": releases}}
    aioclient_mock.get(CATALOG_URL + "releases.json", **answer)


@pytest.mark.parametrize(
    ("sw_version", "expected"),
    [
        ("v11.0.0", "11.0.0"),
        ("v11.0.0:uc:lc:b", "11.0.0"),
        ("11.0.0", "11.0.0"),
        (" v9.1.0 ", "9.1.0"),
        (None, None),
        ("", None),
    ],
)
def test_normalize_version(sw_version: str | None, expected: str | None) -> None:
    """A device version is reduced to the plain version number.

    Args:
        sw_version: The swVersion of the device.
        expected: The expected normalized version.

    Returns:
        None.
    """
    assert normalize_version(sw_version) == expected


def test_parse_manifest() -> None:
    """A complete target gives absolute urls and lower case hashes.

    Returns:
        None.
    """
    spiffs = target("other", [image("firmware.bin"), image("spiffs.bin")])
    result, direct = parse_manifest({"targets": [target(), spiffs]}, CATALOG_URL)

    images = result[ENVIRONMENT]
    expected_base = "https://blueandi.github.io/Pixelix/" + BASE
    assert images.firmware_url == expected_base + "firmware.bin"
    assert images.firmware_sha256 == HASH.lower()
    assert images.filesystem_file == "littlefs.bin"
    assert images.filesystem_url == expected_base + "littlefs.bin"
    assert images.filesystem_sha256 == HASH.lower()
    assert result["other"].filesystem_file == "spiffs.bin"
    assert not direct


def test_parse_manifest_tc002_target() -> None:
    """A complete TC002 target gives absolute urls, sizes and lower case hashes.

    Returns:
        None.
    """
    result, direct = parse_manifest({"targets": [target(), direct_target()]}, CATALOG_URL)

    assert list(result) == [ENVIRONMENT]
    expected_base = "https://blueandi.github.io/Pixelix/" + DIRECT_BASE
    assert direct == {
        BOARD: DirectImages(
            expected_base + "program",
            HASH.lower(),
            100,
            expected_base + "data.tar",
            "cd" * 32,
            300,
        )
    }


@pytest.mark.parametrize(
    "entry",
    [
        direct_target(files=[direct_file("data.tar")]),
        direct_target(files=[direct_file("program")]),
        direct_target(files=[direct_file("program", sha256="g" * 64), direct_file("data.tar")]),
        direct_target(files=[direct_file("program"), direct_file("data.tar", sha256="a" * 63)]),
        direct_target(files=[direct_file("program", -1), direct_file("data.tar")]),
        direct_target(files=[direct_file("program", True), direct_file("data.tar")]),
        direct_target(files=[direct_file("program"), {"name": "data.tar", "sha256": HASH, "url": "x"}]),
        direct_target(files=[direct_file("program"), {"name": "data.tar", "url": "data.tar", "size": 300}]),
        direct_target(files=[direct_file("program"), {"name": "data.tar", "sha256": HASH, "size": 300}]),
        direct_target(board=""),
        direct_target(board=None),
        direct_target(kind="other"),
    ],
)
def test_parse_manifest_tc002_incomplete_left_out(entry: dict[str, Any]) -> None:
    """A TC002 target which is not installable is left out.

    Args:
        entry: The invalid target.

    Returns:
        None.
    """
    _, direct = parse_manifest({"targets": [entry]}, CATALOG_URL)

    assert not direct


@pytest.mark.parametrize(
    ("hw_version", "found"),
    [
        ("ulanzi-tc002-LED-52x16", True),
        ("ulanzi-tc002", True),
        ("ulanzi-tc0021", False),
        ("ulanzi-tc001-LED-32x8", False),
        (None, False),
    ],
)
def test_find_direct_target(hw_version: str | None, found: bool) -> None:
    """A TC002 target matches the board and its layout variants only.

    Args:
        hw_version: The hwVersion of the device.
        found: True if a target is expected.

    Returns:
        None.
    """
    _, direct = parse_manifest({"targets": [direct_target()]}, CATALOG_URL)
    current = Release("11.0.0", "v11.0.0", False, {}, direct)

    result = find_direct_target(current, hw_version)

    assert result == ((BOARD, direct[BOARD]) if found else None)


@pytest.mark.parametrize(
    ("hw_version", "expected"),
    [
        (ENVIRONMENT, True),
        (ENVIRONMENT + "-makapix", False),
        ("esp32doit-devkit-v1", False),
        ("ulanzi-tc002-LED-52x16", True),
        (None, False),
    ],
)
def test_has_target(hw_version: str | None, expected: bool) -> None:
    """An ESP32 target matches exactly, a TC002 target by its board.

    Args:
        hw_version: The hwVersion of the device.
        expected: True if the release is installable.

    Returns:
        None.
    """
    targets, direct = parse_manifest({"targets": [target(), direct_target()]}, CATALOG_URL)
    current = Release("11.0.0", "v11.0.0", False, targets, direct)

    assert has_target(current, hw_version) is expected


def test_manifest_skips_incomplete_targets() -> None:
    """Targets which are not installable are left out.

    Returns:
        None.
    """
    targets = [
        target("no-firmware", [image("littlefs.bin")]),
        target("no-filesystem", [image("firmware.bin")]),
        {"environment": "tc002", "files": [{"file": "firmware.bin"}]},
        target("short-hash", [image("firmware.bin", "a" * 63), image("littlefs.bin")]),
        target("bad-hash", [image("firmware.bin"), image("littlefs.bin", "g" * 64)]),
        target(None),
        "garbage",
        target("valid"),
    ]

    result, _ = parse_manifest({"targets": targets}, CATALOG_URL)

    assert list(result) == ["valid"]


@pytest.mark.parametrize("payload", [None, [], {}, {"targets": "x"}])
def test_manifest_without_targets(payload: Any) -> None:
    """A manifest without a list of targets is rejected.

    Args:
        payload: The decoded manifest.

    Returns:
        None.
    """
    with pytest.raises(CatalogError):
        parse_manifest(payload, CATALOG_URL)


async def test_fetch_catalog_stable_and_latest(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """The newest release and the newest stable release are both read.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    mock_releases(
        aioclient_mock,
        [release("11.1.0-rc.1", True), release("11.0.0"), release("10.2.0")],
    )
    mock_release(aioclient_mock, "11.1.0-rc.1")
    mock_release(aioclient_mock, "11.0.0")

    catalog = await async_fetch_catalog(async_get_clientsession(hass))

    assert catalog.latest is not None
    assert catalog.latest.version == "11.1.0-rc.1"
    assert catalog.latest.tag == "v11.1.0-rc.1"
    assert catalog.latest.prerelease is True
    assert catalog.stable is not None
    assert catalog.stable.version == "11.0.0"
    assert ENVIRONMENT in catalog.stable.targets
    assert BOARD in catalog.stable.direct_targets
    assert aioclient_mock.call_count == 3


async def test_fetch_catalog_same_release_fetched_once(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A stable newest release is requested only once.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    mock_releases(aioclient_mock, [release("11.0.0"), release("10.2.0")])
    mock_release(aioclient_mock, "11.0.0")

    catalog = await async_fetch_catalog(async_get_clientsession(hass))

    assert catalog.stable == catalog.latest
    assert catalog.latest is not None
    assert catalog.latest.version == "11.0.0"
    assert aioclient_mock.call_count == 2


async def test_fetch_catalog_without_releases(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """An empty catalog gives no release and requests no manifest.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    mock_releases(aioclient_mock, [])

    catalog = await async_fetch_catalog(async_get_clientsession(hass))

    assert catalog.stable is None
    assert catalog.latest is None
    assert aioclient_mock.call_count == 1


async def test_fetch_catalog_rejects_unknown_schema(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A catalog of another schema version is rejected.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    mock_releases(aioclient_mock, [], {"json": {"schema": 2, "releases": []}})

    with pytest.raises(CatalogError):
        await async_fetch_catalog(async_get_clientsession(hass))


@pytest.mark.parametrize(
    "answer",
    [
        {"status": 404},
        {"exc": TimeoutError()},
        {"text": "not json"},
        {"json": {"schema": 1, "releases": "x"}},
    ],
)
async def test_fetch_catalog_http_error(
    hass: HomeAssistant,
    aioclient_mock: AiohttpClientMocker,
    answer: dict[str, Any],
) -> None:
    """A failing or invalid answer of releases.json is a catalog error.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.
        answer: The keyword arguments of the mocked answer.

    Returns:
        None.
    """
    mock_releases(aioclient_mock, [], answer)

    with pytest.raises(CatalogError):
        await async_fetch_catalog(async_get_clientsession(hass))


async def test_fetch_catalog_manifest_error(
    hass: HomeAssistant, aioclient_mock: AiohttpClientMocker
) -> None:
    """A missing manifest of a release is a catalog error.

    Args:
        hass: The Home Assistant test instance.
        aioclient_mock: The mock of the aiohttp client.

    Returns:
        None.
    """
    mock_releases(aioclient_mock, [release("11.0.0")])
    aioclient_mock.get(CATALOG_URL + "firmware/v11.0.0/manifest.json", status=404)

    with pytest.raises(CatalogError):
        await async_fetch_catalog(async_get_clientsession(hass))
