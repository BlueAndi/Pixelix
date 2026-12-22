"""Tests for copying the configuration icons which fit to the display layout."""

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
from pathlib import Path
import tempfile
import unittest

import copy_configuration_icons

###############################################################################
# Variables
###############################################################################

###############################################################################
# Classes
###############################################################################


class CopyConfigurationIconsTest(unittest.TestCase):
    """Verify the layout dependent icon selection with temporary folders."""

    def _create_sources(self, src: Path) -> None:
        """Create one icon set per size, each icon contains its size as text.

        Args:
            self: Test case instance.
            src: Folder, which shall contain one folder per icon size.

        Returns:
            None.
        """
        for size in ("icon8x8", "icon16x16"):
            (src / size).mkdir(parents=True)

            for name in ("smiley.bmp", "sun.bmp"):
                (src / size / name).write_text(size, encoding="utf-8")

    def test_icon_size_by_layout(self) -> None:
        """Check that only the 52x16 and 64x64 layouts select 16x16 icons.

        Args:
            self: Test case instance.

        Returns:
            None.
        """
        self.assertEqual("icon8x8", copy_configuration_icons.get_icon_size("LAYOUT_GENERIC"))
        self.assertEqual("icon8x8", copy_configuration_icons.get_icon_size("LAYOUT_32X8"))
        self.assertEqual("icon8x8", copy_configuration_icons.get_icon_size("LAYOUT_32X16"))
        self.assertEqual("icon16x16", copy_configuration_icons.get_icon_size("LAYOUT_52X16"))
        self.assertEqual("icon16x16", copy_configuration_icons.get_icon_size("LAYOUT_64X64"))

    def test_copy_replaces_icons_of_other_size(self) -> None:
        """Check that a layout change replaces the icons and keeps other files.

        Args:
            self: Test case instance.

        Returns:
            None.
        """
        with tempfile.TemporaryDirectory() as temporary:
            src = Path(temporary) / "src"
            dst = Path(temporary) / "dst"
            self._create_sources(src)
            dst.mkdir()
            (dst / "slotConfig.json").write_text("{}", encoding="utf-8")

            copied = copy_configuration_icons.copy_configuration_icons("LAYOUT_52X16", str(src), str(dst))
            self.assertEqual(["smiley.bmp", "sun.bmp"], copied)
            self.assertEqual("icon16x16", (dst / "smiley.bmp").read_text(encoding="utf-8"))

            copied = copy_configuration_icons.copy_configuration_icons("LAYOUT_32X8", str(src), str(dst))
            self.assertEqual(["smiley.bmp", "sun.bmp"], copied)
            self.assertEqual("icon8x8", (dst / "sun.bmp").read_text(encoding="utf-8"))
            self.assertEqual("{}", (dst / "slotConfig.json").read_text(encoding="utf-8"))

    def test_missing_size_removes_stale_icons(self) -> None:
        """Check that without a fitting icon set no stale icons remain.

        Args:
            self: Test case instance.

        Returns:
            None.
        """
        with tempfile.TemporaryDirectory() as temporary:
            src = Path(temporary) / "src"
            dst = Path(temporary) / "dst"
            self._create_sources(src)
            (src / "icon16x16" / "smiley.bmp").unlink()
            (src / "icon16x16" / "sun.bmp").unlink()
            (src / "icon16x16").rmdir()

            copy_configuration_icons.copy_configuration_icons("LAYOUT_32X8", str(src), str(dst))
            copied = copy_configuration_icons.copy_configuration_icons("LAYOUT_64X64", str(src), str(dst))
            self.assertEqual([], copied)
            self.assertFalse((dst / "smiley.bmp").exists())
            self.assertFalse((dst / "sun.bmp").exists())

###############################################################################
# Functions
###############################################################################

###############################################################################
# Main
###############################################################################


if __name__ == "__main__":
    unittest.main()
