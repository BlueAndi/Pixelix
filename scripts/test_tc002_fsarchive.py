"""Tests of the TC002 filesystem archive builder."""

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
import tarfile
from pathlib import Path

from tc002_fsarchive import MANIFEST_ENTRY, build_archive
from tc002_run import build_manifest, serialize_manifest

###############################################################################
# Variables
###############################################################################

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


def _make_data(data_dir: Path) -> None:
    """Create a small data folder with a sub folder.

    Args:
        data_dir: Folder to create.

    Returns:
        None.
    """
    (data_dir / "js").mkdir(parents=True)
    (data_dir / "index.html").write_text("<html></html>", encoding="utf-8")
    (data_dir / "js" / "app.js").write_bytes(b"let a = 1;\n")


def test_archive_layout(tmp_path: Path) -> None:
    """Check the names, types, format and metadata of the archive entries.

    Args:
        tmp_path: Temporary folder of the test.

    Returns:
        None.
    """
    data_dir = tmp_path / "data"
    out = tmp_path / "out" / "data.tar"
    _make_data(data_dir)

    build_archive(data_dir, out)

    raw = out.read_bytes()
    assert b"ustar\x0000" == raw[257:265]

    with tarfile.open(out, "r:") as archive:
        members = archive.getmembers()

    names = [member.name for member in members]
    assert ["data", "data/index.html", "data/js", "data/js/app.js", MANIFEST_ENTRY] == names
    assert "data.manifest" == MANIFEST_ENTRY

    for member in members:
        assert 0 == member.mtime
        assert 0 == member.uid
        assert 0 == member.gid
        assert member.isdir() or member.isfile()
        assert (0o755 if member.isdir() else 0o644) == member.mode


def test_archive_file_content(tmp_path: Path) -> None:
    """Check the archive keeps the file content.

    Args:
        tmp_path: Temporary folder of the test.

    Returns:
        None.
    """
    data_dir = tmp_path / "data"
    out = tmp_path / "data.tar"
    _make_data(data_dir)

    build_archive(data_dir, out)

    with tarfile.open(out, "r:") as archive:
        member = archive.extractfile("data/js/app.js")
        assert member is not None
        assert b"let a = 1;\n" == member.read()


def test_archive_manifest_matches_run_script(tmp_path: Path) -> None:
    """Check the manifest in the archive is the one of the developer run script.

    Args:
        tmp_path: Temporary folder of the test.

    Returns:
        None.
    """
    data_dir = tmp_path / "data"
    out = tmp_path / "data.tar"
    _make_data(data_dir)

    build_archive(data_dir, out)

    with tarfile.open(out, "r:") as archive:
        member = archive.extractfile(MANIFEST_ENTRY)
        assert member is not None
        manifest = member.read().decode("utf-8")

    assert serialize_manifest(build_manifest(data_dir)) == manifest


def test_archive_is_reproducible(tmp_path: Path) -> None:
    """Check the same data folder results in the same archive.

    Args:
        tmp_path: Temporary folder of the test.

    Returns:
        None.
    """
    data_dir = tmp_path / "data"
    _make_data(data_dir)

    build_archive(data_dir, tmp_path / "a.tar")
    build_archive(data_dir, tmp_path / "b.tar")

    assert (tmp_path / "a.tar").read_bytes() == (tmp_path / "b.tar").read_bytes()
