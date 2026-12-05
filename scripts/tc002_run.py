#!/usr/bin/env python3
"""Run Pixelix on an Ulanzi TC002 without installing it.

The program and the filesystem content are pushed with adb into /tmp of the
device (a RAM disk), the stock app is stopped and Pixelix runs in the
foreground, so its log is streamed to the terminal. Ctrl+C stops it.
Nothing is written outside /tmp, a reboot or "setprop ctl.start zkswe" brings
back the stock app.

Layout on the device, same as deploy_native_fs.py uses for the native build:

    /tmp/pixelix/
        program             The firmware (static ARM executable).
        data/               Copy of ./data, the filesystem content.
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

################################################################################
# Imports
################################################################################
import argparse
import subprocess
import sys
from pathlib import Path

################################################################################
# Variables
################################################################################

# Build folder of the TC002 environment.
_PROGRAM = Path(".pio/build/ulanzi-tc002-LED-52x16/program")

# Filesystem content.
_DATA_DIR = Path("data")

# Working directory on the device.
_DEVICE_DIR = "/tmp/pixelix"

# Port of adbd over TCP.
_ADB_TCP_PORT = 5555

################################################################################
# Classes
################################################################################

################################################################################
# Functions
################################################################################


def _adb(serial: str | None, *args: str) -> list[str]:
    """Create an adb command line.

    Args:
        serial: adb serial or None for the only device.
        args: Arguments of adb.

    Returns:
        list[str]: Command line.
    """
    cmd = ["adb"]

    if serial is not None:
        cmd += ["-s", serial]

    return cmd + list(args)


def resolve_serial(serial: str | None, host: str | None) -> str | None:
    """Determine the adb serial.

    Args:
        serial: Explicit adb serial or None.
        host: IP address of the device or None.

    Returns:
        str | None: The serial, the adb TCP endpoint of the host or None.
    """
    result = serial

    if (result is None) and (host is not None):
        result = f"{host}:{_ADB_TCP_PORT}"

    return result


def build_push_commands(serial: str | None, program: Path, data_dir: Path) -> list[list[str]]:
    """Create the commands which copy the program and the data folder to the device.

    Args:
        serial: adb serial or None for the only device.
        program: Local firmware executable.
        data_dir: Local filesystem content folder.

    Returns:
        list[list[str]]: Command lines, to be run in order.
    """
    return [
        _adb(serial, "shell", f"mkdir -p {_DEVICE_DIR}"),
        _adb(serial, "push", str(program), f"{_DEVICE_DIR}/program"),
        _adb(serial, "push", str(data_dir), f"{_DEVICE_DIR}/"),
        _adb(serial, "shell", f"chmod 755 {_DEVICE_DIR}/program"),
    ]


def build_stop_command(serial: str | None) -> list[str]:
    """Create the command which stops the stock app.

    Args:
        serial: adb serial or None for the only device.

    Returns:
        list[str]: Command line.
    """
    return _adb(serial, "shell", "setprop ctl.stop zkswe")


def build_start_command(serial: str | None) -> list[str]:
    """Create the command which runs Pixelix in the foreground.

    Args:
        serial: adb serial or None for the only device.

    Returns:
        list[str]: Command line.
    """
    return _adb(serial, "shell", f"cd {_DEVICE_DIR} && exec ./program --work-dir {_DEVICE_DIR}")


def build_parser() -> argparse.ArgumentParser:
    """Create the command line parser.

    Returns:
        argparse.ArgumentParser: The parser.
    """
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--serial", help="adb serial of the device")
    parser.add_argument("--host", help="IP address of the device, connects with adb over TCP")
    return parser


def main() -> int:
    """Push, stop the stock app and run Pixelix.

    Returns:
        int: Exit code.
    """
    args = build_parser().parse_args()
    serial = resolve_serial(args.serial, args.host)
    ret = 0

    if not _PROGRAM.is_file():
        print(f"{_PROGRAM} not found, build with: platformio run --environment ulanzi-tc002-LED-52x16", file=sys.stderr)
        ret = 1
    elif not _DATA_DIR.is_dir():
        print(f"{_DATA_DIR} not found, the build creates it.", file=sys.stderr)
        ret = 1
    else:
        try:
            if args.host is not None:
                subprocess.run(["adb", "connect", f"{args.host}:{_ADB_TCP_PORT}"], check=True)

            for cmd in build_push_commands(serial, _PROGRAM, _DATA_DIR):
                subprocess.run(cmd, check=True)

            subprocess.run(build_stop_command(serial), check=True)
            print("Pixelix is running, press Ctrl+C to stop it.")
            ret = subprocess.run(build_start_command(serial), check=False).returncode
        except KeyboardInterrupt:
            ret = 0
        except (OSError, subprocess.CalledProcessError) as exc:
            print(f"Failed: {exc}", file=sys.stderr)
            ret = 1

    return ret

################################################################################
# Main
################################################################################


if __name__ == "__main__":
    sys.exit(main())
