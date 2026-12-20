"""Build the filesystem archive for the web update of the Ulanzi TC002.

The web filesystem update of the TC002 accepts an uncompressed ustar archive
with the directory "data", the files below "data/" and the manifest
"data.manifest". The manifest is the same, which the developer run script
writes to the device, so both ways of updating the filesystem result in the
same state. The archive is reproducible: entries are sorted and have no
timestamp, owner or host specific permission.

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
import io
import os
import sys
import tarfile
from pathlib import Path

from tc002_run import build_manifest, serialize_manifest

###############################################################################
# Variables
###############################################################################

# Name of the data folder in the archive.
DATA_ENTRY: str = "data"

# Name of the manifest in the archive.
MANIFEST_ENTRY: str = "data.manifest"

# Permission of a directory in the archive.
_DIR_MODE: int = 0o755

# Permission of a file in the archive.
_FILE_MODE: int = 0o644

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


def _entry_info(name: str, is_dir: bool, size: int = 0) -> tarfile.TarInfo:
    """Create the header of an archive entry without host specific metadata.

    Args:
        name: Entry name in the archive.
        is_dir: True for a directory, False for a regular file.
        size: File size in byte, ignored for a directory.

    Returns:
        tarfile.TarInfo: Header with mtime 0, owner root and a fixed permission.
    """
    info = tarfile.TarInfo(name)
    info.mtime = 0
    info.uid = 0
    info.gid = 0
    info.uname = ""
    info.gname = ""

    if is_dir:
        info.type = tarfile.DIRTYPE
        info.mode = _DIR_MODE
    else:
        info.type = tarfile.REGTYPE
        info.mode = _FILE_MODE
        info.size = size

    return info


def build_archive(data_dir: Path, out: Path) -> None:
    """Build the filesystem archive of the data folder.

    The archive is written to a temporary file next to the output first and
    renamed afterwards, so an aborted build leaves no partial archive.

    Args:
        data_dir: Filesystem content folder.
        out: Path of the archive to write.

    Returns:
        None.

    Raises:
        ValueError: An entry name does not fit into the ustar header.
    """
    manifest = serialize_manifest(build_manifest(data_dir)).encode("utf-8")
    temp = out.with_name(out.name + ".tmp")

    out.parent.mkdir(parents=True, exist_ok=True)

    try:
        with tarfile.open(temp, "w", format=tarfile.USTAR_FORMAT) as archive:
            archive.addfile(_entry_info(DATA_ENTRY, True))

            for path in sorted(data_dir.rglob("*")):
                name = f"{DATA_ENTRY}/{path.relative_to(data_dir).as_posix()}"

                if path.is_dir():
                    archive.addfile(_entry_info(name, True))
                elif path.is_file():
                    content = path.read_bytes()
                    archive.addfile(_entry_info(name, False, len(content)), io.BytesIO(content))

            archive.addfile(_entry_info(MANIFEST_ENTRY, False, len(manifest)), io.BytesIO(manifest))

        os.replace(temp, out)
    finally:
        if temp.exists():
            temp.unlink()


def main(argv: list[str] | None = None) -> int:
    """Build the filesystem archive from the command line.

    Args:
        argv: Command line arguments without the program name, None for sys.argv.

    Returns:
        int: Exit code.
    """
    parser = argparse.ArgumentParser(description="Build the filesystem archive of the Ulanzi TC002.")
    parser.add_argument("data_dir", type=Path, help="filesystem content folder")
    parser.add_argument("out", type=Path, help="archive to write")
    args = parser.parse_args(argv)

    build_archive(args.data_dir, args.out)

    return 0

###############################################################################
# Main
###############################################################################


if __name__ == "__main__":
    sys.exit(main())
