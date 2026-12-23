"""Link the platform specific library of the mbed TLS entropy source.

The entropy source of mbed TLS uses the system random number generator. On
Windows it is BCryptGenRandom, which is provided by bcrypt and must be linked
explicitly. On Linux (also the static musl build for the Ulanzi TC002) it is
the getrandom() system call of the C library, therefore nothing has to be linked.

The target operating system is taken from the PIXELIX_TARGET_OS construction
variable, which a cross toolchain sets (see scripts/toolchain_zig.py). Without
it, the host is the target.

Author: Andreas Merkle <web@blue-andi.de>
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

################################################################################
# Imports
################################################################################
import sys
from typing import Any

Import("env")  # pylint: disable=undefined-variable

################################################################################
# Variables
################################################################################

################################################################################
# Classes
################################################################################

################################################################################
# Functions
################################################################################


def _link_entropy_library(build_env: Any) -> None:
    """Add the entropy library of the host to the linker.

    Args:
        build_env: SCons library build environment.

    Returns:
        None.
    """
    target_os = build_env.get("PIXELIX_TARGET_OS", sys.platform)

    if target_os.startswith("win"):
        # The library is appended to the linker command of the whole program,
        # not only of this library, therefore the global environment is used.
        build_env.Append(LIBS=["bcrypt"])

################################################################################
# Main
################################################################################


_link_entropy_library(env)  # pylint: disable=undefined-variable
