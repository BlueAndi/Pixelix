#!/usr/bin/env python3
"""Install Pixelix on an Ulanzi TC002 for development, update it or restore the stock state.

Pixelix starts on the TC002 through the stock app launcher zkgui: the startup
library in /res/etc/EasyUI.cfg is replaced by the bootstrap library
libpixelix-boot.so, which starts the supervisor in /data/pixelix/bin. The
read-only "res" partition (mtd3, squashfs) is rebuilt for that on the device
with the shipped squashfs-tools and written with the supervisor's flash
commands.

Commands:

    backup              Back up res to the PC only.
    install             Back up res, push Pixelix to /data/pixelix, rebuild and
                        flash res, reboot. --dry-run stops after the new image
                        was built and checked: nothing is flashed or pushed to
                        /data/pixelix, the stock app runs again afterwards.
    update              Push program, supervisor and data/ only, no flash.
    restore <backup>    Write a backup back to res and reboot.
    status              Show the installation state.

Backup: the partition is pulled twice over adb (the device adbd has no
exec-out) directly from the MTD character device to the PC and both SHA-256
values must match. It must list on the device (unsquashfs -lln of the block
device reads all metadata). Only then the backup file and its JSON side file
(MAC, SHA-256, pristine) are written. A backup is pristine if res has the stock
startup library and no bootstrap library. No backup, no flash.

Build: /tmp is a RAM disk on a device with 36 MB RAM, therefore nothing of
res is extracted there. mksquashfs reads the mounted /res, excludes
EasyUI.cfg (and an old bootstrap library) and adds the changed files as pseudo
files from small staged copies, with the owner and permissions of the stock
files. A memory watch over a second adb shell kills mksquashfs if
MemAvailable gets too low. Whatever fails, the install folder is removed and
the apps are started again.

Only USB adb is supported. Nothing on the device is written outside
/tmp/pixelix/install, /data/pixelix and, without --dry-run, the res partition;
the program copy of the run script (/tmp/pixelix/program) is removed to free RAM.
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

import argparse
import hashlib
import json
import math
import os
import subprocess
import sys
import tempfile
import time
from dataclasses import dataclass
from pathlib import Path

from tc002_device import Device, InstallError, MemoryWatch, check_device, mtd_device, recover_device, stop_apps, tmp_free_kib
from tc002_res import (
    BOOT_LIB_ENTRY,
    BOOT_LIB_PATH,
    CFG_ENTRY,
    CFG_LIB_PATTERN,
    FALLBACK_CFG_ENTRY,
    RES_SIZE,
    STOCK_LIB_ENTRY,
    STOCK_LIB_PATH,
    ListingEntry,
    SquashfsInfo,
    backup_meta,
    backup_name,
    check_restore,
    compare_listings,
    is_pristine_cfg,
    parse_listing,
    parse_ls_mode,
    parse_ls_size,
    patch_easyui_cfg,
    squashfs_info,
    unique_backup_path,
)
from tc002_run import _sync_data

###############################################################################
# Variables
###############################################################################

# Repository root, independent of the current directory.
_ROOT_DIR: Path = Path(__file__).resolve().parent.parent

# Build folder of the TC002 environment.
_BUILD_DIR: Path = _ROOT_DIR / ".pio" / "build" / "ulanzi-tc002-LED-52x16"

# Folder of the squashfs-tools for the TC002, see build_tc002_tools.py.
_TOOLS_DIR: Path = _ROOT_DIR / ".pio" / "tc002-tools"

# Default folder of the backups on the PC (outside of the repository).
_DEFAULT_BACKUP_DIR: Path = Path.home() / "pixelix-tc002-backups"

# Block device of res (mounted at /res).
_MTD_BLOCK: str = "/dev/block/mtdblock3"

# Temporary folder of the install on the device (RAM disk).
_INSTALL_DIR: str = "/tmp/pixelix/install"

# The new res image on the device.
_NEW_IMAGE: str = f"{_INSTALL_DIR}/new.bin"

# Program copy of the developer run script (tc002_run.py) on the device.
_RUN_SCRIPT_PROGRAM: str = "/tmp/pixelix/program"

# Tools in the install folder on the device.
_DEVICE_SUPERVISOR: str = f"{_INSTALL_DIR}/supervisor"
_DEVICE_MKSQUASHFS: str = f"{_INSTALL_DIR}/mksquashfs"
_DEVICE_UNSQUASHFS: str = f"{_INSTALL_DIR}/unsquashfs"

# Work directory of Pixelix on the device and its parts.
_WORK_DIR: str = "/data/pixelix"
_BIN_DIR: str = f"{_WORK_DIR}/bin"
_BOOT_ATTEMPTS: str = f"{_WORK_DIR}/state/boot-attempts"

# Entries, which the rebuilt image must contain.
_REQUIRED_ENTRIES: tuple[str, ...] = (STOCK_LIB_ENTRY, BOOT_LIB_ENTRY, FALLBACK_CFG_ENTRY)

# Options of mksquashfs, sized for the 36 MB RAM of the TC002 (4M is the smallest -mem).
_MKSQUASHFS_OPTIONS: str = "-comp xz -b 128K -noappend -processors 1 -mem 4M -no-progress"

# Free space in KiB, which must remain in /tmp besides the new image.
_TMP_RESERVE_KIB: int = 1024

# mksquashfs is killed if MemAvailable drops below this value in KiB, so adbd keeps working.
_MEM_AVAILABLE_LIMIT_KIB: int = 6144

# Exit codes.
_EXIT_OK: int = 0
_EXIT_ERROR: int = 1
_EXIT_INTERRUPTED: int = 130

###############################################################################
# Classes
###############################################################################


@dataclass(frozen=True)
class LocalFiles:
    """Files on the PC, which are pushed to the device."""

    program: Path
    supervisor: Path
    boot_lib: Path
    mksquashfs: Path
    unsquashfs: Path
    data_dir: Path

    @staticmethod
    def from_build() -> LocalFiles:
        """Get the files of the TC002 build.

        Returns:
            LocalFiles: Paths in the build output.
        """
        return LocalFiles(
            program=_BUILD_DIR / "program",
            supervisor=_BUILD_DIR / "supervisor",
            boot_lib=_BUILD_DIR / "libpixelix-boot.so",
            mksquashfs=_TOOLS_DIR / "mksquashfs",
            unsquashfs=_TOOLS_DIR / "unsquashfs",
            data_dir=_ROOT_DIR / "data",
        )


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


@dataclass(frozen=True)
class NewImage:
    """The rebuilt res image on the device."""

    size: int
    identical: bool
    listing: str

###############################################################################
# Functions
###############################################################################


def _find_backup(backup_dir: Path, sha256: str) -> Path | None:
    """Find an existing backup with the given content.

    Args:
        backup_dir: Folder of the backups.
        sha256: SHA-256 of the content.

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

        if isinstance(meta, dict) and (meta.get("sha256") == sha256) and image.is_file() and (_sha256_file(image) == sha256):
            found = image
            break

    return found


def _sha256_file(path: Path) -> str:
    """Compute the SHA-256 of a file.

    Args:
        path: File.

    Returns:
        str: Hex digest.
    """
    return hashlib.sha256(path.read_bytes()).hexdigest()


def prepare_install_dir(device: Device, files: LocalFiles, with_squashfs_tools: bool) -> None:
    """Create the install folder and push the tools.

    Args:
        device: The device.
        files: Local files.
        with_squashfs_tools: Also push mksquashfs and unsquashfs.

    Returns:
        None.
    """
    tools = [(files.supervisor, _DEVICE_SUPERVISOR)]

    if with_squashfs_tools:
        tools += [(files.mksquashfs, _DEVICE_MKSQUASHFS), (files.unsquashfs, _DEVICE_UNSQUASHFS)]

    # The program copy of the run script is not needed while the apps are stopped and frees about 1.2 MB of RAM.
    device.check(f"rm -rf {_INSTALL_DIR} {_RUN_SCRIPT_PROGRAM} && mkdir -p {_INSTALL_DIR}", "Creating the install folder")

    for local, remote in tools:
        device.push(local, remote)

    device.check(f"chmod 755 {' '.join(remote for _, remote in tools)}", "Making the tools executable")


def cleanup(device: Device) -> None:
    """Remove the install folder.

    Args:
        device: The device.

    Returns:
        None.
    """
    device.shell_rc(f"rm -rf {_INSTALL_DIR}")


def _recover(device: Device) -> None:
    """Remove the install folder and start the apps again, report what failed.

    Args:
        device: The device.

    Returns:
        None.
    """
    failed = recover_device(device, _INSTALL_DIR)

    if failed:
        print(
            f"Could not restore the device ({'; '.join(failed)}). Power-cycle it: this clears {_INSTALL_DIR} and starts the apps.",
            file=sys.stderr,
        )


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

        hashes.append(_sha256_file(part))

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
    entries = parse_listing(device.check(f"{_DEVICE_UNSQUASHFS} -lln {_MTD_BLOCK}", "Listing res"))

    if (STOCK_LIB_ENTRY not in entries) or (CFG_ENTRY not in entries):
        raise InstallError(f"The listing of res lacks {STOCK_LIB_ENTRY} or {CFG_ENTRY}.")

    needed_kib = math.ceil(info.image_size / 1024) + _TMP_RESERVE_KIB
    free_kib = tmp_free_kib(device)
    print(f"res lists {len(entries)} entries. /tmp: {free_kib} KiB free, about {needed_kib} KiB needed.")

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
    path = _find_backup(backup_dir, sha256)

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


def _pseudo_file(entry: str, stock: ListingEntry, staged: str) -> str:
    """Create a mksquashfs pseudo definition, which adds a staged file with the permissions and owner of a stock file.

    Args:
        entry: Path in res.
        stock: Listing entry of the stock file, whose permissions and owner are taken.
        staged: File on the device with the content.

    Returns:
        str: Quoted -p option.

    Raises:
        InstallError: The permissions of the stock file are unknown.
    """
    mode = parse_ls_mode(stock.mode)
    uid, _, gid = stock.owner.partition("/")

    if (mode is None) or (not uid.isdigit()) or (not gid.isdigit()):
        raise InstallError(f"Unknown permissions of a stock file: {stock}.")

    return f'-p "{entry} f {mode:o} {uid} {gid} cat {staged}"'


def _stage_file(device: Device, entry: str, content: bytes, stock: ListingEntry) -> str:
    """Push the content of a file, which the new image adds, and create its pseudo definition.

    Args:
        device: The device.
        entry: Path in res.
        content: Content of the file.
        stock: Listing entry of the stock file, whose permissions and owner are taken.

    Returns:
        str: Quoted -p option.
    """
    staged = f"{_INSTALL_DIR}/{Path(entry).name}"

    with tempfile.TemporaryDirectory() as temp_dir:
        local = Path(temp_dir) / Path(entry).name
        local.write_bytes(content)
        device.push(local, staged)

    return _pseudo_file(entry, stock, staged)


def _stage_files(device: Device, files: LocalFiles, backup_info: Backup) -> list[str]:
    """Push the files, which the new image adds or replaces, and create the mksquashfs options for them.

    EasyUI.cfg (and on a reinstall the old bootstrap library) is excluded from
    /res and added again as pseudo file. On a fresh install the stock
    EasyUI.cfg is added as EasyUI-ulanzi.cfg, a reinstall keeps the one in /res.

    Args:
        device: The device.
        files: Local files.
        backup_info: The verified backup.

    Returns:
        list[str]: Options of mksquashfs. The exclude option is the last one, because mksquashfs takes all
            following arguments as excluded paths.

    Raises:
        InstallError: res is neither stock nor a Pixelix installation.
    """
    reinstall = FALLBACK_CFG_ENTRY in backup_info.entries

    if reinstall:
        print("Reinstall: EasyUI-ulanzi.cfg of the installation is kept.")
    elif is_pristine_cfg(backup_info.cfg_text):
        print("Fresh install: the stock EasyUI.cfg becomes EasyUI-ulanzi.cfg.")
    else:
        raise InstallError(f"res is neither stock nor a Pixelix installation ({CFG_ENTRY} does not start {STOCK_LIB_PATH}).")

    try:
        patched = patch_easyui_cfg(backup_info.cfg_text, BOOT_LIB_PATH)
    except ValueError as exc:
        raise InstallError(str(exc)) from exc

    staged_files = [(CFG_ENTRY, patched.encode("utf-8"), backup_info.entries[CFG_ENTRY])]

    if not reinstall:
        staged_files.append((FALLBACK_CFG_ENTRY, backup_info.cfg_text.encode("utf-8"), backup_info.entries[CFG_ENTRY]))

    staged_files.append((BOOT_LIB_ENTRY, files.boot_lib.read_bytes(), backup_info.entries[STOCK_LIB_ENTRY]))
    options = [_stage_file(device, entry, content, stock) for entry, content, stock in staged_files]
    excludes = [CFG_ENTRY] + ([BOOT_LIB_ENTRY] if backup_info.has_boot_lib else [])

    if reinstall:
        # The creation time of the current image is kept, so an unchanged installation can give an identical image.
        options.append(f"-mkfs-time {backup_info.info.mkfs_time}")

    options.append(f"-e {' '.join(excludes)}")

    return options


def _run_mksquashfs(device: Device, command: str) -> None:
    """Run mksquashfs with a memory watch over a second adb shell.

    Args:
        device: The device.
        command: Command line of mksquashfs.

    Returns:
        None.

    Raises:
        InstallError: mksquashfs failed or was killed because the memory got too low.
    """
    with MemoryWatch(device, _DEVICE_MKSQUASHFS, _MEM_AVAILABLE_LIMIT_KIB) as watch:
        ret, output = device.shell_rc(command)

    stats = watch.stats
    print(
        f"MemAvailable before/lowest during/after the build: {stats.before_kib}/{stats.min_available_kib}/{stats.after_kib} KiB, "
        f"lowest free /tmp: {stats.min_tmp_free_kib} KiB."
    )

    if stats.killed:
        raise InstallError(f"mksquashfs was killed, MemAvailable dropped below {_MEM_AVAILABLE_LIMIT_KIB} KiB.")

    if ret != 0:
        raise InstallError(f"Building the new res image failed (exit code {ret}): {output.strip()}")


def build_image(device: Device, files: LocalFiles, backup_info: Backup, mtd: str) -> NewImage:
    """Build the new res image from the mounted /res plus the staged files and check it.

    Nothing of res is extracted: /tmp holds only the new image and the small staged files.

    Args:
        device: The device.
        files: Local files.
        backup_info: The verified backup.
        mtd: MTD character device of res.

    Returns:
        NewImage: The checked image.

    Raises:
        InstallError: The image could not be built or is not fine.
    """
    options = _stage_files(device, files, backup_info)
    _run_mksquashfs(device, f"{_DEVICE_MKSQUASHFS} /res {_NEW_IMAGE} {_MKSQUASHFS_OPTIONS} {' '.join(options)}")
    size = parse_ls_size(device.shell(f"ls -l {_NEW_IMAGE}").strip())

    if (size is None) or (size > RES_SIZE):
        raise InstallError(f"The new image has the size {size}, at most {RES_SIZE} bytes fit.")

    listing = device.check(f"{_DEVICE_UNSQUASHFS} -lln {_NEW_IMAGE}", "Listing the new image")
    entries = parse_listing(listing)
    missing = [entry for entry in _REQUIRED_ENTRIES if entry not in entries]

    if missing:
        raise InstallError(f"The new image lacks {', '.join(missing)}.")

    problems = compare_listings(backup_info.entries, entries)

    if problems:
        raise InstallError("The new image is not fine: " + "; ".join(problems))

    identical = (size == backup_info.info.image_size) and (device.shell_rc(f"{_DEVICE_SUPERVISOR} flash-verify {_NEW_IMAGE} {mtd}")[0] == 0)
    print(f"New image: {size} bytes, {'identical to' if identical else 'differs from'} the current res.")

    return NewImage(size=size, identical=identical, listing=listing)


def push_pixelix(device: Device, files: LocalFiles) -> None:
    """Push supervisor, program and data/ into /data/pixelix and reset the boot attempt counter.

    Args:
        device: The device.
        files: Local files.

    Returns:
        None.

    Raises:
        InstallError: A push failed.
    """
    device.check(f"mkdir -p {_BIN_DIR} {Path(_BOOT_ATTEMPTS).parent.as_posix()}", "Creating the work directory")
    device.push(files.supervisor, f"{_BIN_DIR}/supervisor")
    device.push(files.program, f"{_BIN_DIR}/program")
    device.check(f"chmod 755 {_BIN_DIR}/supervisor {_BIN_DIR}/program", "Making Pixelix executable")

    if _sync_data(device.serial, files.data_dir) != 0:
        raise InstallError("Pushing the data folder failed.")

    device.check(f"echo 0 > {_BOOT_ATTEMPTS}", "Resetting the boot attempt counter")


def install(device: Device, files: LocalFiles, backup_dir: Path, dry_run: bool) -> int:
    """Back up res, install Pixelix, flash the rebuilt res and reboot.

    Args:
        device: The device.
        files: Local files.
        backup_dir: Folder of the backups.
        dry_run: Stop after the new image was built and checked.

    Returns:
        int: Exit code.

    Raises:
        InstallError: A step failed, nothing was flashed unless the message says so.
    """
    mac = check_device(device)
    rebooting = False

    try:
        stop_apps(device)
        prepare_install_dir(device, files, True)
        mtd = mtd_device(device)
        backup_info = take_backup(device, mtd, mac, backup_dir)
        image = build_image(device, files, backup_info, mtd)

        if dry_run:
            print("Dry run: nothing was flashed or pushed to /data/pixelix. Listing of the new image:")
            print(image.listing.strip())
        else:
            push_pixelix(device, files)

            if image.identical:
                print("res is up to date, nothing to flash.")
            else:
                ret, output = device.shell_rc(f"{_DEVICE_SUPERVISOR} flash-write {_NEW_IMAGE} {mtd}")

                if ret != 0:
                    raise InstallError(
                        f"FLASHING res FAILED (exit code {ret}): {output.strip()}\n"
                        f"Do not reboot. Restore the backup with: tc002_install.py restore {backup_info.path}"
                    )

                print("res flashed and verified.")

            cleanup(device)
            rebooting = True
            print("Rebooting, Pixelix starts in about 30 s.")
            device.shell("reboot")
    finally:
        if not rebooting:
            _recover(device)

    return _EXIT_OK


def backup(device: Device, files: LocalFiles, backup_dir: Path) -> int:
    """Back up res to the PC only.

    Args:
        device: The device.
        files: Local files.
        backup_dir: Folder of the backups.

    Returns:
        int: Exit code.
    """
    mac = check_device(device)

    try:
        stop_apps(device)
        prepare_install_dir(device, files, True)
        take_backup(device, mtd_device(device), mac, backup_dir)
    finally:
        _recover(device)

    return _EXIT_OK


def update(device: Device, files: LocalFiles) -> int:
    """Push program, supervisor and data/ without flashing and start the zkswe service again.

    Args:
        device: The device.
        files: Local files.

    Returns:
        int: Exit code.
    """
    check_device(device)

    try:
        stop_apps(device)
        push_pixelix(device, files)
    finally:
        _recover(device)

    print("Pixelix updated, it starts again if it is installed (otherwise the stock app starts).")

    return _EXIT_OK


def _read_meta(backup_file: Path) -> dict[str, object]:
    """Read the JSON side file of a backup.

    Args:
        backup_file: Backup file.

    Returns:
        dict[str, object]: Content of the side file.

    Raises:
        InstallError: The side file is missing or invalid.
    """
    meta_file = backup_file.with_suffix(".json")

    try:
        meta = json.loads(meta_file.read_text(encoding="utf-8"))
    except (OSError, ValueError) as exc:
        raise InstallError(f"Cannot read the side file {meta_file}: {exc}") from exc

    if not isinstance(meta, dict):
        raise InstallError(f"The side file {meta_file} is invalid.")

    return meta


def _flash_backup(device: Device, backup_file: Path, sha256: str) -> None:
    """Write a backup to res and compare a read back on the PC.

    The 8 MiB backup is stored in /tmp only for this, with the apps stopped.

    Args:
        device: The device.
        backup_file: Verified backup file.
        sha256: SHA-256 of the backup.

    Returns:
        None.

    Raises:
        InstallError: Not enough space in /tmp, the flash or the read back failed.
    """
    image = f"{_INSTALL_DIR}/res.bin"
    free_kib = tmp_free_kib(device)

    if free_kib < (RES_SIZE // 1024) + _TMP_RESERVE_KIB:
        raise InstallError(f"Not enough free space in /tmp: {free_kib} KiB.")

    device.push(backup_file, image)
    mtd = mtd_device(device)
    ret, output = device.shell_rc(f"{_DEVICE_SUPERVISOR} flash-write {image} {mtd}")

    if ret != 0:
        raise InstallError(f"FLASHING res FAILED (exit code {ret}): {output.strip()}\nDo not reboot, run the restore again.")

    device.shell_rc(f"rm -f {image}")

    with tempfile.TemporaryDirectory() as temp_dir:
        check_file = Path(temp_dir) / "check.bin"

        if (not device.pull(mtd, check_file)) or (_sha256_file(check_file) != sha256):
            raise InstallError("res differs from the backup after the restore. Do not reboot, run the restore again.")

    print("res restored and verified.")


def restore(device: Device, files: LocalFiles, backup_file: Path, force: bool, wipe_data: bool) -> int:
    """Write a backup back to res and reboot.

    Args:
        device: The device.
        files: Local files.
        backup_file: Backup file.
        force: Accept a foreign or non-pristine backup.
        wipe_data: Remove /data/pixelix too.

    Returns:
        int: Exit code.

    Raises:
        InstallError: The backup does not fit or a step failed.
    """
    meta = _read_meta(backup_file)
    sha256 = _sha256_file(backup_file)

    if sha256 != meta.get("sha256"):
        raise InstallError(f"The SHA-256 of {backup_file} ({sha256}) differs from its side file.")

    if (backup_file.stat().st_size != RES_SIZE) or (squashfs_info(backup_file.read_bytes()) is None):
        raise InstallError(f"{backup_file} is no res backup.")

    error = check_restore(meta, check_device(device), force)

    if error is not None:
        raise InstallError(error)

    rebooting = False

    try:
        stop_apps(device)
        prepare_install_dir(device, files, False)
        _flash_backup(device, backup_file, sha256)

        if wipe_data:
            device.check(f"rm -rf {_WORK_DIR}", "Removing /data/pixelix")
            print(f"{_WORK_DIR} removed.")

        cleanup(device)
        rebooting = True
        print("Rebooting.")
        device.shell("reboot")
    finally:
        if not rebooting:
            _recover(device)

    return _EXIT_OK


def status(device: Device) -> int:
    """Show the installation state.

    Args:
        device: The device.

    Returns:
        int: Exit code.
    """
    mac = check_device(device)
    cfg = device.shell("cat /res/etc/EasyUI.cfg")
    match = CFG_LIB_PATTERN.search(cfg)
    has_fallback = device.shell_rc("[ -f /res/etc/EasyUI-ulanzi.cfg ]")[0] == 0
    has_lib = device.shell_rc(f"[ -f {BOOT_LIB_PATH} ]")[0] == 0

    print(f"MAC:                 {mac}")
    print(f"Startup library:     {match.group(2) if match is not None else 'unknown'}")
    print(f"Pixelix in res:      {'yes' if (has_fallback and has_lib) else 'no'}")
    print(f"zkswe service:       {device.shell('getprop init.svc.zkswe').strip()}")
    print(f"Boot attempts:       {device.shell(f'cat {_BOOT_ATTEMPTS}').strip()}")
    print(f"{_BIN_DIR}:\n{device.shell(f'ls -l {_BIN_DIR}').rstrip()}")
    print(device.shell("df /tmp /data").rstrip())

    return _EXIT_OK


def missing_files(files: LocalFiles, command: str) -> list[Path]:
    """Find the local files, which a command needs, but which do not exist.

    Args:
        files: Local files.
        command: Name of the command.

    Returns:
        list[Path]: Missing files.
    """
    needed: list[Path] = []

    if command in ("install", "backup"):
        needed += [files.supervisor, files.mksquashfs, files.unsquashfs, files.boot_lib]

    if command in ("install", "update"):
        needed += [files.program, files.supervisor]

    if command == "restore":
        needed.append(files.supervisor)

    missing = [path for path in dict.fromkeys(needed) if not path.is_file()]

    if (command in ("install", "update")) and (not files.data_dir.is_dir()):
        missing.append(files.data_dir)

    return missing


def build_parser() -> argparse.ArgumentParser:
    """Create the command line parser.

    Returns:
        argparse.ArgumentParser: The parser.
    """
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--serial", help="adb serial of the device")
    commands = parser.add_subparsers(dest="command", required=True)

    for name in ("install", "backup"):
        sub = commands.add_parser(name, help="install Pixelix" if name == "install" else "back up res only")
        sub.add_argument("--backup-dir", type=Path, default=_DEFAULT_BACKUP_DIR, help=f"backup folder (default: {_DEFAULT_BACKUP_DIR})")

        if name == "install":
            sub.add_argument("--dry-run", action="store_true", help="stop after the new image was built and checked")

    commands.add_parser("update", help="push program, supervisor and data/ only")
    sub = commands.add_parser("restore", help="write a backup back to res")
    sub.add_argument("backup", type=Path, help="backup file (tc002-res-<mac>-<date>.bin)")
    sub.add_argument("--force", action="store_true", help="accept a foreign or non-pristine backup")
    sub.add_argument("--wipe-data", action="store_true", help="also remove /data/pixelix")
    commands.add_parser("status", help="show the installation state")

    return parser


def main(argv: list[str] | None = None) -> int:
    """Run a command.

    Args:
        argv: Command line arguments or None for sys.argv.

    Returns:
        int: Exit code.
    """
    args = build_parser().parse_args(argv)
    files = LocalFiles.from_build()
    missing = missing_files(files, args.command)
    device = Device(args.serial)
    ret = _EXIT_ERROR

    if missing:
        print("Missing: " + ", ".join(str(path) for path in missing), file=sys.stderr)
        print("Build with: platformio run --environment ulanzi-tc002-LED-52x16 (and python scripts/build_tc002_tools.py)", file=sys.stderr)
    else:
        try:
            if args.command == "install":
                ret = install(device, files, args.backup_dir, args.dry_run)
            elif args.command == "backup":
                ret = backup(device, files, args.backup_dir)
            elif args.command == "update":
                ret = update(device, files)
            elif args.command == "restore":
                ret = restore(device, files, args.backup, args.force, args.wipe_data)
            else:
                ret = status(device)
        except KeyboardInterrupt:
            print("Aborted.", file=sys.stderr)
            ret = _EXIT_INTERRUPTED
        except (InstallError, OSError, subprocess.CalledProcessError) as exc:
            print(f"Failed: {exc}", file=sys.stderr)
            ret = _EXIT_ERROR

    return ret


###############################################################################
# Main
###############################################################################


if __name__ == "__main__":
    sys.exit(main())
