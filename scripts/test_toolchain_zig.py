"""Test the Zig cross toolchain helpers of the Ulanzi TC002 environment."""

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
import subprocess
from unittest import mock

from toolchain_zig import ZIG_VERSION, ensure_zig, link_flags, optimization_flags, setup_toolchain, target_flags, zig_command

###############################################################################
# Variables
###############################################################################

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


def test_zig_command_quotes_python() -> None:
    """Check the Python interpreter path is quoted in the Zig command.

    Returns:
        None.
    """
    assert zig_command("C:/py/python.exe", "c++") == '"C:/py/python.exe" -m ziglang c++'


def test_target_flags() -> None:
    """Check the target flags select the TC002 CPU and C library.

    Returns:
        None.
    """
    assert target_flags() == ["-target", "arm-linux-musleabihf", "-mcpu=cortex_a7"]


def test_link_flags_are_static_and_stripped() -> None:
    """Check the binary is linked static and stripped.

    Returns:
        None.
    """
    flags = link_flags()

    assert "-static" in flags
    assert "-s" in flags
    assert flags[:3] == target_flags()


def test_build_is_size_optimized() -> None:
    """Check the build is size optimized, also at the link step for libc++.

    Returns:
        None.
    """
    assert optimization_flags() == ["-Os"]
    assert "-Os" in link_flags()


def test_zig_version_is_pinned() -> None:
    """Check the Zig version is pinned.

    Returns:
        None.
    """
    assert ZIG_VERSION == "0.17.1"


def test_ensure_zig_skips_install_if_present() -> None:
    """Check no installation happens if the pinned version is present.

    Returns:
        None.
    """
    version = subprocess.CompletedProcess(args=[], returncode=0, stdout="0.17.1\n", stderr="")

    with mock.patch("toolchain_zig.subprocess.run", return_value=version) as run:
        ensure_zig("py")

    assert 1 == run.call_count


def test_ensure_zig_installs_if_missing() -> None:
    """Check the pinned version is installed with pip if Zig is missing.

    Returns:
        None.
    """
    missing = subprocess.CompletedProcess(args=[], returncode=1, stdout="", stderr="No module named ziglang")
    installed = subprocess.CompletedProcess(args=[], returncode=0, stdout="", stderr="")

    with mock.patch("toolchain_zig.subprocess.run", side_effect=[missing, installed]) as run:
        ensure_zig("py")

    assert ["py", "-m", "pip", "install", "ziglang==0.17.1"] == run.call_args_list[1].args[0]


def test_assembler_gets_the_target() -> None:
    """Check assembler sources are built for the target too, not for the host.

    A host object in a library archive breaks the link (e.g. PNGdec's
    s3_simd_rgb565.S, whose content is excluded on non-ESP32 targets).

    Returns:
        None.
    """
    build_env = mock.MagicMock()

    setup_toolchain(build_env, "py")

    appended: dict[str, list[str]] = {}

    for call in build_env.Append.call_args_list:
        for key, value in call.kwargs.items():
            appended.setdefault(key, []).extend(value)

    for key in ("CCFLAGS", "ASFLAGS", "ASPPFLAGS"):
        flags = appended.get(key, [])
        assert target_flags() == flags[:3], key
