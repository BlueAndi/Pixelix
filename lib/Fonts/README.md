# Fonts

Bitmap fonts for the text rendering. Pixelix uses Unicode fonts which are generated from BDF files.

## Fonts

| Font           | Height | Glyphs | Source                                                |
| -------------- | ------ | ------ | ----------------------------------------------------- |
| `MatrixLight6` | 6 px   | 440    | [trip5/Matrix-Fonts](https://github.com/trip5/Matrix-Fonts) |
| `MatrixLight8` | 8 px   | 697    | [trip5/Matrix-Fonts](https://github.com/trip5/Matrix-Fonts) |

Every BDF glyph with a code point of `U+0020` or above is part of a font, except the CJK and Hangul ranges `U+1100-U+11FF`, `U+3000-U+9FFF` and `U+AC00-U+D7AF`.
A code point which is missing in a font is drawn as the font's `U+FFFD` glyph (or `?`, if the font has none).

## Upstream and license

- Repository: <https://github.com/trip5/Matrix-Fonts>
- Commit: `24dd4e0b14515368f093392ec1d8ef1c78c3956b`
- Copyright (c) 2026 Trip5
- License: MIT, see `bdf/matrix-fonts/LICENSE`. The BDF files are additionally marked `CC-BY`.

The attribution is repeated in every generated header and in `doc/USED-LIBRARIES.md`.
Every generated header contains the verbatim text of the committed `LICENSE` file of its source (the `files` entry with the path `LICENSE`).

## Configuration

`tools/fonts.json` describes the sources and the fonts:

- Source: `url` (download base, used by `fetch_font_sources.py`), `repository` (page which is shown as source in the generated header, optional, defaults to `url`), `commit`, `copyright`, `files` (with SHA-256). One of the files must have the path `LICENSE`.
- Font: `name`, `source`, `bdf`, `output`, `exclude` (code point ranges which are left out) and optionally `alias` and `override`.

`alias` maps a code point without glyph to a code point with a glyph, e.g. `"0xA0": "0x20"` draws the no-break space like a space.
The generator writes every alias as a range of one code point which points to the glyph of the target, so no glyph is duplicated.
An alias for a code point which has a glyph, or to a target without glyph, is an error.
The configured aliases map the space-like characters `U+00A0`, `U+2000-U+200A`, `U+202F` and `U+205F` to the space glyphs the BDF files contain (`U+0020`, `U+2002`, `U+2003`, `U+2009`).

`override` replaces the bitmap of a glyph without changing the committed BDF file, e.g. `"0x34": ["A0", "A0", "E0", "20", "20"]`.
The rows are hexadecimal like in the BDF `BITMAP` section (left aligned in whole bytes, most significant bit is the leftmost pixel).
Bounding box and advance of the glyph stay unchanged, so the number of rows must match the glyph height and no row may be wider than the glyph.
An override for a code point without glyph is an error.
Every generated header lists its overridden glyphs below the attribution, because they differ from the upstream font.

| Font           | Code point | Reason                                                                                   |
| -------------- | ---------- | ---------------------------------------------------------------------------------------- |
| `MatrixLight6` | `U+0034`   | The upstream `4` has a slanted top and is hard to tell apart from the `9`; it is drawn open with two vertical strokes on top. |

## Folder layout

| Folder   | Content                                                                                       |
| -------- | --------------------------------------------------------------------------------------------- |
| `tools/` | `fonts.json` (sources, checksums, fonts), `fetch_font_sources.py`, `bdf_to_unicode_font.py` and their tests |
| `bdf/`   | Fetched upstream files, one folder per source, committed                                      |
| `src/`   | C++ sources and the generated font headers, committed                                         |

Builds never need network access: the BDF files and the generated headers are committed.
The generated headers must not be edited by hand.

## Update workflow

Run it manually, never during a build.

```bash
# 1. Only when upstream or the selection changes: set "commit" (and files) in lib/Fonts/tools/fonts.json
python lib/Fonts/tools/fetch_font_sources.py --update-checksums
# 2. Generate all headers from the committed BDF files
python lib/Fonts/tools/bdf_to_unicode_font.py
clang-format -i lib/Fonts/src/MatrixLight*.h
# 3. Check and commit
python -m pytest lib/Fonts/tools
git add lib/Fonts/tools/fonts.json lib/Fonts/bdf lib/Fonts/src
```

Without `--update-checksums` the fetch script verifies the downloaded files against the SHA-256 values in `fonts.json` and aborts without writing anything on a mismatch.
Use clang-format 18 in step 2, otherwise `test_committed_font_headers_are_up_to_date` is skipped or fails.
