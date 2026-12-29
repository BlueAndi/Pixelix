"""Tests for the BDF to Unicode font generator."""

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
import dataclasses
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess

import pytest

import bdf_to_unicode_font as gen
from bdf_to_unicode_font import BdfFont, BdfGlyph, SourceConfig, SourceFile

###############################################################################
# Variables
###############################################################################
_BDF_TEXT = """STARTFONT 2.1
FONT -Test-Font
SIZE 6 75 75
FONTBOUNDINGBOX 4 6 0 0
STARTPROPERTIES 2
FONT_ASCENT 6
FONT_DESCENT 0
ENDPROPERTIES
CHARS 4
STARTCHAR null
ENCODING 0
SWIDTH 1000 0
DWIDTH 4 0
BBX 1 1 0 0
BITMAP
80
ENDCHAR
STARTCHAR A
ENCODING 65
SWIDTH 1000 0
DWIDTH 4 0
BBX 3 5 0 1
BITMAP
40
A0
E0
A0
A0
ENDCHAR
STARTCHAR question
ENCODING 63
SWIDTH 1000 0
DWIDTH 4 0
BBX 3 2 0 0
BITMAP
E0
A0
ENDCHAR
STARTCHAR wide
ENCODING 19968
SWIDTH 1000 0
DWIDTH 9 0
BBX 9 1 0 0
BITMAP
FF80
ENDCHAR
ENDFONT
"""

_FONTS_ROOT: Path = Path(__file__).resolve().parent.parent
_FONTS_CONFIG: Path = _FONTS_ROOT / "tools" / "fonts.json"
_REPO_ROOT: Path = _FONTS_ROOT.parent.parent
_CLANG_FORMAT_VERSION: int = 18

_LICENSE = "MIT License\n\nCopyright (c) 2026 Somebody\n\nPermission is hereby granted, free of charge.\n"

_SOURCE = SourceConfig(
    url="https://example.com/fonts",
    commit="abc123",
    copyright="Copyright (c) 2026 Somebody",
    license="MIT",
    files=[],
    repository="https://example.com/repo",
    license_text=_LICENSE,
)

###############################################################################
# Functions
###############################################################################


def _glyph(rows: list[int] | None = None, width: int = 3) -> BdfGlyph:
    """Create a glyph with a few default values.

    Args:
        rows: Bitmap rows, one integer per row, left aligned in whole bytes.
        width: Glyph width in pixels.

    Returns:
        The glyph.
    """
    data = rows if rows is not None else [0xE0]
    return BdfGlyph(width, len(data), 0, 0, width + 1, data)


def _font(codepoints: list[int]) -> BdfFont:
    """Create a font which contains the given code points.

    Args:
        codepoints: Code points, each gets a one row glyph.

    Returns:
        The font.
    """
    return BdfFont(6, 0, {cp: _glyph() for cp in codepoints})


def _write_config(tmp_path: Path, names: list[str]) -> Path:
    """Write a font config and the BDF files it refers to.

    Args:
        tmp_path: Folder which is the root of the config.
        names: Names of the fonts.

    Returns:
        Path to the config file.
    """
    (tmp_path / "bdf").mkdir()
    (tmp_path / "bdf" / "LICENSE").write_text(_LICENSE, encoding="utf-8")
    fonts = []

    for name in names:
        (tmp_path / "bdf" / f"{name}.bdf").write_text(_BDF_TEXT, encoding="utf-8")
        fonts.append({"name": name, "source": "src", "bdf": f"bdf/{name}.bdf", "output": f"out/{name}.h", "exclude": ["0x3000-0x9FFF"]})

    config = {
        "sources": {
            "src": {
                "url": "https://example.com/fonts",
                "commit": "abc123",
                "copyright": "Copyright (c) 2026 Somebody",
                "license": "MIT",
                "files": [
                    {"path": "a.bdf", "target": "bdf/a.bdf", "sha256": "00"},
                    {"path": "LICENSE", "target": "bdf/LICENSE", "sha256": "00"},
                ],
            }
        },
        "fonts": fonts,
    }
    config_path = tmp_path / "fonts.json"
    config_path.write_text(json.dumps(config), encoding="utf-8")
    return config_path


def test_build_ranges_splits_on_gaps() -> None:
    """Consecutive code points form one range, a gap starts a new one."""
    assert gen.build_ranges([0x20, 0x21, 0x23]) == [(0x20, 2, 0), (0x23, 1, 2)]


def test_build_ranges_empty() -> None:
    """No code points, no ranges."""
    assert not gen.build_ranges([])


def test_glyph_y_offset_matches_tomthumb_baseline() -> None:
    """The cursor row is the bottom cell row."""
    assert gen.glyph_y_offset(BdfGlyph(3, 5, 0, 1, 4, []), 0) == -5
    assert gen.glyph_y_offset(BdfGlyph(3, 5, 0, 0, 4, []), 0) == -4


def test_pack_bitmap_is_continuous() -> None:
    """Bits run continuously across rows, MSB first."""
    assert gen.pack_bitmap(BdfGlyph(3, 2, 0, 0, 4, [0xE0, 0xA0])) == bytes([0xF4])


def test_pack_bitmap_multi_byte_rows() -> None:
    """Rows wider than 8 pixels are read from the left aligned row value."""
    # 9 pixels per row, row 1 all set (0xFF80), row 2 empty: 9 ones, 9 zeros
    assert gen.pack_bitmap(BdfGlyph(9, 2, 0, 0, 10, [0xFF80, 0x0000])) == bytes([0xFF, 0x80, 0x00])


def test_parse_bdf(tmp_path: Path) -> None:
    """Header values and glyph values are read."""
    path = tmp_path / "t.bdf"
    path.write_text(_BDF_TEXT, encoding="utf-8")
    font = gen.parse_bdf(path)

    assert (font.ascent, font.descent) == (6, 0)
    assert sorted(font.glyphs) == [0, 63, 65, 19968]
    glyph = font.glyphs[65]
    assert (glyph.width, glyph.height, glyph.x_offset, glyph.y_offset, glyph.advance) == (3, 5, 0, 1, 4)
    assert glyph.rows == [0x40, 0xA0, 0xE0, 0xA0, 0xA0]
    assert font.glyphs[19968].rows == [0xFF80]


def test_select_codepoints_drops_controls_and_excludes() -> None:
    """Code points below U+0020 and excluded ranges vanish."""
    font = _font([0x00, 0x41, 0x4E00])
    assert gen.select_codepoints(font, [(0x3000, 0x9FFF)]) == [0x41]


def test_fallback_is_replacement_character() -> None:
    """U+FFFD is preferred as fallback."""
    text = gen.render_header(_font([0x3F, 0x41, 0xFFFD]), [0x3F, 0x41, 0xFFFD], "TestFont", _SOURCE)
    assert "2, /* fallbackGlyphIndex */" in text


def test_fallback_question_mark_without_fffd() -> None:
    """The question mark is the fallback without U+FFFD."""
    text = gen.render_header(_font([0x3F, 0x41]), [0x3F, 0x41], "TestFont", _SOURCE)
    assert "0, /* fallbackGlyphIndex */" in text


def test_fallback_missing_raises() -> None:
    """Neither U+FFFD nor the question mark is an error."""
    with pytest.raises(ValueError):
        gen.render_header(_font([0x41]), [0x41], "TestFont", _SOURCE)


def test_bitmap_over_64k_raises() -> None:
    """Glyph offsets are 16 bit."""
    big = BdfGlyph(8, 100, 0, 0, 9, [0xFF] * 100)
    font = BdfFont(6, 0, {cp: big for cp in range(0x100, 0x100 + 700)})
    font.glyphs[0x3F] = _glyph()

    with pytest.raises(ValueError):
        gen.render_header(font, sorted(font.glyphs), "TestFont", _SOURCE)


def test_render_header_is_deterministic() -> None:
    """Same input, same output."""
    font = _font([0x3F, 0x41])
    first = gen.render_header(font, [0x3F, 0x41], "TestFont", _SOURCE)
    second = gen.render_header(font, [0x3F, 0x41], "TestFont", _SOURCE)
    assert first == second


def test_render_header_content() -> None:
    """Attribution, arrays and the font structure are present."""
    font = BdfFont(5, 1, {0x3F: _glyph(), 0xB0: _glyph(), 0x2A: _glyph()})
    text = gen.render_header(font, [0x2A, 0x3F, 0xB0], "TestFont", _SOURCE)

    assert "Copyright (c) 2026 Somebody" in text
    assert "https://example.com/repo" in text
    assert "https://example.com/fonts" not in text
    assert "abc123" in text
    assert "static const uint8_t TestFontBitmaps[] PROGMEM" in text
    assert "static const GFXglyph TestFontGlyphs[] PROGMEM" in text
    assert "static const FontRange TestFontRanges[] PROGMEM" in text
    assert "const UnicodeFont TestFont PROGMEM" in text
    assert "/* U+00B0 '°' */" in text
    assert "/* U+002A '*' */" in text
    assert "6, /* yAdvance */" in text
    assert "#ifndef TESTFONT_H" in text


def test_render_header_unsafe_character_falls_back_to_code() -> None:
    """Characters which could break a comment or file show only the code point."""
    font = BdfFont(5, 0, {0x3F: _glyph(), 0x5C: _glyph(), 0x85: _glyph(), 0x300: _glyph()})
    text = gen.render_header(font, [0x3F, 0x5C, 0x85, 0x300], "TestFont", _SOURCE)

    assert "/* U+005C */" in text
    assert "/* U+0085 */" in text
    assert "/* U+0300 */" in text


def test_render_header_embeds_license_verbatim() -> None:
    """The license text of the source is part of the header, a comment terminator in it is defused."""
    source = dataclasses.replace(_SOURCE, license_text="Line one\n\n  indented */ end\n")
    text = gen.render_header(_font([0x3F]), [0x3F], "TestFont", source)

    assert " * Line one\n *\n *   indented * / end\n */" in text
    assert text.count("*/") == text.count("/*")


def test_committed_headers_embed_upstream_license() -> None:
    """The committed headers contain the committed LICENSE file of the upstream, verbatim."""
    config = gen.load_config(_FONTS_CONFIG)
    license_text = (_FONTS_ROOT / "bdf" / "matrix-fonts" / "LICENSE").read_text(encoding="utf-8").strip()
    expected = "\n".join(f" * {line}".rstrip() for line in license_text.splitlines())

    for font_config in config.fonts:
        assert expected in (_FONTS_ROOT / font_config.output).read_text(encoding="utf-8")
        assert "https://github.com/trip5/Matrix-Fonts" in (_FONTS_ROOT / font_config.output).read_text(encoding="utf-8")


def test_alias_becomes_range_with_target_glyph() -> None:
    """An alias is a range of one code point which refers to the glyph of its target."""
    assert gen.build_ranges([0x20, 0x21, 0x2009], {0xA0: 0x20, 0x202F: 0x2009}) == [
        (0x20, 2, 0),
        (0xA0, 1, 0),
        (0x2009, 1, 2),
        (0x202F, 1, 2),
    ]


def test_alias_in_header_adds_no_glyph() -> None:
    """The alias entry is in the range table, but no glyph is duplicated."""
    font = _font([0x20, 0x3F])
    plain = gen.render_header(font, [0x20, 0x3F], "TestFont", _SOURCE)
    aliased = gen.render_header(font, [0x20, 0x3F], "TestFont", _SOURCE, aliases={0xA0: 0x20})

    assert "{ 0xA0, 1, 0 }," in aliased
    assert aliased.count("/* U+0020") == plain.count("/* U+0020")
    assert "3, /* rangeCount */" in aliased


def test_alias_must_not_override_glyph() -> None:
    """An alias for a code point with a glyph is an error."""
    with pytest.raises(ValueError):
        gen.build_ranges([0x20, 0xA0], {0xA0: 0x20})


def test_alias_target_must_exist() -> None:
    """An alias to a code point without glyph is an error."""
    with pytest.raises(ValueError):
        gen.build_ranges([0x20], {0xA0: 0x2009})


def test_load_config_parses_alias_and_repository(tmp_path: Path) -> None:
    """Alias keys and values are hexadecimal, the repository defaults to the url."""
    path = _write_config(tmp_path, ["A"])
    data = json.loads(path.read_text(encoding="utf-8"))
    data["fonts"][0]["alias"] = {"0xA0": "0x20"}
    path.write_text(json.dumps(data), encoding="utf-8")
    config = gen.load_config(path)

    assert config.fonts[0].alias == {0xA0: 0x20}
    assert config.sources["src"].repository == "https://example.com/fonts"

    data["fonts"][0]["alias"] = {"nonsense": "0x20"}
    path.write_text(json.dumps(data), encoding="utf-8")

    with pytest.raises(ValueError):
        gen.load_config(path)


def test_override_replaces_bitmap_only() -> None:
    """An override replaces the rows of a glyph, its box and advance stay, the font itself is not modified."""
    font = BdfFont(5, 1, {0x34: BdfGlyph(3, 2, 0, 1, 4, [0x60, 0xA0])})
    result = gen.apply_overrides(font, {0x34: [0xA0, 0xE0]})

    assert result.glyphs[0x34] == BdfGlyph(3, 2, 0, 1, 4, [0xA0, 0xE0])
    assert result.modified == [0x34]
    assert font.glyphs[0x34].rows == [0x60, 0xA0]
    assert len(font.modified) == 0


def test_override_errors() -> None:
    """An override for a missing glyph, with a wrong row count or with too wide rows is an error."""
    font = BdfFont(5, 1, {0x34: BdfGlyph(3, 2, 0, 1, 4, [0x60, 0xA0])})

    for bad in ({0x35: [0xA0, 0xE0]}, {0x34: [0xA0]}, {0x34: [0xA0, 0xF0]}):
        with pytest.raises(ValueError):
            gen.apply_overrides(font, bad)


def test_override_is_listed_in_header() -> None:
    """A modified glyph is named in the attribution block of the header."""
    font = _font([0x20, 0x3F])
    plain = gen.render_header(font, [0x20, 0x3F], "TestFont", _SOURCE)
    modified = gen.render_header(gen.apply_overrides(font, {0x3F: font.glyphs[0x3F].rows}), [0x20, 0x3F], "TestFont", _SOURCE)

    assert "Glyphs which differ from the BDF file:" not in plain
    assert " * - U+003F '?'" in modified


def test_load_config_parses_override(tmp_path: Path) -> None:
    """Override keys and rows are hexadecimal."""
    path = _write_config(tmp_path, ["A"])
    data = json.loads(path.read_text(encoding="utf-8"))
    data["fonts"][0]["override"] = {"0x34": ["A0", "E0"]}
    path.write_text(json.dumps(data), encoding="utf-8")

    assert gen.load_config(path).fonts[0].override == {0x34: [0xA0, 0xE0]}

    data["fonts"][0]["override"] = {"0x34": ["xy"]}
    path.write_text(json.dumps(data), encoding="utf-8")

    with pytest.raises(ValueError):
        gen.load_config(path)


def test_committed_matrixlight6_four_is_open() -> None:
    """The 4 of MatrixLight6 has two vertical strokes on top, so it can not be mistaken for a 9."""
    config = gen.load_config(_FONTS_CONFIG)
    font_config = next(item for item in config.fonts if item.name == "MatrixLight6")
    font = gen.apply_overrides(gen.parse_bdf(_FONTS_ROOT / font_config.bdf), font_config.override)

    assert font.glyphs[0x34].rows == [0xA0, 0xA0, 0xE0, 0x20, 0x20]


def test_committed_fonts_resolve_space_like_characters() -> None:
    """The configured aliases of both fonts are valid for the real BDF files."""
    config = gen.load_config(_FONTS_CONFIG)

    for font_config in config.fonts:
        font = gen.parse_bdf(_FONTS_ROOT / font_config.bdf)
        codepoints = gen.select_codepoints(font, font_config.exclude)
        starts = {first for first, _, _ in gen.build_ranges(codepoints, font_config.alias)}

        assert {0xA0, 0x2007, 0x2008, 0x202F} <= starts


def test_load_config_parses_exclude_ranges(tmp_path: Path) -> None:
    """Exclude strings become integer tuples."""
    config = gen.load_config(_write_config(tmp_path, ["A"]))

    assert config.fonts[0].exclude == [(0x3000, 0x9FFF)]
    assert config.sources["src"].files == [SourceFile("a.bdf", "bdf/a.bdf", "00"), SourceFile("LICENSE", "bdf/LICENSE", "00")]
    assert config.sources["src"].commit == "abc123"


def test_load_config_bad_range_raises(tmp_path: Path) -> None:
    """A malformed or reversed range is an error."""
    path = _write_config(tmp_path, ["A"])

    for bad in ("0x3000", "0x9FFF-0x3000", "x-y"):
        data = json.loads(path.read_text(encoding="utf-8"))
        data["fonts"][0]["exclude"] = [bad]
        path.write_text(json.dumps(data), encoding="utf-8")

        with pytest.raises(ValueError):
            gen.load_config(path)


def test_main_generates_all_configured_fonts(tmp_path: Path) -> None:
    """Every configured font gets its output file, paths relative to the root."""
    config_path = _write_config(tmp_path, ["FontOne", "FontTwo"])

    assert gen.main(["--config", str(config_path), "--root", str(tmp_path)]) == 0

    for name in ("FontOne", "FontTwo"):
        text = (tmp_path / "out" / f"{name}.h").read_text(encoding="utf-8")
        assert f"const UnicodeFont {name} PROGMEM" in text
        assert "U+4E00" not in text
        assert _LICENSE.strip().splitlines()[2] in text


def _clang_format_major() -> int | None:
    """Get the major version of the clang-format on the path.

    Returns:
        Major version, None if clang-format is not installed or its version is unknown.
    """
    executable = shutil.which("clang-format")
    major = None

    if executable is not None:
        output = subprocess.run([executable, "--version"], capture_output=True, text=True, check=True).stdout
        match = re.search(r"version (\d+)\.", output)

        if match is not None:
            major = int(match.group(1))

    return major


def test_committed_font_headers_are_up_to_date() -> None:
    """The committed headers are the clang-formatted generator output of the committed BDF files."""
    major = _clang_format_major()

    if (major != _CLANG_FORMAT_VERSION) and (os.environ.get("CI") is not None):
        pytest.fail(f"clang-format {_CLANG_FORMAT_VERSION} is required in CI, found: {major}.")

    if major != _CLANG_FORMAT_VERSION:
        pytest.skip(f"clang-format {_CLANG_FORMAT_VERSION} is required to compare the headers, found: {major}.")

    config = gen.load_config(_FONTS_CONFIG)

    for font_config in config.fonts:
        font = gen.apply_overrides(gen.parse_bdf(_FONTS_ROOT / font_config.bdf), font_config.override)
        codepoints = gen.select_codepoints(font, font_config.exclude)
        source = config.sources[font_config.source]
        source = dataclasses.replace(source, license_text=gen.read_license(_FONTS_ROOT, source))
        text = gen.render_header(font, codepoints, font_config.name, source, aliases=font_config.alias)
        output = _FONTS_ROOT / font_config.output
        formatted = subprocess.run(
            ["clang-format", f"--assume-filename={output}", f"--style=file:{_REPO_ROOT / '.clang-format'}"],
            input=text.encode("utf-8"),
            capture_output=True,
            check=True,
        ).stdout

        assert formatted == output.read_bytes(), f"{font_config.output} is outdated, regenerate it."


def test_committed_bdf_files_match_checksums() -> None:
    """Every fetched source file has the checksum of fonts.json."""
    config = gen.load_config(_FONTS_CONFIG)

    for source in config.sources.values():
        for item in source.files:
            data = (_FONTS_ROOT / item.target).read_bytes()
            assert hashlib.sha256(data).hexdigest() == item.sha256, item.target
