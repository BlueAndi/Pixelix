"""Test the build of the supervisor and the bootstrap library of the Ulanzi TC002."""

# MIT License
#
# Copyright (c) 2019 - 2026 Andreas Merkle (web@blue-andi.de)
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.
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
import re
from pathlib import Path

from build_tc002_extras import (boot_library_command, build_version, fsarchive_dependencies, supervisor_command, supervisor_dependencies,
                                supervisor_sources)

###############################################################################
# Variables
###############################################################################

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


def test_supervisor_command_is_static_arm() -> None:
    """Check the supervisor is built static for the TC002.

    Returns:
        None.
    """
    command = supervisor_command("py", ["a.cpp", "b.cpp"], ["inc"], "out")

    assert command[:4] == ["py", "-m", "ziglang", "c++"]
    assert "-static" in command
    assert "arm-linux-musleabihf" in command
    assert command[command.index("-target") + 1] == "arm-linux-musleabihf"
    assert "a.cpp" in command
    assert "b.cpp" in command
    assert "-Iinc" in command
    assert "-std=c++17" in command
    assert "-fno-exceptions" in command
    assert "-fno-rtti" in command
    assert command[command.index("-o") + 1] == "out"
    assert not [arg for arg in command if arg.startswith("-DPIXELIX_VERSION")]


def test_supervisor_command_version() -> None:
    """Check the supervisor gets the version as string literal.

    Returns:
        None.
    """
    command = supervisor_command("py", ["a.cpp"], ["inc"], "out", "v9.0.0:b")

    assert '-DPIXELIX_VERSION="v9.0.0:b"' in command


def test_build_version() -> None:
    """Check the program version is taken of the build flags of scripts/get_git_rev.py.

    Returns:
        None.
    """
    assert build_version(["-DFOO=1", "-DSW_VERSION=v9.0.0:uc:lc:b", "-DSW_REV=abc"]) == "v9.0.0:uc:lc:b"
    assert build_version(["-DFOO=1 -DSW_VERSION=v9.0.0"]) == "v9.0.0"
    assert build_version(['-DSW_VERSION="v9.0.0"']) == "v9.0.0"


def test_build_version_rejects_invalid() -> None:
    """Check no version is passed, if there is none or it has other characters.

    Returns:
        None.
    """
    assert build_version([]) == ""
    assert build_version(["-DSW_VERSION="]) == ""
    assert build_version(["-DSW_VERSION=v9;rm"]) == ""
    assert build_version(["-DSW_VERSION=" + "a" * 65]) == ""


def test_boot_library_is_freestanding() -> None:
    """Check the bootstrap library is a freestanding shared library.

    Returns:
        None.
    """
    command = boot_library_command("py", "boot.c", "out.so")

    assert command[:4] == ["py", "-m", "ziglang", "cc"]
    assert "-nostdlib" in command
    assert "-shared" in command
    assert "-ffreestanding" in command
    assert "-fPIC" in command
    assert "-fno-stack-protector" in command
    assert "-Wl,--hash-style=both" in command
    assert "-Wl,-z,defs" in command
    assert "-fvisibility=hidden" in command
    assert "-fno-unwind-tables" in command
    assert "arm-linux-gnueabihf" in command
    assert "-static" not in command
    assert "boot.c" in command
    assert command[command.index("-o") + 1] == "out.so"


def test_boot_library_defines() -> None:
    """Check the defines are passed to the compiler.

    Returns:
        None.
    """
    command = boot_library_command("py", "boot.c", "out.so", ["DRY_RUN=1"])

    assert "-DDRY_RUN=1" in command
    assert any(arg.endswith("lib/Tc002Core/src") for arg in command)


def test_boot_library_starts_usb_keeper() -> None:
    """Check the Ulanzi fallback starts the USB keeper by raw system calls only.

    The check is on the source: the library must keep including no libc header,
    so it gets no dynamic symbol (the link with -z defs fails otherwise), and
    it must use the fork, wait4 and setsid system calls of ARM EABI.

    Returns:
        None.
    """
    source = (Path(__file__).resolve().parent.parent / "lib" / "Tc002Boot" / "src" / "PixelixBoot.c").read_text(encoding="utf-8")
    includes = re.findall(r"^#include\s+<([^>]+)>", source, re.MULTILINE)

    assert sorted(includes) == ["BootPolicy.h", "stdint.h"]
    assert re.search(r"^#define SYS_FORK 2\s", source, re.MULTILINE)
    assert re.search(r"^#define SYS_WAIT4 114\s", source, re.MULTILINE)
    assert re.search(r"^#define SYS_SETSID 66\s", source, re.MULTILINE)
    assert '"usb-keeper"' in source
    assert "sysCall0(SYS_FORK)" in source
    assert "sysCall4(SYS_WAIT4," in source
    assert "sysCall0(SYS_SETSID)" in source

    start_ulanzi = re.search(r"^static void startUlanzi\([^)]*\)\n\{\n(.*?)^\}", source, re.MULTILINE | re.DOTALL)

    assert start_ulanzi is not None
    assert "startUsbKeeper(envp);" in start_ulanzi.group(1)


def test_supervisor_sources_exclude_arduino_units() -> None:
    """Check the supervisor sources contain no unit, which needs more than the standard library.

    Returns:
        None.
    """
    names = [source.replace("\\", "/").rsplit("/", 1)[-1] for source in supervisor_sources(".")]

    assert "main.cpp" in names
    core_units = ("SupervisorPolicy.cpp", "TarReader.cpp", "ManifestKeys.cpp", "DataMerger.cpp", "ElfCheck.cpp", "UsbCheckSchedule.cpp")
    job_units = (
        "JobStatus.cpp", "JobPolicy.cpp", "JobSequence.cpp", "ResImagePlan.cpp",
        "ResRules.cpp", "BackupMeta.cpp", "DeviceText.cpp", "Sha256.cpp",
    )
    for core in core_units + ("MemWatchPolicy.cpp", "UploadStager.cpp") + job_units:
        assert core in names
    assert "LinuxFileOps.cpp" in names
    assert "ProtectedPath.cpp" in names
    assert "FileUtil.cpp" not in names
    assert "NetConfigText.cpp" not in names
    assert "Board.cpp" not in names
    assert "DisplayDrv.cpp" not in names
    assert "WpaCtrlProtocol.cpp" not in names
    assert "McuSession.cpp" not in names


def test_supervisor_dependencies_contain_only_used_hal_headers() -> None:
    """Check the supervisor depends on the HalTc002 header it uses, but not on the Arduino based ones.

    Returns:
        None.
    """
    paths = [path.replace("\\", "/") for path in supervisor_dependencies(".")]

    assert any(path.endswith("lib/HalTc002/src/LinuxFileOps.h") for path in paths)
    assert any(path.endswith("lib/HalTc002/src/LinuxFileOps.cpp") for path in paths)
    assert any(path.endswith("lib/Utilities/src/ProtectedPath.h") for path in paths)
    assert not any(path.endswith("lib/HalTc002/src/Board.h") for path in paths)


def test_fsarchive_depends_on_data_files(tmp_path: Path) -> None:
    """Check the filesystem archive depends on every file of the data folder and on its scripts.

    Args:
        tmp_path: Temporary project folder.

    Returns:
        None.
    """
    (tmp_path / "data" / "js").mkdir(parents=True)
    (tmp_path / "data" / "index.html").write_text("x", encoding="utf-8")
    (tmp_path / "data" / "js" / "app.js").write_text("y", encoding="utf-8")

    dependencies = [Path(path) for path in fsarchive_dependencies(str(tmp_path))]

    assert tmp_path / "data" / "index.html" in dependencies
    assert tmp_path / "data" / "js" / "app.js" in dependencies
    assert tmp_path / "data" / "js" not in dependencies
    assert tmp_path / "scripts" / "tc002_fsarchive.py" in dependencies
    assert tmp_path / "scripts" / "tc002_run.py" in dependencies
