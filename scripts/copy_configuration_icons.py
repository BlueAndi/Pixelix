"""Copy the configuration icons which fit to the display layout."""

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
import os
import shutil

###############################################################################
# Variables
###############################################################################
_ICON_SRC_PATH: str = "./doc/images/configuration"
_ICON_DST_PATH: str = "./data/configuration"
_ICON_SIZE_DEFAULT: str = "icon8x8"

# Layouts whose views show 16x16 icons, equal to the plugin icon selection in their pixelix.json.
_ICON_SIZE_BY_LAYOUT: dict[str, str] = {
    "LAYOUT_52X16": "icon16x16",
    "LAYOUT_64X64": "icon16x16"
}

###############################################################################
# Classes
###############################################################################

###############################################################################
# Functions
###############################################################################


def get_icon_size(layout: str) -> str:
    """Get the icon size folder name which fits to the display layout.

    Args:
        layout: Display layout, e.g. "LAYOUT_32X8".

    Returns:
        Folder name of the icon size, e.g. "icon8x8".
    """
    return _ICON_SIZE_BY_LAYOUT.get(layout, _ICON_SIZE_DEFAULT)


def _list_icon_names(src_path: str) -> list[str]:
    """List the file names of all icons in all icon size folders.

    Args:
        src_path: Path to the folder, which contains one folder per icon size.

    Returns:
        Sorted file names without duplicates.
    """
    names: set[str] = set()

    if os.path.isdir(src_path) is True:
        for size in os.listdir(src_path):
            size_path = os.path.join(src_path, size)

            if os.path.isdir(size_path) is True:
                names.update(name for name in os.listdir(size_path) if os.path.isfile(os.path.join(size_path, name)))

    return sorted(names)


def copy_configuration_icons(layout: str, src_path: str = _ICON_SRC_PATH, dst_path: str = _ICON_DST_PATH) -> list[str]:
    """Copy the configuration icons which fit to the display layout.

    The icons are not scaled by the firmware, therefore they are available
    in one size per layout family. They are a generated part of the filesystem
    image and not under version control. Icons of another size, left over
    from a build for another layout, are removed first. Other files in the
    destination, like configuration files, are kept.

    Args:
        layout: Display layout, e.g. "LAYOUT_32X8".
        src_path: Path to the folder, which contains one folder per icon size.
        dst_path: Path to the destination folder.

    Returns:
        File names of the copied icons.
    """
    size = get_icon_size(layout)
    size_path = os.path.join(src_path, size)
    copied: list[str] = []

    for name in _list_icon_names(src_path):
        dst_full_path = os.path.join(dst_path, name)

        if os.path.isfile(dst_full_path) is True:
            os.remove(dst_full_path)

    if os.path.isdir(size_path) is False:
        print(f"Configuration icons: none available for {layout}, expected {size_path}.")
    else:
        os.makedirs(dst_path, exist_ok=True)

        for name in sorted(os.listdir(size_path)):
            src_full_path = os.path.join(size_path, name)

            if os.path.isfile(src_full_path) is True:
                shutil.copyfile(src_full_path, os.path.join(dst_path, name))
                copied.append(name)

        print(f"Configuration icons: {len(copied)} of {size} copied to {dst_path}.")

    return copied

###############################################################################
# Main
###############################################################################
