"""Backup of the res partition of the Ulanzi TC002 to the PC.

The partition is pulled twice from the MTD character device (the TC002 adbd
has no exec-out) and both SHA-256 values must match. It must list on the
device (unsquashfs -lln of the block device reads all metadata, nothing is
extracted into the RAM disk /tmp). Only then the backup file and its JSON side
file (MAC, SHA-256, pristine) are written. A backup of the same device with
the same content is reused, an existing backup is never overwritten.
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

import hashlib
import json
import os
import tempfile
import time
from dataclasses import dataclass
from pathlib import Path

from tc002_device import DEVICE_UNSQUASHFS, MTD_BLOCK, TMP_RESERVE_KIB, Device, InstallError, tmp_free_kib
from tc002_res import (
    BOOT_LIB_ENTRY,
    CFG_ENTRY,
    RES_SIZE,
    STOCK_LIB_ENTRY,
    ListingEntry,
    SquashfsInfo,
    backup_meta,
    backup_name,
    is_pristine_cfg,
    parse_listing,
    squashfs_info,
    unique_backup_path,
)

###############################################################################
# Variables
###############################################################################

###############################################################################
# Classes
###############################################################################


@dataclass(frozen=True)
class Backup:
    """A verified backup of res and what it says about the installation."""

    path: Path
    sha256: str
    pristine: bool
    info: SquashfsInfo
    cfg_text: str
    has_boot_lib: bool
    entries: dict[str, ListingEntry]

###############################################################################
# Functions
###############################################################################


def _find_backup(backup_dir: Path, sha256: str, mac: str) -> Path | None:
    """Find an existing backup of the same device with the given content.

    The stock res is likely identical on every TC002, so a backup of another
    device (other MAC) is not reused: its restore would need --force.

    Args:
        backup_dir: Folder of the backups.
        sha256: SHA-256 of the content.
        mac: MAC address of the device.

    Returns:
        Path | None: Backup file or None.
    """
    found: Path | None = None

    for meta_file in sorted(backup_dir.glob("tc002-res-*.json")):
        try:
            meta = json.loads(meta_file.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            continue

        image = meta_file.with_suffix(".bin")

        is_match = isinstance(meta, dict) and (meta.get("sha256") == sha256) and (str(meta.get("mac", "")).lower() == mac.lower())

        if is_match and image.is_file() and (sha256_file(image) == sha256):
            found = image
            break

    return found


def sha256_file(path: Path) -> str:
    """Compute the SHA-256 of a file.

    Args:
        path: File.

    Returns:
        str: Hex digest.
    """
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _read_partition(device: Device, mtd: str, part_files: tuple[Path, Path]) -> tuple[str, SquashfsInfo]:
    """Read res twice to the PC and compare both reads.

    Args:
        device: The device.
        mtd: MTD character device.
        part_files: The two local files.

    Returns:
        tuple[str, SquashfsInfo]: SHA-256 and superblock of the content.

    Raises:
        InstallError: A read failed, the reads differ or the content is no squashfs.
    """
    hashes: list[str] = []

    for part in part_files:
        if not device.pull(mtd, part):
            raise InstallError(f"Reading {mtd} failed.")

        if part.stat().st_size != RES_SIZE:
            raise InstallError(f"Reading {mtd} gave {part.stat().st_size} bytes instead of {RES_SIZE}.")

        hashes.append(sha256_file(part))

    if hashes[0] != hashes[1]:
        raise InstallError(f"Two reads of {mtd} differ ({hashes[0]} / {hashes[1]}), no backup.")

    info = squashfs_info(part_files[0].read_bytes())

    if info is None:
        raise InstallError("The res partition holds no squashfs, no backup.")

    return hashes[0], info


def _check_res(device: Device, info: SquashfsInfo) -> dict[str, ListingEntry]:
    """List res from the block device (reads all metadata, nothing is extracted) and check the space in /tmp.

    Args:
        device: The device.
        info: Superblock of the current res.

    Returns:
        dict[str, ListingEntry]: Listing of the current res.

    Raises:
        InstallError: res does not list or not enough space in /tmp for the new image.
    """
    entries = parse_listing(device.check(f"{DEVICE_UNSQUASHFS} -lln {MTD_BLOCK}", "Listing res"))

    if (STOCK_LIB_ENTRY not in entries) or (CFG_ENTRY not in entries):
        raise InstallError(f"The listing of res lacks {STOCK_LIB_ENTRY} or {CFG_ENTRY}.")

    # /tmp holds only the tools and the small staged files, the image is written to /data.
    needed_kib = TMP_RESERVE_KIB
    free_kib = tmp_free_kib(device)
    print(f"res lists {len(entries)} entries, image {info.image_size} bytes. /tmp: {free_kib} KiB free, {needed_kib} KiB needed.")

    if free_kib < needed_kib:
        raise InstallError(f"Not enough free space in /tmp: {free_kib} KiB free, {needed_kib} KiB needed.")

    return entries


def _store_backup(part: Path, backup_dir: Path, mac: str, sha256: str, pristine: bool) -> Path:
    """Keep a verified read as backup with its JSON side file.

    A backup with the same content is reused, an existing backup is never overwritten.

    Args:
        part: Verified read.
        backup_dir: Folder of the backups.
        mac: MAC address of the device.
        sha256: SHA-256 of the read.
        pristine: True if the read holds the stock res.

    Returns:
        Path: Backup file.
    """
    path = _find_backup(backup_dir, sha256, mac)

    if path is not None:
        print(f"res is already backed up in {path}.")
    else:
        path = unique_backup_path(backup_dir, backup_name(mac, time.strftime("%Y%m%d")))
        os.replace(part, path)
        path.with_suffix(".json").write_text(backup_meta(mac, sha256, pristine), encoding="utf-8")
        print(f"Backup written to {path} (SHA-256 {sha256}, {'pristine' if pristine else 'Pixelix installed'}).")

    return path


def _read_res_cfg(device: Device) -> str:
    """Read EasyUI.cfg of the mounted res.

    Args:
        device: The device.

    Returns:
        str: Content of EasyUI.cfg.

    Raises:
        InstallError: The file could not be read.
    """
    with tempfile.TemporaryDirectory() as temp_dir:
        cfg_file = Path(temp_dir) / "EasyUI.cfg"

        if not device.pull(f"/res/{CFG_ENTRY}", cfg_file):
            raise InstallError(f"Reading {CFG_ENTRY} of res failed.")

        return cfg_file.read_bytes().decode("utf-8")


def take_backup(device: Device, mtd: str, mac: str, backup_dir: Path) -> Backup:
    """Back up res to the PC and check that it lists on the device.

    The apps must be stopped and the install folder must hold the tools.

    Args:
        device: The device.
        mtd: MTD character device of res.
        mac: MAC address of the device.
        backup_dir: Folder of the backups.

    Returns:
        Backup: The verified backup.

    Raises:
        InstallError: The backup could not be verified.
    """
    backup_dir.mkdir(parents=True, exist_ok=True)
    stamp = f"{os.getpid()}-{int(time.time())}"
    part_files = (backup_dir / f"read1-{stamp}.part", backup_dir / f"read2-{stamp}.part")

    try:
        sha256, info = _read_partition(device, mtd, part_files)
        entries = _check_res(device, info)
        cfg_text = _read_res_cfg(device)
        has_boot_lib = BOOT_LIB_ENTRY in entries
        pristine = is_pristine_cfg(cfg_text) and (not has_boot_lib)
        path = _store_backup(part_files[0], backup_dir, mac, sha256, pristine)
    finally:
        for part in part_files:
            part.unlink(missing_ok=True)

    return Backup(path=path, sha256=sha256, pristine=pristine, info=info, cfg_text=cfg_text, has_boot_lib=has_boot_lib, entries=entries)
