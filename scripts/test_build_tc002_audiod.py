"""Test the build of the audio helper of the Ulanzi TC002 and its embedding into the program."""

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
import os
from pathlib import Path

from build_tc002_audiod import audiod_command, audiod_dependencies, audiod_sources, image_source, is_outdated

###############################################################################
# Variables
###############################################################################

# Project root directory.
_PROJECT_DIR: Path = Path(__file__).resolve().parent.parent

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


def test_command_targets_glibc_dynamic() -> None:
    """Check the helper is built dynamic against the glibc 2.30 of the device.

    Returns:
        None.
    """
    command = audiod_command("py", ["a.cpp", "b.cpp"], ["inc"], "out")

    assert command[:4] == ["py", "-m", "ziglang", "c++"]
    assert command[command.index("-target") + 1] == "arm-linux-gnueabihf.2.30"
    assert "-mcpu=cortex_a7" in command
    assert "-ldl" in command
    assert "-s" in command
    assert "-static" not in command
    assert "-Iinc" in command
    assert "a.cpp" in command
    assert "b.cpp" in command
    assert command[-2:] == ["-o", "out"]


def test_sources_include_shared_units() -> None:
    """Check the helper sources contain its own units and the shared Tc002Core units.

    Returns:
        None.
    """
    names = [Path(source).name for source in audiod_sources(str(_PROJECT_DIR))]

    assert "main.cpp" in names
    assert "Audiod.cpp" in names
    assert "MiAo.cpp" in names
    assert "AmpGpio.cpp" in names
    assert "AudiodProtocol.cpp" in names
    assert "SquareWave.cpp" in names


def test_dependencies_include_headers() -> None:
    """Check the dependencies contain the sources and their headers.

    Returns:
        None.
    """
    names = [Path(dependency).name for dependency in audiod_dependencies(str(_PROJECT_DIR))]

    assert "Audiod.cpp" in names
    assert "Audiod.h" in names
    assert "AudiodProtocol.h" in names
    assert "SquareWave.h" in names


def test_image_source_round_trip() -> None:
    """Check the generated source holds the bytes and the size of the image.

    Returns:
        None.
    """
    text = image_source(b"\x00\x7f\xff")

    assert '#include "AudiodImage.h"' in text
    assert "0x00, 0x7F, 0xFF" in text
    assert "AUDIOD_IMAGE_SIZE = 3U" in text
    assert "MIT License" in text


def test_image_source_keeps_array_layout() -> None:
    """Check the array is excluded from clang-format, which would put every byte on its own line.

    Returns:
        None.
    """
    text = image_source(b"")

    assert text.index("/* clang-format off */") < text.index("0x01") < text.index("/* clang-format on */")


def test_image_source_wraps_lines() -> None:
    """Check the generated source puts 16 bytes on a line.

    Returns:
        None.
    """
    text = image_source(bytes(range(17)))
    rows = [line for line in text.splitlines() if line.strip().startswith("0x")]

    assert len(rows) == 2
    assert rows[0].count("0x") == 16
    assert rows[1].count("0x") == 1


def test_is_outdated(tmp_path: Path) -> None:
    """Check an output is outdated if it is missing or older than one dependency.

    Args:
        tmp_path: Temporary directory of pytest.

    Returns:
        None.
    """
    dependency = tmp_path / "dep.cpp"
    output = tmp_path / "out"

    dependency.write_text("x", encoding="utf-8")
    assert is_outdated(str(output), [str(dependency)])

    output.write_text("y", encoding="utf-8")
    os.utime(dependency, (1000, 1000))
    os.utime(output, (2000, 2000))
    assert not is_outdated(str(output), [str(dependency)])

    os.utime(dependency, (3000, 3000))
    assert is_outdated(str(output), [str(dependency)])
