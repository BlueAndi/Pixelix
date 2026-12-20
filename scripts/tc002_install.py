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
files, and writes the image to /data/pixelix/install (flash), because adbd
needs about 8 MiB of free RAM to open a shell. The stock app, zkdisp and
hciattach, zkdaemon and logd are stopped meanwhile. The build is refused below
12 MiB MemAvailable. mksquashfs runs in the same adb shell under the memory
watch of the supervisor ("supervisor memwatch"), which samples MemAvailable on
the device every 500 ms and kills mksquashfs if it drops below 4 MiB or can not
be read; a kill aborts the install before any flash. Before a
flash, whatever fails, the install folders are removed and the services are
started again; after a flash started, the services stay stopped and the
restore command is printed. If the flash command was interrupted (Ctrl+C,
adb lost), the flash may still run on the device: the script waits until no
"supervisor flash-write" process is left before it prints the hint, and
install and restore refuse to start while one runs.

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
import json
import subprocess
import sys
import tempfile
from dataclasses import dataclass
from pathlib import Path

from tc002_backup import Backup, sha256_file, take_backup
from tc002_device import (
    BUILD_SERVICES,
    DEVICE_MKSQUASHFS,
    DEVICE_SUPERVISOR,
    DEVICE_UNSQUASHFS,
    FLASH_WRITE,
    INSTALL_DIR,
    TMP_RESERVE_KIB,
    Device,
    InstallError,
    RESTORE_SERVICES,
    check_device,
    mem_available_kib,
    mtd_device,
    recover_device,
    refuse_running_flash,
    run_memwatched,
    stop_apps,
    tmp_free_kib,
    wait_for_flash_writer,
)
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
from tc002_run import has_enough_space, parse_df_free_kib, sync_data

###############################################################################
# Variables
###############################################################################

# Public interface; the res and backup helpers of tc002_res are part of it.
__all__ = [
    "BOOT_LIB_PATH",
    "RES_SIZE",
    "Device",
    "InstallError",
    "ListingEntry",
    "LocalFiles",
    "backup",
    "backup_meta",
    "backup_name",
    "check_restore",
    "compare_listings",
    "install",
    "is_pristine_cfg",
    "main",
    "parse_listing",
    "parse_ls_mode",
    "parse_ls_size",
    "patch_easyui_cfg",
    "restore",
    "squashfs_info",
    "status",
    "unique_backup_path",
    "update",
]

# Repository root, independent of the current directory.
_ROOT_DIR: Path = Path(__file__).resolve().parent.parent

# Build folder of the TC002 environment.
_BUILD_DIR: Path = _ROOT_DIR / ".pio" / "build" / "ulanzi-tc002-LED-52x16"

# Folder of the squashfs-tools for the TC002, see build_tc002_tools.py.
_TOOLS_DIR: Path = _ROOT_DIR / ".pio" / "tc002-tools"

# Default folder of the backups on the PC (outside of the repository).
_DEFAULT_BACKUP_DIR: Path = Path.home() / "pixelix-tc002-backups"

# Folder of the new res image on the device: /data (flash), because the image in the RAM disk /tmp leaves too
# little memory for adbd during the build.
_DATA_INSTALL_DIR: str = "/data/pixelix/install"
_NEW_IMAGE: str = f"{_DATA_INSTALL_DIR}/new.bin"

# Free space in KiB, which /data needs for the new image (estimate 4 MiB plus 512 KiB).
_IMAGE_SPACE_KIB: int = 4096 + 512

# Both install folders, removed after every install, backup, update and restore.
_INSTALL_DIRS: str = f"{INSTALL_DIR} {_DATA_INSTALL_DIR}"

# MemAvailable in KiB, which a restore needs before the 8 MiB backup is pushed to /tmp.
_RESTORE_MEM_KIB: int = 8192 + (RES_SIZE // 1024)

# Program copy of the developer run script (tc002_run.py) on the device.
_RUN_SCRIPT_PROGRAM: str = "/tmp/pixelix/program"

# Work directory of Pixelix on the device and its parts.
_WORK_DIR: str = "/data/pixelix"
_BIN_DIR: str = f"{_WORK_DIR}/bin"
_BOOT_ATTEMPTS: str = f"{_WORK_DIR}/state/boot-attempts"

# State of web updates, which belongs to the program replaced by a push: the previous and a rolled back program and
# the marker of an update, which was not healthy yet. A pushed program must not be rolled back to or replaced by them.
_WEB_UPDATE_STATE: tuple[str, ...] = (f"{_BIN_DIR}/program.prev", f"{_BIN_DIR}/program.failed", f"{_WORK_DIR}/state/update-pending")

# Mount point of the work directory.
_DATA_MOUNT: str = "/data"

# Entries, which the rebuilt image must contain.
_REQUIRED_ENTRIES: tuple[str, ...] = (STOCK_LIB_ENTRY, BOOT_LIB_ENTRY, FALLBACK_CFG_ENTRY)

# Options of mksquashfs, sized for the 36 MB RAM of the TC002 (4M is the smallest -mem).
_MKSQUASHFS_OPTIONS: str = "-comp xz -b 128K -noappend -processors 1 -mem 4M -no-progress"

# The build is not started below this MemAvailable in KiB.
_BUILD_MIN_MEM_KIB: int = 12288

# The memory watch on the device kills mksquashfs if MemAvailable drops below this value in KiB. The watch needs no
# adb shell; the memory recovers after the build, because the image is written to /data.
_MEMWATCH_LIMIT_KIB: int = 4096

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


@dataclass
class FlashState:
    """Whether a flash of res has started or was written and verified, and the command, which restores the backup then."""

    started: bool = False
    written: bool = False
    hint: str = ""


@dataclass(frozen=True)
class NewImage:
    """The rebuilt res image on the device."""

    size: int
    identical: bool
    listing: str

###############################################################################
# Functions
###############################################################################


def prepare_install_dir(device: Device, files: LocalFiles, with_squashfs_tools: bool) -> None:
    """Create the install folder and push the tools.

    Args:
        device: The device.
        files: Local files.
        with_squashfs_tools: Also push mksquashfs and unsquashfs.

    Returns:
        None.
    """
    tools = [(files.supervisor, DEVICE_SUPERVISOR)]

    if with_squashfs_tools:
        tools += [(files.mksquashfs, DEVICE_MKSQUASHFS), (files.unsquashfs, DEVICE_UNSQUASHFS)]

    # The program copy of the run script is not needed while the apps are stopped and frees about 1.2 MB of RAM.
    device.check(f"rm -rf {INSTALL_DIR} {_RUN_SCRIPT_PROGRAM} && mkdir -p {INSTALL_DIR}", "Creating the install folder")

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
    device.shell_rc(f"rm -rf {_INSTALL_DIRS}")


def _recover(device: Device) -> None:
    """Remove the install folder and start the apps again, report what failed.

    Args:
        device: The device.

    Returns:
        None.
    """
    failed = recover_device(device, _INSTALL_DIRS)

    if failed:
        print(
            f"Could not restore the device ({'; '.join(failed)}). Power-cycle it: this clears {INSTALL_DIR} and starts the apps.",
            file=sys.stderr,
        )


def _restore_command(backup_file: Path, force: bool) -> str:
    """Create the command line, which restores a backup.

    Args:
        backup_file: Backup file.
        force: Add --force (needed for a non-pristine backup).

    Returns:
        str: Command line with the quoted backup path.
    """
    return f'python scripts/tc002_install.py restore "{backup_file}"' + (" --force" if force else "")


def _finish(device: Device, flash: FlashState) -> None:
    """Leave the device after a dry run or a failure.

    Before a flash the install folder is removed and the apps are started
    again. If res was written and verified, only the reboot is missing. Else,
    once a flash has started, res may be half written: the script waits until
    the flash-write on the device ended, the apps are not started, only the
    install folder is removed, and the restore command is printed.

    Args:
        device: The device.
        flash: Flash state of the command.

    Returns:
        None.
    """
    if not flash.started:
        _recover(device)
    elif flash.written:
        try:
            cleanup(device)
        except (OSError, subprocess.SubprocessError):
            pass

        print("res was written and verified, but the reboot did not happen. Reboot the device by power-cycling it.", file=sys.stderr)
    else:
        try:
            ended = wait_for_flash_writer(device)
        except KeyboardInterrupt:
            ended = False

        try:
            cleanup(device)
        except (OSError, subprocess.SubprocessError):
            pass

        if ended:
            print(
                "res MAY BE HALF WRITTEN. Do not reboot the device and do not run install again.\n"
                f"Restore the backup now with: {flash.hint}",
                file=sys.stderr,
            )
        else:
            print(
                "res MAY BE HALF WRITTEN and a flash-write may still run on the device. Do not reboot the device and do not run "
                "install again.\nWait until 'adb shell ps' no longer lists 'supervisor flash-write' (restore refuses to start "
                f"before), then restore the backup with: {flash.hint}",
                file=sys.stderr,
            )


def _reboot(device: Device, written: bool) -> None:
    """Reboot the device, tell the user to power-cycle it if the reboot command failed.

    Args:
        device: The device.
        written: res was written and verified before.

    Returns:
        None.
    """
    try:
        ret, output = device.adb("shell", "reboot")
    except (OSError, subprocess.SubprocessError) as exc:
        ret, output = 1, str(exc)

    if ret != 0:
        print(
            f"The reboot command failed ({output.strip() or f'exit code {ret}'}). "
            + ("res was written and verified. " if written else "")
            + "If the device does not restart within a minute, reboot it by power-cycling it.",
            file=sys.stderr,
        )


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
    staged = f"{INSTALL_DIR}/{Path(entry).name}"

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
    """Run mksquashfs in one adb shell under the memory watch of the supervisor on the device.

    Args:
        device: The device.
        command: Command line of mksquashfs.

    Returns:
        None.

    Raises:
        InstallError: Too little memory before the build, mksquashfs failed or was killed by the watch, or the watch
            did not report its summary.
    """
    ret, output = run_memwatched(device, command, _BUILD_MIN_MEM_KIB, _MEMWATCH_LIMIT_KIB)

    if ret != 0:
        raise InstallError(f"Building the new res image failed (exit code {ret}): {output.strip()}")


def build_image(device: Device, files: LocalFiles, backup_info: Backup, mtd: str) -> NewImage:
    """Build the new res image from the mounted /res plus the staged files and check it.

    Nothing of res is extracted: /tmp holds only the small staged files, the new image is written to /data.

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
    free_kib = parse_df_free_kib(device.shell(f"df {_DATA_MOUNT}"), _DATA_MOUNT)
    print(f"{_DATA_MOUNT}: {free_kib} KiB free before the build, {_IMAGE_SPACE_KIB} KiB needed for the new image.")

    if (free_kib is None) or (free_kib < _IMAGE_SPACE_KIB):
        raise InstallError(f"Not enough free space on {_DATA_MOUNT} for the new image: {free_kib} KiB free, {_IMAGE_SPACE_KIB} KiB needed.")

    options = _stage_files(device, files, backup_info)
    device.check(f"mkdir -p {_DATA_INSTALL_DIR}", "Creating the image folder")
    _run_mksquashfs(device, f"{DEVICE_MKSQUASHFS} /res {_NEW_IMAGE} {_MKSQUASHFS_OPTIONS} {' '.join(options)}")
    size = parse_ls_size(device.shell(f"ls -l {_NEW_IMAGE}").strip())

    if (size is None) or (size > RES_SIZE):
        raise InstallError(f"The new image has the size {size}, at most {RES_SIZE} bytes fit.")

    listing = device.check(f"{DEVICE_UNSQUASHFS} -lln {_NEW_IMAGE}", "Listing the new image")
    entries = parse_listing(listing)
    missing = [entry for entry in _REQUIRED_ENTRIES if entry not in entries]

    if missing:
        raise InstallError(f"The new image lacks {', '.join(missing)}.")

    problems = compare_listings(backup_info.entries, entries)

    if problems:
        raise InstallError("The new image is not fine: " + "; ".join(problems))

    identical = (size == backup_info.info.image_size) and (device.shell_rc(f"{DEVICE_SUPERVISOR} flash-verify {_NEW_IMAGE} {mtd}")[0] == 0)
    print(f"New image: {size} bytes, {'identical to' if identical else 'differs from'} the current res.")

    return NewImage(size=size, identical=identical, listing=listing)


def push_pixelix(device: Device, files: LocalFiles) -> None:
    """Push supervisor, program and data/ into /data/pixelix and reset the boot attempt counter.

    The web update state of the replaced program (previous and rolled back
    program, pending marker) is removed, so the supervisor neither rolls the
    pushed program back nor starts an older one instead.

    Args:
        device: The device.
        files: Local files.

    Returns:
        None.

    Raises:
        InstallError: A push failed.
    """
    free_kib = parse_df_free_kib(device.shell(f"df {_DATA_MOUNT}"), _DATA_MOUNT)
    bin_bytes = files.program.stat().st_size + files.supervisor.stat().st_size

    if free_kib is None:
        print(f"Warning: could not determine the free space of {_DATA_MOUNT}, continuing.", file=sys.stderr)
    elif not has_enough_space(free_kib, bin_bytes):
        raise InstallError(f"Not enough free space on {_DATA_MOUNT} for program and supervisor: {free_kib} KiB free.")

    device.check(f"mkdir -p {_BIN_DIR} {Path(_BOOT_ATTEMPTS).parent.as_posix()}", "Creating the work directory")
    device.check(f"rm -f {' '.join(_WEB_UPDATE_STATE)}", "Removing the web update state of the old program")
    device.push(files.supervisor, f"{_BIN_DIR}/supervisor")
    device.push(files.program, f"{_BIN_DIR}/program")
    device.check(f"chmod 755 {_BIN_DIR}/supervisor {_BIN_DIR}/program", "Making Pixelix executable")

    if sync_data(device.serial, files.data_dir) != 0:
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
    refuse_running_flash(device)
    rebooting = False
    flash = FlashState()

    try:
        stop_apps(device, BUILD_SERVICES)
        prepare_install_dir(device, files, True)
        mtd = mtd_device(device)
        backup_info = take_backup(device, mtd, mac, backup_dir)
        flash.hint = _restore_command(backup_info.path, not backup_info.pristine)
        image = build_image(device, files, backup_info, mtd)

        if dry_run:
            print("Dry run: nothing was flashed or pushed to /data/pixelix. Listing of the new image:")
            print(image.listing.strip())
        else:
            push_pixelix(device, files)

            if image.identical:
                print("res is up to date, nothing to flash.")
            else:
                flash.started = True
                ret, output = device.shell_rc(f"{DEVICE_SUPERVISOR} {FLASH_WRITE} {_NEW_IMAGE} {mtd}")

                if ret != 0:
                    raise InstallError(f"FLASHING res FAILED (exit code {ret}): {output.strip()}")

                flash.written = True
                print("res flashed and verified.")

            cleanup(device)
            rebooting = True
            print("Rebooting, Pixelix starts in about 30 s.")
            _reboot(device, flash.written)
    finally:
        if not rebooting:
            _finish(device, flash)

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


def _flash_backup(device: Device, backup_file: Path, sha256: str, flash: FlashState) -> None:
    """Write a backup to res and compare a read back on the PC.

    The 8 MiB backup is stored in /tmp only for this, with the apps stopped.

    Args:
        device: The device.
        backup_file: Verified backup file.
        sha256: SHA-256 of the backup.
        flash: Is marked as started just before the flash.

    Returns:
        None.

    Raises:
        InstallError: Not enough space in /tmp, the flash or the read back failed.
    """
    image = f"{INSTALL_DIR}/res.bin"
    free_kib = tmp_free_kib(device)
    available_kib = mem_available_kib(device)

    if free_kib < (RES_SIZE // 1024) + TMP_RESERVE_KIB:
        raise InstallError(f"Not enough free space in /tmp: {free_kib} KiB.")

    # The backup in the RAM disk must leave adbd about 8 MiB.
    if (available_kib is None) or (available_kib < _RESTORE_MEM_KIB):
        raise InstallError(f"Not enough memory for the restore: MemAvailable {available_kib} KiB, {_RESTORE_MEM_KIB} KiB needed.")

    device.push(backup_file, image)
    mtd = mtd_device(device)
    flash.started = True
    ret, output = device.shell_rc(f"{DEVICE_SUPERVISOR} {FLASH_WRITE} {image} {mtd}")

    if ret != 0:
        raise InstallError(f"FLASHING res FAILED (exit code {ret}): {output.strip()}")

    device.shell_rc(f"rm -f {image}")

    with tempfile.TemporaryDirectory() as temp_dir:
        check_file = Path(temp_dir) / "check.bin"

        if (not device.pull(mtd, check_file)) or (sha256_file(check_file) != sha256):
            raise InstallError("res differs from the backup after the restore.")

    flash.written = True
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
    sha256 = sha256_file(backup_file)

    if sha256 != meta.get("sha256"):
        raise InstallError(f"The SHA-256 of {backup_file} ({sha256}) differs from its side file.")

    if (backup_file.stat().st_size != RES_SIZE) or (squashfs_info(backup_file.read_bytes()) is None):
        raise InstallError(f"{backup_file} is no res backup.")

    # The pristine check needs no device; the MAC check reads the device only.
    error = check_restore(meta, str(meta.get("mac", "")), force)

    if error is None:
        error = check_restore(meta, check_device(device), force)

    if error is not None:
        raise InstallError(error)

    refuse_running_flash(device)
    rebooting = False
    flash = FlashState(hint=_restore_command(backup_file, force))

    try:
        stop_apps(device, RESTORE_SERVICES)
        prepare_install_dir(device, files, False)
        _flash_backup(device, backup_file, sha256, flash)

        if wipe_data:
            device.check(f"rm -rf {_WORK_DIR}", "Removing /data/pixelix")
            print(f"{_WORK_DIR} removed.")

        cleanup(device)
        rebooting = True
        print("Rebooting.")
        _reboot(device, flash.written)
    finally:
        if not rebooting:
            _finish(device, flash)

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
