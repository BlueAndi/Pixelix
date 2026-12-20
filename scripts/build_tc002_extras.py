"""Build the supervisor and the bootstrap library for the Ulanzi TC002.

Besides Pixelix the device needs two small artifacts, which are built with the
same Zig as Pixelix after the program was linked: the static supervisor
executable and the freestanding bootstrap shared library, which has no
dependency to any other library.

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
import subprocess
import sys
from typing import Any

from toolchain_zig import ZIG_CPU, ensure_zig, link_flags

################################################################################
# Variables
################################################################################

# Directory of the supervisor sources.
_SUPERVISOR_DIR: str = "lib/Tc002Supervisor/src"

# Directory of the Tc002Core sources.
_CORE_DIR: str = "lib/Tc002Core/src"

# Source of the bootstrap library.
_BOOT_SOURCE: str = "lib/Tc002Boot/src/PixelixBoot.c"

# Tc002Core units, which the supervisor uses. They need only the C++ standard library.
_CORE_SOURCES: tuple[str, ...] = ("SupervisorPolicy.cpp", "TarReader.cpp", "ManifestKeys.cpp", "DataMerger.cpp", "ElfCheck.cpp")

# Target of the bootstrap library: it is loaded by the glibc based host process of the device.
_BOOT_TARGET: str = "arm-linux-gnueabihf"

# File name of the supervisor.
SUPERVISOR_NAME: str = "supervisor"

# File name of the bootstrap library.
BOOT_LIBRARY_NAME: str = "libpixelix-boot.so"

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
        list[str]: Sources of the supervisor and the Tc002Core units it uses.
    """
    own_sources = sorted(glob.glob(os.path.join(project_dir, _SUPERVISOR_DIR, "*.cpp")))
    core_sources = [os.path.join(project_dir, _CORE_DIR, name) for name in _CORE_SOURCES]

    return own_sources + core_sources


def supervisor_command(python_exe: str, sources: list[str], includes: list[str], output: str) -> list[str]:
    """Get the command, which builds the static supervisor.

    Args:
        python_exe: Path to the Python interpreter, which has Zig installed.
        sources: Source files.
        includes: Include directories.
        output: Path of the executable.

    Returns:
        list[str]: Command with its arguments.
    """
    command = [python_exe, "-m", "ziglang", "c++", "-std=c++17", "-fno-exceptions", "-fno-rtti"]

    command += [f"-I{include}" for include in includes]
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

    command += ["-shared", "-fPIC", "-nostdlib", "-ffreestanding", "-fno-stack-protector", "-Os", "-s", "-Wl,--hash-style=both"]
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
    print(" ".join(command))
    subprocess.run(command, cwd=project_dir, check=True)


def build_extras(python_exe: str, project_dir: str, build_dir: str) -> None:
    """Build the supervisor and the bootstrap library.

    Args:
        python_exe: Path to the Python interpreter, which has Zig installed.
        project_dir: Project root directory.
        build_dir: Build directory of the environment.

    Returns:
        None.
    """
    sources = [os.path.relpath(source, project_dir) for source in supervisor_sources(project_dir)]

    _run(supervisor_command(python_exe, sources, [_CORE_DIR], os.path.join(build_dir, SUPERVISOR_NAME)), project_dir)
    _run(boot_library_command(python_exe, _BOOT_SOURCE, os.path.join(build_dir, BOOT_LIBRARY_NAME)), project_dir)


def _post_program(target: Any, source: Any, env: Any) -> None:  # pylint: disable=unused-argument
    """SCons post action of the program target.

    Args:
        target: Targets of the action.
        source: Sources of the action.
        env: SCons build environment.

    Returns:
        None.
    """
    build_extras(sys.executable, env.subst("$PROJECT_DIR"), env.subst("$BUILD_DIR"))

################################################################################
# Main
################################################################################


# The module is imported by the tests too, where no SCons environment exists.
if "SCons" in sys.modules:
    # pylint: disable=undefined-variable
    Import("env")  # type: ignore

    ensure_zig(sys.executable)
    # pylint: disable=undefined-variable
    env.AddPostAction("$BUILD_DIR/${PROGNAME}$PROGSUFFIX", _post_program)  # type: ignore
