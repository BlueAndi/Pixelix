# Fonts

Bitmap fonts for the text rendering. Besides the legacy `TomThumb` font, Pixelix uses Unicode fonts which are generated from BDF files.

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
