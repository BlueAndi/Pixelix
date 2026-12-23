"""Tests for the font source fetch script."""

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
import hashlib
import json
from pathlib import Path

import pytest

import fetch_font_sources as fetch
from bdf_to_unicode_font import FontsConfig, SourceConfig, SourceFile

###############################################################################
# Variables
###############################################################################
_URL: str = "https://example.com/repo"
_COMMIT: str = "abc123"
_CONTENT: dict[str, bytes] = {"6-series/A.bdf": b"font a", "LICENSE": b"license text"}

###############################################################################
# Functions
###############################################################################


def _sha(data: bytes) -> str:
    """Calculate the SHA-256 of data.

    Args:
        data: The data.

    Returns:
        Hex digest.
    """
    return hashlib.sha256(data).hexdigest()


def _config(checksums: dict[str, str] | None = None) -> FontsConfig:
    """Create a configuration with one source.

    Args:
        checksums: Expected checksum per upstream path, empty if not given.

    Returns:
        The configuration.
    """
    checksums = checksums or {}
    files = [
        SourceFile("6-series/A.bdf", "bdf/src/A.bdf", checksums.get("6-series/A.bdf", "")),
        SourceFile("LICENSE", "bdf/src/LICENSE", checksums.get("LICENSE", "")),
    ]
    source = SourceConfig(_URL, _COMMIT, "Copyright (c) 2026 Somebody", "MIT", files)
    return FontsConfig({"src": source}, [])


class _FakeDownload:  # pylint: disable=too-few-public-methods
    """Download replacement, which records the requested URLs."""

    def __init__(self) -> None:
        self.urls: list[str] = []

    def __call__(self, url: str, timeout: float) -> bytes:
        """Return the content of the file the URL points to.

        Args:
            url: Requested URL.
            timeout: Timeout in seconds, unused.

        Returns:
            File content.
        """
        del timeout
        self.urls.append(url)
        return _CONTENT[url.removeprefix(f"{_URL}/{_COMMIT}/")]


def test_verify_sha256() -> None:
    """The comparison is case insensitive."""
    assert fetch.verify_sha256(b"abc", _sha(b"abc")) is True
    assert fetch.verify_sha256(b"abc", _sha(b"abc").upper()) is True
    assert fetch.verify_sha256(b"abc", _sha(b"abd")) is False
    assert fetch.verify_sha256(b"abc", "") is False


def test_fetch_writes_targets_from_commit_url(tmp_path: Path) -> None:
    """Files are requested from <url>/<commit>/<path> and land at base_dir/target."""
    checksums = {path: _sha(data) for path, data in _CONTENT.items()}
    download = _FakeDownload()

    result = fetch.fetch_sources(_config(checksums), tmp_path, False, download)

    assert download.urls == [f"{_URL}/{_COMMIT}/6-series/A.bdf", f"{_URL}/{_COMMIT}/LICENSE"]
    assert (tmp_path / "bdf" / "src" / "A.bdf").read_bytes() == b"font a"
    assert (tmp_path / "bdf" / "src" / "LICENSE").read_bytes() == b"license text"
    assert result == _config(checksums)


def test_checksum_mismatch_aborts_without_writing(tmp_path: Path) -> None:
    """A wrong checksum of any file leaves the target folder untouched."""
    checksums = {"6-series/A.bdf": _sha(b"font a"), "LICENSE": _sha(b"other")}

    with pytest.raises(ValueError, match="LICENSE"):
        fetch.fetch_sources(_config(checksums), tmp_path, False, _FakeDownload())

    assert not any(tmp_path.iterdir())


def test_update_checksums_writes_new_values(tmp_path: Path) -> None:
    """With update_checksums the computed values replace the configured ones."""
    result = fetch.fetch_sources(_config({"LICENSE": "wrong"}), tmp_path, True, _FakeDownload())

    assert [item.sha256 for item in result.sources["src"].files] == [_sha(b"font a"), _sha(b"license text")]
    assert (tmp_path / "bdf" / "src" / "A.bdf").read_bytes() == b"font a"


def test_main_updates_checksums_in_config_file(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    """The command line writes the new checksums back into the JSON file."""
    config_path = tmp_path / "fonts.json"
    config_path.write_text(
        json.dumps(
            {
                "sources": {
                    "src": {
                        "url": _URL,
                        "commit": _COMMIT,
                        "copyright": "c",
                        "license": "MIT",
                        "files": [{"path": "LICENSE", "target": "bdf/LICENSE", "sha256": ""}],
                    }
                },
                "fonts": [],
            }
        ),
        encoding="utf-8",
    )
    monkeypatch.setattr(fetch, "download_file", _FakeDownload())

    assert fetch.main(["--config", str(config_path), "--root", str(tmp_path), "--update-checksums"]) == 0

    data = json.loads(config_path.read_text(encoding="utf-8"))
    assert data["sources"]["src"]["files"][0]["sha256"] == _sha(b"license text")


def test_main_checksum_mismatch_returns_one(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    """Without --update-checksums a mismatch is an error and nothing is written."""
    config_path = tmp_path / "fonts.json"
    config_path.write_text(
        json.dumps(
            {
                "sources": {
                    "src": {
                        "url": _URL,
                        "commit": _COMMIT,
                        "copyright": "c",
                        "license": "MIT",
                        "files": [{"path": "LICENSE", "target": "bdf/LICENSE", "sha256": "00"}],
                    }
                },
                "fonts": [],
            }
        ),
        encoding="utf-8",
    )
    monkeypatch.setattr(fetch, "download_file", _FakeDownload())

    assert fetch.main(["--config", str(config_path), "--root", str(tmp_path)]) == 1
    assert not (tmp_path / "bdf").exists()
