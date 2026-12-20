/* MIT License
 *
 * Copyright (c) 2019 - 2026 Andreas Merkle <web@blue-andi.de>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/*******************************************************************************
    DESCRIPTION
*******************************************************************************/
/**
 * @file   Tc002UpdatePaths.h
 * @brief  Staging paths and space reserves of the TC002 web update, shared by Pixelix and the supervisor
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef TC002_UPDATE_PATHS_H
#define TC002_UPDATE_PATHS_H

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Pixelix stages a web update in a RAM disk and requests a restart; the
 * supervisor applies it before the next start. Both sides use these paths and
 * reserves.
 */
namespace Tc002UpdatePaths
{

/** Firmware, which Pixelix staged for the next start. */
static constexpr const char* STAGED_PROGRAM_PATH      = "/tmp/pixelix/update/program";

/** Filesystem archive, which Pixelix staged for the next start. */
static constexpr const char* STAGED_DATA_PATH         = "/tmp/pixelix/update/data.tar";

/** Suffix of the part file, which an upload writes before it is complete. */
static constexpr const char* PART_SUFFIX              = ".part";

/** Part file of the firmware upload. */
static constexpr const char* STAGED_PROGRAM_PART_PATH = "/tmp/pixelix/update/program.part";

/** Part file of the filesystem archive upload. */
static constexpr const char* STAGED_DATA_PART_PATH    = "/tmp/pixelix/update/data.tar.part";

/** Filesystem of the staging directory (RAM disk). */
static constexpr const char* STAGING_FILESYSTEM       = "/tmp";

/** Filesystem of the installed program and its data. */
static constexpr const char* PROGRAM_FILESYSTEM       = "/data";

/** Space in byte, which shall stay free on the program filesystem after a firmware update. */
static constexpr uint64_t PROGRAM_DATA_RESERVE        = 64U * 1024U;

/** Space in byte, which shall stay free on the program filesystem after a filesystem update. */
static constexpr uint64_t ARCHIVE_DATA_RESERVE        = 512U * 1024U;

/**
 * Available memory in byte, which shall stay after an upload was staged in
 * the RAM disk. adbd needs about 8 MiB to open a shell.
 */
static constexpr uint64_t MEMORY_RESERVE              = 8U * 1024U * 1024U;

/** Maximum size of an upload in byte (firmware about 1.2 MB, archive about 1.1 MB). */
static constexpr uint64_t MAX_UPLOAD_SIZE             = 4U * 1024U * 1024U;

} /* namespace Tc002UpdatePaths */

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* TC002_UPDATE_PATHS_H */

/** @} */
