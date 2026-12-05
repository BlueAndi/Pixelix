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
import time
from pathlib import Path

################################################################################
# Variables
################################################################################

# Repository root, independent of the current directory.
_ROOT_DIR = Path(__file__).resolve().parent.parent

# Build folder of the TC002 environment.
_PROGRAM = _ROOT_DIR / ".pio" / "build" / "ulanzi-tc002-LED-52x16" / "program"

# Filesystem content.
_DATA_DIR = _ROOT_DIR / "data"

# Working directory on the device.
_DEVICE_DIR = "/tmp/pixelix"

# Command lines of Pixelix in the process list of the device.
_PROCESS_MARKERS = (f"{_DEVICE_DIR}/program", f"./program --work-dir {_DEVICE_DIR}")

# Exit code after an abort with Ctrl+C.
_EXIT_INTERRUPTED = 130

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


def build_ps_command(serial: str | None) -> list[str]:
    """Create the command which lists the processes of the device.

    Args:
        serial: adb serial or None for the only device.

    Returns:
        list[str]: Command line.
    """
    return _adb(serial, "shell", "ps")


def parse_program_pids(ps_output: str) -> list[int]:
    """Find the processes of Pixelix in the output of ps.

    The vendor busybox has neither pidof nor pkill, therefore the output is
    parsed on the host. The first column is the process id.

    Args:
        ps_output: Output of ps.

    Returns:
        list[int]: Process ids of the running Pixelix instances.
    """
    pids: list[int] = []

    for line in ps_output.splitlines():
        tokens = line.split()

        if tokens and tokens[0].isdigit() and any(marker in line for marker in _PROCESS_MARKERS):
            pids.append(int(tokens[0]))

    return pids


def build_kill_command(serial: str | None, pids: list[int], force: bool = False) -> list[str]:
    """Create the command which kills processes.

    Args:
        serial: adb serial or None for the only device.
        pids: Process ids.
        force: Send SIGKILL instead of SIGTERM.

    Returns:
        list[str]: Command line.
    """
    option = "-9 " if force else ""

    return _adb(serial, "shell", f"kill {option}{' '.join(str(pid) for pid in pids)}")


def kill_previous_instances(serial: str | None) -> None:
    """Stop Pixelix instances which are still running on the device.

    A program which is still running keeps the panel and the serial port and
    blocks the push of a new program ("Text file busy"). It is asked to
    terminate first and killed if it is still there one second later.

    Args:
        serial: adb serial or None for the only device.

    Returns:
        None.
    """
    for force in (False, True):
        result = subprocess.run(build_ps_command(serial), check=False, capture_output=True, text=True)
        pids = parse_program_pids(result.stdout)

        if not pids:
            break

        subprocess.run(build_kill_command(serial, pids, force), check=False)
        time.sleep(1)


def build_parser() -> argparse.ArgumentParser:
    """Create the command line parser.

    Returns:
        argparse.ArgumentParser: The parser.
    """
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--serial", help="adb serial of the device")
    parser.add_argument("--host", help="IP address of the device, connects with adb over TCP")
    return parser


def _run(serial: str | None, host: str | None) -> int:
    """Push, stop the stock app and run Pixelix.

    Older adbd does not forward Ctrl+C to the program, therefore the program
    is killed on the device afterwards.

    Args:
        serial: adb serial or None for the only device.
        host: IP address of the device or None.

    Returns:
        int: Exit code.
    """
    ret = 0
    stock_stopped = False

    try:
        if host is not None:
            subprocess.run(["adb", "connect", f"{host}:{_ADB_TCP_PORT}"], check=True)

        kill_previous_instances(serial)

        for cmd in build_push_commands(serial, _PROGRAM, _DATA_DIR):
            subprocess.run(cmd, check=True)

        stock_stopped = True
        subprocess.run(build_stop_command(serial), check=True)
        print("Pixelix is running, press Ctrl+C to stop it.")
        ret = subprocess.run(build_start_command(serial), check=False).returncode
    except KeyboardInterrupt:
        # Ctrl+C is the regular way to stop Pixelix, but an abort while pushing is not a success.
        ret = 0 if stock_stopped else _EXIT_INTERRUPTED
    except (OSError, subprocess.CalledProcessError) as exc:
        print(f"Failed: {exc}", file=sys.stderr)
        ret = 1
    finally:
        if stock_stopped:
            try:
                kill_previous_instances(serial)
            except (OSError, KeyboardInterrupt):
                print("Could not stop Pixelix on the device, reboot it.", file=sys.stderr)

            print("Restore the stock app with: adb shell setprop ctl.start zkswe (or reboot the device).")

    return ret


def main() -> int:
    """Check the build output and run Pixelix.

    Returns:
        int: Exit code.
    """
    args = build_parser().parse_args()
    ret = 0

    if not _PROGRAM.is_file():
        print(f"{_PROGRAM} not found, build with: platformio run --environment ulanzi-tc002-LED-52x16", file=sys.stderr)
        ret = 1
    elif not _DATA_DIR.is_dir():
        print(f"{_DATA_DIR} not found, the build creates it.", file=sys.stderr)
        ret = 1
    else:
        ret = _run(resolve_serial(args.serial, args.host), args.host)

    return ret

################################################################################
# Main
################################################################################


if __name__ == "__main__":
    sys.exit(main())
