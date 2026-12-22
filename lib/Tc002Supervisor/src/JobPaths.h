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
 * @file   JobPaths.h
 * @brief  Paths of the work directory of Pixelix and of the job directory
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef JOB_PATHS_H
#define JOB_PATHS_H

/******************************************************************************
 * Includes
 *****************************************************************************/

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
 * Paths, which the supervisor commands and the device jobs share: the work
 * directory of Pixelix in /data and the file names inside a job directory.
 */
namespace JobPaths
{

/** Filesystem of the work directory. */
static constexpr const char* DATA_MOUNT              = "/data";

/** Work directory of Pixelix. */
static constexpr const char* WORK_DIR                = "/data/pixelix";

/** Programs of Pixelix: program and supervisor. */
static constexpr const char* BIN_DIR                 = "/data/pixelix/bin";

/** State of the supervisor and the bootstrap library. */
static constexpr const char* STATE_DIR               = "/data/pixelix/state";

/** Boot attempt counter of the bootstrap library. */
static constexpr const char* BOOT_ATTEMPTS_PATH      = "/data/pixelix/state/boot-attempts";

/** Name of the version file of the installed supervisor, in the state directory. */
static constexpr const char* SUPERVISOR_VERSION_NAME = "supervisor-version";

/** Name of the version file of the installed program, in the state directory. A web update of the program removes it. */
static constexpr const char* PROGRAM_VERSION_NAME    = "program-version";

/** Version file of the installed supervisor, written by the push of Pixelix. */
static constexpr const char* SUPERVISOR_VERSION_PATH = "/data/pixelix/state/supervisor-version";

/** Version file of the installed program, written by the push of Pixelix. */
static constexpr const char* PROGRAM_VERSION_PATH    = "/data/pixelix/state/program-version";

/** Folder of the new res image: /data (flash), because the image in the RAM disk leaves too little memory for adbd. */
static constexpr const char* INSTALL_DIR             = "/data/pixelix/install";

/** New res image, written by mksquashfs. */
static constexpr const char* NEW_IMAGE_PATH          = "/data/pixelix/install/new.bin";

/** Lock of the job directory, holds the PID of the job process. */
static constexpr const char* LOCK_NAME               = "lock";

/** Status of the last job. */
static constexpr const char* STATUS_NAME             = "status";

/** Log of the last job. */
static constexpr const char* LOG_NAME                = "job.log";

/** Backup of res. */
static constexpr const char* BACKUP_NAME             = "backup.bin";

/** Side file of the backup. */
static constexpr const char* BACKUP_META_NAME        = "backup.json";

/** Temporary listing of res. */
static constexpr const char* LISTING_NAME            = "res-listing.txt";

/** unsquashfs, pushed by the client. */
static constexpr const char* UNSQUASHFS_NAME         = "unsquashfs";

/** mksquashfs, pushed by the client. */
static constexpr const char* MKSQUASHFS_NAME         = "mksquashfs";

/** Bootstrap library, pushed by the client together with the tools (the image build needs it). */
static constexpr const char* BOOT_LIB_NAME           = "libpixelix-boot.so";

/** Folder of the files, which the new image adds. */
static constexpr const char* STAGE_DIR               = "stage";

/** Prefix of an acknowledge file, followed by its token. */
static constexpr const char* ACK_PREFIX              = "ack-";

/** Folder of the package, which the client pushes at package-pushed. */
static constexpr const char* PACKAGE_DIR             = "pkg";

} /* namespace JobPaths */

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* JOB_PATHS_H */

/** @} */
