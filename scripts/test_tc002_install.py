"""Tests of the TC002 install script, a client of the device jobs.

The fake device replays the status files of a job: every "job-status" call
returns the next status of a list. The procedure itself (checks, build, flash)
runs on the device and is tested in test/test_Tc002Job and test/test_Tc002Res.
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

import hashlib
import json
import tarfile
import time
from pathlib import Path

import pytest

import tc002_install
from tc002_device import Device

###############################################################################
# Variables
###############################################################################

# MAC address of the fake device.
MAC = "cc:c4:b2:44:26:41"

# Content of the fake res backup and its checksum.
IMAGE = b"hsqs" + bytes(1020)
IMAGE_SHA256 = hashlib.sha256(IMAGE).hexdigest()

# Side file of the fake backup, as the job writes it.
META = json.dumps({"mac": MAC, "sha256": IMAGE_SHA256, "pristine": True}, indent=4) + "\n"

# Job directory on the device.
JOB_DIR = "/tmp/pixelix-job"

# Marker, which the Device class appends to get the exit code of a shell command.
RC_MARKER = "; echo __RC__$?"

# Marker in a status list: the status read raises KeyboardInterrupt (Ctrl+C).
INTERRUPT = "<interrupt>"

# Marker in a status list: the status read fails (device gone).
GONE = "<gone>"

###############################################################################
# Classes
###############################################################################


class FakeJobDevice:
    """Fake adb layer of a TC002, whose supervisor replays a list of job status files."""

    def __init__(self, statuses: list[str], job_rc: int = 0, pulls: dict[str, bytes] | None = None) -> None:
        """Create the fake.

        Args:
            self: The fake.
            statuses: Status texts, one per job-status call after the job command; the last one repeats.
                INTERRUPT raises KeyboardInterrupt, GONE fails the call. Before the job command the
                attribute before is returned, by default no status; None means the job was started.
            job_rc: Exit code of "supervisor job".
            pulls: Device path -> content of the files, which can be pulled.

        Returns:
            None.
        """
        self.statuses = list(statuses)
        self.job_rc = job_rc
        self.pulls = pulls if pulls is not None else {}
        self.cmds: list[list[str]] = []
        self.pushed: dict[str, bytes] = {}
        self.acks: dict[str, str] = {}
        self.before: str | None = GONE

    def __call__(self, cmd: list[str]) -> tuple[int, str]:
        """Run an adb command line.

        Args:
            self: The fake.
            cmd: adb command line.

        Returns:
            tuple[int, str]: Exit code and output.
        """
        self.cmds.append(cmd)
        result = (0, "")

        if "push" in cmd:
            self.pushed[cmd[-1]] = Path(cmd[-2]).read_bytes()
        elif "pull" in cmd:
            content = self.pulls.get(cmd[-2])

            if content is None:
                result = (1, "remote object does not exist")
            else:
                Path(cmd[-1]).write_bytes(content)
        elif "shell" in cmd:
            text = cmd[-1]
            ret, output = self._shell(text.removesuffix(RC_MARKER))
            result = (0, f"{output}\r\n__RC__{ret}\r\n") if text.endswith(RC_MARKER) else (0, output)

        return result

    def _shell(self, command: str) -> tuple[int, str]:
        """Answer a shell command.

        Args:
            self: The fake.
            command: Shell command without the exit code marker.

        Returns:
            tuple[int, str]: Exit code and output.
        """
        result = (0, "")

        if "ro.product.model" in command:
            result = (0, "Zkswe_SSD21X_SPINOR\r\n")
        elif "/proc/mounts" in command:
            result = (0, "/dev/block/mtdblock3 /res squashfs ro,relatime 0 0\r\n")
        elif "wlan0/address" in command:
            result = (0, f"{MAC}\r\n")
        elif " job-status " in command:
            result = self._next_status()
        elif " job " in command:
            result = (self.job_rc, "busy\r\n" if self.job_rc == 3 else "")
            self.before = None if self.job_rc == 0 else self.before
        elif command.endswith(" status"):
            result = (0, "supervisor-version=1\r\nres=pixelix\r\njob=none\r\n")
        elif command.startswith("echo ") and "/ack-" in command:
            content, _, rest = command.removeprefix("echo ").partition(" > ")
            self.acks[rest.split(".tmp", 1)[0].rsplit("/ack-", 1)[1]] = content
        elif command.startswith("[ -f "):
            result = (0 if command.split()[2] in self.pushed else 1, "")
        elif command.startswith("cat ") and command.endswith("job.log"):
            result = (0, "listing of the new image\r\n")
        elif "mv -f " in command:
            self._rename(command)

        return result

    def _next_status(self) -> tuple[int, str]:
        """Get the next status of the list.

        Args:
            self: The fake.

        Returns:
            tuple[int, str]: Exit code and output of job-status.

        Raises:
            KeyboardInterrupt: The status list simulates Ctrl+C.
        """
        if self.before is not None:
            # Before the job command: the status of an earlier job (none by default).
            status = self.before
        else:
            status = self.statuses.pop(0) if len(self.statuses) > 1 else self.statuses[0]

        if status == INTERRUPT:
            raise KeyboardInterrupt

        return (1, "No job status in /tmp/pixelix-job.\r\n") if status == GONE else (0, status.replace("\n", "\r\n"))

    def _rename(self, command: str) -> None:
        """Apply the renames of pushed temporary files.

        Args:
            self: The fake.
            command: Shell command with "mv -f <tmp> <target>" parts.

        Returns:
            None.
        """
        for part in command.split("&&"):
            tokens = part.split()

            if tokens[:2] == ["mv", "-f"]:
                self.pushed[tokens[3]] = self.pushed.pop(tokens[2], b"")

    def shell_commands(self) -> list[str]:
        """List the shell commands.

        Args:
            self: The fake.

        Returns:
            list[str]: Shell command texts without the exit code marker.
        """
        return [cmd[-1].removesuffix(RC_MARKER) for cmd in self.cmds if "shell" in cmd]

    def index_of(self, part: str) -> int:
        """Find the first command, which contains a text.

        Args:
            self: The fake.
            part: Text.

        Returns:
            int: Index in the command list, -1 if no command contains it.
        """
        return next((idx for idx, cmd in enumerate(self.cmds) if any(part in arg for arg in cmd)), -1)


###############################################################################
# Functions
###############################################################################


def job_status(job: str, state: str = "running", step: str = "check-input", **values: str) -> str:
    """Create a status file of a job.

    Args:
        job: Name of the job.
        state: running, done or failed.
        step: Machine name of the step.
        values: Further keys (wait, error, message, flash, sha256, mac, pristine).

    Returns:
        str: Status text with key=value lines.
    """
    fields = {"job": job, "state": state, "step": step, "wait": "", "progress": "0", "error": "", "message": "", "flash": "none"}
    fields.update({"sha256": "", "mac": MAC, "pristine": "0", "size": "0"})
    fields.update(values)

    return "".join(f"{key}={value}\n" for key, value in fields.items())


def make_files(tmp_path: Path) -> tc002_install.LocalFiles:
    """Create fake build outputs.

    Args:
        tmp_path: Temporary folder.

    Returns:
        tc002_install.LocalFiles: Paths of the fake files.
    """
    files = tc002_install.LocalFiles(
        program=tmp_path / "program",
        supervisor=tmp_path / "supervisor",
        boot_lib=tmp_path / "libpixelix-boot.so",
        mksquashfs=tmp_path / "mksquashfs",
        unsquashfs=tmp_path / "unsquashfs",
        data_dir=tmp_path / "data",
    )

    for path in (files.program, files.supervisor, files.boot_lib, files.mksquashfs, files.unsquashfs):
        path.write_bytes(path.name.encode("utf-8"))

    files.data_dir.mkdir()
    (files.data_dir / "index.html").write_text("<html></html>", encoding="utf-8")

    return files


def install_statuses(sha256: str = IMAGE_SHA256, pristine: str = "1") -> list[str]:
    """Create the status files of an install job, which ends with the reboot.

    Args:
        sha256: SHA-256 of the backup in the status.
        pristine: Pristine flag of the backup.

    Returns:
        list[str]: Status texts.
    """
    backup = {"sha256": sha256, "pristine": pristine}

    return [
        job_status("install"),
        job_status("install", step="read-res"),
        job_status("install", step="wait-client", wait="backup-pulled", **backup),
        job_status("install", step="build-image", **backup),
        job_status("install", step="wait-client", wait="package-pushed", **backup),
        job_status("install", step="flash", flash="started", **backup),
        job_status("install", "done", "done", flash="written", **backup),
    ]


def backup_pulls() -> dict[str, bytes]:
    """Get the files of a backup in the job directory.

    Returns:
        dict[str, bytes]: Device path -> content.
    """
    return {f"{JOB_DIR}/backup.bin": IMAGE, f"{JOB_DIR}/backup.json": META.encode("utf-8")}


def backup_files(backup_dir: Path) -> list[str]:
    """List the backup files of a folder.

    Args:
        backup_dir: Folder of the backups.

    Returns:
        list[str]: Sorted file names.
    """
    return sorted(path.name for path in backup_dir.iterdir()) if backup_dir.is_dir() else []


@pytest.fixture(autouse=True)
def no_sleep(monkeypatch: pytest.MonkeyPatch) -> None:
    """Let the status polls run without waiting.

    Args:
        monkeypatch: pytest monkeypatch.

    Returns:
        None.
    """
    monkeypatch.setattr(tc002_install.time, "sleep", lambda _seconds: None)


def test_parse_job_status() -> None:
    """The status parser reads key=value lines like JobStatus::parse."""
    status = tc002_install.parse_job_status("job=install\r\nstate=running\r\nmessage=a=b c\r\n=x\r\ngarbage\r\n")

    assert status == {"job": "install", "state": "running", "message": "a=b c"}


def test_install_acks_backup_checksum(tmp_path: Path) -> None:
    """The install pushes its inputs, starts the job, stores the backup, acks its checksum and pushes the package."""
    fake = FakeJobDevice(install_statuses(), pulls=backup_pulls())
    backup_dir = tmp_path / "backups"
    files = make_files(tmp_path)

    ret = tc002_install.run_job(Device(None, fake), "install", [], tc002_install.JobInputs(files, backup_dir))

    assert ret == 0
    assert fake.acks["backup-pulled"] == IMAGE_SHA256
    assert "package-pushed" in fake.acks

    start = fake.index_of(f"{JOB_DIR}/supervisor job install {JOB_DIR}")
    assert start > 0

    for name in ("supervisor", "mksquashfs", "unsquashfs", "libpixelix-boot.so"):
        assert fake.pushed[f"{JOB_DIR}/{name}"] == name.encode("utf-8")
        assert fake.index_of(f"{JOB_DIR}/{name}.tmp") < start

    assert fake.pushed[f"{JOB_DIR}/pkg/program"] == b"program"
    assert fake.pushed[f"{JOB_DIR}/pkg/supervisor"] == b"supervisor"

    data_tar = tmp_path / "pushed-data.tar"
    data_tar.write_bytes(fake.pushed[f"{JOB_DIR}/pkg/data.tar"])

    with tarfile.open(data_tar) as archive:
        assert "data/index.html" in archive.getnames()

    name = f"tc002-res-{MAC.replace(':', '')}-{time.strftime('%Y%m%d')}"
    assert backup_files(backup_dir) == [f"{name}.bin", f"{name}.json"]
    assert (backup_dir / f"{name}.bin").read_bytes() == IMAGE
    assert json.loads((backup_dir / f"{name}.json").read_text(encoding="utf-8"))["sha256"] == IMAGE_SHA256

    # The ack is written atomically and only after the backup is stored.
    assert fake.index_of(f"mv -f {JOB_DIR}/ack-backup-pulled.tmp {JOB_DIR}/ack-backup-pulled") > fake.index_of(f"{JOB_DIR}/backup.json")


def test_install_dry_run_prints_listing(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    """A dry run passes --dry-run, needs no package and prints the job log with the listing."""
    statuses = install_statuses()[:3] + [job_status("install", "done", "done", sha256=IMAGE_SHA256)]
    fake = FakeJobDevice(statuses, pulls=backup_pulls())

    inputs = tc002_install.JobInputs(make_files(tmp_path), tmp_path / "b", dry_run=True)

    ret = tc002_install.run_job(Device(None, fake), "install", ["--dry-run"], inputs)

    assert ret == 0
    assert fake.index_of(f"supervisor job install {JOB_DIR} --dry-run") > 0
    assert "package-pushed" not in fake.acks
    assert "listing of the new image" in capsys.readouterr().out


def test_ack_mismatch_reports_failure(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    """A pulled backup with another checksum is not stored, the ack carries the own checksum and the failure is reported."""
    statuses = install_statuses(sha256="ab" * 32)[:3] + [
        job_status("install", "failed", "wait-client", error="ack-mismatch", message="The acknowledge backup-pulled does not match.")
    ]
    fake = FakeJobDevice(statuses, pulls=backup_pulls())
    backup_dir = tmp_path / "backups"

    ret = tc002_install.run_job(Device(None, fake), "install", [], tc002_install.JobInputs(make_files(tmp_path), backup_dir))

    assert ret == 1
    assert fake.acks["backup-pulled"] == IMAGE_SHA256
    assert backup_files(backup_dir) == []
    err = capsys.readouterr().err
    assert "ack-mismatch" in err
    assert "does not match" in err


def test_pull_failure_aborts_the_job(tmp_path: Path) -> None:
    """A failed pull is acknowledged with a checksum, which never matches, so the job aborts before any flash."""
    statuses = install_statuses()[:3] + [job_status("install", "failed", "wait-client", error="ack-mismatch")]
    fake = FakeJobDevice(statuses, pulls={})
    backup_dir = tmp_path / "backups"

    assert tc002_install.run_job(Device(None, fake), "install", [], tc002_install.JobInputs(make_files(tmp_path), backup_dir)) == 1
    assert fake.acks["backup-pulled"] == "none"
    assert backup_files(backup_dir) == []


def test_interrupt_leaves_job_running(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    """Ctrl+C ends the client with 130 and the hint, the job on the device is not touched."""
    fake = FakeJobDevice([job_status("install"), INTERRUPT], pulls=backup_pulls())

    ret = tc002_install.run_job(Device(None, fake), "install", [], tc002_install.JobInputs(make_files(tmp_path), tmp_path / "b"))

    assert ret == 130
    assert "the job keeps running on the device, follow it with: python scripts/tc002_install.py status" in capsys.readouterr().err
    assert fake.shell_commands()[-1].endswith(f"job-status {JOB_DIR}")


def test_pristine_backup_never_overwritten(tmp_path: Path) -> None:
    """An existing backup with the same name is kept, the new backup gets a numbered name."""
    backup_dir = tmp_path / "backups"
    backup_dir.mkdir()
    name = f"tc002-res-{MAC.replace(':', '')}-{time.strftime('%Y%m%d')}"
    old_meta = json.dumps({"mac": MAC, "sha256": "cd" * 32, "pristine": True})
    (backup_dir / f"{name}.bin").write_bytes(b"pristine stock res")
    (backup_dir / f"{name}.json").write_text(old_meta, encoding="utf-8")
    fake = FakeJobDevice(install_statuses(pristine="0"), pulls=backup_pulls())

    assert tc002_install.run_job(Device(None, fake), "install", [], tc002_install.JobInputs(make_files(tmp_path), backup_dir)) == 0
    assert (backup_dir / f"{name}.bin").read_bytes() == b"pristine stock res"
    assert (backup_dir / f"{name}.json").read_text(encoding="utf-8") == old_meta
    assert (backup_dir / f"{name}-1.bin").read_bytes() == IMAGE
    assert (backup_dir / f"{name}-1.json").is_file()


def test_identical_backup_is_reused(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    """A backup of the same device with the same content is not stored a second time."""
    backup_dir = tmp_path / "backups"
    backup_dir.mkdir()
    (backup_dir / "tc002-res-ccc4b2442641-20261201.bin").write_bytes(IMAGE)
    (backup_dir / "tc002-res-ccc4b2442641-20261201.json").write_text(META, encoding="utf-8")
    fake = FakeJobDevice(install_statuses(), pulls=backup_pulls())

    assert tc002_install.run_job(Device(None, fake), "install", [], tc002_install.JobInputs(make_files(tmp_path), backup_dir)) == 0
    assert backup_files(backup_dir) == ["tc002-res-ccc4b2442641-20261201.bin", "tc002-res-ccc4b2442641-20261201.json"]
    assert fake.acks["backup-pulled"] == IMAGE_SHA256
    assert "already backed up" in capsys.readouterr().out


def test_restore_pushes_backup_on_request(tmp_path: Path) -> None:
    """The restore pushes backup and side file only when the job asks for them, with the options of the command."""
    backup_file = tmp_path / "tc002-res-ccc4b2442641-20261220.bin"
    backup_file.write_bytes(IMAGE)
    backup_file.with_suffix(".json").write_bytes(META.encode("utf-8"))
    statuses = [
        job_status("restore", step="check-memory"),
        job_status("restore", step="wait-client", wait="backup-pushed"),
        job_status("restore", step="flash", flash="started"),
        job_status("restore", "done", "done", flash="written"),
    ]
    fake = FakeJobDevice(statuses)
    inputs = tc002_install.JobInputs(make_files(tmp_path), restore_backup=backup_file)

    assert tc002_install.run_job(Device(None, fake), "restore", ["--force", "--wipe-data"], inputs) == 0
    assert fake.index_of(f"supervisor job restore {JOB_DIR} --force --wipe-data") > 0
    assert fake.pushed[f"{JOB_DIR}/backup.bin"] == IMAGE
    assert fake.pushed[f"{JOB_DIR}/backup.json"] == META.encode("utf-8")
    assert fake.index_of(f"{JOB_DIR}/backup.bin.tmp") > fake.index_of(f"supervisor job restore {JOB_DIR}")
    assert "backup-pushed" in fake.acks


def test_restore_needs_side_file(tmp_path: Path) -> None:
    """A backup without its side file is refused before the job starts, unless --force is given."""
    backup_file = tmp_path / "tc002-res-ccc4b2442641-20261220.bin"
    backup_file.write_bytes(IMAGE)
    fake = FakeJobDevice([job_status("restore")])

    with pytest.raises(tc002_install.InstallError, match="side file .* is missing.*--force"):
        tc002_install.run_job(Device(None, fake), "restore", [], tc002_install.JobInputs(make_files(tmp_path), restore_backup=backup_file))

    assert fake.index_of(" job restore ") < 0
    assert not fake.cmds


def test_restore_needs_backup_image(tmp_path: Path) -> None:
    """A missing backup image is refused even with --force."""
    backup_file = tmp_path / "tc002-res-ccc4b2442641-20261220.bin"
    fake = FakeJobDevice([job_status("restore")])
    inputs = tc002_install.JobInputs(make_files(tmp_path), restore_backup=backup_file, force=True)

    with pytest.raises(tc002_install.InstallError, match="Cannot read"):
        tc002_install.run_job(Device(None, fake), "restore", ["--force"], inputs)

    assert fake.index_of(" job restore ") < 0


def test_restore_without_side_file_forced(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    """With --force a backup without side file gets one with the device MAC, its SHA-256 and pristine false."""
    backup_file = tmp_path / "tc002-res-ccc4b2442641-20261220.bin"
    backup_file.write_bytes(IMAGE)
    statuses = [
        job_status("restore", step="wait-client", wait="backup-pushed"),
        job_status("restore", "done", "done", flash="written"),
    ]
    fake = FakeJobDevice(statuses)
    inputs = tc002_install.JobInputs(make_files(tmp_path), restore_backup=backup_file, force=True)

    assert tc002_install.run_job(Device(None, fake), "restore", ["--force"], inputs) == 0
    assert fake.index_of(f"supervisor job restore {JOB_DIR} --force") > 0
    assert fake.pushed[f"{JOB_DIR}/backup.bin"] == IMAGE
    assert json.loads(fake.pushed[f"{JOB_DIR}/backup.json"]) == {"mac": MAC, "sha256": IMAGE_SHA256, "pristine": False}
    assert b"\r" not in fake.pushed[f"{JOB_DIR}/backup.json"]
    assert not backup_file.with_suffix(".json").exists()
    assert "No side file" in capsys.readouterr().out


def test_backup_meta_text_matches_job_format() -> None:
    """The side file has the format of the job (BackupMeta::serialize()), the MAC in lower case."""
    expected = '{\n    "mac": "cc:c4:b2:44:26:41",\n    "sha256": "ab12",\n    "pristine": false\n}\n'

    assert tc002_install.backup_meta_text("CC:C4:B2:44:26:41", "ab12", False) == expected
    assert tc002_install.backup_meta_text(MAC, IMAGE_SHA256, True) == META


def test_busy_exit_code(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    """A running job is found before its inputs are touched: exit code 1 with a message, no tool is pushed, no job started."""
    fake = FakeJobDevice([job_status("install")])
    fake.before = job_status("install", step="read-res")

    ret = tc002_install.run_job(Device(None, fake), "install", [], tc002_install.JobInputs(make_files(tmp_path), tmp_path / "b"))

    assert ret == 1
    assert "Another job runs on the device" in capsys.readouterr().err
    assert fake.index_of(" job install ") < 0
    assert list(fake.pushed) == [f"{JOB_DIR}/supervisor"]

    for name in ("mksquashfs", "unsquashfs", "libpixelix-boot.so"):
        assert fake.index_of(f"{JOB_DIR}/{name}.tmp") < 0


def test_busy_lock_is_final(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    """A job, which starts between the status check and the start, is refused by the lock (exit code 3): exit code 1."""
    fake = FakeJobDevice([job_status("backup")], job_rc=3)
    fake.before = job_status("backup", "done", "done")

    ret = tc002_install.run_job(Device(None, fake), "update", [], tc002_install.JobInputs(make_files(tmp_path)))

    assert ret == 1
    assert "Another job runs on the device" in capsys.readouterr().err
    assert fake.shell_commands()[-1].endswith(f"job update {JOB_DIR}")


def test_failure_after_flash_start_prints_restore_hint(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    """A failure after the flash started prints the restore command of the stored backup."""
    statuses = install_statuses(pristine="0")[:6] + [
        job_status("install", "failed", "flash", flash="started", error="flash-failed", message="Writing res failed.")
    ]
    fake = FakeJobDevice(statuses, pulls=backup_pulls())
    backup_dir = tmp_path / "backups"

    assert tc002_install.run_job(Device(None, fake), "install", [], tc002_install.JobInputs(make_files(tmp_path), backup_dir)) == 1

    err = capsys.readouterr().err
    assert "MAY BE HALF WRITTEN" in err
    assert f"tc002_install.py restore \"{backup_dir / 'tc002-res-'}" in err
    assert "--force" in err


def test_update_pushes_package(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    """The update pushes only the supervisor before the start and the package when the job asks for it."""
    statuses = [
        job_status("update", step="wait-client", wait="package-pushed"),
        job_status("update", step="push-pixelix"),
        job_status("update", "done", "done"),
    ]
    fake = FakeJobDevice(statuses)

    assert tc002_install.run_job(Device(None, fake), "update", [], tc002_install.JobInputs(make_files(tmp_path))) == 0
    assert f"{JOB_DIR}/mksquashfs" not in fake.pushed
    assert fake.pushed[f"{JOB_DIR}/pkg/program"] == b"program"
    assert "Pixelix updated" in capsys.readouterr().out


def test_reboot_ends_the_connection(tmp_path: Path) -> None:
    """A device, which is gone after the reboot step, counts as done."""
    fake = FakeJobDevice([job_status("restore", step="reboot", flash="written"), GONE])
    backup_file = tmp_path / "tc002-res-ccc4b2442641-20261220.bin"
    backup_file.write_bytes(IMAGE)
    backup_file.with_suffix(".json").write_bytes(META.encode("utf-8"))

    inputs = tc002_install.JobInputs(make_files(tmp_path), restore_backup=backup_file)

    assert tc002_install.run_job(Device(None, fake), "restore", [], inputs) == 0


def test_lost_device_reports_hint(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    """A device, which stops answering before the end, gives exit code 1 and the hint to follow the job."""
    fake = FakeJobDevice([job_status("backup", step="read-res"), GONE])

    assert tc002_install.run_job(Device(None, fake), "backup", [], tc002_install.JobInputs(make_files(tmp_path), tmp_path / "b")) == 1
    assert "python scripts/tc002_install.py status" in capsys.readouterr().err


def test_status_resumes_running_job(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    """The status command shows the device state and continues the hand-overs of a running job."""
    statuses = [
        job_status("backup", step="wait-client", wait="backup-pulled", sha256=IMAGE_SHA256, pristine="1"),
        job_status("backup", step="wait-client", wait="backup-pulled", sha256=IMAGE_SHA256, pristine="1"),
        job_status("backup", "done", "done", sha256=IMAGE_SHA256, pristine="1"),
    ]
    fake = FakeJobDevice(statuses, pulls=backup_pulls())
    fake.before = None
    backup_dir = tmp_path / "backups"

    assert tc002_install.status(Device(None, fake), make_files(tmp_path), backup_dir) == 0
    assert fake.acks["backup-pulled"] == IMAGE_SHA256
    assert len(backup_files(backup_dir)) == 2
    assert "res=pixelix" in capsys.readouterr().out


def test_status_skips_acknowledged_hand_over(tmp_path: Path) -> None:
    """A hand-over, whose ack is already on the device, is not done again by a reconnecting client."""
    statuses = [
        job_status("update", step="wait-client", wait="package-pushed"),
        job_status("update", "done", "done"),
    ]
    fake = FakeJobDevice(statuses)
    fake.before = None
    fake.pushed[f"{JOB_DIR}/ack-package-pushed"] = b"1"

    assert tc002_install.status(Device(None, fake), make_files(tmp_path), tmp_path / "b") == 0
    assert f"{JOB_DIR}/pkg/program" not in fake.pushed


def test_main_reports_missing_files(tmp_path: Path, monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]) -> None:
    """Missing build outputs are reported before the device is used."""
    files = make_files(tmp_path)
    files.mksquashfs.unlink()
    monkeypatch.setattr(tc002_install.LocalFiles, "from_build", staticmethod(lambda: files))

    assert tc002_install.main(["install"]) == 1
    assert str(files.mksquashfs) in capsys.readouterr().err


def test_main_starts_adb_server_first(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    """The adb server is started before the first device command."""
    cmds: list[list[str]] = []

    def runner(cmd: list[str]) -> tuple[int, str]:
        """Record a command line and stop the command after it.

        Args:
            cmd: Command line.

        Returns:
            tuple[int, str]: Exit code and output.
        """
        cmds.append(cmd)

        return (0, "* daemon started successfully") if len(cmds) == 1 else (1, "no device")

    monkeypatch.setattr(tc002_install.LocalFiles, "from_build", staticmethod(lambda: make_files(tmp_path)))
    monkeypatch.setattr(tc002_install, "Device", lambda serial: Device(serial, runner))

    assert tc002_install.main(["status"]) == 1
    assert cmds[0] == ["adb", "start-server"]
    assert len(cmds) > 1


def test_main_reports_adb_start_failure(tmp_path: Path, monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]) -> None:
    """A failing adb start ends the command with a message and the error exit code."""
    cmds: list[list[str]] = []

    def runner(cmd: list[str]) -> tuple[int, str]:
        """Record a command line and fail.

        Args:
            cmd: Command line.

        Returns:
            tuple[int, str]: Exit code and output.
        """
        cmds.append(cmd)

        return 1, "adb: not found"

    monkeypatch.setattr(tc002_install.LocalFiles, "from_build", staticmethod(lambda: make_files(tmp_path)))
    monkeypatch.setattr(tc002_install, "Device", lambda serial: Device(serial, runner))

    assert tc002_install.main(["status"]) == 1
    assert cmds == [["adb", "start-server"]]
    assert "adb could not be started: adb: not found" in capsys.readouterr().err


def test_restore_failure_repeats_its_options(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    """A restore, which failed after the flash started, prints its own command again, with --force if it was given."""
    backup_file = tmp_path / "tc002-res-ccc4b2442641-20261220.bin"
    backup_file.write_bytes(IMAGE)
    backup_file.with_suffix(".json").write_bytes(META.encode("utf-8"))
    statuses = [
        job_status("restore", step="wait-client", wait="backup-pushed"),
        job_status("restore", "failed", "flash", flash="started", pristine="1", error="flash-failed", message="Writing res failed."),
    ]
    fake = FakeJobDevice(statuses)
    inputs = tc002_install.JobInputs(make_files(tmp_path), restore_backup=backup_file)
    inputs.force = True

    assert tc002_install.run_job(Device(None, fake), "restore", ["--force"], inputs) == 1
    assert f'tc002_install.py restore "{backup_file}" --force' in capsys.readouterr().err


def test_status_recognises_dry_run(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    """A followed install, which ends after starting the services again, is reported as dry run with the job log."""
    statuses = [
        job_status("install", step="check-image"),
        job_status("install", step="check-image"),
        job_status("install", step="start-services"),
        job_status("install", "done", "done"),
    ]
    fake = FakeJobDevice(statuses)
    fake.before = None

    assert tc002_install.status(Device(None, fake), make_files(tmp_path), tmp_path / "b") == 0
    out = capsys.readouterr().out
    assert "Dry run" in out
    assert "listing of the new image" in out
