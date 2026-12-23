"""Create previews of icons, showing every pixel as a LED dot.

The previews of all icon sets in doc/images/icons are created with this
script, so they look the same. A static icon gets a PNG preview, an animated
GIF an animated GIF preview with the same frame timing. Every icon size is
supported; the dot size is chosen so that the preview is about 90 pixels on
its longer side.

The preview of an icon is written to the preview directory of its icon set:
an icon in an icon8x8, icon16x16, ... directory belongs to the parent of that
directory, any other icon to its own directory. The preview has the name of
the icon. Icons which are not 8x8 pixels get their size appended, unless
their name already ends with it, e.g. btc_usd_16x16.png.

Requires Pillow (pip install pillow).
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
import argparse
import fnmatch
import sys
from pathlib import Path

# Pillow is needed only to create previews and therefore not installed in the CI.
from PIL import Image, ImageDraw  # pylint: disable=import-error

###############################################################################
# Variables
###############################################################################
_ICON_EXTENSIONS: tuple[str, ...] = (".bmp", ".gif", ".png")

_PREVIEW_DIR_NAME: str = "preview"

# Approximate size of the longer preview side in pixels.
_PREVIEW_SIZE: int = 88

# Smallest dot size in pixels.
_MIN_DOT_SIZE: int = 3

_COLOR_PANEL: tuple[int, int, int] = (24, 24, 24)
_COLOR_LED_OFF: tuple[int, int, int] = (12, 12, 12)
_COLOR_BLACK: tuple[int, int, int] = (0, 0, 0)

_DEFAULT_FRAME_DURATION: int = 100

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


def _read_frames(icon_path: Path) -> tuple[list[Image.Image], list[int]]:
    """Read all frames of an icon as RGB images.

    Args:
        icon_path: Path of the icon.

    Returns:
        The frames and their durations in milliseconds.
    """
    frames: list[Image.Image] = []
    durations: list[int] = []

    with Image.open(icon_path) as image:
        for index in range(getattr(image, "n_frames", 1)):
            image.seek(index)
            frames.append(image.convert("RGB"))
            durations.append(int(image.info.get("duration", _DEFAULT_FRAME_DURATION)))

    return frames, durations


def _render_leds(frame: Image.Image) -> Image.Image:
    """Render a frame as round LED dots on a dark panel.

    Args:
        frame: Icon frame in RGB.

    Returns:
        The preview frame.
    """
    width, height = frame.size
    dot = max(_MIN_DOT_SIZE, round(_PREVIEW_SIZE / max(width, height)))
    preview = Image.new("RGB", (width * dot + 1, height * dot + 1), _COLOR_PANEL)
    draw = ImageDraw.Draw(preview)

    for y_pos in range(height):
        for x_pos in range(width):
            color = frame.getpixel((x_pos, y_pos))

            if _COLOR_BLACK == color:
                color = _COLOR_LED_OFF

            draw.ellipse((x_pos * dot + 1, y_pos * dot + 1, x_pos * dot + dot - 1, y_pos * dot + dot - 1), fill=color)

    return preview


def _to_palette_frames(frames: list[Image.Image]) -> list[Image.Image]:
    """Convert RGB frames to palette frames with one common palette.

    Up to 256 colors are mapped exactly, otherwise the colors are reduced.

    Args:
        frames: Frames in RGB.

    Returns:
        Frames in palette mode.
    """
    colors = sorted({color for frame in frames for color in frame.getdata()})
    palette_frames: list[Image.Image] = []

    if len(colors) <= 256:
        index = {color: idx for idx, color in enumerate(colors)}
        palette = [value for color in colors for value in color]

        for frame in frames:
            palette_frame = Image.new("P", frame.size)
            palette_frame.putpalette(palette)
            palette_frame.putdata([index[color] for color in frame.getdata()])
            palette_frames.append(palette_frame)
    else:
        strip = Image.new("RGB", (frames[0].width * len(frames), frames[0].height))

        for idx, frame in enumerate(frames):
            strip.paste(frame, (idx * frame.width, 0))

        reference = strip.quantize(colors=256, dither=Image.Dither.NONE)
        palette_frames = [frame.quantize(palette=reference, dither=Image.Dither.NONE) for frame in frames]

    return palette_frames


def get_preview_path(icon_path: Path, size: tuple[int, int], is_animated: bool) -> Path:
    """Determine the path of the preview of an icon.

    Args:
        icon_path: Path of the icon.
        size: Icon width and height in pixels.
        is_animated: Whether the icon is animated.

    Returns:
        Path of the preview.
    """
    set_dir = icon_path.parent.parent if icon_path.parent.name.startswith("icon") else icon_path.parent
    size_suffix = f"_{size[0]}x{size[1]}"
    name = icon_path.stem

    if ((8, 8) != size) and (name.endswith(size_suffix) is False):
        name += size_suffix

    return set_dir / _PREVIEW_DIR_NAME / (name + (".gif" if is_animated is True else ".png"))


def create_preview(icon_path: Path) -> Path:
    """Create the preview of an icon.

    Args:
        icon_path: Path of the icon.

    Returns:
        Path of the created preview.
    """
    frames, durations = _read_frames(icon_path)
    is_animated = 1 < len(frames)
    preview_path = get_preview_path(icon_path, frames[0].size, is_animated)
    previews = [_render_leds(frame) for frame in frames]

    preview_path.parent.mkdir(parents=True, exist_ok=True)

    if is_animated is True:
        palette_frames = _to_palette_frames(previews)
        palette_frames[0].save(preview_path, save_all=True, append_images=palette_frames[1:], duration=durations, loop=0, disposal=1)
    else:
        previews[0].save(preview_path)

    return preview_path


def find_icons(paths: list[Path], excludes: list[str]) -> list[Path]:
    """Collect the icons from files and directories.

    Directories are searched recursively; their preview directories are skipped.

    Args:
        paths: Icon files and directories.
        excludes: File name patterns of icons to skip, e.g. "hum*".

    Returns:
        Sorted list of icon paths.
    """
    icons: set[Path] = set()

    for path in paths:
        if path.is_dir() is True:
            candidates = [item for item in path.rglob("*") if _PREVIEW_DIR_NAME not in item.relative_to(path).parts]
        else:
            candidates = [path]

        for candidate in candidates:
            is_excluded = any(fnmatch.fnmatch(candidate.name, pattern) for pattern in excludes)

            if (candidate.is_file() is True) and (candidate.suffix.lower() in _ICON_EXTENSIONS) and (is_excluded is False):
                icons.add(candidate)

    return sorted(icons)


def main() -> int:
    """Parse the command line and create the previews.

    Returns:
        Exit status, 0 on success and 1 if no icon was found.
    """
    parser = argparse.ArgumentParser(description="Create LED dot previews of icons.")
    parser.add_argument("paths", nargs="+", type=Path, help="Icon files or directories, e.g. an icon set")
    parser.add_argument("--exclude", action="append", default=[], help="File name pattern of icons to skip, e.g. 'hum*'; repeatable")
    args = parser.parse_args()
    icons = find_icons(args.paths, args.exclude)

    for icon_path in icons:
        print(f"{icon_path} -> {create_preview(icon_path)}")

    if 0 == len(icons):
        print("No icon found.")

    return 0 if 0 < len(icons) else 1

###############################################################################
# Main
###############################################################################


if __name__ == "__main__":
    sys.exit(main())
