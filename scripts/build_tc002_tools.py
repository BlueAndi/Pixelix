"""Build mksquashfs and unsquashfs for the Ulanzi TC002.

The install script rebuilds the read-only "res" squashfs of the TC002 on the
device, which needs mksquashfs and unsquashfs with xz support. The device
has none of them, therefore both are built here from pinned upstream source
tarballs as static ARM executables with the pinned Zig toolchain.

The source tarballs are verified against pinned SHA-256 values before they
are extracted. The extracted trees are untrusted input: no build script,
configure script or Makefile of them is run, only their C sources are
compiled with Zig from an explicit list. liblzma of xz is configured with
preprocessor definitions instead of its generated config.h and contains only
what squashfs-tools needs: the LZMA1/LZMA2 coders, the BCJ filters which
squashfs-tools offers and the CRC32 check, without threads.

Output in .pio/tc002-tools/:
- mksquashfs and unsquashfs
- LICENSES/ with the license texts of squashfs-tools, xz and musl
- SOURCES.txt with the source URLs, SHA-256 values and the written offer

The tools are rebuilt only if one of them is missing or the pinned sources
changed.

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

###############################################################################
# Imports
###############################################################################
from __future__ import annotations

import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import tarfile
import urllib.request
from collections.abc import Callable
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
from pathlib import Path

from toolchain_zig import ZIG_TARGET, ZIG_VERSION, ensure_zig, link_flags, optimization_flags, target_flags

###############################################################################
# Classes
###############################################################################

# Note: the classes precede the variables, because the pinned source packages are instances of them.


class SourceError(Exception):
    """A source package is refused: wrong checksum, unsafe content or a forbidden version."""


@dataclass(frozen=True)
class SourcePackage:
    """Pinned upstream source tarball.

    Attributes:
        name: Package name, the tarball has the top folder "<name>-<version>".
        version: Package version.
        url: Download URL (https).
        sha256: Expected SHA-256 of the tarball as lower case hex string.
        licenses: License files relative to the top folder, which are shipped with the tools.
    """

    name: str
    version: str
    url: str
    sha256: str
    licenses: tuple[str, ...]

    @property
    def top_folder(self) -> str:
        """Get the top folder of the tarball.

        Args:
            self: The package.

        Returns:
            str: "<name>-<version>".
        """
        return f"{self.name}-{self.version}"

    @property
    def archive_name(self) -> str:
        """Get the file name of the tarball in the download cache.

        Args:
            self: The package.

        Returns:
            str: Last path element of the URL.
        """
        return self.url.rsplit("/", 1)[-1]

###############################################################################
# Variables
###############################################################################


# Repository root, independent of the current directory.
_ROOT_DIR: Path = Path(__file__).resolve().parent.parent

# Output folder of the tools.
OUT_DIR: Path = _ROOT_DIR / ".pio" / "tc002-tools"

# Download cache of the source tarballs.
CACHE_DIR: Path = _ROOT_DIR / ".pio" / "tc002-tools-cache"

# Work folder of the build: extracted sources and object files.
WORK_DIR: Path = _ROOT_DIR / ".pio" / "tc002-tools-build"

# squashfs-tools source tarball.
# SHA-256 source: the "digest" of the release asset squashfs-tools-4.6.1.tar.gz, which GitHub
# publishes for https://github.com/plougher/squashfs-tools/releases/tag/4.6.1
# (api.github.com/repos/plougher/squashfs-tools/releases/tags/4.6.1). The same value is published
# in Buildroot package/squashfs/squashfs.hash (tag 2025.05).
SQUASHFS_TOOLS: SourcePackage = SourcePackage(
    name="squashfs-tools",
    version="4.6.1",
    url="https://github.com/plougher/squashfs-tools/releases/download/4.6.1/squashfs-tools-4.6.1.tar.gz",
    sha256="94201754b36121a9f022a190c75f718441df15402df32c2b520ca331a107511c",
    licenses=("COPYING",),
)

# xz source tarball. Never 5.6.0 or 5.6.1, these release tarballs contain a backdoor (CVE-2024-3094).
# At least 5.8.5: it fixes the LZMA2 encoder data corruption GHSA-vhhh-g38j-pr8q, mksquashfs uses the encoder.
# SHA-256 source: the "digest" of the release asset xz-5.8.5.tar.bz2, which GitHub publishes for
# https://github.com/tukaani-project/xz/releases/tag/v5.8.5 (api.github.com/repos/tukaani-project/xz/releases/tags/v5.8.5).
# The same value is published in Buildroot package/xz/xz.hash (master, "From
# https://github.com/tukaani-project/xz/releases/tag/v5.8.5"). The OpenPGP signature xz-5.8.5.tar.bz2.sig was
# verified with the key 3690C240CE51B4670D30AD1C38EE757D69184620 (Lasse Collin) of tukaani.org.
XZ: SourcePackage = SourcePackage(
    name="xz",
    version="5.8.5",
    url="https://github.com/tukaani-project/xz/releases/download/v5.8.5/xz-5.8.5.tar.bz2",
    sha256="68510a9bfaf7ab6b76d2020dcbe1500d8d242b2f5fcb1402e18d31e3b8b58273",
    licenses=("COPYING", "COPYING.0BSD"),
)

# All source packages of the tools.
PACKAGES: tuple[SourcePackage, ...] = (SQUASHFS_TOOLS, XZ)

# xz versions, whose release tarballs contain the backdoor CVE-2024-3094.
BACKDOORED_XZ_VERSIONS: tuple[str, ...] = ("5.6.0", "5.6.1")

# Lowest accepted xz version: 5.8.5 fixes the LZMA2 encoder data corruption GHSA-vhhh-g38j-pr8q.
MIN_XZ_VERSION: tuple[int, ...] = (5, 8, 5)

# Release date of squashfs-tools, which its Makefile passes to the compiler.
_SQUASHFS_DATE: str = "2023/03/25"

# Names of the built tools.
TOOL_NAMES: tuple[str, ...] = ("mksquashfs", "unsquashfs")

# Name of the source information file.
SOURCES_NAME: str = "SOURCES.txt"

# Name of the license folder.
LICENSES_NAME: str = "LICENSES"

# Timeout of a download in seconds.
_DOWNLOAD_TIMEOUT: float = 120.0

# Number of hex digits of a SHA-256.
_SHA256_HEX_LENGTH: int = 64

# Sources of mksquashfs relative to the squashfs-tools folder, see its Makefile (MKSQUASHFS_OBJS, xz, xattr).
_MKSQUASHFS_SOURCES: tuple[str, ...] = (
    "mksquashfs.c", "read_fs.c", "action.c", "swap.c", "pseudo.c", "compressor.c", "sort.c", "progressbar.c", "info.c",
    "restore.c", "process_fragments.c", "caches-queues-lists.c", "reader.c", "tar.c", "date.c",
    "xz_wrapper.c",
    "xattr.c", "read_xattrs.c", "tar_xattr.c", "pseudo_xattr.c",
)

# Sources of unsquashfs relative to the squashfs-tools folder, see its Makefile (UNSQUASHFS_OBJS, xz, xattr).
_UNSQUASHFS_SOURCES: tuple[str, ...] = (
    "unsquashfs.c", "unsquash-1.c", "unsquash-2.c", "unsquash-3.c", "unsquash-4.c", "unsquash-123.c", "unsquash-34.c",
    "unsquash-1234.c", "unsquash-12.c", "swap.c", "compressor.c", "unsquashfs_info.c", "date.c",
    "xz_wrapper.c",
    "read_xattrs.c", "unsquashfs_xattr.c",
)

# Sources of liblzma relative to the xz/src folder, see the xz CMakeLists.txt.
_LIBLZMA_SOURCES: tuple[str, ...] = (
    # Always built
    "common/tuklib_cgroup.c",
    "common/tuklib_physmem.c",
    "liblzma/check/check.c",
    "liblzma/check/crc32_fast.c",
    "liblzma/common/block_util.c",
    "liblzma/common/common.c",
    "liblzma/common/easy_preset.c",
    "liblzma/common/filter_common.c",
    "liblzma/common/hardware_physmem.c",
    "liblzma/common/index.c",
    "liblzma/common/stream_flags_common.c",
    "liblzma/common/string_conversion.c",
    "liblzma/common/vli_size.c",
    # Encoders
    "liblzma/common/alone_encoder.c",
    "liblzma/common/block_buffer_encoder.c",
    "liblzma/common/block_encoder.c",
    "liblzma/common/block_header_encoder.c",
    "liblzma/common/easy_buffer_encoder.c",
    "liblzma/common/easy_encoder.c",
    "liblzma/common/easy_encoder_memusage.c",
    "liblzma/common/filter_buffer_encoder.c",
    "liblzma/common/filter_encoder.c",
    "liblzma/common/filter_flags_encoder.c",
    "liblzma/common/index_encoder.c",
    "liblzma/common/stream_buffer_encoder.c",
    "liblzma/common/stream_encoder.c",
    "liblzma/common/stream_flags_encoder.c",
    "liblzma/common/vli_encoder.c",
    "liblzma/lzma/lzma_encoder.c",
    "liblzma/lzma/lzma_encoder_optimum_fast.c",
    "liblzma/lzma/lzma_encoder_optimum_normal.c",
    "liblzma/lzma/fastpos_table.c",
    "liblzma/lzma/lzma2_encoder.c",
    "liblzma/lz/lz_encoder.c",
    "liblzma/lz/lz_encoder_mf.c",
    "liblzma/rangecoder/price_table.c",
    "liblzma/simple/simple_encoder.c",
    # Decoders
    "liblzma/common/alone_decoder.c",
    "liblzma/common/auto_decoder.c",
    "liblzma/common/block_buffer_decoder.c",
    "liblzma/common/block_decoder.c",
    "liblzma/common/block_header_decoder.c",
    "liblzma/common/easy_decoder_memusage.c",
    "liblzma/common/file_info.c",
    "liblzma/common/filter_buffer_decoder.c",
    "liblzma/common/filter_decoder.c",
    "liblzma/common/filter_flags_decoder.c",
    "liblzma/common/index_decoder.c",
    "liblzma/common/index_hash.c",
    "liblzma/common/stream_buffer_decoder.c",
    "liblzma/common/stream_decoder.c",
    "liblzma/common/stream_flags_decoder.c",
    "liblzma/common/vli_decoder.c",
    "liblzma/lzma/lzma_decoder.c",
    "liblzma/lzma/lzma2_decoder.c",
    "liblzma/lz/lz_decoder.c",
    "liblzma/simple/simple_decoder.c",
    # Encoders and decoders
    "liblzma/lzma/lzma_encoder_presets.c",
    "liblzma/simple/simple_coder.c",
    "liblzma/simple/x86.c",
    "liblzma/simple/powerpc.c",
    "liblzma/simple/ia64.c",
    "liblzma/simple/arm.c",
    "liblzma/simple/armthumb.c",
    "liblzma/simple/sparc.c",
)

# Include folders of liblzma relative to the xz/src folder, see the xz CMakeLists.txt.
_LIBLZMA_INCLUDES: tuple[str, ...] = (
    "liblzma/api", "liblzma/common", "liblzma/check", "liblzma/lz", "liblzma/rangecoder", "liblzma/lzma",
    "liblzma/delta", "liblzma/simple", "common",
)

# Filters of liblzma: LZMA1/LZMA2 and the BCJ filters, which the xz compressor of squashfs-tools offers.
_LIBLZMA_FILTERS: tuple[str, ...] = ("LZMA1", "LZMA2", "X86", "POWERPC", "IA64", "ARM", "ARMTHUMB", "SPARC")

# Downloader: URL, destination file.
Downloader = Callable[[str, Path], None]

# Source modifications: package name -> (file relative to the top folder, original text, replacement).
# mksquashfs refuses to run with less than SQUASHFS_LOWMEM MB of physical memory, before it evaluates
# its -mem option. The TC002 has 36 MB, therefore the limit is lowered to 16 MB, which keeps a minimum
# -mem of 4 MB (SQUASHFS_LOWMEM / SQUASHFS_TAKE). Each original text must occur exactly once.
PATCHES: dict[str, tuple[tuple[str, str, str], ...]] = {
    "squashfs-tools": (("squashfs-tools/mksquashfs.h", "#define SQUASHFS_LOWMEM 64\n", "#define SQUASHFS_LOWMEM 16\n"),),
}

###############################################################################
# Functions
###############################################################################


def _version_tuple(version: str) -> tuple[int, ...]:
    """Convert a version string to a comparable tuple.

    Args:
        version: Version, e.g. "5.8.5". A non numeric part, e.g. "5.9.0alpha", counts as 0.

    Returns:
        tuple[int, ...]: Numeric parts of the version.
    """
    return tuple(int(part) if part.isdigit() else 0 for part in version.split("."))


def check_package(package: SourcePackage) -> None:
    """Refuse a source package, which must never be built.

    Args:
        package: Source package.

    Returns:
        None.

    Raises:
        SourceError: The package is a backdoored or too old xz, is not downloaded via https or has no complete SHA-256.
    """
    if ("xz" == package.name) and (package.version in BACKDOORED_XZ_VERSIONS):
        raise SourceError(f"xz {package.version} contains the backdoor CVE-2024-3094 and is refused.")

    if ("xz" == package.name) and (_version_tuple(package.version) < MIN_XZ_VERSION):
        minimum = ".".join(str(part) for part in MIN_XZ_VERSION)
        raise SourceError(f"xz {package.version} is older than {minimum}, which fixes the LZMA2 encoder data corruption, and is refused.")

    if not package.url.startswith("https://"):
        raise SourceError(f"{package.top_folder} is not downloaded via https: {package.url}")

    if (_SHA256_HEX_LENGTH != len(package.sha256)) or (package.sha256.strip("0123456789abcdef")):
        raise SourceError(f"{package.top_folder} has no valid pinned SHA-256.")


def download(url: str, destination: Path) -> None:
    """Download a file.

    Args:
        url: URL of the file.
        destination: File to write.

    Returns:
        None.
    """
    print(f"Download {url}")

    with urllib.request.urlopen(url, timeout=_DOWNLOAD_TIMEOUT) as response, destination.open("wb") as file:  # nosec B310
        shutil.copyfileobj(response, file)


def sha256_of(path: Path) -> str:
    """Calculate the SHA-256 of a file.

    Args:
        path: File.

    Returns:
        str: SHA-256 as lower case hex string.
    """
    digest = hashlib.sha256()

    with path.open("rb") as file:
        for chunk in iter(lambda: file.read(1024 * 1024), b""):
            digest.update(chunk)

    return digest.hexdigest()


def fetch(package: SourcePackage, cache_dir: Path, downloader: Downloader) -> Path:
    """Get the verified tarball of a package from the cache or download it.

    A download is written to a temporary file and moved into the cache only if
    its SHA-256 matches. A cached tarball with a wrong SHA-256 is removed.

    Args:
        package: Source package.
        cache_dir: Download cache.
        downloader: Function, which downloads a URL into a file.

    Returns:
        Path: The verified tarball.

    Raises:
        SourceError: The package is refused or the download has a wrong SHA-256.
    """
    check_package(package)

    archive = cache_dir / package.archive_name
    cache_dir.mkdir(parents=True, exist_ok=True)

    if archive.is_file() and (package.sha256 != sha256_of(archive)):
        archive.unlink()

    if not archive.is_file():
        part = archive.with_name(archive.name + ".part")

        try:
            downloader(package.url, part)
            actual = sha256_of(part)

            if package.sha256 != actual:
                raise SourceError(f"{package.archive_name} has the SHA-256 {actual}, expected is {package.sha256}.")

            os.replace(part, archive)
        finally:
            if part.exists():
                part.unlink()

    return archive


def extract(package: SourcePackage, archive: Path, work_dir: Path) -> Path:
    """Extract a verified tarball into a fresh folder.

    The "data" extraction filter of tarfile refuses absolute paths, paths
    outside of the destination, links leaving it and device files.

    Args:
        package: Source package.
        archive: Verified tarball.
        work_dir: Folder, which receives the top folder of the tarball.

    Returns:
        Path: Top folder of the extracted tarball.

    Raises:
        SourceError: The tarball has unsafe content or not the expected top folder.
    """
    tree = work_dir / package.top_folder

    if tree.exists():
        shutil.rmtree(tree)

    work_dir.mkdir(parents=True, exist_ok=True)

    try:
        with tarfile.open(archive, "r:*") as tarball:
            tarball.extractall(work_dir, filter="data")
    except tarfile.TarError as error:
        shutil.rmtree(work_dir)
        raise SourceError(f"{package.archive_name} has unsafe content: {error}") from error

    if not tree.is_dir():
        raise SourceError(f"{package.archive_name} has no top folder {package.top_folder}.")

    return tree


def fetch_and_extract(package: SourcePackage, cache_dir: Path, work_dir: Path, downloader: Downloader = download) -> Path:
    """Get the verified tarball of a package and extract it into a fresh folder.

    Args:
        package: Source package.
        cache_dir: Download cache.
        work_dir: Folder, which receives the top folder of the tarball. It is created only after the verification.
        downloader: Function, which downloads a URL into a file.

    Returns:
        Path: Top folder of the extracted tarball.

    Raises:
        SourceError: The package is refused, has a wrong SHA-256 or unsafe content.
    """
    return extract(package, fetch(package, cache_dir, downloader), work_dir)


def apply_patches(package: SourcePackage, tree: Path) -> None:
    """Apply the pinned source modifications of a package.

    Args:
        package: Source package.
        tree: Top folder of the extracted sources.

    Returns:
        None.

    Raises:
        SourceError: The original text of a modification is not found exactly once.
    """
    for name, original, replacement in PATCHES.get(package.name, ()):
        path = tree / name
        content = path.read_bytes()
        count = content.count(original.encode("utf-8"))

        if 1 != count:
            raise SourceError(f"{package.top_folder}/{name} contains the text to modify {count} times instead of once.")

        path.write_bytes(content.replace(original.encode("utf-8"), replacement.encode("utf-8")))


def liblzma_defines() -> list[str]:
    """Get the preprocessor definitions, which replace the config.h of liblzma.

    Returns:
        list[str]: Definitions without the -D prefix.
    """
    defines = ["HAVE_STDBOOL_H", "HAVE__BOOL", "HAVE_STDINT_H", "HAVE_INTTYPES_H", "SIZEOF_SIZE_T=4", "NDEBUG"]
    defines += ["HAVE_CHECK_CRC32", "HAVE_ENCODERS", "HAVE_DECODERS"]
    defines += [f"HAVE_MF_{name}" for name in ("HC3", "HC4", "BT2", "BT3", "BT4")]
    defines += [f"HAVE_ENCODER_{name}" for name in _LIBLZMA_FILTERS]
    defines += [f"HAVE_DECODER_{name}" for name in _LIBLZMA_FILTERS]
    defines += ["TUKLIB_SYMBOL_PREFIX=lzma_", "TUKLIB_PHYSMEM_SYSCONF", "HAVE_FUNC_ATTRIBUTE_CONSTRUCTOR", "LZMA_API_STATIC"]

    return defines


def squashfs_defines() -> list[str]:
    """Get the preprocessor definitions of squashfs-tools with the xz compressor only.

    Returns:
        list[str]: Definitions without the -D prefix, as its Makefile sets them.
    """
    year = _SQUASHFS_DATE.split("/", 1)[0]

    return [
        "_FILE_OFFSET_BITS=64", "_LARGEFILE_SOURCE", "_GNU_SOURCE", 'COMP_DEFAULT="xz"', "XZ_SUPPORT",
        "XATTR_SUPPORT", "XATTR_DEFAULT", "REPRODUCIBLE_DEFAULT", "LZMA_API_STATIC",
        f'VERSION="{SQUASHFS_TOOLS.version}"', f'DATE="{_SQUASHFS_DATE}"', f'YEAR="{year}"',
    ]


def compile_command(python_exe: str, source: Path, obj: Path, includes: list[Path], defines: list[str]) -> list[str]:
    """Get the command, which compiles a C source for the TC002.

    Args:
        python_exe: Path to the Python interpreter, which has Zig installed.
        source: C source.
        obj: Object file to write.
        includes: Include folders.
        defines: Preprocessor definitions without the -D prefix.

    Returns:
        list[str]: Command with its arguments.
    """
    command = [python_exe, "-m", "ziglang", "cc", "-std=gnu11", "-c"]

    command += target_flags() + optimization_flags()
    command += [f"-I{include}" for include in includes]
    command += [f"-D{define}" for define in defines]
    command += [str(source), "-o", str(obj)]

    return command


def link_command(python_exe: str, objects: list[Path], library: Path, output: Path) -> list[str]:
    """Get the command, which links a static and stripped tool for the TC002.

    Args:
        python_exe: Path to the Python interpreter, which has Zig installed.
        objects: Object files of the tool.
        library: Static liblzma.
        output: Executable to write.

    Returns:
        list[str]: Command with its arguments.
    """
    command = [python_exe, "-m", "ziglang", "cc"]

    command += [str(obj) for obj in objects]
    command += [str(library), "-lpthread", "-lm"]
    command += link_flags()
    command += ["-o", str(output)]

    return command


def _run(command: list[str]) -> None:
    """Run a command and fail if it fails.

    Args:
        command: Command with its arguments.

    Returns:
        None.
    """
    subprocess.run(command, check=True)


def _compile_all(python_exe: str, jobs: list[tuple[Path, Path]], includes: list[Path], defines: list[str]) -> None:
    """Compile C sources in parallel.

    Args:
        python_exe: Path to the Python interpreter, which has Zig installed.
        jobs: Pairs of C source and object file.
        includes: Include folders.
        defines: Preprocessor definitions without the -D prefix.

    Returns:
        None.
    """
    commands = [compile_command(python_exe, source, obj, includes, defines) for source, obj in jobs]

    with ThreadPoolExecutor(max_workers=os.cpu_count() or 1) as executor:
        list(executor.map(_run, commands))


def _object_of(obj_dir: Path, source: str) -> Path:
    """Get the object file of a source.

    Args:
        obj_dir: Folder of the object files.
        source: Source relative to its source folder, with slashes.

    Returns:
        Path: Object file.
    """
    return obj_dir / (source.replace("/", "_").removesuffix(".c") + ".o")


def build_liblzma(python_exe: str, xz_dir: Path, obj_dir: Path) -> Path:
    """Build the static liblzma.

    Args:
        python_exe: Path to the Python interpreter, which has Zig installed.
        xz_dir: Top folder of the xz sources.
        obj_dir: Folder of the object files.

    Returns:
        Path: The static library.
    """
    src_dir = xz_dir / "src"
    jobs = [(src_dir / source, _object_of(obj_dir, source)) for source in _LIBLZMA_SOURCES]
    library = obj_dir / "liblzma.a"

    print(f"Compile liblzma of xz {XZ.version}.")
    _compile_all(python_exe, jobs, [src_dir / include for include in _LIBLZMA_INCLUDES], liblzma_defines())
    _run([python_exe, "-m", "ziglang", "ar", "rcs", str(library)] + [str(obj) for _, obj in jobs])

    return library


def build_squashfs_tools(python_exe: str, trees: dict[str, Path], library: Path, obj_dir: Path, out_dir: Path) -> None:
    """Build mksquashfs and unsquashfs.

    Args:
        python_exe: Path to the Python interpreter, which has Zig installed.
        trees: Package name -> top folder of its extracted sources.
        library: Static liblzma.
        obj_dir: Folder of the object files.
        out_dir: Folder of the tools.

    Returns:
        None.
    """
    src_dir = trees[SQUASHFS_TOOLS.name] / "squashfs-tools"
    sources = sorted(set(_MKSQUASHFS_SOURCES) | set(_UNSQUASHFS_SOURCES))
    includes = [src_dir, trees[XZ.name] / "src" / "liblzma" / "api"]

    print(f"Compile squashfs-tools {SQUASHFS_TOOLS.version}.")
    _compile_all(python_exe, [(src_dir / source, _object_of(obj_dir, source)) for source in sources], includes, squashfs_defines())

    out_dir.mkdir(parents=True, exist_ok=True)

    for name, tool_sources in (("mksquashfs", _MKSQUASHFS_SOURCES), ("unsquashfs", _UNSQUASHFS_SOURCES)):
        print(f"Link {name}.")
        _run(link_command(python_exe, [_object_of(obj_dir, source) for source in tool_sources], library, out_dir / name))


def _zig_lib_dir(python_exe: str) -> Path:
    """Get the library folder of Zig, which contains the musl sources.

    Args:
        python_exe: Path to the Python interpreter, which has Zig installed.

    Returns:
        Path: Zig library folder.
    """
    # "zig env" prints ZON, therefore the folder is taken from the location of the Python package.
    script = "import pathlib, ziglang; print(pathlib.Path(ziglang.__file__).parent / 'lib')"
    result = subprocess.run([python_exe, "-I", "-c", script], capture_output=True, text=True, check=True)

    return Path(result.stdout.strip())


def sources_text() -> str:
    """Get the content of SOURCES.txt.

    Returns:
        str: Source URLs, SHA-256 values, build description and the written offer.
    """
    lines = [
        "mksquashfs and unsquashfs for the Ulanzi TC002",
        "==============================================",
        "",
        "Both tools are built from the upstream sources below, as static",
        f"executables for {ZIG_TARGET} with Zig {ZIG_VERSION} (zig cc), linked with musl libc",
        "of Zig. Compressor support: xz only. The build is scripts/build_tc002_tools.py of",
        "Pixelix (https://github.com/BlueAndi/Pixelix), which contains the complete",
        "build configuration.",
        "",
    ]

    for package, license_name in ((SQUASHFS_TOOLS, "GPL-2.0-or-later"), (XZ, "0BSD (liblzma)")):
        lines += [
            f"{package.name} {package.version}",
            f"    URL:     {package.url}",
            f"    SHA-256: {package.sha256}",
            f"    License: {license_name}",
            "",
        ]

    lines += ["Modifications of the upstream sources", "-------------------------------------"]

    for package_name, patches in PATCHES.items():
        for name, original, replacement in patches:
            lines += [f"{package_name}/{name}:", f"    - {original.strip()}", f"    + {replacement.strip()}"]

    lines += [
        "mksquashfs refuses to run with less than SQUASHFS_LOWMEM MB of physical memory,",
        "the TC002 has 36 MB.",
        "",
        "musl libc (part of Zig)",
        f"    URL:     https://ziglang.org/download/{ZIG_VERSION}/",
        "    License: MIT",
        "",
        "Written offer",
        "-------------",
        "mksquashfs and unsquashfs are licensed under the GNU General Public License",
        "version 2 or later. For at least three years after the distribution of these",
        "binaries, Andreas Merkle (web@blue-andi.de) offers to give any third party,",
        "for a charge no more than the cost of physically performing the source",
        "distribution, a complete machine-readable copy of the corresponding source",
        "code: the source tarballs listed above and the build script.",
        "",
        "License texts: see the LICENSES folder.",
    ]

    return "\n".join(lines) + "\n"


def _copy_licenses(python_exe: str, trees: dict[str, Path], out_dir: Path) -> None:
    """Copy the license texts of the sources into the license folder.

    Args:
        python_exe: Path to the Python interpreter, which has Zig installed.
        trees: Package name -> top folder of its extracted sources.
        out_dir: Folder of the tools.

    Returns:
        None.
    """
    licenses_dir = out_dir / LICENSES_NAME

    if licenses_dir.exists():
        shutil.rmtree(licenses_dir)

    licenses_dir.mkdir(parents=True)

    for package in PACKAGES:
        for name in package.licenses:
            shutil.copyfile(trees[package.name] / name, licenses_dir / f"{package.name}-{name}")

    shutil.copyfile(_zig_lib_dir(python_exe) / "libc" / "musl" / "COPYRIGHT", licenses_dir / "musl-COPYRIGHT")


def is_up_to_date(out_dir: Path) -> bool:
    """Check whether the tools are built from the pinned sources.

    Args:
        out_dir: Folder of the tools.

    Returns:
        bool: True if all tools exist and SOURCES.txt matches the pinned sources.
    """
    sources = out_dir / SOURCES_NAME
    is_complete = all((out_dir / name).is_file() for name in TOOL_NAMES) and sources.is_file()

    return is_complete and (sources_text() == sources.read_text(encoding="utf-8"))


def build_tools(python_exe: str, out_dir: Path, cache_dir: Path, work_dir: Path, downloader: Downloader = download) -> None:
    """Build mksquashfs and unsquashfs from the pinned sources.

    Args:
        python_exe: Path to the Python interpreter, which has Zig installed.
        out_dir: Folder of the tools.
        cache_dir: Download cache.
        work_dir: Work folder, it is recreated.
        downloader: Function, which downloads a URL into a file.

    Returns:
        None.
    """
    for package in PACKAGES:
        check_package(package)

    if work_dir.exists():
        shutil.rmtree(work_dir)

    src_dir = work_dir / "src"
    obj_dir = work_dir / "obj"
    trees = {package.name: fetch_and_extract(package, cache_dir, src_dir, downloader) for package in PACKAGES}

    for package in PACKAGES:
        apply_patches(package, trees[package.name])

    obj_dir.mkdir(parents=True)
    ensure_zig(python_exe)

    sources = out_dir / SOURCES_NAME
    if sources.exists():
        sources.unlink()

    library = build_liblzma(python_exe, trees[XZ.name], obj_dir)
    build_squashfs_tools(python_exe, trees, library, obj_dir, out_dir)
    _copy_licenses(python_exe, trees, out_dir)

    # Written last: it marks the build as complete.
    sources.write_text(sources_text(), encoding="utf-8", newline="\n")


def main(argv: list[str] | None = None) -> int:
    """Build the tools from the command line, if they are not up to date.

    Args:
        argv: Command line arguments without the program name, None for sys.argv.

    Returns:
        int: Exit code.
    """
    parser = argparse.ArgumentParser(description="Build static mksquashfs and unsquashfs for the Ulanzi TC002.")
    parser.add_argument("--python", default=sys.executable, help="Python interpreter with Zig (default: this one)")
    parser.add_argument("--force", action="store_true", help="rebuild even if the tools are up to date")
    args = parser.parse_args(argv)
    ret = 0

    if (not args.force) and is_up_to_date(OUT_DIR):
        print(f"The tools in {OUT_DIR} are up to date.")
    else:
        try:
            build_tools(args.python, OUT_DIR, CACHE_DIR, WORK_DIR)
            print(f"The tools are in {OUT_DIR}.")
        except SourceError as error:
            print(error, file=sys.stderr)
            ret = 1

    return ret

###############################################################################
# Main
###############################################################################


if __name__ == "__main__":
    sys.exit(main())
