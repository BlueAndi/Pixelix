"""Tests of the Ulanzi TC002 release package script."""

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
import zipfile
from pathlib import Path

import pytest

import package_tc002_release as ptr

###############################################################################
# Variables
###############################################################################
BUILD_FILES: tuple[str, ...] = ("program", "supervisor", "data.tar", "libpixelix-boot.so")
TOOL_FILES: tuple[str, ...] = ("mksquashfs", "unsquashfs")

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


def create_inputs(tmp_path: Path) -> tuple[Path, Path]:
    """Create a build folder and a tools folder with all package inputs.

    Args:
        tmp_path: Temporary test directory.

    Returns:
        Build folder and tools folder.
    """
    build_dir = tmp_path / "build"
    tools_dir = tmp_path / "tools"
    licenses_dir = tools_dir / "LICENSES"
    build_dir.mkdir()
    licenses_dir.mkdir(parents=True)

    for name in BUILD_FILES:
        (build_dir / name).write_bytes(f"content of {name}".encode("utf-8"))

    for name in TOOL_FILES:
        (tools_dir / name).write_bytes(f"content of {name}".encode("utf-8"))

    (tools_dir / "SOURCES.txt").write_text("sources", encoding="utf-8")
    (licenses_dir / "squashfs-tools-COPYING").write_text("GPL", encoding="utf-8")
    (licenses_dir / "xz-COPYING.0BSD").write_text("0BSD", encoding="utf-8")

    return build_dir, tools_dir


###############################################################################
# Tests
###############################################################################


def test_package_lists_all_files_with_sha256(tmp_path: Path) -> None:
    """The package contains all files and the manifest lists them with SHA-256 and size.

    Args:
        tmp_path: Temporary test directory.

    Returns:
        None.
    """
    build_dir, tools_dir = create_inputs(tmp_path)

    archive_path = ptr.build_package("v11.2.0-rc.1", build_dir, tools_dir, tmp_path / "out")

    assert "pixelix-11.2.0-rc.1-ulanzi-tc002.zip" == archive_path.name

    with zipfile.ZipFile(archive_path) as archive:
        names = set(archive.namelist())
        manifest = json.loads(archive.read("manifest.json"))
        contents = {name: archive.read(name) for name in names}

    assert "ulanzi-tc002" == manifest["board"]
    assert "tc002-adb" == manifest["kind"]
    assert "11.2.0-rc.1" == manifest["version"]
    assert {"board", "kind", "version", "files"} == set(manifest)
    assert set(BUILD_FILES + TOOL_FILES) == {entry["name"] for entry in manifest["files"]}

    for entry in manifest["files"]:
        assert {"name", "sha256", "size"} == set(entry)
        assert hashlib.sha256(contents[entry["name"]]).hexdigest() == entry["sha256"]
        assert entry["sha256"] == entry["sha256"].lower()
        assert len(contents[entry["name"]]) == entry["size"]

    assert {
        "licenses/SOURCES.txt",
        "licenses/squashfs-tools-COPYING",
        "licenses/xz-COPYING.0BSD",
    } <= names
    assert names == {"manifest.json"} | set(BUILD_FILES + TOOL_FILES) | {name for name in names if name.startswith("licenses/")}


@pytest.mark.parametrize("missing", ["program", "data.tar", "mksquashfs", "SOURCES.txt", "LICENSES"])
def test_package_refuses_missing_file(tmp_path: Path, missing: str) -> None:
    """A missing or empty input aborts the packaging without an archive.

    Args:
        tmp_path: Temporary test directory.
        missing: Input which is removed.

    Returns:
        None.
    """
    build_dir, tools_dir = create_inputs(tmp_path)
    output_dir = tmp_path / "out"

    if missing in BUILD_FILES:
        (build_dir / missing).unlink()
    elif "LICENSES" == missing:
        for path in (tools_dir / "LICENSES").iterdir():
            path.unlink()
    else:
        (tools_dir / missing).unlink()

    with pytest.raises(ptr.PackageError):
        ptr.build_package("11.2.0", build_dir, tools_dir, output_dir)

    assert not list(output_dir.glob("*.zip"))


def test_package_refuses_empty_file(tmp_path: Path) -> None:
    """An empty build output aborts the packaging.

    Args:
        tmp_path: Temporary test directory.

    Returns:
        None.
    """
    build_dir, tools_dir = create_inputs(tmp_path)
    (build_dir / "supervisor").write_bytes(b"")

    with pytest.raises(ptr.PackageError):
        ptr.build_package("11.2.0", build_dir, tools_dir, tmp_path / "out")


def test_package_is_reproducible(tmp_path: Path) -> None:
    """Packaging the same inputs twice results in the same archive.

    Args:
        tmp_path: Temporary test directory.

    Returns:
        None.
    """
    build_dir, tools_dir = create_inputs(tmp_path)

    first = ptr.build_package("11.2.0", build_dir, tools_dir, tmp_path / "first").read_bytes()
    second = ptr.build_package("11.2.0", build_dir, tools_dir, tmp_path / "second").read_bytes()

    assert first == second


def test_main_prints_archive(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    """The command line writes the archive and prints its path; errors give exit code 1.

    Args:
        tmp_path: Temporary test directory.
        capsys: Pytest fixture capturing the output.

    Returns:
        None.
    """
    build_dir, tools_dir = create_inputs(tmp_path)
    arguments = ["--tag", "11.2.0", "--build-dir", str(build_dir), "--tools-dir", str(tools_dir), "--output-dir", str(tmp_path / "out")]

    assert 0 == ptr.main(arguments)
    assert "pixelix-11.2.0-ulanzi-tc002.zip" in capsys.readouterr().out

    (build_dir / "program").unlink()
    assert 1 == ptr.main(arguments)
