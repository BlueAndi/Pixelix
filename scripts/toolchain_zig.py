"""Cross compile with Zig for the Ulanzi TC002.

The Ulanzi TC002 runs Linux on an ARM Cortex-A7. The application is built
with the host stack of the native environment, but cross compiled with Zig to
a static executable against musl, so it runs on the device without any shared
library of its root filesystem. Zig is installed as Python package, therefore
every tool is called via "python -m ziglang <tool>".

The native platform of PlatformIO selects gcc and g++ in its builder script,
which runs after this pre script. Therefore the Tool() method of the
environment is wrapped, so the Zig compilers are applied again after the gcc
and g++ tools were loaded.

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

import subprocess
import sys
from typing import Any

################################################################################
# Variables
################################################################################

# Zig version, which is used to build. It is pinned to get reproducible builds.
ZIG_VERSION: str = "0.17.1"

# Target triple of the Ulanzi TC002: 32-bit ARM, Linux, musl with hard float.
ZIG_TARGET: str = "arm-linux-musleabihf"

# CPU of the Ulanzi TC002.
ZIG_CPU: str = "cortex_a7"

# Target operating system, which the library build scripts evaluate.
_TARGET_OS: str = "linux"

# SCons tools, after which the Zig compilers must be applied again.
_COMPILER_TOOLS: tuple[str, ...] = ("gcc", "g++")

################################################################################
# Classes
################################################################################

################################################################################
# Functions
################################################################################


def zig_command(python_exe: str, tool: str) -> str:
    """Get the command line, which calls a Zig tool.

    Args:
        python_exe: Path to the Python interpreter, which has Zig installed.
        tool: Zig tool, e.g. "cc", "c++", "ar" or "ranlib".

    Returns:
        Command line with the quoted Python interpreter path.
    """
    return f'"{python_exe}" -m ziglang {tool}'


def target_flags() -> list[str]:
    """Get the compiler and linker flags, which select the target.

    Returns:
        Target and CPU flags.
    """
    return ["-target", ZIG_TARGET, f"-mcpu={ZIG_CPU}"]


def optimization_flags() -> list[str]:
    """Get the optimization flags for compiling and linking.

    Without an optimization flag Zig builds in its debug mode with the
    undefined behaviour sanitizer, which results in a binary of about 12 MB
    instead of about 1.6 MB. The device /tmp is a tmpfs, which counts against
    the RAM of 36 MB. Zig builds its bundled libc++ with the optimization of
    the link step, therefore the flag is passed to the linker too.

    Returns:
        list[str]: Optimization flags.
    """
    return ["-Os"]


def link_flags() -> list[str]:
    """Get the linker flags.

    The binary is linked static and stripped: the device /tmp is a 16 MiB
    tmpfs and symbols are not needed on the device.

    Returns:
        list[str]: Linker flags.
    """
    return target_flags() + optimization_flags() + ["-static", "-s"]


def ensure_zig(python_exe: str) -> None:
    """Install the pinned Zig version with pip, if it is not available.

    Args:
        python_exe: Path to the Python interpreter, which shall have Zig installed.

    Returns:
        None.
    """
    result = subprocess.run([python_exe, "-m", "ziglang", "version"], capture_output=True, text=True, check=False)

    if (0 != result.returncode) or (ZIG_VERSION != result.stdout.strip()):
        print(f"Install Zig {ZIG_VERSION}.")
        subprocess.run([python_exe, "-m", "pip", "install", f"ziglang=={ZIG_VERSION}"], check=True)


def _apply_compilers(build_env: Any, python_exe: str) -> None:
    """Replace the compilers and binary tools of the environment with Zig.

    Args:
        build_env: SCons build environment.
        python_exe: Path to the Python interpreter, which has Zig installed.

    Returns:
        None.
    """
    build_env.Replace(
        CC=zig_command(python_exe, "cc"),
        CXX=zig_command(python_exe, "c++"),
        AR=zig_command(python_exe, "ar"),
        RANLIB=zig_command(python_exe, "ranlib"),
        LINK=zig_command(python_exe, "c++"),
    )


def setup_toolchain(build_env: Any, python_exe: str) -> None:
    """Set up the Zig cross toolchain in the SCons environment.

    Args:
        build_env: SCons build environment.
        python_exe: Path to the Python interpreter, which has Zig installed.

    Returns:
        None.
    """
    original_tool = build_env.Tool

    def tool_with_zig(tool_env: Any, tool: Any, *args: Any, **kwargs: Any) -> Any:
        """Load a SCons tool and keep the Zig compilers afterwards.

        Args:
            tool_env: SCons environment, which loads the tool.
            tool: Name of the tool or the tool itself.
            args: Further positional arguments of Tool().
            kwargs: Further keyword arguments of Tool().

        Returns:
            Result of the original Tool() method.
        """
        result = original_tool.__func__(tool_env, tool, *args, **kwargs)

        if tool in _COMPILER_TOOLS:
            _apply_compilers(tool_env, python_exe)

        return result

    build_env.AddMethod(tool_with_zig, "Tool")
    _apply_compilers(build_env, python_exe)

    build_env.Append(CCFLAGS=target_flags() + optimization_flags(), LINKFLAGS=link_flags())

    # Assembler sources are built with "zig cc" too, which targets the host
    # without the target flags. A host object in a library archive (e.g.
    # PNGdec's s3_simd_rgb565.S, whose content is ESP32 only) breaks the link.
    build_env.Append(ASFLAGS=target_flags(), ASPPFLAGS=target_flags())

    # On a Windows host SCons appends ".exe" to the program, which a Linux
    # executable does not have.
    build_env.Replace(PROGSUFFIX="")
    build_env["PIXELIX_TARGET_OS"] = _TARGET_OS

################################################################################
# Main
################################################################################


# The module is imported by the tests and by other build scripts too, where it must
# not set up the toolchain: it is only run as SCons script, not as imported module.
if ("SCons" in sys.modules) and ("toolchain_zig" != __name__):
    # pylint: disable=undefined-variable
    Import("env")  # type: ignore

    ensure_zig(sys.executable)
    # pylint: disable=undefined-variable
    setup_toolchain(env, sys.executable)  # type: ignore
