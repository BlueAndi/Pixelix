"""Fetch the upstream BDF files of the font configuration."""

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
import argparse
from collections.abc import Callable
import dataclasses
import hashlib
import http.client
import json
from pathlib import Path
import sys
import urllib.request

from bdf_to_unicode_font import FontsConfig, SourceConfig, SourceFile, load_config

###############################################################################
# Variables
###############################################################################
_ROOT_PATH: Path = Path(__file__).resolve().parent.parent
_DEFAULT_CONFIG_PATH: Path = _ROOT_PATH / "tools" / "fonts.json"
_TIMEOUT: float = 30.0

###############################################################################
# Functions
###############################################################################


def download_file(url: str, timeout: float) -> bytes:
    """Download a file.

    Args:
        url: URL of the file.
        timeout: Timeout in seconds.

    Returns:
        The file content.
    """
    with urllib.request.urlopen(url, timeout=timeout) as response:  # nosec B310
        return response.read()


def verify_sha256(data: bytes, expected: str) -> bool:
    """Check the SHA-256 of data.

    Args:
        data: The data.
        expected: Expected checksum as hex digest, case insensitive.

    Returns:
        True if the checksum matches.
    """
    return hashlib.sha256(data).hexdigest() == expected.lower()


def fetch_sources(
    config: FontsConfig,
    base_dir: Path,
    update_checksums: bool,
    download: Callable[[str, float], bytes] = download_file,
) -> FontsConfig:
    """Download all source files and write them to their targets.

    All files are downloaded and verified first, so a failure leaves the target folders untouched.

    Args:
        config: The font configuration.
        base_dir: Folder which the targets are relative to.
        update_checksums: True to accept the downloaded files and return their checksums instead of verifying them.
        download: Function which downloads a URL, replaceable for tests.

    Returns:
        The configuration, with the checksums of the downloaded files if update_checksums is set.

    Raises:
        ValueError: The checksum of a downloaded file does not match.
    """
    downloaded: list[tuple[Path, bytes]] = []
    sources: dict[str, SourceConfig] = {}

    for key, source in config.sources.items():
        files: list[SourceFile] = []

        for item in source.files:
            data = download(f"{source.url.rstrip('/')}/{source.commit}/{item.path}", _TIMEOUT)
            checksum = hashlib.sha256(data).hexdigest()

            if (update_checksums is False) and (verify_sha256(data, item.sha256) is False):
                raise ValueError(f"{item.path}: SHA-256 is {checksum}, expected '{item.sha256}'.")

            downloaded.append((base_dir / item.target, data))
            files.append(dataclasses.replace(item, sha256=checksum if update_checksums else item.sha256))

        sources[key] = dataclasses.replace(source, files=files)

    for target, data in downloaded:
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)

    return FontsConfig(sources, config.fonts)


def _store_checksums(path: Path, config: FontsConfig) -> None:
    """Write the checksums of the configuration into the JSON file, everything else stays as it is.

    Args:
        path: The JSON file.
        config: Configuration with the new checksums.
    """
    data = json.loads(path.read_text(encoding="utf-8"))

    for key, source in config.sources.items():
        for entry, item in zip(data["sources"][key]["files"], source.files):
            entry["sha256"] = item.sha256

    path.write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")


###############################################################################
# Main
###############################################################################


def main(argv: list[str] | None = None) -> int:
    """Fetch the source files of the font configuration.

    Args:
        argv: Command line arguments without the program name, None for sys.argv.

    Returns:
        Exit code, 0 on success, 1 on a checksum mismatch or download error.
    """
    parser = argparse.ArgumentParser(description="Download the upstream font files of the font configuration.")
    parser.add_argument("--config", type=Path, default=_DEFAULT_CONFIG_PATH, help="Font configuration file.")
    parser.add_argument("--root", type=Path, default=_ROOT_PATH, help="Folder which the targets in the configuration are relative to.")
    parser.add_argument("--update-checksums", action="store_true", help="Write the downloaded files' checksums into the configuration.")
    args = parser.parse_args(argv)

    config = load_config(args.config)

    try:
        result = fetch_sources(config, args.root, args.update_checksums, download_file)
    except (ValueError, OSError, http.client.HTTPException) as error:
        print(f"Error: {error}", file=sys.stderr)
        return 1

    if args.update_checksums is True:
        _store_checksums(args.config, result)

    for source in result.sources.values():
        for item in source.files:
            print(f"{item.target}: {item.sha256}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
