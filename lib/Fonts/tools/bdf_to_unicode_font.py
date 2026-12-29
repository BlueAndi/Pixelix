"""Generate Unicode bitmap font headers from BDF files."""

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
from collections.abc import Iterator
import dataclasses
from dataclasses import dataclass, field
import json
from pathlib import Path
import re
import sys
import unicodedata

###############################################################################
# Variables
###############################################################################
_ROOT_PATH: Path = Path(__file__).resolve().parent.parent
_DEFAULT_CONFIG_PATH: Path = _ROOT_PATH / "tools" / "fonts.json"
_FIRST_CODEPOINT: int = 0x20
_CP_REPLACEMENT: int = 0xFFFD
_CP_QUESTION_MARK: int = 0x3F
_MAX_BITMAP_SIZE: int = 0xFFFF
_MAX_GLYPHS: int = 0xFFFF
_RANGE_PATTERN = re.compile(r"^(0[xX][0-9A-Fa-f]+)-(0[xX][0-9A-Fa-f]+)$")
_REGENERATE_COMMAND: str = "python lib/Fonts/tools/bdf_to_unicode_font.py"

###############################################################################
# Classes
###############################################################################


@dataclass
class SourceFile:
    """A file which is fetched from the upstream repository."""

    path: str
    target: str
    sha256: str


@dataclass
class SourceConfig:
    """Upstream repository of font files."""

    url: str
    commit: str
    copyright: str
    license: str
    files: list[SourceFile] = field(default_factory=list)
    repository: str = ""
    license_text: str = ""


@dataclass
class FontConfig:
    """A font which shall be generated."""

    name: str
    source: str
    bdf: str
    output: str
    exclude: list[tuple[int, int]] = field(default_factory=list)
    alias: dict[int, int] = field(default_factory=dict)
    override: dict[int, list[int]] = field(default_factory=dict)


@dataclass
class FontsConfig:
    """Content of the font configuration file."""

    sources: dict[str, SourceConfig]
    fonts: list[FontConfig]


@dataclass
class BdfGlyph:
    """A glyph of a BDF font.

    The rows are left aligned in whole bytes, the most significant bit is the leftmost pixel.
    """

    width: int
    height: int
    x_offset: int
    y_offset: int
    advance: int
    rows: list[int]


@dataclass
class BdfFont:
    """A BDF font, modified lists the code points whose bitmap was replaced by apply_overrides."""

    ascent: int
    descent: int
    glyphs: dict[int, BdfGlyph]
    modified: list[int] = field(default_factory=list)


###############################################################################
# Functions
###############################################################################


def _parse_exclude(text: str) -> tuple[int, int]:
    """Parse an excluded code point range like "0x3000-0x9FFF".

    Args:
        text: Range as text.

    Returns:
        First and last code point of the range.

    Raises:
        ValueError: The text is not a valid range.
    """
    match = _RANGE_PATTERN.match(text)

    if match is None:
        raise ValueError(f"Invalid exclude range '{text}', expected e.g. '0x3000-0x9FFF'.")

    first = int(match.group(1), 16)
    last = int(match.group(2), 16)

    if first > last:
        raise ValueError(f"Invalid exclude range '{text}', first is greater than last.")

    return (first, last)


def _parse_alias(aliases: dict[str, str]) -> dict[int, int]:
    """Parse the alias map of a font, e.g. {"0xA0": "0x20"}.

    Args:
        aliases: Alias code point as text to target code point as text.

    Returns:
        Alias code point to target code point.

    Raises:
        ValueError: A code point is not a hexadecimal number.
    """
    result: dict[int, int] = {}

    for key, value in aliases.items():
        try:
            result[int(key, 16)] = int(value, 16)
        except ValueError as exc:
            raise ValueError(f"Invalid alias '{key}': '{value}', expected e.g. '0xA0': '0x20'.") from exc

    return result


def _parse_override(overrides: dict[str, list[str]]) -> dict[int, list[int]]:
    """Parse the glyph override map of a font, e.g. {"0x34": ["A0", "A0", "E0", "20", "20"]}.

    Args:
        overrides: Code point as text to the bitmap rows as hexadecimal text, in the BDF BITMAP format.

    Returns:
        Code point to bitmap rows.

    Raises:
        ValueError: A code point or a row is not a hexadecimal number.
    """
    result: dict[int, list[int]] = {}

    for key, rows in overrides.items():
        try:
            result[int(key, 16)] = [int(row, 16) for row in rows]
        except ValueError as exc:
            raise ValueError(f"Invalid override '{key}': {rows}, expected e.g. '0x34': ['A0', 'E0', '20'].") from exc

    return result


def load_config(path: Path) -> FontsConfig:
    """Load the font configuration.

    Args:
        path: Path to the JSON file.

    Returns:
        The configuration.

    Raises:
        ValueError: The configuration contains an invalid exclude range, alias or override.
    """
    data = json.loads(path.read_text(encoding="utf-8"))
    sources: dict[str, SourceConfig] = {}
    fonts: list[FontConfig] = []

    for key, source in data["sources"].items():
        sources[key] = SourceConfig(
            url=source["url"],
            commit=source["commit"],
            copyright=source["copyright"],
            license=source["license"],
            files=[SourceFile(item["path"], item["target"], item["sha256"]) for item in source["files"]],
            repository=source.get("repository", source["url"]),
        )

    for font in data["fonts"]:
        fonts.append(
            FontConfig(
                name=font["name"],
                source=font["source"],
                bdf=font["bdf"],
                output=font["output"],
                exclude=[_parse_exclude(item) for item in font.get("exclude", [])],
                alias=_parse_alias(font.get("alias", {})),
                override=_parse_override(font.get("override", {})),
            )
        )

    return FontsConfig(sources, fonts)


def _parse_glyph(lines: Iterator[str]) -> tuple[int, BdfGlyph]:
    """Parse the lines of one glyph, after its STARTCHAR line, up to and including ENDCHAR.

    Args:
        lines: Remaining lines of the BDF file.

    Returns:
        Encoding (code point, -1 if unencoded) and the glyph.
    """
    encoding = -1
    box = (0, 0, 0, 0)
    advance = 0
    rows: list[int] = []
    in_bitmap = False

    for line in lines:
        parts = line.split()

        if len(parts) == 0:
            continue

        if parts[0] == "ENDCHAR":
            break

        if in_bitmap is True:
            rows.append(int(parts[0], 16))
        elif parts[0] == "ENCODING":
            encoding = int(parts[1])
        elif parts[0] == "DWIDTH":
            advance = int(parts[1])
        elif parts[0] == "BBX":
            box = (int(parts[1]), int(parts[2]), int(parts[3]), int(parts[4]))
        elif parts[0] == "BITMAP":
            in_bitmap = True

    return (encoding, BdfGlyph(box[0], box[1], box[2], box[3], advance, rows))


def parse_bdf(path: Path) -> BdfFont:
    """Parse a BDF file.

    Args:
        path: Path to the BDF file.

    Returns:
        The font with all its glyphs, keyed by code point.
    """
    font = BdfFont(0, 0, {})
    lines = iter(path.read_text(encoding="utf-8").splitlines())

    for line in lines:
        parts = line.split()

        if len(parts) < 2:
            continue

        if parts[0] == "FONT_ASCENT":
            font.ascent = int(parts[1])
        elif parts[0] == "FONT_DESCENT":
            font.descent = int(parts[1])
        elif parts[0] == "STARTCHAR":
            encoding, glyph = _parse_glyph(lines)

            if encoding >= 0:
                font.glyphs[encoding] = glyph

    return font


def apply_overrides(font: BdfFont, overrides: dict[int, list[int]]) -> BdfFont:
    """Replace the bitmaps of glyphs, the bounding box and the advance of every glyph stay unchanged.

    Args:
        font: The BDF font, it is not modified.
        overrides: Code point to bitmap rows, left aligned in whole bytes like BdfGlyph.rows.

    Returns:
        A copy of the font with the replaced bitmaps and their code points in modified.

    Raises:
        ValueError: A code point has no glyph, the number of rows differs from the glyph height or a row is wider than the glyph.
    """
    glyphs = dict(font.glyphs)

    for codepoint, rows in overrides.items():
        if codepoint not in glyphs:
            raise ValueError(f"Override U+{codepoint:04X}: the font has no glyph to override.")

        glyph = glyphs[codepoint]
        row_bits = ((glyph.width + 7) // 8) * 8
        width_mask = ((1 << glyph.width) - 1) << (row_bits - glyph.width)

        if len(rows) != glyph.height:
            raise ValueError(f"Override U+{codepoint:04X}: {len(rows)} rows, the glyph has {glyph.height}.")

        if any((row & ~width_mask) != 0 for row in rows):
            raise ValueError(f"Override U+{codepoint:04X}: a row is wider than the glyph width {glyph.width}.")

        glyphs[codepoint] = dataclasses.replace(glyph, rows=list(rows))

    return dataclasses.replace(font, glyphs=glyphs, modified=sorted(set(font.modified) | set(overrides)))


def select_codepoints(font: BdfFont, excludes: list[tuple[int, int]]) -> list[int]:
    """Select the code points which shall be part of the generated font.

    Args:
        font: The BDF font.
        excludes: Ranges (first, last), both inclusive, which are left out.

    Returns:
        Sorted code points, without control characters and excluded ranges.
    """
    return sorted(
        cp for cp in font.glyphs if cp >= _FIRST_CODEPOINT and not any(first <= cp <= last for first, last in excludes)
    )


def build_ranges(codepoints: list[int], aliases: dict[int, int] | None = None) -> list[tuple[int, int, int]]:
    """Group sorted code points to ranges of consecutive code points.

    Every alias becomes a range of its own with one code point, which refers to the glyph of its target.

    Args:
        codepoints: Sorted code points without duplicates.
        aliases: Alias code point to target code point, the target must be in codepoints, the alias must not.

    Returns:
        Sorted list of (first code point, count, index of the first glyph).

    Raises:
        ValueError: An alias has a glyph already or its target has no glyph.
    """
    ranges: list[tuple[int, int, int]] = []

    for index, codepoint in enumerate(codepoints):
        if (len(ranges) > 0) and (ranges[-1][0] + ranges[-1][1] == codepoint):
            first, count, glyph_index = ranges[-1]
            ranges[-1] = (first, count + 1, glyph_index)
        else:
            ranges.append((codepoint, 1, index))

    for alias, target in (aliases or {}).items():
        if alias in codepoints:
            raise ValueError(f"Alias U+{alias:04X} has a glyph already.")

        if target not in codepoints:
            raise ValueError(f"Alias U+{alias:04X}: target U+{target:04X} has no glyph.")

        ranges.append((alias, 1, codepoints.index(target)))

    return sorted(ranges)


def pack_bitmap(glyph: BdfGlyph) -> bytes:
    """Pack the glyph bitmap, bits are continuous across rows and MSB first.

    The packed bitmap starts on a byte boundary and is padded with zero bits.

    Args:
        glyph: The glyph.

    Returns:
        The packed bitmap.
    """
    row_bits = ((glyph.width + 7) // 8) * 8
    bits: list[int] = []

    for row in glyph.rows[: glyph.height]:
        bits.extend((row >> (row_bits - 1 - x)) & 1 for x in range(glyph.width))

    bits.extend([0] * (-len(bits) % 8))

    return bytes(sum(bit << (7 - pos) for pos, bit in enumerate(bits[start : start + 8])) for start in range(0, len(bits), 8))


def glyph_y_offset(glyph: BdfGlyph, descent: int) -> int:
    """Calculate the y offset of the glyph, the cursor is on the bottom cell row.

    Args:
        glyph: The glyph.
        descent: Font descent.

    Returns:
        Y distance from the cursor position to the upper left corner of the glyph.
    """
    return 1 - (glyph.y_offset + glyph.height + descent)


def _comment_text(text: str) -> str:
    """Make a text safe for the use inside a C comment.

    Args:
        text: Any text.

    Returns:
        The text without comment terminators.
    """
    return text.replace("*/", "* /").replace("/*", "/ *")


def _glyph_label(codepoint: int) -> str:
    """Create the comment text of a glyph, the character only if it is safe in a source file.

    Args:
        codepoint: Unicode code point.

    Returns:
        E.g. "U+00B0 '°'" or "U+0300" for a combining character.
    """
    char = chr(codepoint)
    label = f"U+{codepoint:04X}"

    if (char.isprintable() is True) and (unicodedata.category(char)[0] != "M") and (char != "\\"):
        label += f" '{char}'"

    return label


def _check_byte_range(value: int, low: int, high: int, what: str, codepoint: int) -> None:
    """Check that a glyph value fits to its C type.

    Args:
        value: The value.
        low: Smallest allowed value.
        high: Greatest allowed value.
        what: Name of the value for the error message.
        codepoint: Code point of the glyph for the error message.

    Raises:
        ValueError: The value does not fit.
    """
    if not low <= value <= high:
        raise ValueError(f"U+{codepoint:04X}: {what} {value} is not in {low}..{high}.")


def _license_block(name: str, source: SourceConfig, modified: list[int]) -> str:
    """Create the license block of a generated header.

    Args:
        name: Font name.
        source: Upstream of the BDF file, including the verbatim text of its license.
        modified: Sorted code points whose glyph bitmap differs from the BDF file.

    Returns:
        The comment, which contains the attribution, the modified glyphs and the license text.
    """
    license_lines = [f" * {line}".rstrip() for line in _comment_text(source.license_text.strip()).splitlines()]
    modified_lines: list[str] = []

    if len(modified) > 0:
        modified_lines = [
            " *",
            " * Glyphs which differ from the BDF file:",
            *[f" * - {_comment_text(_glyph_label(codepoint))}" for codepoint in modified],
        ]

    lines = [
        f"/* {_comment_text(name)}: Unicode bitmap font, generated from a BDF file.",
        " *",
        f" * Do not edit. Regenerate with: {_REGENERATE_COMMAND}",
        " *",
        f" * Source:    {_comment_text(source.repository)}",
        f" * Commit:    {_comment_text(source.commit)}",
        f" * Copyright: {_comment_text(source.copyright)}",
        ' * The BDF files carry the comment "CC-BY".',
        *modified_lines,
        " *",
        " * The license of the source, verbatim:",
        " *",
        *license_lines,
        " */",
        "",
    ]

    return "\n".join(lines)


def read_license(root: Path, source: SourceConfig) -> str:
    """Read the committed license file of a source.

    Args:
        root: Folder, which the paths in the configuration are relative to.
        source: Upstream of the BDF file.

    Returns:
        Content of the file, whose path in the upstream is LICENSE.

    Raises:
        ValueError: The source has no LICENSE file.
    """
    for item in source.files:
        if item.path == "LICENSE":
            return (root / item.target).read_text(encoding="utf-8")

    raise ValueError("The source has no file with the path 'LICENSE'.")


def _render_tables(font: BdfFont, codepoints: list[int]) -> tuple[list[str], list[str], int]:
    """Render the lines of the bitmap array and the glyph array.

    Args:
        font: The BDF font.
        codepoints: Sorted code points which shall be part of the font.

    Returns:
        Lines of the bitmap array, lines of the glyph array and the size of the bitmap in bytes.

    Raises:
        ValueError: A glyph value does not fit to its C type.
    """
    bitmap_lines: list[str] = []
    glyph_lines: list[str] = []
    offset = 0

    for codepoint in codepoints:
        glyph = font.glyphs[codepoint]
        packed = pack_bitmap(glyph)
        y_offset = glyph_y_offset(glyph, font.descent)
        label = _comment_text(_glyph_label(codepoint))

        _check_byte_range(glyph.width, 0, 255, "width", codepoint)
        _check_byte_range(glyph.height, 0, 255, "height", codepoint)
        _check_byte_range(glyph.advance, 0, 255, "advance", codepoint)
        _check_byte_range(glyph.x_offset, -128, 127, "x offset", codepoint)
        _check_byte_range(y_offset, -128, 127, "y offset", codepoint)

        if len(packed) > 0:
            bitmap_lines.append("    " + ", ".join(f"0x{byte:02X}" for byte in packed) + f", /* {label} */")
        else:
            bitmap_lines.append(f"    /* {label}: no bitmap */")

        glyph_values = f"{offset}, {glyph.width}, {glyph.height}, {glyph.advance}, {glyph.x_offset}, {y_offset}"
        glyph_lines.append(f"    {{ {glyph_values} }}, /* {label} */")
        offset += len(packed)

    return (bitmap_lines, glyph_lines, offset)


def render_header(
    font: BdfFont, codepoints: list[int], name: str, source: SourceConfig, *, aliases: dict[int, int] | None = None
) -> str:
    """Render the C++ header of a font.

    Args:
        font: The BDF font.
        codepoints: Sorted code points which shall be part of the font.
        name: C++ name of the font.
        source: Upstream of the BDF file, including the verbatim text of its license.
        aliases: Alias code point to target code point, see build_ranges.

    Returns:
        The header file content.

    Raises:
        ValueError: The bitmap is too large, a value does not fit, there is no fallback glyph or an alias is invalid.
    """

    if len(codepoints) > _MAX_GLYPHS:
        raise ValueError(f"{name}: {len(codepoints)} glyphs, maximum is {_MAX_GLYPHS}.")

    if _CP_REPLACEMENT in codepoints:
        fallback = codepoints.index(_CP_REPLACEMENT)
    elif _CP_QUESTION_MARK in codepoints:
        fallback = codepoints.index(_CP_QUESTION_MARK)
    else:
        raise ValueError(f"{name}: neither U+FFFD nor '?' available as fallback glyph.")

    y_advance = font.ascent + font.descent
    _check_byte_range(y_advance, 0, 255, "yAdvance", 0)

    bitmap_lines, glyph_lines, bitmap_size = _render_tables(font, codepoints)

    if bitmap_size > _MAX_BITMAP_SIZE:
        raise ValueError(f"{name}: bitmap has {bitmap_size} bytes, maximum is {_MAX_BITMAP_SIZE}.")

    ranges = build_ranges(codepoints, aliases)
    range_lines = [f"    {{ 0x{first:X}, {count}, {index} }}," for first, count, index in ranges]
    guard = f"{name.upper()}_H"

    lines = [
        _license_block(name, source, [cp for cp in font.modified if cp in codepoints]),
        "/*******************************************************************************",
        "    DESCRIPTION",
        "*******************************************************************************/",
        "/**",
        f" * @file   {name}.h",
        f" * @brief  {name} Unicode bitmap font",
        " * @author Andreas Merkle <web@blue-andi.de>",
        " *",
        " * @addtogroup GFX",
        " *",
        " * @{",
        " */",
        "",
        f"#ifndef {guard}",
        f"#define {guard}",
        "",
        "/******************************************************************************",
        " * Includes",
        " *****************************************************************************/",
        '#include "UnicodeFont.h"',
        "#include <stdint.h>",
        "",
        "/******************************************************************************",
        " * Compiler Switches",
        " *****************************************************************************/",
        "",
        "/******************************************************************************",
        " * Macros",
        " *****************************************************************************/",
        "",
        "/******************************************************************************",
        " * Types and Classes",
        " *****************************************************************************/",
        "",
        "/******************************************************************************",
        " * Variables",
        " *****************************************************************************/",
        "",
        f"static const uint8_t {name}Bitmaps[] PROGMEM = {{",
        *bitmap_lines,
        "};",
        "",
        "/* {offset, width, height, advance cursor, x offset, y offset} */",
        f"static const GFXglyph {name}Glyphs[] PROGMEM = {{",
        *glyph_lines,
        "};",
        "",
        "/* {first code point, count, index of the first glyph} */",
        f"static const FontRange {name}Ranges[] PROGMEM = {{",
        *range_lines,
        "};",
        "",
        f"const UnicodeFont {name} PROGMEM = {{",
        f"    {name}Bitmaps,",
        f"    {name}Glyphs,",
        f"    {name}Ranges,",
        f"    {len(ranges)}, /* rangeCount */",
        f"    {fallback}, /* fallbackGlyphIndex */",
        f"    {y_advance}, /* yAdvance */",
        "};",
        "",
        "/******************************************************************************",
        " * Functions",
        " *****************************************************************************/",
        "",
        f"#endif /* {guard} */",
        "",
        "/** @} */",
        "",
    ]

    return "\n".join(lines)


def generate_font(root: Path, config: FontsConfig, font_config: FontConfig) -> str:
    """Generate one configured font.

    Args:
        root: Folder, which the paths in the configuration are relative to.
        config: The complete configuration.
        font_config: The font to generate.

    Returns:
        Summary line with the sizes of the generated font.

    Raises:
        ValueError: The font refers to an unknown source, has an invalid override or can not be generated.
    """
    if font_config.source not in config.sources:
        raise ValueError(f"{font_config.name}: unknown source '{font_config.source}'.")

    font = apply_overrides(parse_bdf(root / font_config.bdf), font_config.override)
    codepoints = select_codepoints(font, font_config.exclude)
    source = config.sources[font_config.source]
    source = dataclasses.replace(source, license_text=read_license(root, source))
    text = render_header(font, codepoints, font_config.name, source, aliases=font_config.alias)
    output = root / font_config.output

    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(text, encoding="utf-8", newline="\n")

    bitmap_size = sum(len(pack_bitmap(font.glyphs[cp])) for cp in codepoints)
    glyph_size = len(codepoints) * 8
    range_size = len(build_ranges(codepoints, font_config.alias)) * 8

    return f"{font_config.name}: bitmap {bitmap_size} bytes, glyphs {glyph_size} bytes ({len(codepoints)}), ranges {range_size} bytes"


###############################################################################
# Main
###############################################################################


def main(argv: list[str] | None = None) -> int:
    """Generate all fonts of the configuration.

    Args:
        argv: Command line arguments without the program name, None for sys.argv.

    Returns:
        Exit code, 0 on success.
    """
    parser = argparse.ArgumentParser(description="Generate Unicode font headers from BDF files.")
    parser.add_argument("--config", type=Path, default=_DEFAULT_CONFIG_PATH, help="Font configuration file.")
    parser.add_argument("--root", type=Path, default=_ROOT_PATH, help="Folder which the paths in the configuration are relative to.")
    args = parser.parse_args(argv)

    config = load_config(args.config)

    for font_config in config.fonts:
        print(generate_font(args.root, config, font_config))

    return 0


if __name__ == "__main__":
    sys.exit(main())
