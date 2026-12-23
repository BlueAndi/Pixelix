"""Apply a weather icon set to the OpenWeatherPlugin or the OpenMeteoPlugin.

An icon set is a directory below doc/images/icons/weather with the subdirectories
icon8x8 and icon16x16. Its weather icons are named by the OpenWeather icon ids
(01d, 01n, 02d, 02n, 03, 04, 09d, 09n, 10, 11, 13, 50) plus the OpenMeteo only
ids drizzle, hail and sleet. The 16x16 icons carry the suffix _16x16. Every
icon may be a bitmap (.bmp) or a GIF (.gif), e.g. an animated one.

The OpenMeteoPlugin shows overcast sky with icon 03, which corresponds to the
OpenWeather icon 04 (broken clouds). The plugin logo (std) is never replaced.
Because only files listed in the plugin's pixelix.json get into the filesystem
image, the file list is updated to the file types of the applied icons.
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
import re
import shutil
import sys
from pathlib import Path

###############################################################################
# Variables
###############################################################################
_REPO_ROOT: Path = Path(__file__).resolve().parents[4]

# Plugin icon id -> icon id in the icon set.
_PLUGIN_ICONS: dict[str, dict[str, str]] = {
    "OpenWeatherPlugin": {key: key for key in ("01d", "01n", "02d", "02n", "03", "04", "09d", "09n", "10", "11", "13", "50")},
    "OpenMeteoPlugin": {
        **{key: key for key in ("01d", "01n", "02d", "02n", "09d", "09n", "10", "11", "13", "50", "drizzle", "hail", "sleet")},
        "03": "04",
    },
}

# Icons which are applied only if the icon set provides them.
_OPTIONAL_ICONS: tuple[str, ...] = ("hum", "uvi", "wind")

# Icon directory -> file name suffix.
_SIZES: dict[str, str] = {"icon8x8": "", "icon16x16": "_16x16"}

_EXTENSIONS: tuple[str, ...] = (".bmp", ".gif")

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


def _find_icon(directory: Path, name: str) -> Path | None:
    """Find an icon file by its name without file extension.

    Args:
        directory: Directory to search in.
        name: File name without extension.

    Returns:
        Path of the icon, or None if no bitmap or GIF exists.
    """
    found = None

    for extension in _EXTENSIONS:
        candidate = directory / (name + extension)

        if candidate.is_file() is True:
            found = candidate
            break

    return found


def _plan(set_dir: Path, plugin: str) -> tuple[list[tuple[Path, Path]], list[str]]:
    """Determine which icon set files replace which plugin icons.

    Args:
        set_dir: Icon set directory.
        plugin: Plugin name, e.g. "OpenMeteoPlugin".

    Returns:
        Pairs of source file and destination file without extension, and the
        list of icons missing in the icon set.
    """
    copies: list[tuple[Path, Path]] = []
    missing: list[str] = []
    web_dir = _REPO_ROOT / "lib" / plugin / "web"
    icons = dict(_PLUGIN_ICONS[plugin])
    icons.update({key: key for key in _OPTIONAL_ICONS})

    for size, suffix in _SIZES.items():
        set_size_dir = set_dir / size

        if set_size_dir.is_dir() is False:
            print(f"{size}: not provided by the icon set, the plugin icons are kept.")
            continue

        for plugin_key, set_key in icons.items():
            source = _find_icon(set_size_dir, set_key + suffix)

            if source is not None:
                copies.append((source, web_dir / size / (plugin_key + suffix)))
            elif plugin_key not in _OPTIONAL_ICONS:
                missing.append(f"{size}/{set_key}{suffix}")

    return copies, missing


def _update_file_list(plugin: str, copies: list[tuple[Path, Path]]) -> None:
    """Update the file types of the copied icons in the plugin's pixelix.json.

    Args:
        plugin: Plugin name, e.g. "OpenMeteoPlugin".
        copies: Pairs of source file and destination file without extension.

    Returns:
        None.
    """
    json_path = _REPO_ROOT / "lib" / plugin / "pixelix.json"

    # Read and write without newline translation to keep the line endings.
    with open(json_path, encoding="utf-8", newline="") as file:
        text = file.read()

    for source, destination in copies:
        pattern = rf'("\./web/{destination.parent.name}/{re.escape(destination.name)})\.(?:bmp|gif)"'
        text = re.sub(pattern, rf'\1{source.suffix}"', text)

    with open(json_path, "w", encoding="utf-8", newline="") as file:
        file.write(text)


def apply_icon_set(set_dir: Path, plugin: str) -> bool:
    """Copy the icons of an icon set into the plugin and update its file list.

    Nothing is changed if an icon required by the plugin is missing in the
    icon set.

    Args:
        set_dir: Icon set directory.
        plugin: Plugin name, e.g. "OpenMeteoPlugin".

    Returns:
        Whether the icon set was applied.
    """
    is_applied = False
    copies, missing = _plan(set_dir, plugin)

    if 0 < len(missing):
        print(f"The icon set {set_dir.name} lacks icons required by the {plugin}: {', '.join(missing)}")
    else:
        for source, destination in copies:
            for extension in _EXTENSIONS:
                destination.with_name(destination.name + extension).unlink(missing_ok=True)

            shutil.copyfile(source, destination.with_name(destination.name + source.suffix))

        _update_file_list(plugin, copies)
        print(f"{len(copies)} icons of {set_dir.name} applied to the {plugin}.")
        is_applied = True

    return is_applied


def main() -> int:
    """Parse the command line and apply the icon set.

    Returns:
        Exit status, 0 on success and 1 if the icon set is incomplete.
    """
    parser = argparse.ArgumentParser(description="Apply a weather icon set to the OpenWeatherPlugin or the OpenMeteoPlugin.")
    parser.add_argument("set_dir", type=Path, help="Icon set directory, e.g. doc/images/icons/weather/ColorLess")
    parser.add_argument("plugin", nargs="?", default="OpenWeatherPlugin", choices=sorted(_PLUGIN_ICONS),
                        help="Plugin which gets the icons (default: OpenWeatherPlugin)")
    args = parser.parse_args()

    return 0 if apply_icon_set(args.set_dir.resolve(), args.plugin) is True else 1

###############################################################################
# Main
###############################################################################


if __name__ == "__main__":
    sys.exit(main())
