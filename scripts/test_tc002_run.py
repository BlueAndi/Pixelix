"""Tests of the TC002 developer run script."""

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
from pathlib import Path

import tc002_run

################################################################################
# Variables
################################################################################

################################################################################
# Classes
################################################################################

################################################################################
# Functions
################################################################################


def test_push_commands_target_tmp_only() -> None:
    """Every push writes below /tmp/pixelix only."""
    cmds = tc002_run.build_push_commands(None, Path("prog"), Path("data"))
    pushes = [c for c in cmds if c[1] == "push"]

    assert len(pushes) == 2
    assert all(c[-1].startswith("/tmp/pixelix") for c in pushes)


def test_data_is_pushed_into_work_dir() -> None:
    """The data folder ends up as <work dir>/data, like the native deployment."""
    cmds = tc002_run.build_push_commands(None, Path("prog"), Path("data"))

    assert ["adb", "push", "data", "/tmp/pixelix/"] in cmds


def test_program_is_made_executable() -> None:
    """The pushed program gets the execute permission."""
    cmds = tc002_run.build_push_commands(None, Path("prog"), Path("data"))

    assert ["adb", "shell", "chmod 755 /tmp/pixelix/program"] in cmds


def test_serial_is_passed_to_all_commands() -> None:
    """The adb serial is used by every command."""
    cmds = tc002_run.build_push_commands("ABC", Path("prog"), Path("data"))

    assert all(c[:3] == ["adb", "-s", "ABC"] for c in cmds)


def test_serial_is_passed_to_start() -> None:
    """The adb serial is used by the start command."""
    assert tc002_run.build_start_command("ABC")[:3] == ["adb", "-s", "ABC"]


def test_start_uses_work_dir() -> None:
    """The program is started with its working directory in /tmp."""
    assert "--work-dir /tmp/pixelix" in tc002_run.build_start_command(None)[-1]


def test_start_runs_in_foreground() -> None:
    """The program is not sent to the background, so its log streams and Ctrl+C stops it."""
    assert not tc002_run.build_start_command(None)[-1].rstrip().endswith("&")


def test_stop_command_stops_stock_app() -> None:
    """The stock app is stopped through its init service."""
    assert tc002_run.build_stop_command(None) == ["adb", "shell", "setprop ctl.stop zkswe"]


def test_serial_from_host() -> None:
    """A host address selects the adb TCP endpoint unless a serial is given."""
    assert tc002_run.resolve_serial(None, "192.168.1.5") == "192.168.1.5:5555"
    assert tc002_run.resolve_serial("XYZ", "192.168.1.5") == "XYZ"
    assert tc002_run.resolve_serial(None, None) is None


PS_OUTPUT = """PID   USER     VSZ STAT COMMAND
    1 root     1200 S    /init
  412 root    11560 S    ./program --work-dir /tmp/pixelix
  530 root     1200 R    ps
  777 root     9000 S    /tmp/pixelix/program
"""


def test_parse_program_pids() -> None:
    """Only Pixelix processes are found in the output of ps."""
    assert tc002_run.parse_program_pids(PS_OUTPUT) == [412, 777]


def test_parse_program_pids_none() -> None:
    """No process and unparsable lines give an empty list."""
    assert not tc002_run.parse_program_pids("PID USER COMMAND\n  1 root /init\n\nfoo")


def test_kill_command() -> None:
    """The kill command lists all pids and can force."""
    assert tc002_run.build_kill_command(None, [1, 2]) == ["adb", "shell", "kill 1 2"]
    assert tc002_run.build_kill_command("S", [3], True) == ["adb", "-s", "S", "shell", "kill -9 3"]


def test_ps_command() -> None:
    """The process list is read with ps."""
    assert tc002_run.build_ps_command("S") == ["adb", "-s", "S", "shell", "ps"]


def test_paths_are_anchored_to_repository() -> None:
    """The build output does not depend on the current directory."""
    assert tc002_run._PROGRAM.is_absolute()  # pylint: disable=protected-access
    assert tc002_run._DATA_DIR.is_absolute()  # pylint: disable=protected-access
