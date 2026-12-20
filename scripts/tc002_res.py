"""Helpers for the res partition of the Ulanzi TC002 and its backups.

The res partition (mtd3) is a read-only squashfs, which holds the stock app
and its configuration EasyUI.cfg. The functions here have no side effect on a
device; they are used by tc002_install.py.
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
from __future__ import annotations

import json
import math
import re
import struct
from dataclasses import dataclass
from pathlib import Path

###############################################################################
# Variables
###############################################################################

# Size of the res partition in byte.
RES_SIZE: int = 8388608

# Startup library of the stock app and the bootstrap library, as named in EasyUI.cfg.
STOCK_LIB_PATH: str = "/res/lib/libzkgui.so"
BOOT_LIB_PATH: str = "/res/lib/libpixelix-boot.so"

# Paths inside res.
CFG_ENTRY: str = "etc/EasyUI.cfg"
FALLBACK_CFG_ENTRY: str = "etc/EasyUI-ulanzi.cfg"
STOCK_LIB_ENTRY: str = "lib/libzkgui.so"
BOOT_LIB_ENTRY: str = "lib/libpixelix-boot.so"

# Entries, which the install adds to res.
_ADDED_ENTRIES: tuple[str, ...] = (BOOT_LIB_ENTRY, FALLBACK_CFG_ENTRY)

# Owner of the stock files in res, as listed by unsquashfs.
STOCK_OWNER: str = "1000/1000"

# Mount point of res.
_RES_MOUNT: str = "/res"

# Squashfs images are padded to this size.
_SQUASHFS_PADDING: int = 4096

# Squashfs superblock: magic, minimum size and offsets of the fields.
_SQUASHFS_MAGIC: bytes = b"hsqs"
_SQUASHFS_SUPERBLOCK_SIZE: int = 96
_SQUASHFS_MKFS_TIME_OFFSET: int = 8
_SQUASHFS_BYTES_USED_OFFSET: int = 40

# The startupLibPath entry of EasyUI.cfg: prefix, value and suffix.
CFG_LIB_PATTERN: re.Pattern[str] = re.compile(r'("startupLibPath"\s*:\s*")([^"]*)(")')

# Permission string of ls and unsquashfs.
_MODE_PATTERN: re.Pattern[str] = re.compile(r"^[-dlcbps][-r][-w][-xsS][-r][-w][-xsS][-r][-w][-xtT]$")

# A line of "unsquashfs -lln": mode, uid/gid, size (or major, minor), date, path.
_LISTING_PATTERN: re.Pattern[str] = re.compile(
    r"^(?P<mode>[-dlcbps][-rwxsStT]{9}) (?P<owner>\S+)\s+(?P<size>\d+|\d+,\s*\d+)\s+\d{4}-\d{2}-\d{2} \d{2}:\d{2}(?::\d{2})? (?P<path>.+)$"
)

###############################################################################
# Classes
###############################################################################


@dataclass(frozen=True)
class SquashfsInfo:
    """Fields of a squashfs superblock."""

    bytes_used: int
    mkfs_time: int

    @property
    def image_size(self) -> int:
        """Size of the image file, which mksquashfs writes (padded to 4 KiB).

        Args:
            self: The superblock information.

        Returns:
            int: Size in byte.
        """
        return math.ceil(self.bytes_used / _SQUASHFS_PADDING) * _SQUASHFS_PADDING


@dataclass(frozen=True)
class ListingEntry:
    """An entry of a squashfs listing."""

    mode: str
    owner: str
    size: int

###############################################################################
# Functions
###############################################################################


def patch_easyui_cfg(text: str, lib_path: str) -> str:
    """Set the startup library in the content of EasyUI.cfg.

    Only the value of "startupLibPath" changes, all other bytes stay as they are.

    Args:
        text: Content of EasyUI.cfg.
        lib_path: New startup library.

    Returns:
        str: Changed content.

    Raises:
        ValueError: The key is missing or occurs more than once.
    """
    matches = list(CFG_LIB_PATTERN.finditer(text))

    if len(matches) != 1:
        raise ValueError(f'EasyUI.cfg must contain "startupLibPath" exactly once, found {len(matches)}.')

    match = matches[0]

    return text[:match.start(2)] + lib_path + text[match.end(2):]


def is_pristine_cfg(text: str) -> bool:
    """Decide if EasyUI.cfg starts the stock app.

    Args:
        text: Content of EasyUI.cfg.

    Returns:
        bool: True if "startupLibPath" is /res/lib/libzkgui.so.
    """
    matches = list(CFG_LIB_PATTERN.finditer(text))

    return (len(matches) == 1) and (matches[0].group(2) == STOCK_LIB_PATH)


def backup_name(mac: str, date: str) -> str:
    """Create the file name of a backup.

    Args:
        mac: MAC address of wlan0.
        date: Date as YYYYMMDD.

    Returns:
        str: File name.
    """
    return f"tc002-res-{mac.replace(':', '').lower()}-{date}.bin"


def backup_meta(mac: str, sha256: str, pristine: bool) -> str:
    """Create the JSON side file of a backup.

    Args:
        mac: MAC address of wlan0.
        sha256: SHA-256 of the backup file (hex).
        pristine: True if the backup holds the stock res.

    Returns:
        str: JSON text.
    """
    return json.dumps({"mac": mac.lower(), "sha256": sha256, "pristine": pristine}, indent=4) + "\n"


def check_restore(meta: dict[str, object], device_mac: str, force: bool) -> str | None:
    """Decide if a backup may be written to a device.

    Args:
        meta: Content of the JSON side file.
        device_mac: MAC address of the device.
        force: Accept a foreign or non-pristine backup.

    Returns:
        str | None: Error text or None if the backup may be restored.
    """
    error: str | None = None

    if force:
        error = None
    elif meta.get("pristine") is not True:
        error = "The backup is not pristine (it was taken with Pixelix installed), use --force to restore it anyway."
    elif str(meta.get("mac", "")).lower() != device_mac.lower():
        error = f"The backup belongs to {meta.get('mac')}, the device is {device_mac}; use --force to restore it anyway."

    return error


def squashfs_info(data: bytes) -> SquashfsInfo | None:
    """Read the superblock of a squashfs image.

    Args:
        data: Image or partition content.

    Returns:
        SquashfsInfo | None: Superblock fields or None if it is no squashfs.
    """
    info: SquashfsInfo | None = None

    if (len(data) >= _SQUASHFS_SUPERBLOCK_SIZE) and data.startswith(_SQUASHFS_MAGIC):
        mkfs_time = struct.unpack_from("<I", data, _SQUASHFS_MKFS_TIME_OFFSET)[0]
        bytes_used = struct.unpack_from("<Q", data, _SQUASHFS_BYTES_USED_OFFSET)[0]

        if _SQUASHFS_SUPERBLOCK_SIZE <= bytes_used <= len(data):
            info = SquashfsInfo(bytes_used=bytes_used, mkfs_time=mkfs_time)

    return info


def parse_listing(text: str) -> dict[str, ListingEntry]:
    """Parse the output of "unsquashfs -lln".

    Args:
        text: Output of unsquashfs.

    Returns:
        dict[str, ListingEntry]: Path relative to the image root ("" for the root) -> entry.
    """
    entries: dict[str, ListingEntry] = {}

    for line in text.splitlines():
        match = _LISTING_PATTERN.match(line.rstrip())

        if match is not None:
            path = match.group("path")

            if match.group("mode").startswith("l"):
                path = path.split(" -> ", 1)[0]

            parts = path.split("/", 1)
            size_text = match.group("size")
            size = int(size_text) if size_text.isdigit() else 0
            entries[parts[1] if len(parts) == 2 else ""] = ListingEntry(match.group("mode"), match.group("owner"), size)

    return entries


def compare_listings(old: dict[str, ListingEntry], new: dict[str, ListingEntry]) -> list[str]:
    """Check the rebuilt image against the current one.

    Every entry of the current image must still exist with the same mode and
    owner. The new image may only add the bootstrap library and the fallback
    configuration, owned like the stock files.

    Args:
        old: Listing of the current res.
        new: Listing of the rebuilt image.

    Returns:
        list[str]: Problems, empty if the image is fine.
    """
    problems: list[str] = []

    for path, entry in old.items():
        other = new.get(path)

        if other is None:
            problems.append(f"{path or '/'} is missing")
        elif (other.mode != entry.mode) or (other.owner != entry.owner):
            problems.append(f"{path or '/'} changed from {entry.mode} {entry.owner} to {other.mode} {other.owner}")

    for path, entry in new.items():
        if path in old:
            pass
        elif path not in _ADDED_ENTRIES:
            problems.append(f"{path} is unexpected")
        elif entry.owner != STOCK_OWNER:
            problems.append(f"{path} is owned by {entry.owner} instead of {STOCK_OWNER}")

    return problems


def parse_ls_mode(line: str) -> int | None:
    """Get the permission bits from a line of "ls -l".

    Args:
        line: Output line of ls.

    Returns:
        int | None: Permission bits (without setuid, setgid, sticky) or None.
    """
    tokens = line.split()
    mode: int | None = None

    if tokens and (_MODE_PATTERN.match(tokens[0]) is not None):
        mode = 0

        for char in tokens[0][1:]:
            mode = (mode << 1) | (1 if char in "rwxst" else 0)

    return mode


def parse_ls_size(line: str) -> int | None:
    """Get the size of a file from a line of "ls -l".

    Args:
        line: Output line of ls.

    Returns:
        int | None: Size in byte or None.
    """
    tokens = line.split()
    size: int | None = None

    if (len(tokens) > 4) and (_MODE_PATTERN.match(tokens[0]) is not None) and tokens[4].isdigit():
        size = int(tokens[4])

    return size


def res_is_squashfs(mounts: str) -> bool:
    """Decide if /res is mounted as squashfs.

    Args:
        mounts: Content of /proc/mounts.

    Returns:
        bool: True if /res is a squashfs.
    """
    rows = (line.split() for line in mounts.splitlines())

    return any((len(tokens) > 2) and (tokens[1] == _RES_MOUNT) and (tokens[2] == "squashfs") for tokens in rows)


def unique_backup_path(backup_dir: Path, name: str) -> Path:
    """Find a backup path, which does not exist yet, so no backup is ever overwritten.

    Args:
        backup_dir: Folder of the backups.
        name: Preferred file name.

    Returns:
        Path: The preferred path or a numbered sibling.
    """
    path = backup_dir / name
    index = 0

    while path.exists() or path.with_suffix(".json").exists():
        index += 1
        path = backup_dir / f"{Path(name).stem}-{index}{Path(name).suffix}"

    return path
