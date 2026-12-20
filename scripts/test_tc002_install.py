"""Tests of the TC002 install script."""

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
import hashlib
import json
import struct
from pathlib import Path

import pytest

import tc002_device as tc002_install_device
import tc002_install

###############################################################################
# Variables
###############################################################################

# Stock EasyUI.cfg of the TC002 (tabs, no line feed at the end).
STOCK_CFG = (
    '{\n\t"baud":"115200",\n\t"rotateTouch":0,\n\t"startupLibPath":"/res/lib/libzkgui.so",\n'
    '\t"languageCode":"zh_CN",\n\t"resPath":"/res/ui/"\n}'
)

# MAC address of the fake device.
MAC = "cc:c4:b2:44:26:41"

# Listing of the stock res partition (unsquashfs -lln).
STOCK_LISTING = """Parallel unsquashfs: Using 1 processor
6 inodes (4 blocks) to write

drwxrwx--- 1000/1000                80 2026-11-13 10:59 squashfs-root
drwxrwx--- 1000/1000                33 2026-11-13 10:59 squashfs-root/etc
-rwxrwx--- 1000/1000               318 2026-11-13 10:59 squashfs-root/etc/EasyUI.cfg
drwxrwx--- 1000/1000                80 2026-11-13 10:59 squashfs-root/lib
-rwxrwx--- 1000/1000           8287376 2026-11-13 10:09 squashfs-root/lib/libzkgui.so
lrwxrwxrwx 1000/1000                 9 2026-11-13 10:09 squashfs-root/lib/link.so -> libzkgui.so
"""

# Listing of the rebuilt image.
NEW_LISTING = STOCK_LISTING + (
    "-rwxrwx--- 1000/1000               318 2026-12-20 10:59 squashfs-root/etc/EasyUI-ulanzi.cfg\n"
    "-rwxrwx--- 1000/1000              2508 2026-12-20 10:59 squashfs-root/lib/libpixelix-boot.so\n"
)

# Commands of the recovery after a dry run or a failure before the flash.
# Output of a successful mksquashfs and the summary of its memory watch.
MKSQUASHFS_OUTPUT = "Parallel mksquashfs: Using 1 processor\r\nCreating 4.0 filesystem on /data/pixelix/install/new.bin\r\n"
MEMWATCH_OK = "memwatch: min-available-kib=9112 killed=0 exit=0\r\n"

RECOVERY = ["rm -rf /tmp/pixelix/install /data/pixelix/install"] + [
    f"setprop ctl.start {name}" for name in ("logd", "zkdaemon", "zkdisp", "hciattach", "zkswe")
]

###############################################################################
# Classes
###############################################################################


class FakeAdb:
    """Fake adb layer: answers shell commands by substring and records all commands."""

    def __init__(self, image: bytes, responses: dict[str, tuple[int, str]] | None = None, pulls: dict[str, bytes] | None = None) -> None:
        """Create the fake.

        Args:
            self: The fake.
            image: Content of the res partition, returned by a pull of the MTD device.
            responses: Substring of a shell command -> (exit code, output), first match wins.
            pulls: Device path -> content for pulls of other files.

        Returns:
            None.
        """
        self.image = image
        self.responses = responses if responses is not None else {}
        self.pulls = pulls if pulls is not None else {}
        self.cmds: list[list[str]] = []

    def __call__(self, cmd: list[str]) -> tuple[int, str]:
        """Run a command.

        Args:
            self: The fake.
            cmd: adb command line.

        Returns:
            tuple[int, str]: Exit code and output.
        """
        self.cmds.append(cmd)
        result = (0, "")

        if "pull" in cmd:
            remote = cmd[-2]
            content = self.image if remote.startswith("/dev/mtd") else self.pulls.get(remote)

            if content is None:
                result = (1, "remote object does not exist")
            else:
                Path(cmd[-1]).write_bytes(content)
        elif "shell" in cmd:
            text = cmd[-1]
            rc_marker = "; echo __RC__$?"
            command = text.removesuffix(rc_marker)
            result = (0, "")

            for key, response in self.responses.items():
                if key in command:
                    result = response
                    break

            if text.endswith(rc_marker):
                result = (0, f"{result[1]}\r\n__RC__{result[0]}\r\n")

        return result

    def shell_commands(self) -> list[str]:
        """List the shell commands.

        Args:
            self: The fake.

        Returns:
            list[str]: Shell command texts.
        """
        return [cmd[-1].removesuffix("; echo __RC__$?") for cmd in self.cmds if "shell" in cmd]


###############################################################################
# Functions
###############################################################################


def make_image(bytes_used: int = 3153946, mkfs_time: int = 1782000000) -> bytes:
    """Create a fake res partition with a squashfs superblock.

    Args:
        bytes_used: Used bytes in the superblock.
        mkfs_time: Creation time in the superblock.

    Returns:
        bytes: Partition content of 8 MiB.
    """
    header = b"hsqs" + struct.pack("<I", 0x1F5) + struct.pack("<I", mkfs_time) + bytes(28) + struct.pack("<Q", bytes_used)
    return header + bytes(tc002_install.RES_SIZE - len(header))


def make_paths(tmp_path: Path) -> tc002_install.LocalFiles:
    """Create fake build outputs.

    Args:
        tmp_path: Temporary directory.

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
        path.write_bytes(b"\x7fELF" + path.name.encode("utf-8"))

    files.data_dir.mkdir()
    return files


def device_responses(unsquashfs_rc: int = 0, mem_available_kib: int = 20000) -> dict[str, tuple[int, str]]:
    """Create the answers of a healthy, pristine device.

    Args:
        unsquashfs_rc: Exit code of the listing of res.
        mem_available_kib: MemAvailable before and after the build.

    Returns:
        dict[str, tuple[int, str]]: Responses for FakeAdb.
    """
    return {
        "supervisor memwatch": (0, MKSQUASHFS_OUTPUT + MEMWATCH_OK),
        "getprop ro.product.model": (0, "Zkswe_SSD21X_SPINOR\r\n"),
        "cat /proc/mounts": (0, "/dev/block/mtdblock3 /res squashfs ro,noatime 0 0\r\n"),
        "cat /sys/class/net/wlan0/address": (0, MAC + "\r\n"),
        "getprop init.svc.zkswe": (0, "stopped\r\n"),
        "df /tmp": (0, "Filesystem 1024-blocks Used Available Use% Mounted on\r\ntmpfs 16504 1184 15320 7% /tmp\r\n"),
        "df /data": (0, "Filesystem 1024-blocks Used Available Use% Mounted on\r\nmtd:data 8192 1576 6616 19% /data\r\n"),
        "cat /proc/meminfo": (0, f"MemAvailable: {mem_available_kib} kB\r\n"),
        "-lln /dev/block/mtdblock3": (unsquashfs_rc, STOCK_LISTING if unsquashfs_rc == 0 else "listing failed"),
        "-lln /data/pixelix/install/new.bin": (0, NEW_LISTING),
        "ps": (0, "    1 0         1944 S    /sbin/init\r\r\n 2001 0         9000 R    /tmp/pixelix/install/mksquashfs /res\r\r\n"),
        "ls -l /data/pixelix/install/new.bin": (0, "-rw-r--r--    1 0        0          3158016 Dec 20 10:59 x\r\n"),
    }


def with_overrides(overrides: dict[str, tuple[int, str]]) -> dict[str, tuple[int, str]]:
    """Create the answers of a healthy device with some answers replaced; the overrides are matched first.

    Args:
        overrides: Substring of a shell command -> (exit code, output).

    Returns:
        dict[str, tuple[int, str]]: Responses for FakeAdb.
    """
    responses = dict(overrides)

    for key, value in device_responses().items():
        responses.setdefault(key, value)

    return responses


def test_patch_easyui_cfg_keeps_other_bytes() -> None:
    """Only the value of startupLibPath changes, everything else stays byte for byte."""
    patched = tc002_install.patch_easyui_cfg(STOCK_CFG, "/res/lib/libpixelix-boot.so")

    assert patched == STOCK_CFG.replace("/res/lib/libzkgui.so", "/res/lib/libpixelix-boot.so")
    assert tc002_install.patch_easyui_cfg(patched, "/res/lib/libpixelix-boot.so") == patched
    spaced = '{ "startupLibPath" : "/a.so" ,\r\n"x":1}'
    assert tc002_install.patch_easyui_cfg(spaced, "/b.so") == '{ "startupLibPath" : "/b.so" ,\r\n"x":1}'


def test_patch_easyui_cfg_missing_key_raises() -> None:
    """A configuration without startupLibPath (or with two) is rejected."""
    with pytest.raises(ValueError):
        tc002_install.patch_easyui_cfg('{"baud":"115200"}', "/res/lib/libpixelix-boot.so")

    with pytest.raises(ValueError):
        tc002_install.patch_easyui_cfg('{"startupLibPath":"/a","startupLibPath":"/b"}', "/c")


def test_is_pristine_cfg() -> None:
    """Only the stock startup library counts as pristine."""
    assert tc002_install.is_pristine_cfg(STOCK_CFG)
    assert not tc002_install.is_pristine_cfg(tc002_install.patch_easyui_cfg(STOCK_CFG, "/res/lib/libpixelix-boot.so"))
    assert not tc002_install.is_pristine_cfg('{"baud":"115200"}')


def test_backup_name() -> None:
    """The backup is named after the MAC without colons and the date."""
    assert tc002_install.backup_name("CC:C4:B2:44:26:41", "20261220") == "tc002-res-ccc4b2442641-20261220.bin"


def test_backup_meta() -> None:
    """The side file holds MAC, SHA-256 and the pristine flag."""
    meta = json.loads(tc002_install.backup_meta(MAC, "ab" * 32, True))

    assert meta["mac"] == MAC
    assert meta["sha256"] == "ab" * 32
    assert meta["pristine"] is True


def test_check_restore_rejects_non_pristine() -> None:
    """A backup taken with Pixelix installed is refused."""
    meta = json.loads(tc002_install.backup_meta(MAC, "00" * 32, False))

    assert tc002_install.check_restore(meta, MAC, False) is not None


def test_check_restore_rejects_other_mac() -> None:
    """A backup of another device is refused, the MAC is compared case insensitive."""
    meta = json.loads(tc002_install.backup_meta(MAC, "00" * 32, True))

    assert tc002_install.check_restore(meta, "cc:c4:b2:44:26:42", False) is not None
    assert tc002_install.check_restore(meta, MAC.upper(), False) is None


def test_check_restore_force() -> None:
    """--force accepts a foreign or non-pristine backup."""
    meta = json.loads(tc002_install.backup_meta(MAC, "00" * 32, False))

    assert tc002_install.check_restore(meta, "00:11:22:33:44:55", True) is None


def test_squashfs_info() -> None:
    """Used bytes and creation time are read from the superblock, other data is rejected."""
    info = tc002_install.squashfs_info(make_image(4097, 1234))

    assert info is not None
    assert (info.bytes_used, info.mkfs_time, info.image_size) == (4097, 1234, 8192)
    assert tc002_install.squashfs_info(bytes(64)) is None
    assert tc002_install.squashfs_info(b"hsqs") is None


def test_parse_listing() -> None:
    """The long listing gives path, mode, owner and size, the root is an empty path."""
    entries = tc002_install.parse_listing(STOCK_LISTING)

    assert set(entries) == {"", "etc", "etc/EasyUI.cfg", "lib", "lib/libzkgui.so", "lib/link.so"}
    assert entries["lib/libzkgui.so"] == tc002_install.ListingEntry("-rwxrwx---", "1000/1000", 8287376)
    assert entries["lib/link.so"].mode.startswith("l")


def test_compare_listings() -> None:
    """Stock entries must keep mode and owner, the new entries must be owned by 1000/1000."""
    old = tc002_install.parse_listing(STOCK_LISTING)
    new = tc002_install.parse_listing(NEW_LISTING)

    assert not tc002_install.compare_listings(old, new)
    renamed = STOCK_LISTING.replace("squashfs-root/lib/link.so", "squashfs-root/x")
    foreign_new = NEW_LISTING.replace("1000/1000              2508", "0/0              2508")
    changed_stock = NEW_LISTING.replace("1000/1000           8287376", "0/0           8287376")

    assert tc002_install.compare_listings(old, tc002_install.parse_listing(renamed))
    assert tc002_install.compare_listings(old, tc002_install.parse_listing(foreign_new))
    assert tc002_install.compare_listings(old, tc002_install.parse_listing(changed_stock))


def test_parse_ls_mode_and_size() -> None:
    """Permission bits and size are read from ls -ln."""
    line = "-rwxrwx---    1 1000     1000       8287376 Nov 13 10:09 /res/lib/libzkgui.so"

    assert tc002_install.parse_ls_mode(line) == 0o770
    assert tc002_install.parse_ls_size(line) == 8287376
    assert tc002_install.parse_ls_mode("-rwxr-xr-x 1 0 0 5 Jan 1 1970 x") == 0o755
    assert tc002_install.parse_ls_mode("ls: x: No such file or directory") is None
    assert tc002_install.parse_ls_size("garbage") is None


def test_unique_backup_path_never_overwrites(tmp_path: Path) -> None:
    """An existing backup of the same day gets a numbered sibling."""
    first = tc002_install.unique_backup_path(tmp_path, "tc002-res-x-20261220.bin")
    first.write_bytes(b"a")
    second = tc002_install.unique_backup_path(tmp_path, "tc002-res-x-20261220.bin")

    assert first.name == "tc002-res-x-20261220.bin"
    assert second.name == "tc002-res-x-20261220-1.bin"


def test_install_refuses_without_verified_backup(tmp_path: Path) -> None:
    """If res does not unpack, there is no backup file and no flash-write."""
    fake = FakeAdb(make_image(), device_responses(unsquashfs_rc=1))
    device = tc002_install.Device(None, fake)
    backup_dir = tmp_path / "backups"

    with pytest.raises(tc002_install.InstallError):
        tc002_install.install(device, make_paths(tmp_path), backup_dir, False)

    assert not any("flash-write" in text for text in fake.shell_commands())
    assert not list(backup_dir.glob("*.bin"))


def test_install_refuses_unequal_reads(tmp_path: Path) -> None:
    """Two reads of the partition, which differ, give no backup and no flash-write."""
    fake = FakeAdb(make_image(), device_responses())
    images = iter([make_image(), make_image(bytes_used=5)])
    original = fake.__call__

    def flaky(cmd: list[str]) -> tuple[int, str]:
        """Return another image on the second read.

        Args:
            cmd: adb command line.

        Returns:
            tuple[int, str]: Exit code and output.
        """
        if ("pull" in cmd) and cmd[-2].startswith("/dev/mtd"):
            fake.image = next(images)

        return original(cmd)

    device = tc002_install.Device(None, flaky)

    with pytest.raises(tc002_install.InstallError):
        tc002_install.install(device, make_paths(tmp_path), tmp_path / "backups", False)

    assert not any("flash-write" in text for text in fake.shell_commands())
    assert not list((tmp_path / "backups").glob("*.bin"))


def test_install_dry_run_never_writes(tmp_path: Path) -> None:
    """A dry run builds and checks the image, keeps the backup, but neither flashes nor touches /data/pixelix."""
    image = make_image()
    fake = FakeAdb(image, device_responses(), {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})
    device = tc002_install.Device("SER", fake)
    backup_dir = tmp_path / "backups"

    assert tc002_install.install(device, make_paths(tmp_path), backup_dir, True) == 0

    texts = fake.shell_commands()
    pushes = [cmd[-1] for cmd in fake.cmds if "push" in cmd]
    backups = list(backup_dir.glob("*.bin"))

    assert all(cmd[:3] == ["adb", "-s", "SER"] for cmd in fake.cmds)
    assert not any(("flash-write" in text) or ("reboot" in text) or ("boot-attempts" in text) for text in texts)
    assert not any(target.startswith("/data") for target in pushes)
    build = next(text for text in texts if "mksquashfs /res /data/pixelix/install/new.bin -comp xz -b 128K -noappend" in text)
    assert build.endswith(" -e etc/EasyUI.cfg"), "mksquashfs takes all arguments after -e as excludes"
    assert '-p "etc/EasyUI.cfg f 770 1000 1000 cat /tmp/pixelix/install/EasyUI.cfg"' in build
    assert '-p "etc/EasyUI-ulanzi.cfg f 770 1000 1000 cat /tmp/pixelix/install/EasyUI-ulanzi.cfg"' in build
    assert '-p "lib/libpixelix-boot.so f 770 1000 1000 cat /tmp/pixelix/install/libpixelix-boot.so"' in build
    assert not any(target.startswith("/tmp/pixelix/install/tree") for target in pushes)
    assert texts.index("setprop ctl.stop zkswe") < texts.index("setprop ctl.start zkswe")
    assert "setprop ctl.start hciattach" in texts
    assert any(text.startswith("rm -rf /tmp/pixelix/install /data/pixelix/install") for text in texts[-6:])
    assert len(backups) == 1
    assert backups[0].name == "tc002-res-ccc4b2442641-" + backups[0].name.rsplit("-", 1)[1]
    meta = json.loads(backups[0].with_suffix(".json").read_text(encoding="utf-8"))
    assert meta == {"mac": MAC, "sha256": hashlib.sha256(image).hexdigest(), "pristine": True}
    assert not list(backup_dir.glob("*.part"))


def test_install_rejects_modified_res(tmp_path: Path) -> None:
    """A res, which is neither stock nor a Pixelix installation, is not rebuilt."""
    cfg = STOCK_CFG.replace("/res/lib/libzkgui.so", "/res/lib/other.so")
    fake = FakeAdb(make_image(), device_responses(), {"/res/etc/EasyUI.cfg": cfg.encode("utf-8")})

    with pytest.raises(tc002_install.InstallError):
        tc002_install.install(tc002_install.Device(None, fake), make_paths(tmp_path), tmp_path / "b", False)

    assert not any(("-comp xz" in text) or ("flash-write" in text) for text in fake.shell_commands())


def test_backup_only_keeps_device_untouched(tmp_path: Path) -> None:
    """The backup command writes the backup and restarts the stock app, without building an image."""
    fake = FakeAdb(make_image(), device_responses(), {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})

    assert tc002_install.backup(tc002_install.Device(None, fake), make_paths(tmp_path), tmp_path / "b") == 0

    texts = fake.shell_commands()
    assert not any(("-comp xz" in text) or ("flash-write" in text) for text in texts)
    assert "setprop ctl.start zkswe" in texts
    assert len(list((tmp_path / "b").glob("*.bin"))) == 1


def test_restore_checks_hash_before_device(tmp_path: Path) -> None:
    """A backup, whose SHA-256 differs from its side file, is refused before any device command."""
    backup_file = tmp_path / "tc002-res-ccc4b2442641-20261220.bin"
    backup_file.write_bytes(make_image())
    backup_file.with_suffix(".json").write_text(tc002_install.backup_meta(MAC, "00" * 32, True), encoding="utf-8")
    fake = FakeAdb(make_image(), device_responses())

    with pytest.raises(tc002_install.InstallError):
        tc002_install.restore(tc002_install.Device(None, fake), make_paths(tmp_path), backup_file, False, False)

    assert not fake.cmds


def test_install_flashes_after_push_and_reboots(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    """A real install pushes Pixelix and resets the counter before the flash, then reboots without starting the stock app."""
    responses = device_responses()
    responses["ls -l /data/pixelix/install/new.bin"] = (0, "-rw-r--r-- 1 0 0 3162112 Dec 20 10:59 x\r\n")
    fake = FakeAdb(make_image(), responses, {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})
    synced: list[str | None] = []
    monkeypatch.setattr(tc002_install, "sync_data", lambda serial, data_dir: synced.append(serial) or 0)

    assert tc002_install.install(tc002_install.Device(None, fake), make_paths(tmp_path), tmp_path / "b", False) == 0

    texts = fake.shell_commands()
    flash = next(i for i, text in enumerate(texts) if "flash-write /data/pixelix/install/new.bin /dev/mtd/mtd3" in text)
    pushes = [cmd[-1] for cmd in fake.cmds if "push" in cmd]

    assert synced == [None]
    assert {"/data/pixelix/bin/supervisor", "/data/pixelix/bin/program"} <= set(pushes)
    assert next(i for i, text in enumerate(texts) if "echo 0 > /data/pixelix/state/boot-attempts" in text) < flash
    assert texts[-1] == "reboot"
    assert "setprop ctl.start zkswe" not in texts


def test_restore_writes_and_verifies(tmp_path: Path) -> None:
    """A pristine backup of the same device is written, read back and the device reboots."""
    image = make_image()
    backup_file = tmp_path / "tc002-res-ccc4b2442641-20261220.bin"
    backup_file.write_bytes(image)
    backup_file.with_suffix(".json").write_text(tc002_install.backup_meta(MAC, hashlib.sha256(image).hexdigest(), True), encoding="utf-8")
    fake = FakeAdb(image, device_responses())

    assert tc002_install.restore(tc002_install.Device(None, fake), make_paths(tmp_path), backup_file, False, False) == 0

    texts = fake.shell_commands()
    assert any("flash-write /tmp/pixelix/install/res.bin /dev/mtd/mtd3" in text for text in texts)
    assert not any("rm -rf /data/pixelix" in text for text in texts)
    assert texts[-1] == "reboot"


def test_failed_build_still_recovers(tmp_path: Path) -> None:
    """A failing step removes the install folders and starts the stopped services again."""
    responses = {"mksquashfs /res": (1, "out of memory\r\nmemwatch: min-available-kib=9000 killed=0 exit=1\r\n")}
    responses = with_overrides(responses)
    fake = FakeAdb(make_image(), responses, {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})

    with pytest.raises(tc002_install.InstallError, match="exit code 1"):
        tc002_install.install(tc002_install.Device(None, fake), make_paths(tmp_path), tmp_path / "b", True)

    texts = fake.shell_commands()
    assert texts[-6:] == RECOVERY


def test_recover_retries_failed_steps(monkeypatch: pytest.MonkeyPatch) -> None:
    """A recovery step, whose shell got no answer, is repeated; the later steps run anyway."""
    answers = iter([(0, "error: closed"), (0, "__RC__0\r\n")])
    cmds: list[list[str]] = []

    def flaky(cmd: list[str]) -> tuple[int, str]:
        """Fail the first removal, answer all others.

        Args:
            cmd: adb command line.

        Returns:
            tuple[int, str]: Exit code and output.
        """
        cmds.append(cmd)
        return next(answers) if "rm -rf" in cmd[-1] else (0, "__RC__0\r\n")

    monkeypatch.setattr(tc002_install_device.time, "sleep", lambda _seconds: None)

    assert not tc002_install_device.recover_device(tc002_install.Device(None, flaky), "/tmp/pixelix/install")
    assert [cmd[-1].split(";")[0] for cmd in cmds] == [
        "rm -rf /tmp/pixelix/install",
        "rm -rf /tmp/pixelix/install",
        "setprop ctl.start logd",
        "setprop ctl.start zkdaemon",
        "setprop ctl.start zkdisp",
        "setprop ctl.start hciattach",
        "setprop ctl.start zkswe",
    ]


def test_recover_reports_lost_device(monkeypatch: pytest.MonkeyPatch) -> None:
    """If adb never answers, every step is tried three times and reported."""
    monkeypatch.setattr(tc002_install_device.time, "sleep", lambda _seconds: None)
    calls: list[list[str]] = []

    failed = tc002_install_device.recover_device(tc002_install.Device(None, lambda cmd: calls.append(cmd) or (1, "error: closed")), "/x")

    assert len(failed) == 6
    assert len(calls) == 18


def test_low_memory_kills_the_build(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    """If the memory watch on the device killed mksquashfs, nothing is pushed or flashed and the services run again."""
    killed = (125, MKSQUASHFS_OUTPUT + "memwatch: min-available-kib=3900 killed=1 exit=-9\r\n")
    fake = FakeAdb(make_image(), with_overrides({"supervisor memwatch": killed}), {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})

    with pytest.raises(tc002_install.InstallError, match="killed by the memory watch"):
        tc002_install.install(tc002_install.Device(None, fake), make_paths(tmp_path), tmp_path / "b", False)

    texts = fake.shell_commands()
    pushes = [cmd[-1] for cmd in fake.cmds if "push" in cmd]
    assert not any("flash-write" in text for text in texts)
    assert not any(text.startswith("kill") for text in texts)
    assert not any(target.startswith("/data") for target in pushes)
    assert texts[-6:] == RECOVERY
    assert "MemAvailable before/lowest during/after the build: 20000/3900/20000 KiB." in capsys.readouterr().out


def test_missing_memwatch_summary_aborts(tmp_path: Path) -> None:
    """Without the summary line of the memory watch (e.g. adb lost) the install is aborted before any flash."""
    responses = with_overrides({"supervisor memwatch": (255, "error: closed")})
    fake = FakeAdb(make_image(), responses, {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})

    with pytest.raises(tc002_install.InstallError, match="without its summary"):
        tc002_install.install(tc002_install.Device(None, fake), make_paths(tmp_path), tmp_path / "b", False)

    texts = fake.shell_commands()
    assert not any("flash-write" in text for text in texts)
    assert texts[-6:] == RECOVERY


def test_build_runs_under_device_memwatch(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    """mksquashfs runs in one adb shell under the supervisor memory watch, MemAvailable is read once before and after."""
    fake = FakeAdb(make_image(), device_responses(), {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})

    assert tc002_install.install(tc002_install.Device(None, fake), make_paths(tmp_path), tmp_path / "b", True) == 0

    texts = fake.shell_commands()
    builds = [i for i, text in enumerate(texts) if "mksquashfs /res" in text]
    assert len(builds) == 1
    build = builds[0]
    assert texts[build].startswith("/tmp/pixelix/install/supervisor memwatch 4096 -- /tmp/pixelix/install/mksquashfs /res ")
    assert texts[build - 1] == "cat /proc/meminfo"
    assert texts[build + 1] == "cat /proc/meminfo"
    assert texts.count("cat /proc/meminfo") == 2
    assert "MemAvailable before/lowest during/after the build: 20000/9112/20000 KiB." in capsys.readouterr().out


def test_parse_memwatch_summary() -> None:
    """The summary line of the memory watch is found after the output of the command."""
    summary = tc002_install_device.parse_memwatch_summary("Parallel mksquashfs\nmemwatch: min-available-kib=7536 killed=0 exit=0\n__x")
    assert summary == tc002_install_device.MemWatchSummary(min_available_kib=7536, killed=False, result=0)

    summary = tc002_install_device.parse_memwatch_summary("memwatch: min-available-kib=-1 killed=1 exit=-9\n")
    assert summary == tc002_install_device.MemWatchSummary(min_available_kib=None, killed=True, result=-9)

    summary = tc002_install_device.parse_memwatch_summary("memwatch: min-available-kib=-1 killed=0 exit=127")
    assert summary == tc002_install_device.MemWatchSummary(min_available_kib=None, killed=False, result=127)

    assert tc002_install_device.parse_memwatch_summary("error: closed") is None
    assert tc002_install_device.parse_memwatch_summary("") is None
    assert tc002_install_device.parse_memwatch_summary("x memwatch: min-available-kib=1 killed=0 exit=0") is None
    assert tc002_install_device.parse_memwatch_summary("memwatch: min-available-kib=1 killed=2 exit=0") is None
    assert tc002_install_device.parse_memwatch_summary("memwatch: min-available-kib=1 killed=0") is None


def test_memwatch_command() -> None:
    """The memory watch runs the command with the supervisor in the install folder."""
    command = tc002_install_device.memwatch_command(4096, "/tmp/pixelix/install/mksquashfs /res /x")
    assert command == "/tmp/pixelix/install/supervisor memwatch 4096 -- /tmp/pixelix/install/mksquashfs /res /x"


def test_low_memory_before_the_build(tmp_path: Path) -> None:
    """With too little memory before the build, mksquashfs is not started."""
    fake = FakeAdb(make_image(), device_responses(mem_available_kib=5000), {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})

    with pytest.raises(tc002_install.InstallError, match="MemAvailable"):
        tc002_install.install(tc002_install.Device(None, fake), make_paths(tmp_path), tmp_path / "b", True)

    assert not any("mksquashfs /res" in text for text in fake.shell_commands())


def test_parse_meminfo_kib() -> None:
    """MemAvailable is read from /proc/meminfo."""
    assert tc002_install_device.parse_meminfo_kib("MemFree: 984 kB\nMemAvailable: 17200 kB\n", "MemAvailable") == 17200
    assert tc002_install_device.parse_meminfo_kib("error: closed", "MemAvailable") is None


def test_reinstall_replaces_boot_lib(tmp_path: Path) -> None:
    """On a reinstall the old bootstrap library is excluded and EasyUI-ulanzi.cfg of /res is kept."""
    responses = device_responses()
    responses["-lln /dev/block/mtdblock3"] = (0, NEW_LISTING)
    cfg = tc002_install.patch_easyui_cfg(STOCK_CFG, tc002_install.BOOT_LIB_PATH)
    fake = FakeAdb(make_image(), responses, {"/res/etc/EasyUI.cfg": cfg.encode("utf-8")})

    assert tc002_install.install(tc002_install.Device(None, fake), make_paths(tmp_path), tmp_path / "b", True) == 0

    build = next(text for text in fake.shell_commands() if "mksquashfs /res" in text)
    assert build.endswith(" -e etc/EasyUI.cfg lib/libpixelix-boot.so")
    assert "EasyUI-ulanzi.cfg f" not in build
    assert "-mkfs-time 1782000000" in build
    meta = json.loads(next((tmp_path / "b").glob("*.json")).read_text(encoding="utf-8"))
    assert meta["pristine"] is False


def real_install(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch, responses: dict[str, tuple[int, str]]
) -> tuple[FakeAdb, Exception | None]:
    """Run a real (not dry) install against a fake device.

    Args:
        tmp_path: Temporary directory.
        monkeypatch: Pytest monkeypatch, replaces the data push.
        responses: Responses of the fake device.

    Returns:
        tuple[FakeAdb, Exception | None]: The fake and the raised InstallError or None.
    """
    fake = FakeAdb(make_image(), responses, {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})
    monkeypatch.setattr(tc002_install, "sync_data", lambda serial, data_dir: 0)
    error: Exception | None = None

    try:
        tc002_install.install(tc002_install.Device(None, fake), make_paths(tmp_path), tmp_path / "b", False)
    except tc002_install.InstallError as exc:
        error = exc

    return fake, error


@pytest.mark.parametrize(
    "key, response",
    [
        ("ls -l /data/pixelix/install/new.bin", (0, "-rw-r--r-- 1 0 0 8392704 Dec 20 10:59 x\r\n")),
        ("-lln /data/pixelix/install/new.bin", (0, STOCK_LISTING)),
        ("-lln /data/pixelix/install/new.bin", (0, NEW_LISTING.replace("1000/1000              2508", "0/0              2508"))),
    ],
    ids=["too-big", "lacks-entries", "wrong-owner"],
)
def test_bad_image_is_never_flashed(tmp_path: Path, monkeypatch: pytest.MonkeyPatch, key: str, response: tuple[int, str]) -> None:
    """An image, which is too big, lacks an entry or changes ownership, is neither flashed nor is Pixelix pushed."""
    responses = {key: response}
    responses = with_overrides(responses)
    fake, error = real_install(tmp_path, monkeypatch, responses)
    texts = fake.shell_commands()

    assert error is not None
    assert not any("flash-write" in text for text in texts)
    assert not any(cmd[-1].startswith("/data") for cmd in fake.cmds if "push" in cmd)
    assert texts[-1] == "setprop ctl.start zkswe"


def test_identical_image_skips_flash(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    """An image identical to the current res is not flashed, Pixelix is pushed and the device reboots."""
    fake, error = real_install(tmp_path, monkeypatch, device_responses())
    texts = fake.shell_commands()

    assert error is None
    assert any("flash-verify /data/pixelix/install/new.bin /dev/mtd/mtd3" in text for text in texts)
    assert not any("flash-write" in text for text in texts)
    assert texts[-1] == "reboot"


def test_failed_flash_keeps_apps_stopped(tmp_path: Path, monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]) -> None:
    """After a failed flash nothing is started, and the hint names the quoted backup path and warns about install and reboot."""
    responses = {"flash-write": (1, "verification failed"), "ls -l /data/pixelix/install/new.bin": (0, "-rw-r--r-- 1 0 0 3162112 x\r\n")}
    responses = with_overrides(responses)
    fake, error = real_install(tmp_path, monkeypatch, responses)
    texts = fake.shell_commands()
    err = capsys.readouterr().err
    backup_file = next((tmp_path / "b").glob("*.bin"))

    assert error is not None
    assert not any(text.startswith("setprop ctl.start") or (text == "reboot") for text in texts)
    assert texts[-1] == "rm -rf /tmp/pixelix/install /data/pixelix/install"
    assert f'restore "{backup_file}"' in err
    assert "--force" not in err
    assert "do not run install again" in err.lower()
    assert "do not reboot" in err.lower()


def test_interrupted_flash_keeps_apps_stopped(tmp_path: Path, monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]) -> None:
    """Ctrl+C during the flash gives the restore hint too and starts nothing."""
    responses = {"ls -l /data/pixelix/install/new.bin": (0, "-rw-r--r-- 1 0 0 3162112 Dec 20 x\r\n")}
    responses = with_overrides(responses)
    fake = FakeAdb(make_image(), responses, {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})
    original = fake.__call__

    def interrupted(cmd: list[str]) -> tuple[int, str]:
        """Raise Ctrl+C at the flash.

        Args:
            cmd: adb command line.

        Returns:
            tuple[int, str]: Exit code and output.
        """
        result = original(cmd)

        if "flash-write" in cmd[-1]:
            raise KeyboardInterrupt

        return result

    monkeypatch.setattr(tc002_install, "sync_data", lambda serial, data_dir: 0)

    with pytest.raises(KeyboardInterrupt):
        tc002_install.install(tc002_install.Device(None, interrupted), make_paths(tmp_path), tmp_path / "b", False)

    assert not any(text.startswith("setprop ctl.start") for text in fake.shell_commands())
    assert "restore" in capsys.readouterr().err


def test_install_stops_display_for_the_build(tmp_path: Path) -> None:
    """The image build runs with zkdisp stopped, a dry run starts it again before the stock app."""
    fake = FakeAdb(make_image(), device_responses(), {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})

    assert tc002_install.install(tc002_install.Device(None, fake), make_paths(tmp_path), tmp_path / "b", True) == 0

    texts = fake.shell_commands()
    build = next(i for i, text in enumerate(texts) if "mksquashfs /res" in text)
    assert texts.index("setprop ctl.stop zkdisp") < build
    assert texts.index("setprop ctl.start zkdisp") < texts.index("setprop ctl.start zkswe")
    assert "setprop ctl.stop wpa_supplicant" not in texts


def test_backup_of_other_device_is_not_reused(tmp_path: Path) -> None:
    """A backup with the same content but another MAC gets an own backup and side file."""
    image = make_image()
    backup_dir = tmp_path / "b"
    backup_dir.mkdir()
    other = backup_dir / "tc002-res-001122334455-20261219.bin"
    other.write_bytes(image)
    meta = tc002_install.backup_meta("00:11:22:33:44:55", hashlib.sha256(image).hexdigest(), True)
    other.with_suffix(".json").write_text(meta, encoding="utf-8")
    fake = FakeAdb(image, device_responses(), {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})

    files = make_paths(tmp_path)

    assert tc002_install.backup(tc002_install.Device(None, fake), files, backup_dir) == 0

    own = list(backup_dir.glob("tc002-res-ccc4b2442641-*.bin"))
    assert len(own) == 1
    assert json.loads(own[0].with_suffix(".json").read_text(encoding="utf-8"))["mac"] == MAC

    assert tc002_install.backup(tc002_install.Device(None, fake), files, backup_dir) == 0
    assert len(list(backup_dir.glob("*.bin"))) == 2


def make_backup(tmp_path: Path, mac: str = MAC, pristine: bool = True) -> Path:
    """Create a backup file with its side file.

    Args:
        tmp_path: Temporary directory.
        mac: MAC in the side file.
        pristine: Pristine flag in the side file.

    Returns:
        Path: Backup file.
    """
    image = make_image()
    backup_file = tmp_path / "tc002-res-ccc4b2442641-20261220.bin"
    backup_file.write_bytes(image)
    meta = tc002_install.backup_meta(mac, hashlib.sha256(image).hexdigest(), pristine)
    backup_file.with_suffix(".json").write_text(meta, encoding="utf-8")
    return backup_file


def test_restore_refuses_non_pristine_without_device(tmp_path: Path) -> None:
    """A non-pristine backup is refused without any device command."""
    fake = FakeAdb(make_image(), device_responses())

    with pytest.raises(tc002_install.InstallError, match="pristine"):
        tc002_install.restore(tc002_install.Device(None, fake), make_paths(tmp_path), make_backup(tmp_path, pristine=False), False, False)

    assert not fake.cmds


def test_restore_refuses_other_mac(tmp_path: Path) -> None:
    """A backup of another device is refused after reading the device only."""
    fake = FakeAdb(make_image(), device_responses())

    with pytest.raises(tc002_install.InstallError, match="belongs to"):
        foreign = make_backup(tmp_path, mac="00:11:22:33:44:55")
        tc002_install.restore(tc002_install.Device(None, fake), make_paths(tmp_path), foreign, False, False)

    texts = fake.shell_commands()
    assert texts == ["getprop ro.product.model", "cat /proc/mounts", "cat /sys/class/net/wlan0/address"]
    assert not any("push" in cmd for cmd in fake.cmds)


def test_restore_read_back_mismatch(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    """If res differs from the backup after the flash, the restore fails with the hint and starts nothing."""
    fake = FakeAdb(make_image(bytes_used=5000), device_responses())
    backup_file = make_backup(tmp_path)

    with pytest.raises(tc002_install.InstallError, match="differs"):
        tc002_install.restore(tc002_install.Device(None, fake), make_paths(tmp_path), backup_file, False, False)

    texts = fake.shell_commands()
    assert any("flash-write" in text for text in texts)
    assert not any(text.startswith("setprop ctl.start") or (text == "reboot") for text in texts)
    assert f'restore "{backup_file}"' in capsys.readouterr().err


def test_data_space_checked_before_push(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    """Without room on /data for program and supervisor (plus 1 MiB reserve) update pushes nothing there and starts the apps again."""
    df_output = "Filesystem 1024-blocks Used Available Use% Mounted on\r\nmtd:data 8192 7192 1000 88% /data\r\n"
    fake = FakeAdb(make_image(), with_overrides({"df /data": (0, df_output)}))
    synced: list[str | None] = []
    monkeypatch.setattr(tc002_install, "sync_data", lambda serial, data_dir: synced.append(serial) or 0)

    with pytest.raises(tc002_install.InstallError, match="for program and supervisor: 1000 KiB free"):
        tc002_install.update(tc002_install.Device(None, fake), make_paths(tmp_path))

    assert not any(cmd[-1].startswith("/data") for cmd in fake.cmds if "push" in cmd)
    assert not synced
    assert fake.shell_commands()[-1] == "setprop ctl.start zkswe"


def test_watch_refuses_unknown_memory(tmp_path: Path) -> None:
    """If MemAvailable can not be read before the build, mksquashfs is not started."""
    responses = {"cat /proc/meminfo": (0, "error: closed")}
    responses = with_overrides(responses)
    fake = FakeAdb(make_image(), responses, {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})

    with pytest.raises(tc002_install.InstallError, match="MemAvailable"):
        tc002_install.install(tc002_install.Device(None, fake), make_paths(tmp_path), tmp_path / "b", True)

    assert not any("mksquashfs /res" in text for text in fake.shell_commands())


def test_image_is_built_in_data(tmp_path: Path) -> None:
    """The new image is written to /data/pixelix/install, which is removed afterwards with the /tmp folder."""
    fake = FakeAdb(make_image(), device_responses(), {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})

    assert tc002_install.install(tc002_install.Device(None, fake), make_paths(tmp_path), tmp_path / "b", True) == 0

    texts = fake.shell_commands()
    build = next(i for i, text in enumerate(texts) if "mksquashfs /res" in text)
    assert "/res /data/pixelix/install/new.bin " in texts[build]
    assert texts.index("mkdir -p /data/pixelix/install") < build
    assert texts[-6] == "rm -rf /tmp/pixelix/install /data/pixelix/install"


def test_build_needs_space_in_data(tmp_path: Path) -> None:
    """Without 4.5 MiB free on /data the image is not built and the services run again."""
    responses = with_overrides({"df /data": (0, "mtd:data 8192 4000 4000 49% /data\r\n")})
    fake = FakeAdb(make_image(), responses, {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})

    with pytest.raises(tc002_install.InstallError, match="/data"):
        tc002_install.install(tc002_install.Device(None, fake), make_paths(tmp_path), tmp_path / "b", True)

    texts = fake.shell_commands()
    assert not any("mksquashfs /res" in text for text in texts)
    assert texts[-6:] == RECOVERY


def test_build_refused_below_12_mib(tmp_path: Path) -> None:
    """The build needs 12 MiB MemAvailable before it starts: 12000 KiB refuse it and the services run again."""
    fake = FakeAdb(make_image(), device_responses(mem_available_kib=12000), {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})

    with pytest.raises(tc002_install.InstallError, match="MemAvailable"):
        tc002_install.install(tc002_install.Device(None, fake), make_paths(tmp_path), tmp_path / "b", True)

    assert not any("mksquashfs /res" in text for text in fake.shell_commands())
    assert fake.shell_commands()[-6:] == RECOVERY


def test_restore_needs_memory(tmp_path: Path) -> None:
    """With less than 16 MiB MemAvailable the backup is not pushed, nothing is written and the services run again."""
    fake = FakeAdb(make_image(), device_responses(mem_available_kib=12000))

    with pytest.raises(tc002_install.InstallError, match="Not enough memory"):
        tc002_install.restore(tc002_install.Device(None, fake), make_paths(tmp_path), make_backup(tmp_path), False, False)

    texts = fake.shell_commands()
    assert texts.index("setprop ctl.stop zkdisp") < texts.index("cat /proc/meminfo")
    assert not any(cmd[-1].endswith("res.bin") for cmd in fake.cmds if "push" in cmd)
    assert not any("flash-write" in text for text in texts)
    assert texts[-1] == "setprop ctl.start zkswe"


def test_build_stops_memory_services(tmp_path: Path) -> None:
    """The image build stops zkdisp, zkdaemon and logd (checked with getprop), but never wpa_supplicant."""
    fake = FakeAdb(make_image(), device_responses(), {"/res/etc/EasyUI.cfg": STOCK_CFG.encode("utf-8")})

    assert tc002_install.install(tc002_install.Device(None, fake), make_paths(tmp_path), tmp_path / "b", True) == 0

    texts = fake.shell_commands()
    build = next(i for i, text in enumerate(texts) if "mksquashfs /res" in text)

    for name in ("zkswe", "hciattach", "zkdisp", "zkdaemon", "logd"):
        assert texts.index(f"setprop ctl.stop {name}") < texts.index(f"getprop init.svc.{name}") < build

    assert not any("wpa_supplicant" in text for text in texts)


def test_stop_waits_for_services(monkeypatch: pytest.MonkeyPatch) -> None:
    """A service, which does not stop, aborts with its name."""
    monkeypatch.setattr(tc002_install_device.time, "sleep", lambda _seconds: None)
    fake = FakeAdb(make_image(), {"getprop init.svc.logd": (0, "running\r\n")})

    with pytest.raises(tc002_install.InstallError, match="logd"):
        tc002_install_device.stop_apps(tc002_install.Device(None, fake), tc002_install_device.BUILD_SERVICES)


def test_failed_flash_leaves_memory_services_stopped(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    """After a failed flash neither zkdaemon nor logd nor any other service is started."""
    fake, error = real_install(tmp_path, monkeypatch, with_overrides({"flash-write": (1, "failed"), "flash-verify": (1, "differs")}))

    assert error is not None
    assert not any(text.startswith("setprop ctl.start") for text in fake.shell_commands())
