#!/usr/bin/env python3
"""Run Pixelix on an Ulanzi TC002 without installing it.

The program is pushed with adb into /tmp of the device (a RAM disk). The
settings and the filesystem content live in /data/pixelix (flash) and
therefore survive a reboot. The stock app is stopped and Pixelix runs in the
foreground, so its log is streamed to the terminal. Ctrl+C stops it.
"setprop ctl.stop zkswe" stops the stock app and also an installed Pixelix:
it runs as the zkswe service, its supervisor is stopped with the service and
ends Pixelix through PR_SET_PDEATHSIG. "setprop ctl.start zkswe" or a reboot
brings back the stock app, or the installed Pixelix once it is installed with
tc002_install.py. Only USB adb is supported. Nothing is deleted outside
/data/pixelix.

Layout on the device, same as deploy_native_fs.py uses for the native build:

    /tmp/pixelix/
        program             The firmware (static ARM executable).
    /data/pixelix/          Work directory, persistent.
        data/               Content of ./data plus the runtime state of Pixelix
                            (plugin slots, plugin configurations, icons).
        data.manifest       JSON: relative path -> [size, sha1] of the pushed data.
        ...                 Settings and other files written by Pixelix.

The data folder is pushed only if its manifest differs from the one on the
device. The comparison runs on the host, the device has no sha1sum. The push
overwrites, only files of the old manifest which are no longer in ./data are
deleted, so the runtime state of Pixelix survives.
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
import hashlib
import json
import math
import re
import shlex
import subprocess
import sys
import tempfile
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

# Directory of the program on the device (RAM disk).
_DEVICE_DIR = "/tmp/pixelix"

# Persistent work directory on the device (flash), holds settings and data.
_WORK_DIR = "/data/pixelix"

# Mount point whose free space is checked before the data folder is pushed.
_WORK_MOUNT = "/data"

# Name of the data folder in the work directory, the filesystem root of Pixelix.
_DATA_NAME = "data"

# Manifest of the pushed data folder on the device.
_MANIFEST_NAME = "data.manifest"

# Free space in KiB which must remain after the data folder was pushed.
_FREE_RESERVE_KIB = 1024

# Command lines of Pixelix in the process list of the device.
_PROCESS_MARKERS = (f"{_DEVICE_DIR}/program", f"./program --work-dir {_DEVICE_DIR}", f"--work-dir {_WORK_DIR}")

# Exit code after an abort with Ctrl+C.
_EXIT_INTERRUPTED = 130

# Exit code for a usage error or an unmet precondition.
_EXIT_USAGE = 2

# Message for the removed --host option.
_HOST_REMOVED = "adb over Wi-Fi is not supported from milestone 2 on, connect the TC002 via USB"

# Size factors of the suffixes in the output of df, in KiB.
_DF_FACTORS_KIB = {"": 1.0, "K": 1.0, "M": 1024.0, "G": 1024.0 * 1024.0}

# A size as printed by df: plain KiB number or number with K/M/G suffix.
_DF_SIZE_PATTERN = re.compile(r"^(\d+(?:\.\d+)?)([KMG]?)B?$", re.IGNORECASE)

# Newer toolbox format: "/data: 4G total, 2G used, 1G available (block size 4096)".
_DF_SENTENCE_PATTERN = re.compile(r"^(\S+):.*?(\d+(?:\.\d+)?)([KMG]?)B?\s+available", re.IGNORECASE)

# Column of the free space in the toolbox and in the busybox format.
_DF_FREE_COLUMN = 3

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


def build_push_commands(serial: str | None, program: Path) -> list[list[str]]:
    """Create the commands which copy the program to the device.

    Args:
        serial: adb serial or None for the only device.
        program: Local firmware executable.

    Returns:
        list[list[str]]: Command lines, to be run in order.
    """
    return [
        _adb(serial, "shell", f"mkdir -p {_DEVICE_DIR} {_WORK_DIR}"),
        _adb(serial, "push", str(program), f"{_DEVICE_DIR}/program"),
        _adb(serial, "shell", f"chmod 755 {_DEVICE_DIR}/program"),
    ]


def is_safe_data_path(path: str) -> bool:
    """Decide if a manifest path stays inside the data folder.

    The manifest on the device is read back from the device, so its paths are
    not trusted. A safe path is relative, has no empty, "." or ".." component
    and contains no backslash or control character.

    Args:
        path: Relative path from a manifest, with slashes.

    Returns:
        bool: True if the path can be appended to the data folder.
    """
    components = path.split("/")
    is_regular = all(component not in ("", ".", "..") for component in components)
    has_bad_char = any((char == "\\") or (ord(char) < 0x20) or (ord(char) == 0x7F) for char in path)

    return is_regular and (not has_bad_char)


def stale_data_files(old_manifest: dict[str, tuple[int, str]] | None, new_manifest: dict[str, tuple[int, str]]) -> list[str]:
    """Find the files which were pushed before, but are no longer part of the data folder.

    Files which Pixelix creates at runtime (plugin slots, plugin configurations,
    uploaded icons) are never in a manifest, so they are never stale. Unsafe
    paths are skipped, see is_safe_data_path().

    Args:
        old_manifest: Manifest on the device or None if there is none.
        new_manifest: Manifest of the local data folder.

    Returns:
        list[str]: Sorted relative paths of the files to delete.
    """
    stale: list[str] = []

    if old_manifest is not None:
        stale = sorted(path for path in old_manifest if (path not in new_manifest) and is_safe_data_path(path))

    return stale


def build_data_push_commands(serial: str | None, data_dir: Path, manifest: Path, stale: list[str]) -> list[list[str]]:
    """Create the commands which update the data folder on the device.

    The data folder on the device is also the filesystem root of Pixelix and
    holds its runtime state, therefore it is never removed. The old manifest is
    removed first, so an aborted update leads to a full push on the next run.
    Then the stale files are deleted one by one, only inside the data folder,
    before the push, so a stale file can not block a new directory of the same
    name. The push overwrites the existing files and keeps all others. The
    manifest is written last.

    The content is pushed as "<data dir>/." into the existing folder: adb
    copies a directory into an existing destination as a child named after the
    basename of the source, which is "." here, so the files land directly in
    <work dir>/data and not in <work dir>/data/data.

    Args:
        serial: adb serial or None for the only device.
        data_dir: Local filesystem content folder.
        manifest: Local file with the manifest of the data folder.
        stale: Relative paths of the stale files, see stale_data_files().

    Returns:
        list[list[str]]: Command lines, to be run in order.
    """
    device_data_dir = f"{_WORK_DIR}/{_DATA_NAME}"
    cmds = [_adb(serial, "shell", f"rm -f {_WORK_DIR}/{_MANIFEST_NAME}")]

    for path in stale:
        cmds.append(_adb(serial, "shell", f"rm -f {shlex.quote(f'{device_data_dir}/{path}')}"))

    cmds += [
        _adb(serial, "shell", f"mkdir -p {device_data_dir}"),
        _adb(serial, "push", f"{data_dir.as_posix()}/.", device_data_dir),
        _adb(serial, "push", str(manifest), f"{_WORK_DIR}/{_MANIFEST_NAME}"),
    ]

    return cmds


def build_manifest(data_dir: Path) -> dict[str, tuple[int, str]]:
    """Describe the content of the data folder.

    Args:
        data_dir: Local filesystem content folder.

    Returns:
        dict[str, tuple[int, str]]: Relative path (with slashes) -> (size, sha1).
    """
    manifest: dict[str, tuple[int, str]] = {}

    for path in sorted(data_dir.rglob("*")):
        if path.is_file():
            content = path.read_bytes()
            manifest[path.relative_to(data_dir).as_posix()] = (len(content), hashlib.sha1(content, usedforsecurity=False).hexdigest())

    return manifest


def serialize_manifest(manifest: dict[str, tuple[int, str]]) -> str:
    """Convert a manifest to the JSON text stored on the device.

    Args:
        manifest: Manifest of the data folder.

    Returns:
        str: JSON text.
    """
    return json.dumps({path: list(entry) for path, entry in manifest.items()}, sort_keys=True, indent=0)


def parse_manifest(text: str) -> dict[str, tuple[int, str]] | None:
    """Convert the JSON text of a manifest.

    Args:
        text: Content of the manifest file on the device.

    Returns:
        dict[str, tuple[int, str]] | None: The manifest or None if the text is no valid manifest.
    """
    result: dict[str, tuple[int, str]] | None = None

    try:
        raw = json.loads(text)
        result = {str(path): (int(entry[0]), str(entry[1])) for path, entry in raw.items()}
    except (ValueError, TypeError, IndexError, AttributeError):
        result = None

    return result


def parse_df_free_kib(df_output: str, mount: str) -> int | None:
    """Find the free space of a mount point in the output of df.

    The format of the device df is not verified yet. The Android toolbox format
    is assumed (columns Filesystem, Size, Used, Free, Blksize, the mount point
    is the first column):

        Filesystem               Size     Used     Free   Blksize
        /data                    8.0M     3.1M     4.9M   4096

    Sizes may carry a K, M or G suffix, a plain number is KiB. The busybox
    format (Filesystem 1K-blocks Used Available Use% Mounted on, the mount
    point is the last column) and the sentence format of newer toolbox versions
    are accepted too. If the mount point is not found or the line is not
    understood, None is returned and the caller continues with a warning
    instead of blocking the user because of an unknown format.

    Args:
        df_output: Output of df.
        mount: Mount point, e.g. /data.

    Returns:
        int | None: Free space in KiB or None.
    """
    free_kib: int | None = None

    for line in df_output.splitlines():
        tokens = line.split()
        size_text: str | None = None
        sentence = _DF_SENTENCE_PATTERN.match(line.strip())

        if sentence is not None:
            if sentence.group(1) == mount:
                size_text = sentence.group(2) + sentence.group(3)
        elif (len(tokens) > _DF_FREE_COLUMN) and (mount in (tokens[0], tokens[-1])):
            size_text = tokens[_DF_FREE_COLUMN]

        if size_text is not None:
            match = _DF_SIZE_PATTERN.match(size_text)

            if match is not None:
                free_kib = int(float(match.group(1)) * _DF_FACTORS_KIB[match.group(2).upper()])
                break

    return free_kib


def has_enough_space(free_kib: int, data_bytes: int) -> bool:
    """Decide if the data folder fits on the device.

    Args:
        free_kib: Free space on the device in KiB.
        data_bytes: Size of the data folder in bytes.

    Returns:
        bool: True if the free space covers the data folder plus the reserve.
    """
    return free_kib >= (math.ceil(data_bytes / 1024) + _FREE_RESERVE_KIB)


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
    return _adb(serial, "shell", f"cd {_WORK_DIR} && exec {_DEVICE_DIR}/program --work-dir {_WORK_DIR}")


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
    parser.add_argument("--host", help=argparse.SUPPRESS)
    return parser


def _device_output(serial: str | None, *args: str) -> str:
    """Run an adb command and return its output.

    Args:
        serial: adb serial or None for the only device.
        args: Arguments of adb.

    Returns:
        str: Standard output, empty if the command failed.
    """
    return subprocess.run(_adb(serial, *args), check=False, capture_output=True, text=True).stdout


def _sync_data(serial: str | None, data_dir: Path) -> int:
    """Push the data folder if it differs from the one on the device.

    Args:
        serial: adb serial or None for the only device.
        data_dir: Local filesystem content folder.

    Returns:
        int: 0 on success, otherwise the exit code.
    """
    ret = 0
    manifest = build_manifest(data_dir)
    device_manifest = parse_manifest(_device_output(serial, "shell", f"cat {_WORK_DIR}/{_MANIFEST_NAME}"))

    if manifest == device_manifest:
        print("Data folder is up to date on the device.")
    else:
        data_bytes = sum(size for size, _ in manifest.values())
        free_kib = parse_df_free_kib(_device_output(serial, "shell", f"df {_WORK_MOUNT}"), _WORK_MOUNT)

        if free_kib is None:
            print(f"Warning: could not determine the free space of {_WORK_MOUNT}, continuing.", file=sys.stderr)
        elif not has_enough_space(free_kib, data_bytes):
            print(
                f"Not enough free space on {_WORK_MOUNT}: {free_kib} KiB free, "
                f"{math.ceil(data_bytes / 1024)} KiB data plus {_FREE_RESERVE_KIB} KiB reserve needed. "
                f"Wipe with: adb shell rm -r {_WORK_DIR}",
                file=sys.stderr,
            )
            ret = _EXIT_USAGE

        if ret == 0:
            with tempfile.TemporaryDirectory() as temp_dir:
                manifest_file = Path(temp_dir) / _MANIFEST_NAME
                manifest_file.write_text(serialize_manifest(manifest), encoding="utf-8")
                cmds = build_data_push_commands(serial, data_dir, manifest_file, stale_data_files(device_manifest, manifest))

                for cmd in cmds:
                    # The deletes are best effort, the files may be gone already.
                    is_delete = cmd[-1].startswith("rm ")
                    subprocess.run(cmd, check=not is_delete)

    return ret


def _run(serial: str | None) -> int:
    """Stop the service, push and run Pixelix.

    The zkswe service is stopped first: it runs the stock app or the
    supervisor of an installed Pixelix, which would otherwise restart a killed
    Pixelix. Older adbd does not forward Ctrl+C to the program, therefore the
    program is killed on the device afterwards.

    Args:
        serial: adb serial or None for the only device.

    Returns:
        int: Exit code.
    """
    ret = 0
    service_stopped = False
    program_started = False

    try:
        service_stopped = True
        subprocess.run(build_stop_command(serial), check=True)
        kill_previous_instances(serial)

        for cmd in build_push_commands(serial, _PROGRAM):
            subprocess.run(cmd, check=True)

        ret = _sync_data(serial, _DATA_DIR)

        if ret == 0:
            program_started = True
            print("Pixelix is running, press Ctrl+C to stop it.")
            ret = subprocess.run(build_start_command(serial), check=False).returncode
    except KeyboardInterrupt:
        # Ctrl+C is the regular way to stop Pixelix, but an abort while pushing is not a success.
        ret = 0 if program_started else _EXIT_INTERRUPTED
    except (OSError, subprocess.CalledProcessError) as exc:
        print(f"Failed: {exc}", file=sys.stderr)
        ret = 1
    finally:
        if service_stopped:
            try:
                kill_previous_instances(serial)
            except (OSError, KeyboardInterrupt):
                print("Could not stop Pixelix on the device, reboot it.", file=sys.stderr)

            print(
                "Restore the stock app with: adb shell setprop ctl.start zkswe (or reboot the device; "
                "once Pixelix is installed, a reboot starts the installed Pixelix)."
            )

    return ret


def main(argv: list[str] | None = None) -> int:
    """Check the build output and run Pixelix.

    Args:
        argv: Command line arguments or None for sys.argv.

    Returns:
        int: Exit code.
    """
    args = build_parser().parse_args(argv)
    ret = 0

    if args.host is not None:
        print(_HOST_REMOVED, file=sys.stderr)
        ret = _EXIT_USAGE
    elif not _PROGRAM.is_file():
        print(f"{_PROGRAM} not found, build with: platformio run --environment ulanzi-tc002-LED-52x16", file=sys.stderr)
        ret = 1
    elif not _DATA_DIR.is_dir():
        print(f"{_DATA_DIR} not found, the build creates it.", file=sys.stderr)
        ret = 1
    else:
        ret = _run(args.serial)

    return ret

################################################################################
# Main
################################################################################


if __name__ == "__main__":
    sys.exit(main())
