"""adb access to the Ulanzi TC002 for the install script.

The adbd of the TC002 forwards neither the exit code of a shell command nor
supports exec-out, therefore the exit code is printed after the command and
binary data is transferred with pull and push only. The install procedure
itself runs on the device as a job of the supervisor; this module only
transports.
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
from pathlib import Path
from typing import Callable

from tc002_run import _adb

###############################################################################
# Variables
###############################################################################

# Model of the TC002 (ro.product.model).
_MODEL: str = "Zkswe_SSD21X_SPINOR"

# Mount point of res.
_RES_MOUNT: str = "/res"

# Marker of the exit code in the output of a shell command.
_RC_MARKER: str = "__RC__"
_RC_PATTERN: re.Pattern[str] = re.compile(r"__RC__(\d+)\s*$")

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

    def start_server(self) -> None:
        """Start the adb server, if it is not running.

        The first adb call without a server starts it and adb prints the start messages, which must not be taken for device output.

        Args:
            self: The device.

        Returns:
            None.

        Raises:
            InstallError: adb could not be started.
        """
        ret, output = self._runner(["adb", "start-server"])

        if ret != 0:
            raise InstallError(f"adb could not be started: {output.strip()}")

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


def res_is_squashfs(mounts: str) -> bool:
    """Check that res is mounted as squashfs.

    Args:
        mounts: Content of /proc/mounts.

    Returns:
        bool: True if /res is a squashfs.
    """
    rows = (line.split() for line in mounts.splitlines())

    return any((len(tokens) > 2) and (tokens[1] == _RES_MOUNT) and (tokens[2] == "squashfs") for tokens in rows)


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
