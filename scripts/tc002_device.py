"""adb access to the Ulanzi TC002 for the install script.

The adbd of the TC002 forwards neither the exit code of a shell command nor
supports exec-out, therefore the exit code is printed after the command and
binary data is transferred with pull and push only.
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

import re
import subprocess
import sys
import threading
import time
from dataclasses import dataclass
from pathlib import Path
from typing import Callable

from tc002_res import res_is_squashfs
from tc002_run import _adb, parse_df_free_kib, parse_program_pids

###############################################################################
# Variables
###############################################################################

# Model of the TC002 (ro.product.model).
_MODEL: str = "Zkswe_SSD21X_SPINOR"

# MTD character device of res, its fallback node and the numbers of the node.
_MTD_CHAR: str = "/dev/mtd/mtd3"
_MTD_NODE: str = "/dev/mtd3"
_MTD_NODE_NUMBERS: str = "c 90 6"

# Temporary folder of the install on the device (RAM disk) and the tools in it.
INSTALL_DIR: str = "/tmp/pixelix/install"
DEVICE_SUPERVISOR: str = f"{INSTALL_DIR}/supervisor"
DEVICE_MKSQUASHFS: str = f"{INSTALL_DIR}/mksquashfs"
DEVICE_UNSQUASHFS: str = f"{INSTALL_DIR}/unsquashfs"

# Block device of res (mounted at /res).
MTD_BLOCK: str = "/dev/block/mtdblock3"

# Free space in KiB, which must remain in /tmp besides an image.
TMP_RESERVE_KIB: int = 1024

# Mount point of res.
_RES_MOUNT: str = "/res"

# Number of polls (1 s apart) until the zkswe service is stopped.
_STOP_POLLS: int = 10

# Services, which are always stopped: the stock app (or an installed Pixelix) and the Bluetooth attach.
_APP_SERVICES: tuple[str, ...] = ("zkswe", "hciattach")

# Services, which are stopped in addition to free RAM: for the image build and for a restore.
BUILD_SERVICES: tuple[str, ...] = ("zkdisp", "zkdaemon", "logd")
RESTORE_SERVICES: tuple[str, ...] = ("zkdisp",)

# Commands, which start the stopped services again (the stock app last, it uses the others).
_START_COMMANDS: tuple[str, ...] = tuple(
    f"setprop ctl.start {name}" for name in ("logd", "zkdaemon", "zkdisp", "hciattach", "zkswe")
)

# Attempts and their distance in seconds of a recovery step.
_RECOVER_ATTEMPTS: int = 3
_RECOVER_DELAY_S: float = 2.0

# Distance in seconds of the memory samples while a command runs.
_WATCH_INTERVAL_S: float = 2.0

# Marker of the exit code in the output of a shell command.
_RC_MARKER: str = "__RC__"
_RC_PATTERN: re.Pattern[str] = re.compile(r"__RC__(\d+)\s*$")

# Command line argument of the supervisor, which writes res.
FLASH_WRITE: str = "flash-write"

# A flash-write, whose adb command ended early, may still run on the device: it is polled this often, every
# _FLASH_POLL_S seconds (120 s in total; writing res takes less than a minute).
_FLASH_POLLS: int = 60
_FLASH_POLL_S: float = 2.0

# A MAC address.
_MAC_PATTERN: re.Pattern[str] = re.compile(r"^[0-9a-f]{2}(:[0-9a-f]{2}){5}$")

# Runs an adb command line and returns the exit code and the output.
Runner = Callable[[list[str]], tuple[int, str]]

###############################################################################
# Classes
###############################################################################


class InstallError(Exception):
    """A step of the install, the backup or the restore failed."""


class Device:
    """adb access to the TC002."""

    def __init__(self, serial: str | None, runner: Runner | None = None) -> None:
        """Create the access.

        Args:
            self: The device.
            serial: adb serial or None for the only device.
            runner: Runs an adb command line, None for subprocess.

        Returns:
            None.
        """
        self.serial = serial
        self._runner: Runner = runner if runner is not None else _run_subprocess

    def adb(self, *args: str) -> tuple[int, str]:
        """Run adb.

        Args:
            self: The device.
            args: Arguments of adb.

        Returns:
            tuple[int, str]: Exit code and output.
        """
        return self._runner(_adb(self.serial, *args))

    def shell(self, command: str) -> str:
        """Run a shell command, its exit code is not known.

        Args:
            self: The device.
            command: Shell command.

        Returns:
            str: Output without carriage returns (the pty of adbd adds them).
        """
        return self.adb("shell", command)[1].replace("\r", "")

    def shell_rc(self, command: str) -> tuple[int, str]:
        """Run a shell command and get its exit code.

        The adbd of the TC002 does not forward the exit code, therefore it is
        printed after the command and removed from the output.

        Args:
            self: The device.
            command: Shell command.

        Returns:
            tuple[int, str]: Exit code (255 if it is missing) and output.
        """
        output = self.shell(f"{command}; echo {_RC_MARKER}$?")
        match = _RC_PATTERN.search(output)
        ret = 255

        if match is not None:
            ret = int(match.group(1))
            output = output[: match.start()]

        return ret, output

    def check(self, command: str, what: str) -> str:
        """Run a shell command, which must succeed.

        Args:
            self: The device.
            command: Shell command.
            what: Description of the step for the error message.

        Returns:
            str: Output.

        Raises:
            InstallError: The command failed.
        """
        ret, output = self.shell_rc(command)

        if ret != 0:
            raise InstallError(f"{what} failed (exit code {ret}): {output.strip()}")

        return output

    def push(self, local: Path, remote: str) -> None:
        """Copy a file to the device.

        Args:
            self: The device.
            local: Local file.
            remote: Path on the device.

        Returns:
            None.

        Raises:
            InstallError: The push failed.
        """
        ret, output = self.adb("push", str(local), remote)

        if ret != 0:
            raise InstallError(f"Push of {local} to {remote} failed: {output.strip()}")

    def pull(self, remote: str, local: Path) -> bool:
        """Copy a file (or a device) from the device.

        Args:
            self: The device.
            remote: Path on the device.
            local: Local file.

        Returns:
            bool: True if the file was copied.
        """
        ret, _ = self.adb("pull", remote, str(local))

        return (ret == 0) and local.is_file()


@dataclass
class MemoryStats:
    """Result of a memory watch: MemAvailable before, during (lowest) and after the command."""

    before_kib: int | None = None
    min_available_kib: int | None = None
    after_kib: int | None = None
    error: str | None = None
    min_tmp_free_kib: int | None = None
    killed: bool = False


class MemoryWatch:
    """Samples MemAvailable and the free space of /tmp over a second adb shell while a command runs.

    If MemAvailable drops below the limit, the watched process is killed, so
    the device keeps enough memory for adbd. Use it as context manager around
    the command.
    """

    def __init__(self, device: Device, process: str, limit_kib: int) -> None:
        """Create the watch.

        Args:
            self: The watch.
            device: The device.
            process: Path of the watched executable on the device, as shown by ps.
            limit_kib: Lowest allowed MemAvailable in KiB.

        Returns:
            None.
        """
        self._device = device
        self._process = process
        self._limit_kib = limit_kib
        self._stop = threading.Event()
        self._thread = threading.Thread(target=self._run, daemon=True)
        self.stats = MemoryStats()

    def __enter__(self) -> MemoryWatch:
        """Take a first sample and start sampling.

        Args:
            self: The watch.

        Returns:
            MemoryWatch: The watch.

        Raises:
            InstallError: MemAvailable is below the limit already, the command is not started.
        """
        self.stats.before_kib = self.sample(False)

        if (self.stats.before_kib is None) or (self.stats.before_kib < self._limit_kib):
            raise InstallError(f"MemAvailable is {self.stats.before_kib} KiB (limit {self._limit_kib} KiB), the command is not started.")

        self._thread.start()
        return self

    def __exit__(self, *exc_info: object) -> None:
        """Stop sampling and take a last sample.

        Args:
            self: The watch.
            exc_info: Exception information, ignored.

        Returns:
            None.
        """
        self._stop.set()
        self._thread.join()
        self.stats.after_kib = self.sample(False)

    def sample(self, running: bool) -> int | None:
        """Take one sample; while the command runs, kill it if the memory is too low.

        Args:
            self: The watch.
            running: True while the command runs.

        Returns:
            int | None: MemAvailable in KiB or None if it could not be read.
        """
        output = self._device.shell("cat /proc/meminfo; df /tmp")
        available = parse_meminfo_kib(output, "MemAvailable")
        tmp_free = parse_df_free_kib(output, "/tmp")

        stats = self.stats

        if (tmp_free is not None) and ((stats.min_tmp_free_kib is None) or (tmp_free < stats.min_tmp_free_kib)):
            stats.min_tmp_free_kib = tmp_free

        if running and (available is not None):
            if (stats.min_available_kib is None) or (available < stats.min_available_kib):
                stats.min_available_kib = available

            if available < self._limit_kib:
                self._kill()
        elif running:
            stats.error = f"MemAvailable could not be read: {output.strip()[:120]!r}"
            self._kill()

        return available

    def _kill(self) -> None:
        """Kill the watched process (once).

        Args:
            self: The watch.

        Returns:
            None.
        """
        if not self.stats.killed:
            self.stats.killed = True
            pids = [line.split()[0] for line in self._device.shell("ps").splitlines() if self._process in line]
            pids = [pid for pid in pids if pid.isdigit()]

            if pids:
                self._device.shell(f"kill -9 {' '.join(pids)}")

    def _run(self) -> None:
        """Sample until the watch is stopped.

        Args:
            self: The watch.

        Returns:
            None.
        """
        try:
            while (not self._stop.wait(_WATCH_INTERVAL_S)) and (not self.stats.killed):
                self.sample(True)
        except (OSError, subprocess.SubprocessError, ValueError) as exc:
            # A watch, which can not sample, aborts the command instead of letting it run unwatched.
            self.stats.error = f"Sampling failed: {exc}"

            try:
                self._kill()
            except (OSError, subprocess.SubprocessError, ValueError):
                pass

###############################################################################
# Functions
###############################################################################


def _run_subprocess(cmd: list[str]) -> tuple[int, str]:
    """Run a command line.

    Args:
        cmd: Command line.

    Returns:
        tuple[int, str]: Exit code and output (stdout followed by stderr).
    """
    # Bytes instead of text mode: the universal newlines of text mode would turn the "\r\r\n" of the adbd pty into two lines.
    result = subprocess.run(cmd, check=False, capture_output=True)

    return result.returncode, (result.stdout + result.stderr).decode("utf-8", errors="replace")


def tmp_free_kib(device: Device) -> int:
    """Get the free space of /tmp on the device.

    Args:
        device: The device.

    Returns:
        int: Free space in KiB.

    Raises:
        InstallError: The output of df is not understood.
    """
    free_kib = parse_df_free_kib(device.shell("df /tmp"), "/tmp")

    if free_kib is None:
        raise InstallError("Could not determine the free space of /tmp.")

    return free_kib


def check_device(device: Device) -> str:
    """Check that the device is a TC002 with a squashfs res and get its MAC.

    Args:
        device: The device.

    Returns:
        str: MAC address of wlan0 (lower case).

    Raises:
        InstallError: The device does not fit.
    """
    model = device.shell("getprop ro.product.model").strip()

    if model != _MODEL:
        raise InstallError(f"The device is no Ulanzi TC002 (model '{model}' instead of '{_MODEL}'), is it connected over USB?")

    if not res_is_squashfs(device.shell("cat /proc/mounts")):
        raise InstallError(f"{_RES_MOUNT} is not mounted as squashfs.")

    mac = device.shell("cat /sys/class/net/wlan0/address").strip().lower()

    if _MAC_PATTERN.match(mac) is None:
        raise InstallError(f"Could not read the MAC address of wlan0: '{mac}'.")

    return mac


def stop_apps(device: Device, extra_services: tuple[str, ...] = ()) -> None:
    """Stop the zkswe service (stock app or installed Pixelix), hciattach, further services and Pixelix instances of the run script.

    wpa_supplicant keeps running, so Wi-Fi adb stays available as a second channel.

    Args:
        device: The device.
        extra_services: Further init services to stop, which frees RAM (see BUILD_SERVICES, RESTORE_SERVICES).

    Returns:
        None.

    Raises:
        InstallError: A service did not stop.
    """
    services = _APP_SERVICES + extra_services

    for name in services:
        device.shell(f"setprop ctl.stop {name}")

    for name in services:
        polls = 0

        # An empty state means, that the device has no such service.
        while device.shell(f"getprop init.svc.{name}").strip() not in ("stopped", ""):
            polls += 1

            if polls >= _STOP_POLLS:
                raise InstallError(f"The {name} service did not stop.")

            time.sleep(1)

    pids = parse_program_pids(device.shell("ps"))

    if pids:
        device.shell(f"kill -9 {' '.join(str(pid) for pid in pids)}")


def start_apps(device: Device) -> None:
    """Start logd, zkdaemon, zkdisp, hciattach and the zkswe service (stock app or installed Pixelix) again.

    Args:
        device: The device.

    Returns:
        None.
    """
    for command in _START_COMMANDS:
        device.shell(command)


def mtd_device(device: Device) -> str:
    """Get the MTD character device of res, create the node if it is missing.

    Args:
        device: The device.

    Returns:
        str: Path of the character device.
    """
    path = _MTD_CHAR

    if device.shell_rc(f"[ -c {_MTD_CHAR} ]")[0] != 0:
        path = _MTD_NODE

        if device.shell_rc(f"[ -c {_MTD_NODE} ]")[0] != 0:
            device.check(f"mknod {_MTD_NODE} {_MTD_NODE_NUMBERS}", "Creating the MTD node")

    return path


def parse_meminfo_kib(text: str, key: str) -> int | None:
    """Get a value of /proc/meminfo.

    Args:
        text: Content of /proc/meminfo.
        key: Name of the value without colon, e.g. MemAvailable.

    Returns:
        int | None: Value in KiB or None if it is missing.
    """
    value: int | None = None

    for line in text.splitlines():
        tokens = line.split()

        if (len(tokens) >= 2) and (tokens[0] == f"{key}:") and tokens[1].isdigit():
            value = int(tokens[1])
            break

    return value


def flash_writer_pids(ps_output: str) -> list[int] | None:
    """Find the supervisor processes, which write res, in the output of the busybox ps of the device.

    The device has no grep, so the process list is parsed on the PC. The ps
    of the TC002 prints no header line (columns PID, UID, VSZ, STAT, COMMAND)
    and cuts the command line at about 50 characters. The supervisor path
    ("/tmp/pixelix/install/supervisor", 31 characters) and "flash-write"
    always survive the cut, the arguments after it may not. To stay safe with
    a narrower width, a cut last token, which is a prefix of "flash-write",
    counts too (a cut "flash-read" can look the same; waiting for it is
    harmless). A supervisor without arguments (the running Pixelix
    supervisor) never counts. The shell, which runs the command
    ("sh -c .../supervisor flash-write ..."), is not counted.

    Args:
        ps_output: Output of ps.

    Returns:
        list[int] | None: PIDs of the flash-write processes, None if the output is no process list (e.g. adb failed).
    """
    rows = [line.split() for line in ps_output.replace("\r", "").splitlines()]
    rows = [tokens for tokens in rows if tokens]
    pids: list[int] | None = None

    # A process list has at least one process row (PID 1 always exists) or, with another ps, a header.
    if any(tokens[0].isdigit() or (tokens[0] == "PID") for tokens in rows):
        pids = [int(tokens[0]) for tokens in rows if tokens[0].isdigit() and _is_flash_writer(tokens)]

    return pids


def _is_flash_writer(tokens: list[str]) -> bool:
    """Decide if a row of ps is a supervisor, which writes res.

    Args:
        tokens: Columns of the row, the command line split into its arguments.

    Returns:
        bool: True if a supervisor path, which is not run by "sh -c", is followed by "flash-write" or by a cut of it
            as last token.
    """
    found = False

    for idx in range(1, len(tokens) - 1):
        argument = tokens[idx + 1]
        is_last = (idx + 2) == len(tokens)
        is_flash_write = (argument == FLASH_WRITE) or (is_last and FLASH_WRITE.startswith(argument))

        if tokens[idx].endswith("supervisor") and (tokens[idx - 1] != "-c") and is_flash_write:
            found = True
            break

    return found


def _query_flash_writers(device: Device) -> list[int] | None:
    """List the flash-write processes on the device.

    Args:
        device: The device.

    Returns:
        list[int] | None: PIDs, None if the device did not answer.
    """
    try:
        pids = flash_writer_pids(device.shell("ps"))
    except (OSError, subprocess.SubprocessError):
        pids = None

    return pids


def wait_for_flash_writer(device: Device) -> bool:
    """Wait until no flash-write runs on the device any more. It is never killed: res would stay half written.

    A flash-write, whose adb command ended early (Ctrl+C, adb lost), keeps
    writing on the device; a restore started meanwhile would interleave its
    erases and writes with it.

    Args:
        device: The device.

    Returns:
        bool: True if no flash-write runs, False if one still runs or the device did not answer within the wait.
    """
    pids = _query_flash_writers(device)
    polls = 0

    while (pids != []) and (polls < _FLASH_POLLS):
        remaining_s = (_FLASH_POLLS - polls) * _FLASH_POLL_S

        if pids is None:
            print(f"The device does not answer, waiting up to {remaining_s:.0f} s for it.", file=sys.stderr)
        else:
            pid_list = ", ".join(map(str, pids))
            print(f"flash-write still runs on the device (PID {pid_list}), waiting up to {remaining_s:.0f} s.", file=sys.stderr)

        time.sleep(_FLASH_POLL_S)
        polls += 1
        pids = _query_flash_writers(device)

    return pids == []


def refuse_running_flash(device: Device) -> None:
    """Refuse to start while a flash-write of an earlier run still writes res.

    Args:
        device: The device.

    Returns:
        None.

    Raises:
        InstallError: A flash-write runs or the processes could not be listed.
    """
    pids = flash_writer_pids(device.shell("ps"))

    if pids is None:
        raise InstallError("Could not list the processes of the device.")

    if pids:
        raise InstallError(
            f"A flash-write of an earlier run still writes res (PID {', '.join(map(str, pids))}). "
            "Wait until 'adb shell ps' no longer lists it, then run the command again."
        )


def recover_device(device: Device, install_dir: str) -> list[str]:
    """Remove the install folder and start the apps again, also after a failure.

    Every step is tried on its own and repeated a few times, so a short
    failure of adb does not leave the device with the apps stopped and a full
    RAM disk.

    Args:
        device: The device.
        install_dir: Temporary install folder on the device.

    Returns:
        list[str]: Steps, which failed every time.
    """
    failed: list[str] = []

    for command in (f"rm -rf {install_dir}",) + _START_COMMANDS:
        done = False

        for attempt in range(_RECOVER_ATTEMPTS):
            if attempt > 0:
                time.sleep(_RECOVER_DELAY_S)

            try:
                done = device.shell_rc(command)[0] == 0
            except (OSError, subprocess.SubprocessError):
                done = False

            if done:
                break

        if not done:
            failed.append(command)

    return failed
