"""Build the supervisor, the bootstrap library and the filesystem archive for the Ulanzi TC002.

Besides Pixelix the device needs two small artifacts, which are built with the
same Zig as Pixelix after the program was linked: the static supervisor
executable and the freestanding bootstrap shared library, which has no
dependency to any other library.

The filesystem archive data.tar is the content of the data folder for the web
filesystem update. It is built from the final data folder, after the configure
pre script copied the plugin and service web files into it.

Author: Andreas Merkle <web@blue-andi.de>
"""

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
from __future__ import annotations

import glob
import os
import re
import subprocess
import sys
from typing import Any

from pathlib import Path

from tc002_fsarchive import build_archive
from toolchain_zig import ZIG_CPU, ensure_zig, link_flags

################################################################################
# Variables
################################################################################

# Directory of the supervisor sources.
_SUPERVISOR_DIR: str = "lib/Tc002Supervisor/src"

# Directory of the Tc002Core sources.
_CORE_DIR: str = "lib/Tc002Core/src"

# Directory of the HalTc002 sources. Only the units in _HAL_SOURCES are used, the others need Arduino.
_HAL_DIR: str = "lib/HalTc002/src"

# Source of the bootstrap library.
_BOOT_SOURCE: str = "lib/Tc002Boot/src/PixelixBoot.c"

# Tc002Core units, which the supervisor uses. They need only the C++ standard library.
_CORE_SOURCES: tuple[str, ...] = (
    "SupervisorPolicy.cpp",
    "TarReader.cpp",
    "ManifestKeys.cpp",
    "DataMerger.cpp",
    "ElfCheck.cpp",
    "MemWatchPolicy.cpp",
    "UploadStager.cpp",
    "JobStatus.cpp",
    "JobPolicy.cpp",
    "JobSequence.cpp",
    "ResImagePlan.cpp",
    "ResRules.cpp",
    "BackupMeta.cpp",
    "DeviceText.cpp",
    "Sha256.cpp",
    "UsbCheckSchedule.cpp",
)

# HalTc002 units, which the supervisor uses. They need only the C++ standard library and POSIX.
_HAL_SOURCES: tuple[str, ...] = ("LinuxFileOps.cpp",)

# Headers of the HalTc002 units, which the supervisor uses.
_HAL_HEADERS: tuple[str, ...] = ("LinuxFileOps.h",)

# Directory of the Utilities sources. Only the units in _UTILITIES_SOURCES are used, the others need Arduino.
_UTILITIES_DIR: str = "lib/Utilities/src"

# Utilities units, which the supervisor uses (via DataMerger). They need only the C standard library.
_UTILITIES_SOURCES: tuple[str, ...] = ("ProtectedPath.cpp",)

# Headers of the Utilities units, which the supervisor uses.
_UTILITIES_HEADERS: tuple[str, ...] = ("ProtectedPath.h",)

# Target of the bootstrap library: it is loaded by the glibc based host process of the device.
_BOOT_TARGET: str = "arm-linux-gnueabihf"

# File name of the supervisor.
SUPERVISOR_NAME: str = "supervisor"

# File name of the bootstrap library.
BOOT_LIBRARY_NAME: str = "libpixelix-boot.so"

# File name of the filesystem archive.
FSARCHIVE_NAME: str = "data.tar"

# Filesystem content folder.
_DATA_DIR: str = "data"

# Scripts, which build the filesystem archive and its manifest.
_FSARCHIVE_SCRIPTS: tuple[str, ...] = ("scripts/tc002_fsarchive.py", "scripts/tc002_run.py")

# Preprocessor definition of the program version, which scripts/get_git_rev.py adds to the build flags.
_VERSION_DEFINE: str = "SW_VERSION"

# Preprocessor definition of the version in the supervisor (lib/Tc002Supervisor/src/SupervisorVersion.h).
_SUPERVISOR_VERSION_DEFINE: str = "PIXELIX_VERSION"

# A version, which is passed to the supervisor: the characters of DeviceText::normalizeVersion() and at most 64 of them.
_VERSION_PATTERN: re.Pattern[str] = re.compile(r"[A-Za-z0-9._:+-]{1,64}")

################################################################################
# Classes
################################################################################

################################################################################
# Functions
################################################################################


def supervisor_sources(project_dir: str) -> list[str]:
    """Get the source files of the supervisor.

    Args:
        project_dir: Project root directory.

    Returns:
        list[str]: Sources of the supervisor and the Tc002Core, HalTc002 and Utilities units it uses.
    """
    own_sources = sorted(glob.glob(os.path.join(project_dir, _SUPERVISOR_DIR, "*.cpp")))
    core_sources = [os.path.join(project_dir, _CORE_DIR, name) for name in _CORE_SOURCES]
    hal_sources = [os.path.join(project_dir, _HAL_DIR, name) for name in _HAL_SOURCES]
    utilities_sources = [os.path.join(project_dir, _UTILITIES_DIR, name) for name in _UTILITIES_SOURCES]

    return own_sources + core_sources + hal_sources + utilities_sources


def supervisor_command(python_exe: str, sources: list[str], includes: list[str], output: str, version: str = "") -> list[str]:
    """Get the command, which builds the static supervisor.

    Args:
        python_exe: Path to the Python interpreter, which has Zig installed.
        sources: Source files.
        includes: Include directories.
        output: Path of the executable.
        version: Pixelix version, which the supervisor reports; empty for none.

    Returns:
        list[str]: Command with its arguments.
    """
    command = [python_exe, "-m", "ziglang", "c++", "-std=c++17", "-fno-exceptions", "-fno-rtti"]

    command += [f"-I{include}" for include in includes]

    if version:
        command += [f'-D{_SUPERVISOR_VERSION_DEFINE}="{version}"']

    command += sources
    command += link_flags()
    command += ["-o", output]

    return command


def boot_library_command(python_exe: str, source: str, output: str, defines: list[str] | None = None) -> list[str]:
    """Get the command, which builds the freestanding bootstrap library.

    Args:
        python_exe: Path to the Python interpreter, which has Zig installed.
        source: Source file.
        output: Path of the shared library.
        defines: Preprocessor definitions, each is passed as -D<entry>.

    Returns:
        list[str]: Command with its arguments.
    """
    command = [python_exe, "-m", "ziglang", "cc", "-target", _BOOT_TARGET, f"-mcpu={ZIG_CPU}"]

    command += ["-shared", "-fPIC", "-nostdlib", "-ffreestanding", "-fno-stack-protector", "-fvisibility=hidden", "-Os", "-s"]
    # No ARM exception index: it would import the unwinder personality routines of the compiler runtime.
    command += ["-fno-unwind-tables", "-fno-asynchronous-unwind-tables"]
    command += ["-Wl,--hash-style=both", "-Wl,-z,defs"]
    command += [f"-I{_CORE_DIR}"]
    command += [f"-D{define}" for define in (defines or [])]
    command += [source, "-o", output]

    return command


def _run(command: list[str], project_dir: str) -> None:
    """Print and run a command, and fail if it fails.

    Args:
        command: Command with its arguments.
        project_dir: Working directory.

    Returns:
        None.
    """
    print(subprocess.list2cmdline(command))
    subprocess.run(command, cwd=project_dir, check=True)


def build_supervisor(python_exe: str, project_dir: str, output: str, version: str = "") -> None:
    """Build the static supervisor.

    Args:
        python_exe: Path to the Python interpreter, which has Zig installed.
        project_dir: Project root directory.
        output: Path of the executable.
        version: Pixelix version, which the supervisor reports; empty for none.

    Returns:
        None.
    """
    sources = [os.path.relpath(source, project_dir) for source in supervisor_sources(project_dir)]

    _run(supervisor_command(python_exe, sources, [_CORE_DIR, _HAL_DIR, _UTILITIES_DIR], output, version), project_dir)


def build_version(build_flags: list[Any]) -> str:
    """Get the program version of the build flags (-DSW_VERSION=<version> of scripts/get_git_rev.py).

    Args:
        build_flags: Build flags; an entry may hold several flags separated by white space.

    Returns:
        str: Version, or empty if there is none or it has characters, which the supervisor does not accept.
    """
    prefix = f"-D{_VERSION_DEFINE}="
    version = ""

    for entry in build_flags:
        for flag in str(entry).split():
            if flag.startswith(prefix):
                version = flag[len(prefix):].strip('"')

    if _VERSION_PATTERN.fullmatch(version) is None:
        version = ""

    return version


def build_boot_library(python_exe: str, project_dir: str, output: str) -> None:
    """Build the bootstrap library.

    Args:
        python_exe: Path to the Python interpreter, which has Zig installed.
        project_dir: Project root directory.
        output: Path of the shared library.

    Returns:
        None.
    """
    _run(boot_library_command(python_exe, _BOOT_SOURCE, output), project_dir)


def supervisor_dependencies(project_dir: str) -> list[str]:
    """Get all files, which the supervisor depends on.

    Args:
        project_dir: Project root directory.

    Returns:
        list[str]: Sources and headers of the supervisor and the Tc002Core, HalTc002 and Utilities units it uses.
    """
    headers = glob.glob(os.path.join(project_dir, _SUPERVISOR_DIR, "*.h")) + glob.glob(os.path.join(project_dir, _CORE_DIR, "*.h"))
    headers += [os.path.join(project_dir, _HAL_DIR, name) for name in _HAL_HEADERS]
    headers += [os.path.join(project_dir, _UTILITIES_DIR, name) for name in _UTILITIES_HEADERS]

    return supervisor_sources(project_dir) + sorted(headers)


def boot_library_dependencies(project_dir: str) -> list[str]:
    """Get all files, which the bootstrap library depends on.

    Args:
        project_dir: Project root directory.

    Returns:
        list[str]: Source and the headers of Tc002Core, e.g. BootPolicy.h.
    """
    return [os.path.join(project_dir, _BOOT_SOURCE)] + sorted(glob.glob(os.path.join(project_dir, _CORE_DIR, "*.h")))


def fsarchive_dependencies(project_dir: str) -> list[str]:
    """Get all files, which the filesystem archive depends on.

    Args:
        project_dir: Project root directory.

    Returns:
        list[str]: Files of the data folder and the scripts, which build the archive.
    """
    data_dir = Path(project_dir) / _DATA_DIR
    files = sorted(str(path) for path in data_dir.rglob("*") if path.is_file())

    return files + [os.path.join(project_dir, script) for script in _FSARCHIVE_SCRIPTS]


def _supervisor_action(target: Any, source: Any, env: Any) -> None:  # pylint: disable=unused-argument
    """SCons action, which builds the supervisor.

    Args:
        target: Targets of the action.
        source: Sources of the action.
        env: SCons build environment.

    Returns:
        None.
    """
    build_supervisor(sys.executable, env.subst("$PROJECT_DIR"), str(target[0].abspath), build_version(env.get("BUILD_FLAGS", [])))


def _boot_library_action(target: Any, source: Any, env: Any) -> None:  # pylint: disable=unused-argument
    """SCons action, which builds the bootstrap library.

    Args:
        target: Targets of the action.
        source: Sources of the action.
        env: SCons build environment.

    Returns:
        None.
    """
    build_boot_library(sys.executable, env.subst("$PROJECT_DIR"), str(target[0].abspath))


def _fsarchive_action(target: Any, source: Any, env: Any) -> None:  # pylint: disable=unused-argument
    """SCons action, which builds the filesystem archive.

    Args:
        target: Targets of the action.
        source: Sources of the action.
        env: SCons build environment.

    Returns:
        None.
    """
    output = str(target[0].abspath)

    print(f"Build the filesystem archive {output}")
    build_archive(Path(env.subst("$PROJECT_DIR")) / _DATA_DIR, Path(output))


def _quiet(target: Any, source: Any, env: Any) -> str:  # pylint: disable=unused-argument
    """Get the SCons output of an action, which prints its commands itself.

    Args:
        target: Targets of the action.
        source: Sources of the action.
        env: SCons build environment.

    Returns:
        str: Empty string.
    """
    return ""


def setup_extras(build_env: Any) -> None:
    """Declare the supervisor and the bootstrap library as targets, which the program depends on.

    The supervisor is built with the program version of the build flags, so
    it can tell the version of the installation it pushes.

    The filesystem archive is a default target of its own: the program does
    not depend on it, so a change in the data folder does not relink the
    program. Its sources are the files of the data folder, therefore SCons
    rebuilds it when the content of a file changes or a file is added or
    removed, and it builds it after the configure pre script completed the
    data folder.

    Args:
        build_env: SCons build environment.

    Returns:
        None.
    """
    project_dir = build_env.subst("$PROJECT_DIR")
    program = build_env.File("$BUILD_DIR/${PROGNAME}$PROGSUFFIX")
    # The version is a source too, so a new version rebuilds the supervisor.
    version = build_env.Value(build_version(build_env.get("BUILD_FLAGS", [])))

    supervisor = build_env.Command(
        f"$BUILD_DIR/{SUPERVISOR_NAME}", supervisor_dependencies(project_dir) + [version], build_env.Action(_supervisor_action, _quiet)
    )
    boot_library = build_env.Command(
        f"$BUILD_DIR/{BOOT_LIBRARY_NAME}", boot_library_dependencies(project_dir), build_env.Action(_boot_library_action, _quiet)
    )

    build_env.Depends(program, supervisor + boot_library)

    fsarchive = build_env.Command(
        f"$BUILD_DIR/{FSARCHIVE_NAME}", fsarchive_dependencies(project_dir), build_env.Action(_fsarchive_action, _quiet)
    )
    build_env.Default(fsarchive)

################################################################################
# Main
################################################################################


# The module is imported by the tests too, where no SCons environment exists.
if "SCons" in sys.modules:
    # pylint: disable=undefined-variable
    Import("env")  # type: ignore

    ensure_zig(sys.executable)
    setup_extras(env)  # type: ignore
