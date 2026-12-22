"""Tests of the squashfs-tools build for the Ulanzi TC002."""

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
import io
import tarfile
from collections.abc import Callable
from pathlib import Path

import pytest

import build_tc002_tools
from build_tc002_tools import SourceError, SourcePackage

###############################################################################
# Variables
###############################################################################

###############################################################################
# Classes
###############################################################################


###############################################################################
# Functions
###############################################################################


def _stub_downloader(content: bytes, calls: list[str]) -> Callable[[str, Path], None]:
    """Create a stub of the downloader, which writes fixed content and records the calls.

    Args:
        content: Content, which every download writes.
        calls: List, which receives the URL of every call.

    Returns:
        Callable[[str, Path], None]: The stub.
    """

    def downloader(url: str, destination: Path) -> None:
        """Write the fixed content instead of downloading.

        Args:
            url: URL, which would be downloaded.
            destination: File to write.

        Returns:
            None.
        """
        calls.append(url)
        destination.write_bytes(content)

    return downloader


def _tarball(top: str, files: dict[str, bytes]) -> bytes:
    """Create a gzip compressed source tarball in memory.

    Args:
        top: Top folder of the tarball, e.g. "pkg-1.0".
        files: Relative path in the top folder -> content.

    Returns:
        bytes: The tarball.
    """
    buffer = io.BytesIO()

    with tarfile.open(fileobj=buffer, mode="w:gz") as archive:
        for name, content in files.items():
            info = tarfile.TarInfo(f"{top}/{name}")
            info.size = len(content)
            archive.addfile(info, io.BytesIO(content))

    return buffer.getvalue()


def _package(content: bytes, name: str = "pkg", version: str = "1.0") -> SourcePackage:
    """Create a source package, whose checksum matches the content.

    Args:
        content: Content of the tarball.
        name: Package name.
        version: Package version.

    Returns:
        SourcePackage: The package.
    """
    return SourcePackage(
        name=name,
        version=version,
        url=f"https://example.invalid/{name}-{version}.tar.gz",
        sha256=hashlib.sha256(content).hexdigest(),
        licenses=("COPYING",),
    )


def test_tools_accepts_good_checksum(tmp_path: Path) -> None:
    """Check a tarball with the pinned checksum is extracted into a fresh folder.

    Args:
        tmp_path: Temporary folder of the test.

    Returns:
        None.
    """
    content = _tarball("pkg-1.0", {"COPYING": b"licence", "src/a.c": b"int a;"})
    calls: list[str] = []
    downloader = _stub_downloader(content, calls)

    tree = build_tc002_tools.fetch_and_extract(_package(content), tmp_path / "cache", tmp_path / "src", downloader)

    assert tmp_path / "src" / "pkg-1.0" == tree
    assert b"int a;" == (tree / "src" / "a.c").read_bytes()
    assert 1 == len(calls)


def test_tools_uses_cached_tarball(tmp_path: Path) -> None:
    """Check a verified tarball in the cache is not downloaded again.

    Args:
        tmp_path: Temporary folder of the test.

    Returns:
        None.
    """
    content = _tarball("pkg-1.0", {"COPYING": b"licence"})
    calls: list[str] = []
    downloader = _stub_downloader(content, calls)
    package = _package(content)

    build_tc002_tools.fetch_and_extract(package, tmp_path / "cache", tmp_path / "src", downloader)
    build_tc002_tools.fetch_and_extract(package, tmp_path / "cache", tmp_path / "src", downloader)

    assert 1 == len(calls)


def test_tools_rejects_bad_checksum(tmp_path: Path) -> None:
    """Check a tarball with a wrong checksum is refused and nothing is extracted.

    Args:
        tmp_path: Temporary folder of the test.

    Returns:
        None.
    """
    good = _tarball("pkg-1.0", {"COPYING": b"licence"})
    evil = _tarball("pkg-1.0", {"COPYING": b"licence", "evil.c": b"int evil;"})
    calls: list[str] = []
    downloader = _stub_downloader(evil, calls)

    with pytest.raises(SourceError):
        build_tc002_tools.fetch_and_extract(_package(good), tmp_path / "cache", tmp_path / "src", downloader)

    assert not (tmp_path / "src").exists()
    assert not list((tmp_path / "cache").iterdir())


def test_tools_reject_backdoored_xz(tmp_path: Path) -> None:
    """Check the backdoored xz versions are refused before anything is downloaded.

    Args:
        tmp_path: Temporary folder of the test.

    Returns:
        None.
    """
    for version in ("5.6.0", "5.6.1"):
        calls: list[str] = []
        downloader = _stub_downloader(b"", calls)
        package = _package(b"", "xz", version)

        with pytest.raises(SourceError):
            build_tc002_tools.check_package(package)

        with pytest.raises(SourceError):
            build_tc002_tools.fetch_and_extract(package, tmp_path / "cache", tmp_path / "src", downloader)

        assert not calls

    assert build_tc002_tools.XZ.version not in ("5.6.0", "5.6.1")
    build_tc002_tools.check_package(build_tc002_tools.XZ)


def test_tools_reject_xz_without_encoder_fix(tmp_path: Path) -> None:
    """Check an xz older than 5.8.5, which has the LZMA2 encoder data corruption, is refused.

    Args:
        tmp_path: Temporary folder of the test.

    Returns:
        None.
    """
    for version in ("5.8.1", "5.8.4", "5.4.7"):
        calls: list[str] = []

        downloader = _stub_downloader(b"", calls)

        with pytest.raises(SourceError):
            build_tc002_tools.fetch_and_extract(_package(b"", "xz", version), tmp_path / "cache", tmp_path / "src", downloader)

        assert not calls

    for version in ("5.8.5", "5.8.10", "5.10.0"):
        build_tc002_tools.check_package(_package(b"", "xz", version))


def test_tools_rejects_unpinned_checksum() -> None:
    """Check a package without a complete SHA-256 is refused.

    Returns:
        None.
    """
    package = SourcePackage(name="pkg", version="1.0", url="https://example.invalid/pkg.tar.gz", sha256="1234", licenses=())

    with pytest.raises(SourceError):
        build_tc002_tools.check_package(package)


def test_tools_rejects_path_traversal(tmp_path: Path) -> None:
    """Check a tarball, which writes outside of its folder, is refused.

    Args:
        tmp_path: Temporary folder of the test.

    Returns:
        None.
    """
    buffer = io.BytesIO()

    with tarfile.open(fileobj=buffer, mode="w:gz") as archive:
        info = tarfile.TarInfo("../outside.c")
        info.size = 1
        archive.addfile(info, io.BytesIO(b"x"))

    content = buffer.getvalue()

    with pytest.raises(SourceError):
        build_tc002_tools.fetch_and_extract(_package(content), tmp_path / "cache", tmp_path / "src", _stub_downloader(content, []))

    assert not (tmp_path / "outside.c").exists()


def test_pinned_packages() -> None:
    """Check the pinned source packages.

    Returns:
        None.
    """
    assert "4.6.1" == build_tc002_tools.SQUASHFS_TOOLS.version
    assert "5.8.5" == build_tc002_tools.XZ.version

    for package in (build_tc002_tools.SQUASHFS_TOOLS, build_tc002_tools.XZ):
        assert package.url.startswith("https://")
        assert 64 == len(package.sha256)
        build_tc002_tools.check_package(package)


def test_squashfs_supports_xz_only() -> None:
    """Check squashfs-tools is configured with the xz compressor only.

    Returns:
        None.
    """
    defines = build_tc002_tools.squashfs_defines()

    assert "XZ_SUPPORT" in defines
    assert 'COMP_DEFAULT="xz"' in defines
    for other in ("GZIP_SUPPORT", "LZMA_SUPPORT", "LZO_SUPPORT", "LZ4_SUPPORT", "ZSTD_SUPPORT"):
        assert other not in defines


def test_compile_command_is_arm(tmp_path: Path) -> None:
    """Check a source is compiled with Zig for the TC002.

    Args:
        tmp_path: Temporary folder of the test.

    Returns:
        None.
    """
    command = build_tc002_tools.compile_command("py", tmp_path / "a.c", tmp_path / "a.o", [tmp_path], ["FOO=1"])

    assert ["py", "-m", "ziglang", "cc"] == command[:4]
    assert "arm-linux-musleabihf" == command[command.index("-target") + 1]
    assert "-c" in command
    assert "-DFOO=1" in command
    assert f"-I{tmp_path}" in command
    assert str(tmp_path / "a.o") == command[command.index("-o") + 1]


def test_link_command_is_static(tmp_path: Path) -> None:
    """Check the tools are linked static and stripped.

    Args:
        tmp_path: Temporary folder of the test.

    Returns:
        None.
    """
    command = build_tc002_tools.link_command("py", [tmp_path / "a.o"], tmp_path / "liblzma.a", tmp_path / "tool")

    assert ["py", "-m", "ziglang", "cc"] == command[:4]
    assert "-static" in command
    assert "-s" in command
    assert str(tmp_path / "liblzma.a") in command
    assert str(tmp_path / "tool") == command[command.index("-o") + 1]


def test_squashfs_patch_lowers_memory_limit(tmp_path: Path) -> None:
    """Check the patch lets mksquashfs run with the 36 MB RAM of the TC002.

    Args:
        tmp_path: Temporary folder of the test.

    Returns:
        None.
    """
    header = tmp_path / "squashfs-tools" / "mksquashfs.h"
    header.parent.mkdir()
    header.write_bytes(b"/* a */\n#define SQUASHFS_LOWMEM 64\n/* b */\n")

    build_tc002_tools.apply_patches(build_tc002_tools.SQUASHFS_TOOLS, tmp_path)

    assert b"/* a */\n#define SQUASHFS_LOWMEM 16\n/* b */\n" == header.read_bytes()


def test_squashfs_patch_refuses_unexpected_source(tmp_path: Path) -> None:
    """Check a patch, whose original text is not found exactly once, fails.

    Args:
        tmp_path: Temporary folder of the test.

    Returns:
        None.
    """
    header = tmp_path / "squashfs-tools" / "mksquashfs.h"
    header.parent.mkdir()
    header.write_bytes(b"#define SQUASHFS_LOWMEM 32\n")

    with pytest.raises(SourceError):
        build_tc002_tools.apply_patches(build_tc002_tools.SQUASHFS_TOOLS, tmp_path)


def test_sources_text_names_the_modification() -> None:
    """Check SOURCES.txt names the pinned sources and the modification.

    Returns:
        None.
    """
    text = build_tc002_tools.sources_text()

    assert build_tc002_tools.SQUASHFS_TOOLS.sha256 in text
    assert build_tc002_tools.XZ.sha256 in text
    assert "SQUASHFS_LOWMEM" in text
    assert "Written offer" in text
