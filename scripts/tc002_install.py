#!/usr/bin/env python3
"""Install Pixelix on an Ulanzi TC002 for development, update it or restore the stock state.

The procedure runs on the device: the supervisor executes it as a detached
job ("supervisor job <name> /tmp/pixelix-job"), which survives the end of the
adb shell and a lost USB connection. This script is only its client: it
pushes the supervisor (and the squashfs tools and the bootstrap library for
install and backup) into the job directory /tmp/pixelix-job, starts the job,
polls its status every second, prints the step changes and does the
hand-overs, which the job asks for:

    backup-pulled       Pull backup.bin and backup.json, store them in the
                        backup folder (an existing backup is never
                        overwritten) and acknowledge the SHA-256 computed on
                        the PC. The job never flashes without it.
    package-pushed      Push program, supervisor and data.tar into pkg/.
    backup-pushed       Push the chosen backup and its side file.

Commands:

    backup              Back up res to the PC only.
    install             Back up res, push Pixelix to /data/pixelix, rebuild and
                        flash res, reboot. --dry-run stops after the new image
                        was built and checked and prints the job log with its
                        listing: nothing is flashed or pushed to /data/pixelix.
    update              Push program, supervisor and data/ only, no flash.
    restore <backup>    Write a backup back to res and reboot. The device
                        checks the checksum, the MAC and the pristine state
                        (--force accepts a foreign or non-pristine backup).
                        A backup without its side file (.json) is restored
                        only with --force: the script writes a side file with
                        the MAC of the device, the SHA-256 of the backup and
                        pristine false, so the MAC and the original firmware
                        cannot be checked.
    status              Show the device state and the last job; follow a
                        running job and continue its hand-overs.

Exit codes: 0 done, 1 failed (also if another job runs), 130 interrupted.
Ctrl+C ends only the client, the job keeps running on the device; follow it
with the status command. Only USB adb is supported.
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
import os
import subprocess
import sys
import tempfile
import time
from dataclasses import dataclass, field
from pathlib import Path

from tc002_device import Device, InstallError, check_device
from tc002_fsarchive import build_archive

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

# Job directory on the device (RAM disk) and the supervisor in it, which runs every job.
JOB_DIR: str = "/tmp/pixelix-job"
_JOB_SUPERVISOR: str = f"{JOB_DIR}/supervisor"

# Folder of the package in the job directory, filled at package-pushed.
_PKG_DIR: str = f"{JOB_DIR}/pkg"

# Log of the job on the device.
_JOB_LOG: str = f"{JOB_DIR}/job.log"

# Exit codes of "supervisor job".
_JOB_STARTED: int = 0
_JOB_USAGE: int = 2
_JOB_BUSY: int = 3

# Exit codes of this script.
_EXIT_OK: int = 0
_EXIT_ERROR: int = 1
_EXIT_INTERRUPTED: int = 130

# Seconds between two status polls.
_POLL_INTERVAL_S: float = 1.0

# Status polls in a row, which may fail (adb lost, device busy), before the client gives up.
_LOST_POLLS: int = 30

# Hint, how to follow a job, which the client left.
_FOLLOW_HINT: str = "the job keeps running on the device, follow it with: python scripts/tc002_install.py status"

# Content of a backup-pulled acknowledge, which never matches: it aborts the job (nothing was flashed yet).
_NO_CHECKSUM: str = "none"

# Texts of the steps of a job.
_STEP_TEXTS: dict[str, str] = {
    "check-input": "Checking the inputs",
    "stop-services": "Stopping the services",
    "read-res": "Reading res",
    "check-backup": "Checking the backup",
    "remove-backup": "Removing the backup from the device",
    "build-image": "Building the new res image",
    "check-image": "Checking the new res image",
    "push-pixelix": "Installing Pixelix to /data/pixelix",
    "start-services": "Starting the services",
    "flash": "Flashing res (do not power off the device)",
    "check-memory": "Checking the memory",
    "check-restore": "Checking the backup",
    "wipe-data": "Removing /data/pixelix",
    "reboot": "Rebooting",
    "done": "",
}

# Texts of the hand-overs of a job.
_WAIT_TEXTS: dict[str, str] = {
    "backup-pulled": "Pulling the backup",
    "package-pushed": "Pushing the package",
    "backup-pushed": "Pushing the backup",
}

# Texts after a job is done.
_DONE_TEXTS: dict[str, str] = {
    "backup": "Backup done.",
    "install": "Pixelix installed, the device reboots. Pixelix starts in about 30 s.",
    "restore": "res restored, the device reboots.",
    "update": "Pixelix updated, it starts again if it is installed (otherwise the stock app starts).",
}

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
class JobInputs:
    """What a job needs from the PC: the local files, the backup folder and the backup to restore."""

    files: LocalFiles
    backup_dir: Path = _DEFAULT_BACKUP_DIR
    restore_backup: Path | None = None
    dry_run: bool = False
    force: bool = False
    stored_backup: Path | None = field(default=None, init=False)
    restore_meta: str | None = field(default=None, init=False)


class JobFollower:
    """Follows a job on the device: polls its status, prints the steps and does the hand-overs."""

    def __init__(self, device: Device, inputs: JobInputs, mac: str) -> None:
        """Create the follower.

        Args:
            self: The follower.
            device: The device.
            inputs: Inputs of the job.
            mac: MAC address of the device (name of a pulled backup if the status has none).

        Returns:
            None.
        """
        self._device = device
        self._inputs = inputs
        self._mac = mac
        self._handled: set[str] = set()
        self._shown = ("", "")
        self._previous_step = ""

    def follow(self) -> int:
        """Poll the status until the job ended.

        Args:
            self: The follower.

        Returns:
            int: Exit code: 0 done, 1 failed or the device does not answer any more.
        """
        result: int | None = None
        failures = 0
        last_step = ""

        while result is None:
            info = read_job_status(self._device)

            if info is None:
                failures += 1

                if last_step == "reboot":
                    print("The device reboots.")
                    result = _EXIT_OK
                elif failures >= _LOST_POLLS:
                    print(f"The device does not answer any more: {_FOLLOW_HINT}", file=sys.stderr)
                    result = _EXIT_ERROR
            else:
                failures = 0
                last_step = info.get("step", "")
                result = self.process(info)

            if result is None:
                time.sleep(_POLL_INTERVAL_S)

        return result

    def process(self, info: dict[str, str]) -> int | None:
        """Handle one status of the job.

        Args:
            self: The follower.
            info: Parsed status.

        Returns:
            int | None: Exit code if the job ended, else None.
        """
        result: int | None = None
        state = info.get("state", "")
        step = info.get("step", "")
        wait = info.get("wait", "")

        if (step, wait) != self._shown:
            self._previous_step = self._shown[0]
            self._shown = (step, wait)
            text = _WAIT_TEXTS.get(wait, wait) if step == "wait-client" else _STEP_TEXTS.get(step, step)

            if text:
                print(text)

        if state == "done":
            result = self._done(info)
        elif state == "failed":
            result = self._failed(info)
        elif (step == "wait-client") and (wait != "") and (wait not in self._handled):
            self._handled.add(wait)
            self._hand_over(wait, info)

        return result

    def _done(self, info: dict[str, str]) -> int:
        """Report a job, which is done.

        Args:
            self: The follower.
            info: Parsed status.

        Returns:
            int: Exit code 0.
        """
        job = info.get("job", "")
        # A dry run ends with starting the services again, an install with the reboot.
        is_dry_run = self._inputs.dry_run or (self._previous_step == "start-services")

        if (job == "install") and is_dry_run:
            print("Dry run: nothing was flashed or pushed to /data/pixelix. Job log with the listing of the new image:")
            print(self._device.shell(f"cat {_JOB_LOG}").rstrip())
        else:
            print(_DONE_TEXTS.get(job, "Done."))

        if info.get("message", ""):
            print(info["message"])

        return _EXIT_OK

    def _failed(self, info: dict[str, str]) -> int:
        """Report a job, which failed, and what to do if res was touched.

        Args:
            self: The follower.
            info: Parsed status.

        Returns:
            int: Exit code 1.
        """
        print(f"Failed ({info.get('error', '')}): {info.get('message', '')}", file=sys.stderr)
        print(f"Details: adb shell cat {_JOB_LOG}", file=sys.stderr)
        flash = info.get("flash", "none")

        if flash == "started":
            print(
                "res MAY BE HALF WRITTEN. Do not reboot the device and do not run install again.\n"
                f"Restore the backup now with: {self._restore_command(info)}",
                file=sys.stderr,
            )
        elif flash == "written":
            print("res was written and verified. Reboot the device by power-cycling it.", file=sys.stderr)

        return _EXIT_ERROR

    def _restore_command(self, info: dict[str, str]) -> str:
        """Create the command line, which restores the backup of this job.

        Args:
            self: The follower.
            info: Parsed status.

        Returns:
            str: Command line.
        """
        is_restore = info.get("job") == "restore"
        backup_file = self._inputs.restore_backup if is_restore else self._inputs.stored_backup
        force = (is_restore and self._inputs.force) or (info.get("pristine") != "1")
        target = f'"{backup_file}"' if backup_file is not None else "<backup>"

        return f"python scripts/tc002_install.py restore {target}" + (" --force" if force else "")

    def _hand_over(self, token: str, info: dict[str, str]) -> None:
        """Do the transfer, which the job waits for, and acknowledge it.

        The acknowledge is written also if the transfer failed: the job then
        fails at once on its own check (checksum or missing input), before
        res is touched, instead of waiting for the timeout.

        Args:
            self: The follower.
            token: Token of the hand-over.
            info: Parsed status.

        Returns:
            None.
        """
        ack = f"{JOB_DIR}/ack-{token}"

        if self._device.shell_rc(f"[ -f {ack} ]")[0] == 0:
            print(f"The {token} acknowledge is already on the device.")
        else:
            content = "1"

            try:
                if token == "backup-pulled":
                    content = self._pull_backup(info)
                elif token == "package-pushed":
                    self._push_package()
                elif token == "backup-pushed":
                    self._push_backup()
                else:
                    raise InstallError(f"Unknown hand-over {token}.")
            except (InstallError, OSError, ValueError) as exc:
                print(f"Failed: {exc}", file=sys.stderr)
                content = _NO_CHECKSUM if token == "backup-pulled" else content

            ret, output = self._device.shell_rc(f"echo {content} > {ack}.tmp && mv -f {ack}.tmp {ack}")

            if ret != 0:
                # The job keeps waiting; the hand-over is repeated at the next poll.
                print(f"Writing the {token} acknowledge failed (exit code {ret}): {output.strip()}", file=sys.stderr)
                self._handled.discard(token)

    def _pull_backup(self, info: dict[str, str]) -> str:
        """Pull the backup and its side file, store them in the backup folder and get the SHA-256 for the acknowledge.

        Args:
            self: The follower.
            info: Parsed status with the checksum of the job.

        Returns:
            str: SHA-256 of the pulled backup, computed on the PC.

        Raises:
            InstallError: The pull failed.
        """
        backup_dir = self._inputs.backup_dir
        backup_dir.mkdir(parents=True, exist_ok=True)
        part = backup_dir / f".pull-{os.getpid()}.part"
        part_meta = part.with_suffix(".json")

        try:
            if not (self._device.pull(f"{JOB_DIR}/backup.bin", part) and self._device.pull(f"{JOB_DIR}/backup.json", part_meta)):
                raise InstallError("Pulling the backup failed.")

            sha256 = sha256_file(part)

            if sha256 != info.get("sha256", "").lower():
                print(f"The pulled backup has the SHA-256 {sha256}, the device has {info.get('sha256')}; it is not kept.", file=sys.stderr)
            else:
                self._store_backup(part, sha256, info)
        finally:
            part.unlink(missing_ok=True)
            part_meta.unlink(missing_ok=True)

        return sha256

    def _store_backup(self, part: Path, sha256: str, info: dict[str, str]) -> None:
        """Keep a pulled and checked backup with its side file; an existing backup is never overwritten.

        Args:
            self: The follower.
            part: Pulled backup, its side file has the suffix .json.
            sha256: SHA-256 of the backup.
            info: Parsed status.

        Returns:
            None.
        """
        mac = info.get("mac", "") or self._mac
        path = find_backup(self._inputs.backup_dir, sha256, mac)

        if path is not None:
            print(f"res is already backed up in {path}.")
        else:
            path = unique_backup_path(self._inputs.backup_dir, backup_name(mac, time.strftime("%Y%m%d")))
            os.replace(part.with_suffix(".json"), path.with_suffix(".json"))
            os.replace(part, path)
            print(f"Backup written to {path} (SHA-256 {sha256}, {'pristine' if info.get('pristine') == '1' else 'Pixelix installed'}).")

        self._inputs.stored_backup = path

    def _push_package(self) -> None:
        """Push program, supervisor and the filesystem archive of the data folder into the package folder.

        Args:
            self: The follower.

        Returns:
            None.

        Raises:
            InstallError: A file is missing or a push failed.
        """
        files = self._inputs.files

        with tempfile.TemporaryDirectory() as temp_dir:
            data_tar = Path(temp_dir) / "data.tar"
            build_archive(files.data_dir, data_tar)
            push_files(self._device, [(files.program, f"{_PKG_DIR}/program"), (files.supervisor, f"{_PKG_DIR}/supervisor")], True)
            push_files(self._device, [(data_tar, f"{_PKG_DIR}/data.tar")], False)

    def _push_backup(self) -> None:
        """Push the backup to restore and its side file into the job directory.

        Args:
            self: The follower.

        Returns:
            None.

        Raises:
            InstallError: No backup was chosen or a push failed.
        """
        backup_file = self._inputs.restore_backup

        if backup_file is None:
            raise InstallError("The restore job waits for its backup, which only the restore command pushes.")

        with tempfile.TemporaryDirectory() as temp_dir:
            meta_file = backup_file.with_suffix(".json")

            # A backup without side file gets the one, which run_job() created.
            if self._inputs.restore_meta is not None:
                meta_file = Path(temp_dir) / "backup.json"
                meta_file.write_bytes(self._inputs.restore_meta.encode("utf-8"))

            push_files(self._device, [(backup_file, f"{JOB_DIR}/backup.bin"), (meta_file, f"{JOB_DIR}/backup.json")], False)


###############################################################################
# Functions
###############################################################################


def parse_job_status(text: str) -> dict[str, str]:
    """Parse the key=value lines of a job status (the format of JobStatus::parse on the device).

    Args:
        text: Output of "supervisor job-status".

    Returns:
        dict[str, str]: Values by key; lines without a key are ignored.
    """
    info: dict[str, str] = {}

    for line in text.splitlines():
        key, separator, value = line.rstrip("\r").partition("=")

        if separator and key:
            info[key] = value

    return info


def read_job_status(device: Device) -> dict[str, str] | None:
    """Read the status of the last job on the device.

    Args:
        device: The device.

    Returns:
        dict[str, str] | None: Parsed status, None if there is none or the device did not answer.
    """
    info: dict[str, str] | None = None

    try:
        ret, output = device.shell_rc(f"{_JOB_SUPERVISOR} job-status {JOB_DIR}")
    except (OSError, subprocess.SubprocessError):
        ret, output = _EXIT_ERROR, ""

    if ret == 0:
        info = parse_job_status(output)

        if "state" not in info:
            info = None

    return info


def sha256_file(path: Path) -> str:
    """Compute the SHA-256 of a file.

    Args:
        path: File.

    Returns:
        str: Hex digest (lower case).
    """
    digest = hashlib.sha256()

    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)

    return digest.hexdigest()


def backup_meta_text(mac: str, sha256: str, pristine: bool) -> str:
    """Create the side file of a backup in the format of the job (BackupMeta::serialize() of Tc002Core).

    Args:
        mac: MAC address of the device.
        sha256: SHA-256 of the backup image (hex).
        pristine: Is the backup the original Ulanzi firmware?

    Returns:
        str: JSON text with the keys mac, sha256 and pristine.
    """
    return json.dumps({"mac": mac.lower(), "sha256": sha256, "pristine": pristine}, indent=4) + "\n"


def check_restore_backup(backup: Path, force: bool) -> bool:
    """Check the backup to restore and its side file, before the job starts.

    Args:
        backup: Backup image (.bin); its side file has the suffix .json.
        force: Did the owner accept a backup, which cannot be checked (--force)?

    Returns:
        bool: True if the side file is missing and a replacement must be created (only with force).

    Raises:
        InstallError: The backup cannot be read, or its side file is missing without force.
    """
    meta_file = backup.with_suffix(".json")

    if not backup.is_file():
        raise InstallError(f"Cannot read {backup} (the backup and its side file are needed).")

    if (not meta_file.is_file()) and (not force):
        raise InstallError(
            f"The side file {meta_file} is missing. It holds the MAC and the SHA-256 of the backup; without it the backup cannot be "
            "checked for the MAC and the original firmware. Restore it anyway with --force."
        )

    return not meta_file.is_file()


def backup_name(mac: str, date: str) -> str:
    """Create the file name of a backup.

    Args:
        mac: MAC address of wlan0.
        date: Date as YYYYMMDD.

    Returns:
        str: File name.
    """
    return f"tc002-res-{mac.replace(':', '').lower()}-{date}.bin"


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


def find_backup(backup_dir: Path, sha256: str, mac: str) -> Path | None:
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


def push_files(device: Device, files: list[tuple[Path, str]], executable: bool) -> None:
    """Push files to temporary names and rename them, so a file is either complete or missing on the device.

    The rename also leaves a program, which a running job executes, untouched.

    Args:
        device: The device.
        files: Local file and path on the device.
        executable: Make the files executable.

    Returns:
        None.

    Raises:
        InstallError: A push or the rename failed.
    """
    for local, remote in files:
        if not local.is_file():
            raise InstallError(f"Missing: {local}")

        device.push(local, f"{remote}.tmp")

    renames = [f"mv -f {remote}.tmp {remote}" for _, remote in files]

    if executable:
        renames.insert(0, f"chmod 755 {' '.join(f'{remote}.tmp' for _, remote in files)}")

    device.check(" && ".join(renames), "Renaming the pushed files")


def push_supervisor(device: Device, supervisor: Path) -> None:
    """Create the job directory and push the supervisor, which runs the jobs and reads their status.

    Replacing the supervisor by rename leaves a running job untouched.

    Args:
        device: The device.
        supervisor: Local supervisor.

    Returns:
        None.
    """
    device.check(f"mkdir -p {_PKG_DIR}", "Creating the job directory")
    push_files(device, [(supervisor, _JOB_SUPERVISOR)], True)


def push_job_inputs(device: Device, tools: list[Path], extra: list[Path]) -> None:
    """Push the tools and further inputs of a job into the job directory.

    Only done if no job runs: a running job executes the tools and reads the bootstrap library.

    Args:
        device: The device.
        tools: Programs, e.g. the squashfs tools.
        extra: Further files, e.g. the bootstrap library.

    Returns:
        None.
    """
    if tools:
        push_files(device, [(path, f"{JOB_DIR}/{path.name}") for path in tools], True)

    if extra:
        push_files(device, [(path, f"{JOB_DIR}/{path.name}") for path in extra], False)


def _job_tools(files: LocalFiles, name: str) -> tuple[list[Path], list[Path]]:
    """Get the inputs, which a job needs in the job directory before it starts.

    Args:
        files: Local files.
        name: Name of the job.

    Returns:
        tuple[list[Path], list[Path]]: Programs (without the supervisor) and further files.
    """
    tools: list[Path] = []
    extra: list[Path] = []

    if name in ("backup", "install"):
        tools.append(files.unsquashfs)

    if name == "install":
        tools.append(files.mksquashfs)
        extra.append(files.boot_lib)

    return tools, extra


def run_job(device: Device, name: str, options: list[str], inputs: JobInputs) -> int:
    """Push the inputs of a job, start it on the device and follow it to its end.

    Args:
        device: The device.
        name: Name of the job: backup, install, restore or update.
        options: Options of the job (--dry-run, --force, --wipe-data).
        inputs: Inputs of the job.

    Returns:
        int: Exit code: 0 done, 1 failed or another job runs, 130 interrupted (the job keeps running).

    Raises:
        InstallError: The device does not fit or an input could not be pushed; no job was started.
    """
    is_meta_missing = (inputs.restore_backup is not None) and check_restore_backup(inputs.restore_backup, inputs.force)
    mac = check_device(device)

    if is_meta_missing and (inputs.restore_backup is not None):
        # Only reached with --force: the device checks the checksum, size and image, but not MAC and pristine state.
        inputs.restore_meta = backup_meta_text(mac, sha256_file(inputs.restore_backup), False)
        print(f"No side file for {inputs.restore_backup}: restoring it with the MAC of this device, without the original firmware check.")

    push_supervisor(device, inputs.files.supervisor)
    running = read_job_status(device)

    if (running is not None) and (running.get("state") == "running"):
        # The inputs of the running job stay untouched; the job lock below stays the final authority.
        ret = _JOB_BUSY
        output = ""
    else:
        tools, extra = _job_tools(inputs.files, name)
        push_job_inputs(device, tools, extra)
        ret, output = device.shell_rc(" ".join([_JOB_SUPERVISOR, "job", name, JOB_DIR] + options))

    if ret == _JOB_STARTED:
        try:
            ret = JobFollower(device, inputs, mac).follow()
        except KeyboardInterrupt:
            print(f"Interrupted: {_FOLLOW_HINT}", file=sys.stderr)
            ret = _EXIT_INTERRUPTED
    elif ret == _JOB_BUSY:
        print(f"Another job runs on the device, {name} is not started; {_FOLLOW_HINT}", file=sys.stderr)
        ret = _EXIT_ERROR
    else:
        what = "rejected its arguments" if ret == _JOB_USAGE else f"failed (exit code {ret})"
        print(f"Starting the {name} job {what}: {output.strip()}", file=sys.stderr)
        ret = _EXIT_ERROR

    return ret


def status(device: Device, files: LocalFiles, backup_dir: Path) -> int:
    """Show the device state and the last job; follow a running job and continue its hand-overs.

    Args:
        device: The device.
        files: Local files (needed if a running job waits for the package).
        backup_dir: Folder of the backups (needed if a running job waits for its backup to be pulled).

    Returns:
        int: Exit code: 0, or the result of a running job.
    """
    mac = check_device(device)
    ret = _EXIT_OK
    push_supervisor(device, files.supervisor)
    print(device.check(f"{_JOB_SUPERVISOR} status", "Reading the device state").rstrip())
    job = read_job_status(device)

    if job is None:
        print("No job status on the device.")
    else:
        print("Last job:")
        print("\n".join(f"    {key}={value}" for key, value in job.items()))

        if job.get("state") == "running":
            print("The job runs, following it.")

            try:
                ret = JobFollower(device, JobInputs(files, backup_dir), mac).follow()
            except KeyboardInterrupt:
                print(f"Interrupted: {_FOLLOW_HINT}", file=sys.stderr)
                ret = _EXIT_INTERRUPTED

    return ret


def missing_files(files: LocalFiles, command: str) -> list[Path]:
    """Find the local files, which a command needs, but which do not exist.

    Args:
        files: Local files.
        command: Name of the command.

    Returns:
        list[Path]: Missing files.
    """
    needed: list[Path] = [files.supervisor]

    if command in ("install", "backup"):
        needed.append(files.unsquashfs)

    if command == "install":
        needed += [files.mksquashfs, files.boot_lib]

    if command in ("install", "update"):
        needed.append(files.program)

    missing = [path for path in needed if not path.is_file()]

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

    backup_help = f"backup folder (default: {_DEFAULT_BACKUP_DIR})"
    sub = commands.add_parser("install", help="install Pixelix")
    sub.add_argument("--backup-dir", type=Path, default=_DEFAULT_BACKUP_DIR, help=backup_help)
    sub.add_argument("--dry-run", action="store_true", help="stop after the new image was built and checked")
    sub = commands.add_parser("backup", help="back up res only")
    sub.add_argument("--backup-dir", type=Path, default=_DEFAULT_BACKUP_DIR, help=backup_help)
    commands.add_parser("update", help="push program, supervisor and data/ only")
    sub = commands.add_parser("restore", help="write a backup back to res")
    sub.add_argument("backup", type=Path, help="backup file (tc002-res-<mac>-<date>.bin)")
    sub.add_argument("--force", action="store_true", help="accept a foreign or non-pristine backup, or one without its side file")
    sub.add_argument("--wipe-data", action="store_true", help="also remove /data/pixelix")
    sub = commands.add_parser("status", help="show the installation state, follow a running job")
    sub.add_argument("--backup-dir", type=Path, default=_DEFAULT_BACKUP_DIR, help=f"{backup_help}, used if a followed job pulls its backup")

    return parser


def _job_request(args: argparse.Namespace, files: LocalFiles) -> tuple[list[str], JobInputs]:
    """Get the options and inputs of the job of a command.

    Args:
        args: Parsed command line.
        files: Local files.

    Returns:
        tuple[list[str], JobInputs]: Options of the job and its inputs.
    """
    options: list[str] = []
    inputs = JobInputs(files, getattr(args, "backup_dir", _DEFAULT_BACKUP_DIR))

    if (args.command == "install") and args.dry_run:
        options.append("--dry-run")
        inputs.dry_run = True

    if args.command == "restore":
        inputs.restore_backup = args.backup
        inputs.force = args.force
        options += (["--force"] if args.force else []) + (["--wipe-data"] if args.wipe_data else [])

    return options, inputs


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
    ret = _EXIT_ERROR

    if missing:
        print("Missing: " + ", ".join(str(path) for path in missing), file=sys.stderr)
        print("Build with: platformio run --environment ulanzi-tc002-LED-52x16 (and python scripts/build_tc002_tools.py)", file=sys.stderr)
    else:
        device = Device(args.serial)

        try:
            device.start_server()

            if args.command == "status":
                ret = status(device, files, args.backup_dir)
            else:
                options, inputs = _job_request(args, files)
                ret = run_job(device, args.command, options, inputs)
        except KeyboardInterrupt:
            print(f"Aborted: if the job was started already, {_FOLLOW_HINT}", file=sys.stderr)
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
