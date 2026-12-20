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
import json
from pathlib import Path

import pytest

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


def test_program_push_targets_tmp_only() -> None:
    """The program is pushed below /tmp/pixelix only, nothing is deleted."""
    cmds = tc002_run.build_push_commands(None, Path("prog"))
    pushes = [c for c in cmds if c[1] == "push"]

    assert len(pushes) == 1
    assert pushes[0][-1] == "/tmp/pixelix/program"
    assert not any("rm" in c[-1] for c in cmds)


def test_program_is_made_executable() -> None:
    """The pushed program gets the execute permission."""
    cmds = tc002_run.build_push_commands(None, Path("prog"))

    assert ["adb", "shell", "chmod 755 /tmp/pixelix/program"] in cmds


def test_work_dir_is_created() -> None:
    """The persistent work directory exists before the data is pushed."""
    cmds = tc002_run.build_push_commands(None, Path("prog"))

    assert ["adb", "shell", "mkdir -p /tmp/pixelix /data/pixelix"] in cmds


def test_data_is_pushed_into_work_dir() -> None:
    """The content of the data folder is pushed into /data/pixelix/data and the manifest is written last."""
    cmds = tc002_run.build_data_push_commands(None, Path("data"), Path("m"), [])

    assert ["adb", "shell", "mkdir -p /data/pixelix/data"] in cmds
    assert ["adb", "push", "data/.", "/data/pixelix/data"] in cmds
    assert cmds[-1] == ["adb", "push", "m", "/data/pixelix/data.manifest"]


def test_data_folder_is_never_removed() -> None:
    """The data folder holds runtime state of Pixelix, it is never removed recursively."""
    cmds = tc002_run.build_data_push_commands(None, Path("data"), Path("m"), ["a.txt"])

    assert not any("rm -r" in c[-1] for c in cmds)


def test_stale_files_are_deleted_one_by_one() -> None:
    """Every stale file is deleted on its own inside /data/pixelix/data, before the push."""
    cmds = tc002_run.build_data_push_commands(None, Path("data"), Path("m"), ["a.txt", "js/b c.js"])
    deletes = [c for c in cmds if c[-1].startswith("rm ")]
    push_index = cmds.index(["adb", "push", "data/.", "/data/pixelix/data"])

    assert deletes == [
        ["adb", "shell", "rm -f /data/pixelix/data.manifest"],
        ["adb", "shell", "rm -f /data/pixelix/data/a.txt"],
        ["adb", "shell", "rm -f '/data/pixelix/data/js/b c.js'"],
    ]
    assert all(cmds.index(c) < push_index for c in deletes)


def test_stale_data_files() -> None:
    """Only files of the old manifest which are not in the new one are stale."""
    old = {"a": (1, "x"), "b": (2, "y"), "c/d": (3, "z")}
    new = {"b": (5, "q"), "e": (1, "x")}

    assert tc002_run.stale_data_files(old, new) == ["a", "c/d"]
    assert tc002_run.stale_data_files(None, new) == []
    assert tc002_run.stale_data_files(old, old) == []


def test_stale_data_files_skips_unsafe_paths() -> None:
    """Paths which could leave the data folder are never returned."""
    unsafe = ["../x", "/etc/passwd", "a/../../b", "", "a//b", "./a", "a/.", "a\\b", "a\nb", "a\x00b"]
    old = {path: (1, "x") for path in unsafe + ["ok/file.json"]}

    assert tc002_run.stale_data_files(old, {}) == ["ok/file.json"]


def test_is_safe_data_path() -> None:
    """A safe path is relative and has only regular components."""
    assert tc002_run.is_safe_data_path("js/app.js")
    assert tc002_run.is_safe_data_path("a.b..c")
    assert not tc002_run.is_safe_data_path("..")
    assert not tc002_run.is_safe_data_path("/abs")
    assert not tc002_run.is_safe_data_path("a/")


def test_serial_is_passed_to_all_commands() -> None:
    """The adb serial is used by every command."""
    cmds = tc002_run.build_push_commands("ABC", Path("prog")) + tc002_run.build_data_push_commands("ABC", Path("data"), Path("m"), ["a"])

    assert all(c[:3] == ["adb", "-s", "ABC"] for c in cmds)


def test_serial_is_passed_to_start() -> None:
    """The adb serial is used by the start command."""
    assert tc002_run.build_start_command("ABC")[:3] == ["adb", "-s", "ABC"]


def test_start_uses_persistent_work_dir() -> None:
    """The program runs from /tmp but keeps its settings in /data/pixelix."""
    assert tc002_run.build_start_command(None)[-1] == "cd /data/pixelix && exec /tmp/pixelix/program --work-dir /data/pixelix"


def test_start_runs_in_foreground() -> None:
    """The program is not sent to the background, so its log streams and Ctrl+C stops it."""
    assert not tc002_run.build_start_command(None)[-1].rstrip().endswith("&")


def test_stop_command_stops_stock_app() -> None:
    """The stock app is stopped through its init service."""
    assert tc002_run.build_stop_command(None) == ["adb", "shell", "setprop ctl.stop zkswe"]


PS_OUTPUT = """PID   USER     VSZ STAT COMMAND
    1 root     1200 S    /init
  412 root    11560 S    ./program --work-dir /tmp/pixelix
  413 root    11560 S    /tmp/pixelix/program --work-dir /data/pixelix
  530 root     1200 R    ps
  777 root     9000 S    /tmp/pixelix/program
"""


def test_parse_program_pids() -> None:
    """Only Pixelix processes are found in the output of ps."""
    assert tc002_run.parse_program_pids(PS_OUTPUT) == [412, 413, 777]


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


def test_host_option_rejected(capsys: pytest.CaptureFixture[str]) -> None:
    """Adb over Wi-Fi is gone, --host exits with 2 and says why."""
    assert tc002_run.main(["--host", "1.2.3.4"]) == 2
    assert "connect the TC002 via USB" in capsys.readouterr().err


TOOLBOX_DF = """Filesystem               Size     Used     Free   Blksize
/data                    8.0M     3.1M     4.9M   4096
"""

BUSYBOX_DF = """Filesystem           1K-blocks      Used Available Use% Mounted on
/dev/mtdblock5            8192      3200      4992  39% /data
"""

SENTENCE_DF = "/data: 8M total, 3M used, 4.5M available (block size 4096)\n"


def test_parse_df_free() -> None:
    """The free space of /data is read from the toolbox format."""
    assert tc002_run.parse_df_free_kib(TOOLBOX_DF, "/data") == 5017


def test_parse_df_free_suffixes() -> None:
    """K, G and plain KiB numbers are understood."""
    assert tc002_run.parse_df_free_kib("/data 8.0M 3.1M 512K 4096\n", "/data") == 512
    assert tc002_run.parse_df_free_kib("/data 8G 3G 2G 4096\n", "/data") == 2 * 1024 * 1024
    assert tc002_run.parse_df_free_kib("/data 8192 3200 4992 4096\n", "/data") == 4992


def test_parse_df_free_busybox() -> None:
    """The busybox format with the mount point in the last column is accepted."""
    assert tc002_run.parse_df_free_kib(BUSYBOX_DF, "/data") == 4992


def test_parse_df_free_sentence() -> None:
    """The sentence format of newer toolbox versions is accepted."""
    assert tc002_run.parse_df_free_kib(SENTENCE_DF, "/data") == 4608


def test_parse_df_missing_mount() -> None:
    """An unknown mount point and unparsable output give None."""
    assert tc002_run.parse_df_free_kib(TOOLBOX_DF, "/cache") is None
    assert tc002_run.parse_df_free_kib("", "/data") is None
    assert tc002_run.parse_df_free_kib("/data foo bar baz qux\n", "/data") is None
    assert tc002_run.parse_df_free_kib("df: /data: No such file", "/data") is None


def test_manifest_detects_change(tmp_path: Path) -> None:
    """Changing, adding or removing a file changes the manifest."""
    (tmp_path / "sub").mkdir()
    (tmp_path / "a.txt").write_text("one", encoding="utf-8")
    (tmp_path / "sub" / "b.txt").write_text("two", encoding="utf-8")
    first = tc002_run.build_manifest(tmp_path)

    assert set(first) == {"a.txt", "sub/b.txt"}
    assert first["a.txt"][0] == 3
    assert tc002_run.build_manifest(tmp_path) == first

    (tmp_path / "a.txt").write_text("ONE", encoding="utf-8")
    assert tc002_run.build_manifest(tmp_path) != first


def test_manifest_roundtrip(tmp_path: Path) -> None:
    """The stored JSON gives the same manifest back, garbage gives None."""
    (tmp_path / "a.txt").write_text("one", encoding="utf-8")
    manifest = tc002_run.build_manifest(tmp_path)
    text = tc002_run.serialize_manifest(manifest)

    assert json.loads(text)["a.txt"][0] == 3
    assert tc002_run.parse_manifest(text) == manifest
    assert tc002_run.parse_manifest("cat: No such file or directory") is None
    assert tc002_run.parse_manifest("[1, 2]") is None
    assert tc002_run.parse_manifest('{"a": 5}') is None


def test_too_little_space_aborts() -> None:
    """Free space must cover the data plus 1024 KiB."""
    assert not tc002_run.has_enough_space(1024 + 1200 - 1, 1200 * 1024)
    assert tc002_run.has_enough_space(1024 + 1200, 1200 * 1024)
    assert not tc002_run.has_enough_space(0, 0)


def test_run_stops_service_before_anything_else(monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]) -> None:
    """The service (stock app or the supervisor of an installed Pixelix) is stopped first, so it can not restart Pixelix."""
    cmds: list[list[str]] = []

    def fake_run(cmd: list[str], **_kwargs: object) -> object:
        """Record the command and report success.

        Args:
            cmd: Command line.
            _kwargs: Ignored options of subprocess.run.

        Returns:
            object: Result with an empty output and exit code 0.
        """
        cmds.append(cmd)
        return type("Result", (), {"stdout": "", "returncode": 0})()

    monkeypatch.setattr(tc002_run.subprocess, "run", fake_run)
    monkeypatch.setattr(tc002_run, "_sync_data", lambda serial, data_dir: 0)

    assert tc002_run._run(None) == 0  # pylint: disable=protected-access
    assert cmds[0] == tc002_run.build_stop_command(None)
    assert cmds.index(tc002_run.build_start_command(None)) > cmds.index(tc002_run.build_ps_command(None))
    assert "a reboot starts the installed Pixelix" in capsys.readouterr().out
