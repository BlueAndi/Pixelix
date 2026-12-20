"""Tests of the TC002 install script: interrupted and finished flashes, the reboot and the push of Pixelix."""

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
from pathlib import Path

import pytest

import tc002_device
import tc002_install
from test_tc002_install import STOCK_CFG, FakeAdb, device_responses, make_backup, make_image, make_paths, real_install, with_overrides

###############################################################################
# Variables
###############################################################################

# Process list of the ps of the TC002 (no header, "\r\r\n" line ends, command lines cut at about 50 characters): the
# first processes, the running Pixelix supervisor, the shell of an adb command, which runs a flash-write, and the
# flash-write. PS_HEADER is the header of other busybox builds.
PS_HEADER = "  PID USER       VSZ STAT COMMAND\r\r\n"
PS_BASE = (
    "    1 0         1944 S    /sbin/init\r\r\n"
    "    2 0            0 SW   [kthreadd]\r\r\n"
    "    3 0            0 SW   [ksoftirqd/0]\r\r\n"
    "  845 1000       780 S    /data/pixelix/bin/supervisor\r\r\n"
)
PS_FLASH_SHELL = " 2001 0          900 S    /bin/sh -c /tmp/pixelix/install/supervisor flash-wr\r\r\n"
PS_FLASH_WRITER = " 2002 0         1200 D    /tmp/pixelix/install/supervisor flash-write /data/pi\r\r\n"

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


def interrupted_install(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch, writer_polls: int
) -> tuple[FakeAdb, list[str]]:
    """Run an install, whose flash command is interrupted while the flash-write goes on on the device.

    Args:
        tmp_path: Temporary directory.
        monkeypatch: Pytest monkeypatch, replaces the data push and the sleep.
        writer_polls: Number of process lists, which still show the flash-write after the interruption.

    Returns:
        tuple[FakeAdb, list[str]]: The fake and all shell commands.
    """
    responses = with_overrides({"ls -l /data/pixelix/install/new.bin": (0, "-rw-r--r-- 1 0 0 3162112 Dec 20 x\r\n")})
    fake = FakeAdb(make_image(), responses, {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})
    state = {"flashing": False, "polls": 0}

    def device(cmd: list[str]) -> tuple[int, str]:
        """Interrupt the flash command; list the flash-write while it still runs.

        Args:
            cmd: adb command line.

        Returns:
            tuple[int, str]: Exit code and output.
        """
        result = fake(cmd)

        if "flash-write" in cmd[-1]:
            state["flashing"] = True
            raise KeyboardInterrupt

        if state["flashing"] and (cmd[-1] == "ps"):
            state["polls"] += 1

            if state["polls"] <= writer_polls:
                result = (0, PS_BASE + PS_FLASH_SHELL + PS_FLASH_WRITER)

        return result

    monkeypatch.setattr(tc002_install, "sync_data", lambda serial, data_dir: 0)
    monkeypatch.setattr(tc002_device.time, "sleep", lambda _seconds: None)

    with pytest.raises(KeyboardInterrupt):
        tc002_install.install(tc002_install.Device(None, device), make_paths(tmp_path), tmp_path / "b", False)

    return fake, fake.shell_commands()


def test_interrupted_flash_waits_for_the_device(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]
) -> None:
    """After Ctrl+C the flash-write on the device is awaited (never killed) before the clean-up and the restore hint."""
    _, texts = interrupted_install(tmp_path, monkeypatch, 2)
    err = capsys.readouterr().err
    flash = next(i for i, text in enumerate(texts) if "flash-write" in text)
    polls = [i for i, text in enumerate(texts) if (text == "ps") and (i > flash)]

    assert len(polls) == 3
    assert polls[-1] < texts.index("rm -rf /tmp/pixelix/install /data/pixelix/install")
    assert not any(text.startswith("kill") for text in texts)
    assert not any(text.startswith("setprop ctl.start") for text in texts)
    assert "flash-write still runs on the device (PID 2002)" in err
    assert "Restore the backup now with" in err


def test_interrupted_flash_wait_is_bounded(tmp_path: Path, monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]) -> None:
    """A flash-write, which does not end within the wait, gives a hint to wait for it before the restore."""
    monkeypatch.setattr(tc002_device, "_FLASH_POLLS", 3)
    _, texts = interrupted_install(tmp_path, monkeypatch, 100)
    err = capsys.readouterr().err
    flash = next(i for i, text in enumerate(texts) if "flash-write" in text)

    # One query before the wait and one after each of the 3 polls.
    assert texts[(flash + 1):].count("ps") == 4
    assert "may still run on the device" in err
    assert "Restore the backup now" not in err


def test_flash_writer_pids() -> None:
    """Only the flash-write supervisor counts, not the shell running it nor the running supervisor; without process list unknown."""
    # The header-less ps of the TC002, with and without a flash-write.
    assert tc002_device.flash_writer_pids(PS_BASE + PS_FLASH_SHELL + PS_FLASH_WRITER) == [2002]
    assert tc002_device.flash_writer_pids(PS_BASE) == []

    # A command line cut inside "flash-write" still counts, other arguments do not.
    assert tc002_device.flash_writer_pids(PS_BASE + " 2004 0 1200 D /tmp/pixelix/install/supervisor flash-wr\r\r\n") == [2004]
    assert tc002_device.flash_writer_pids(PS_BASE + " 2003 0 900 S /tmp/pixelix/install/supervisor flash-read x -\r\r\n") == []
    assert tc002_device.flash_writer_pids(PS_BASE + " 2005 0 900 S /tmp/pixelix/install/supervisor flash-verify /x\r\r\n") == []

    # The variant with a header.
    assert tc002_device.flash_writer_pids(PS_HEADER + PS_FLASH_WRITER) == [2002]
    assert tc002_device.flash_writer_pids(PS_HEADER) == []

    # No process list.
    assert tc002_device.flash_writer_pids("error: device offline\r\n") is None
    assert tc002_device.flash_writer_pids("") is None


@pytest.mark.parametrize("command", ["install", "restore"])
def test_running_flash_writer_refuses_to_start(tmp_path: Path, command: str) -> None:
    """install and restore refuse to start, while a flash-write of an earlier run still writes res; nothing is stopped."""
    fake = FakeAdb(make_image(), with_overrides({"ps": (0, PS_BASE + PS_FLASH_WRITER)}))
    device = tc002_install.Device(None, fake)

    with pytest.raises(tc002_install.InstallError, match="still writes res"):
        if command == "install":
            tc002_install.install(device, make_paths(tmp_path), tmp_path / "b", True)
        else:
            tc002_install.restore(device, make_paths(tmp_path), make_backup(tmp_path), False, False)

    assert not any(text.startswith("setprop") for text in fake.shell_commands())
    assert not any("push" in cmd for cmd in fake.cmds)


def test_cleanup_failure_after_verified_flash(tmp_path: Path, monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]) -> None:
    """If only the clean-up fails after a verified flash, the user is told to power-cycle, not that res is half written."""
    responses = with_overrides({"ls -l /data/pixelix/install/new.bin": (0, "-rw-r--r-- 1 0 0 3162112 Dec 20 x\r\n")})
    fake = FakeAdb(make_image(), responses, {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})
    state = {"flashed": False}

    def device(cmd: list[str]) -> tuple[int, str]:
        """Lose adb at the clean-up after the flash.

        Args:
            cmd: adb command line.

        Returns:
            tuple[int, str]: Exit code and output.

        Raises:
            OSError: At the clean-up after the flash.
        """
        if state["flashed"] and ("rm -rf /tmp/pixelix/install" in cmd[-1]):
            raise OSError("adb lost")

        state["flashed"] = state["flashed"] or ("flash-write" in cmd[-1])
        return fake(cmd)

    monkeypatch.setattr(tc002_install, "sync_data", lambda serial, data_dir: 0)

    with pytest.raises(OSError):
        tc002_install.install(tc002_install.Device(None, device), make_paths(tmp_path), tmp_path / "b", False)

    err = capsys.readouterr().err
    texts = fake.shell_commands()
    flash = next(i for i, text in enumerate(texts) if "flash-write" in text)

    assert "res was written and verified" in err
    assert "power-cycling" in err
    assert "HALF WRITTEN" not in err
    assert "ps" not in texts[flash:]


def test_failed_reboot_gives_power_cycle_hint(tmp_path: Path, monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]) -> None:
    """A failing reboot command after a verified flash is reported with the hint to power-cycle the device."""
    responses = with_overrides(
        {
            "ls -l /data/pixelix/install/new.bin": (0, "-rw-r--r-- 1 0 0 3162112 Dec 20 x\r\n"),
            "reboot": (1, "error: no devices/emulators found"),
        }
    )
    fake, error = real_install(tmp_path, monkeypatch, responses)
    err = capsys.readouterr().err

    assert error is None
    assert fake.shell_commands()[-1] == "reboot"
    assert "error: no devices/emulators found" in err
    assert "res was written and verified" in err
    assert "power-cycling" in err


def test_install_checks_data_space_again_before_push(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    """If /data has room for the image build, but not for program and supervisor afterwards, nothing is pushed or flashed."""
    answers = iter(["mtd:data 8192 1576 6616 19% /data\r\n", "mtd:data 8192 7192 1000 88% /data\r\n"])
    fake = FakeAdb(make_image(), device_responses(), {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})

    def device(cmd: list[str]) -> tuple[int, str]:
        """Answer the first df of /data with room for the image, the second one with too little room for the push.

        Args:
            cmd: adb command line.

        Returns:
            tuple[int, str]: Exit code and output.
        """
        result = fake(cmd)

        if cmd[-1] == "df /data":
            result = (0, "Filesystem 1024-blocks Used Available Use% Mounted on\r\n" + next(answers))

        return result

    monkeypatch.setattr(tc002_install, "sync_data", lambda serial, data_dir: 0)

    with pytest.raises(tc002_install.InstallError, match="for program and supervisor"):
        tc002_install.install(tc002_install.Device(None, device), make_paths(tmp_path), tmp_path / "b", False)

    texts = fake.shell_commands()
    assert any("mksquashfs /res" in text for text in texts)
    assert not any(cmd[-1].startswith("/data") for cmd in fake.cmds if "push" in cmd)
    assert not any("flash-write" in text for text in texts)


def test_push_removes_web_update_state(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    """A pushed program replaces the web update history: previous and rolled back program and the pending marker are removed first."""
    fake = FakeAdb(make_image(), device_responses())
    monkeypatch.setattr(tc002_install, "sync_data", lambda serial, data_dir: 0)

    assert tc002_install.update(tc002_install.Device(None, fake), make_paths(tmp_path)) == 0

    removal = "rm -f /data/pixelix/bin/program.prev /data/pixelix/bin/program.failed /data/pixelix/state/update-pending"
    texts = [cmd[-1].removesuffix("; echo __RC__$?") for cmd in fake.cmds]
    assert texts.index(removal) < texts.index("/data/pixelix/bin/program")
