#!/usr/bin/env python3
"""Build the Ulanzi TC002 release package for the browser installer.

The package pixelix-<version>-ulanzi-tc002.zip contains at its root:
- manifest.json with board, kind, version and name, SHA-256 and size of every file
- program, supervisor, data.tar and libpixelix-boot.so of the PlatformIO build
- mksquashfs and unsquashfs of scripts/build_tc002_tools.py
- licenses/ with the license texts and SOURCES.txt of the squashfs tools

The archive is reproducible: members are sorted and have a fixed timestamp.

Author: Andreas Merkle <web@blue-andi.de>
"""

# MIT License
#
# Copyright (c) 2019 - 2026 Andreas Merkle <web@blue-andi.de>
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.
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
import argparse
import hashlib
import json
import sys
import zipfile
from pathlib import Path

from prepare_usb_installer import tag_to_version

###############################################################################
# Variables
###############################################################################

# Board and kind of the package, which the installer branches on.
BOARD: str = "ulanzi-tc002"
KIND: str = "tc002-adb"

# Files of the PlatformIO build folder.
BUILD_FILES: tuple[str, ...] = ("program", "supervisor", "data.tar", "libpixelix-boot.so")

# Files of the squashfs tools folder.
TOOL_FILES: tuple[str, ...] = ("mksquashfs", "unsquashfs")

# Files which are executed on the device.
EXECUTABLES: frozenset[str] = frozenset(("program", "supervisor", "mksquashfs", "unsquashfs"))

# License folder and source information file of scripts/build_tc002_tools.py.
TOOLS_LICENSES_NAME: str = "LICENSES"
TOOLS_SOURCES_NAME: str = "SOURCES.txt"

# Folder of the license texts in the package.
PACKAGE_LICENSES_NAME: str = "licenses"

MANIFEST_NAME: str = "manifest.json"

# Fixed timestamp of all archive members (earliest ZIP date).
_ZIP_DATE_TIME: tuple[int, int, int, int, int, int] = (1980, 1, 1, 0, 0, 0)

###############################################################################
# Classes
###############################################################################


class PackageError(Exception):
    """A package input is missing or invalid."""

###############################################################################
# Functions
###############################################################################


def archive_name(version: str) -> str:
    """Get the file name of the release package.

    Args:
        version: Release version without "v" prefix.

    Returns:
        str: File name of the package.
    """
    return f"pixelix-{version}-{BOARD}.zip"


def _require_file(path: Path) -> None:
    """Check that a package input exists and is not empty.

    Args:
        path: Input file.

    Returns:
        None.

    Raises:
        PackageError: If the file is missing or empty.
    """
    if (not path.is_file()) or (0 == path.stat().st_size):
        raise PackageError(f"Missing or empty package input: {path}")


def collect_members(build_dir: Path, tools_dir: Path) -> dict[str, Path]:
    """Collect all archive members except the manifest.

    Args:
        build_dir: PlatformIO build folder of the TC002 environment.
        tools_dir: Output folder of scripts/build_tc002_tools.py.

    Returns:
        dict[str, Path]: Source file per archive member name.

    Raises:
        PackageError: If an input is missing or empty, or the license folder has no file.
    """
    members: dict[str, Path] = {}

    for name in BUILD_FILES:
        members[name] = build_dir / name

    for name in TOOL_FILES:
        members[name] = tools_dir / name

    licenses_dir = tools_dir / TOOLS_LICENSES_NAME
    license_files = sorted(path for path in licenses_dir.iterdir() if path.is_file()) if licenses_dir.is_dir() else []

    if not license_files:
        raise PackageError(f"No license texts in {licenses_dir}")

    for path in license_files:
        members[f"{PACKAGE_LICENSES_NAME}/{path.name}"] = path

    members[f"{PACKAGE_LICENSES_NAME}/{TOOLS_SOURCES_NAME}"] = tools_dir / TOOLS_SOURCES_NAME

    for path in members.values():
        _require_file(path)

    return members


def sha256_of(path: Path) -> str:
    """Calculate the SHA-256 of a file.

    Args:
        path: File to hash.

    Returns:
        str: SHA-256 as lower case hex string.
    """
    digest = hashlib.sha256()

    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(65536), b""):
            digest.update(chunk)

    return digest.hexdigest()


def build_manifest(version: str, members: dict[str, Path]) -> dict[str, object]:
    """Build the package manifest.

    Args:
        version: Release version without "v" prefix.
        members: Source file per archive member name.

    Returns:
        dict[str, object]: Manifest with board, kind, version and the installed files.
    """
    files = [
        {"name": name, "sha256": sha256_of(members[name]), "size": members[name].stat().st_size}
        for name in BUILD_FILES + TOOL_FILES
    ]

    return {"board": BOARD, "kind": KIND, "version": version, "files": files}


def _zip_info(name: str) -> zipfile.ZipInfo:
    """Create the reproducible header of one archive member.

    Args:
        name: Archive member name.

    Returns:
        zipfile.ZipInfo: Member header with fixed timestamp and Unix permissions.
    """
    info = zipfile.ZipInfo(name, date_time=_ZIP_DATE_TIME)
    mode = 0o755 if name in EXECUTABLES else 0o644
    info.external_attr = (0o100000 | mode) << 16
    info.compress_type = zipfile.ZIP_DEFLATED
    info.create_system = 3

    return info


def build_package(tag: str, build_dir: Path, tools_dir: Path, output_dir: Path) -> Path:
    """Write the TC002 release package.

    Args:
        tag: Release tag, optionally prefixed with "v".
        build_dir: PlatformIO build folder of the TC002 environment.
        tools_dir: Output folder of scripts/build_tc002_tools.py.
        output_dir: Folder of the package, created if missing.

    Returns:
        Path: Written package.

    Raises:
        PackageError: If an input is missing or empty.
    """
    version = tag_to_version(tag)
    members = collect_members(build_dir, tools_dir)
    manifest = build_manifest(version, members)
    archive_path = output_dir / archive_name(version)

    output_dir.mkdir(parents=True, exist_ok=True)

    with zipfile.ZipFile(archive_path, "w") as archive:
        archive.writestr(_zip_info(MANIFEST_NAME), json.dumps(manifest, indent=2) + "\n")

        for name in sorted(members):
            archive.writestr(_zip_info(name), members[name].read_bytes())

    return archive_path


def main(argv: list[str] | None = None) -> int:
    """Parse the arguments and write the package.

    Args:
        argv: Command line arguments, None for sys.argv.

    Returns:
        int: Process exit code, 0 on success and 1 on error.
    """
    parser = argparse.ArgumentParser(description="Build the Ulanzi TC002 release package.")
    parser.add_argument("--tag", required=True, help="release tag, optionally prefixed with v")
    parser.add_argument("--build-dir", type=Path, required=True, help="PlatformIO build folder of the TC002 environment")
    parser.add_argument("--tools-dir", type=Path, required=True, help="output folder of build_tc002_tools.py")
    parser.add_argument("--output-dir", type=Path, required=True, help="folder of the package")
    args = parser.parse_args(argv)
    result = 0

    try:
        print(build_package(args.tag, args.build_dir, args.tools_dir, args.output_dir))
    except (OSError, PackageError) as error:
        print(f"TC002 package error: {error}", file=sys.stderr)
        result = 1

    return result


###############################################################################
# Main
###############################################################################
if __name__ == "__main__":
    sys.exit(main())
