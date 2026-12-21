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
 * @file   ResImage.cpp
 * @brief  Build and check of the new res image on the device
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "ResImage.h"
#include "ChildProcess.h"
#include "DeviceInfo.h"
#include "JobPaths.h"
#include "MemWatch.h"
#include "MtdFlash.h"
#include "SupervisorLog.h"

#include <JobSequence.h>
#include <LinuxFileOps.h>
#include <ResImagePlan.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static std::string resImageStageDir(const std::string& jobDir);
static std::string resImageMemText(bool isRead, uint64_t kib);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Upper bound of the staged files. */
static const size_t MAX_STAGED_FILES = 8U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

const char* ResImage::build(const std::string& jobDir, const std::map<std::string, ListingEntry>& entries, const std::string& cfgText, uint32_t mkfsTime, std::string& message)
{
    const char* error   = JobSequence::ERROR_INTERNAL;
    uint64_t    freeKib = 0U;
    ImagePaths  paths;
    ImagePlan   plan;

    paths.stageDir    = resImageStageDir(jobDir);
    paths.bootLibPath = jobDir + "/" + JobPaths::BOOT_LIB_NAME;
    paths.imagePath   = JobPaths::NEW_IMAGE_PATH;

    if (nullptr != ResImagePlan::plan(entries, cfgText, mkfsTime, paths, plan))
    {
        error   = JobSequence::ERROR_UNKNOWN_RES;
        message = "res is neither stock nor a Pixelix installation (etc/EasyUI.cfg does not start /res/lib/libzkgui.so).";
    }
    else if ((false == DeviceInfo::readFreeKib(JobPaths::DATA_MOUNT, freeKib)) || (IMAGE_SPACE_KIB > freeKib))
    {
        error   = JobSequence::ERROR_NO_SPACE;
        message = "Not enough free space on /data for the new image: " + std::to_string(freeKib) + " KiB free, " + std::to_string(IMAGE_SPACE_KIB) + " KiB needed.";
    }
    else if ((false == LinuxFileOps::makeDirectories(paths.stageDir)) || (false == LinuxFileOps::makeDirectories(JobPaths::INSTALL_DIR)))
    {
        message = "Creating the stage or image folder failed.";
    }
    else
    {
        bool isStaged = true;

        SupervisorLog::write("%s /data has %u KiB free.", (InstallKind::Fresh == plan.kind) ? "Fresh install: the stock EasyUI.cfg becomes EasyUI-ulanzi.cfg." : "Reinstall: EasyUI-ulanzi.cfg of res is kept.", static_cast<unsigned int>(freeKib));

        for (size_t idx = 0U; (idx < plan.staged.size()) && (MAX_STAGED_FILES > idx) && (true == isStaged); ++idx)
        {
            const StagedFile& file = plan.staged[idx];

            isStaged               = LinuxFileOps::writeFileSafe(file.path, file.content.c_str(), file.content.size());
        }

        if (false == isStaged)
        {
            message = "Staging the files of the new image failed.";
        }
        else
        {
            error = runMksquashfs(jobDir + "/" + JobPaths::MKSQUASHFS_NAME, plan.args, message);
        }
    }

    return error;
}

const char* ResImage::check(const std::string& jobDir, const std::map<std::string, ListingEntry>& oldEntries, uint64_t oldImageSize, const std::string& mtdChar, bool& isIdentical, std::string& listing, std::string& message)
{
    const char* error = JobSequence::ERROR_IMAGE_CHECK;
    uint64_t    size  = 0U;

    isIdentical       = false;

    if (false == LinuxFileOps::getFileSize(JobPaths::NEW_IMAGE_PATH, size))
    {
        error   = JobSequence::ERROR_BUILD_FAILED;
        message = "The new image is missing.";
    }
    else if (false == list(jobDir + "/" + JobPaths::UNSQUASHFS_NAME, JobPaths::NEW_IMAGE_PATH, jobDir + "/" + JobPaths::LISTING_NAME, listing))
    {
        message = "Listing the new image with unsquashfs failed, see job.log.";
    }
    else
    {
        error = ResImagePlan::checkImage(oldEntries, ResRules::parseListing(listing), size, message);

        if (nullptr == error)
        {
            isIdentical = (oldImageSize == size) && (true == MtdFlash::verify(JobPaths::NEW_IMAGE_PATH, mtdChar.c_str()));
            SupervisorLog::write("New image: %u bytes, %s the current res.", static_cast<unsigned int>(size), (true == isIdentical) ? "identical to" : "differs from");
        }
    }

    return error;
}

bool ResImage::list(const std::string& unsquashfs, const std::string& source, const std::string& listingPath, std::string& listing)
{
    bool        isOk   = false;
    const char* argv[] = { unsquashfs.c_str(), "-lln", source.c_str(), nullptr };
    const int   fd     = open(listingPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);

    if (0 <= fd)
    {
        ChildProcess lister;

        if (ChildProcess::START_OK == lister.start(argv, "/", fd))
        {
            isOk = lister.waitExit(LISTING_TIMEOUT_MS);
        }

        (void)close(fd);
    }

    if ((true == isOk) && (false == DeviceInfo::readText(listingPath, listing)))
    {
        isOk = false;
    }

    (void)LinuxFileOps::removeFile(listingPath);

    return isOk;
}

void ResImage::remove(const std::string& jobDir)
{
    const std::string stageDir = resImageStageDir(jobDir);
    const char* const names[]  = { "EasyUI.cfg", "EasyUI-ulanzi.cfg" };

    for (size_t idx = 0U; idx < (sizeof(names) / sizeof(names[0U])); ++idx)
    {
        (void)LinuxFileOps::removeFile(stageDir + "/" + names[idx]);
    }

    (void)rmdir(stageDir.c_str());
    (void)LinuxFileOps::removeFile(JobPaths::NEW_IMAGE_PATH);
    (void)rmdir(JobPaths::INSTALL_DIR);
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

const char* ResImage::runMksquashfs(const std::string& tool, const std::vector<std::string>& args, std::string& message)
{
    const char*              error     = nullptr;
    uint64_t                 beforeKib = 0U;
    uint64_t                 afterKib  = 0U;
    const bool               isBefore  = DeviceInfo::readMemAvailableKib(beforeKib);
    std::vector<const char*> argv;
    MemWatchResult           result;

    if ((false == isBefore) || (BUILD_MIN_MEM_KIB > beforeKib))
    {
        error   = JobSequence::ERROR_NO_MEMORY;
        message = "MemAvailable is " + resImageMemText(isBefore, beforeKib) + " KiB (" + std::to_string(BUILD_MIN_MEM_KIB) + " KiB needed), mksquashfs is not started.";
    }
    else
    {
        argv.reserve(args.size() + 2U);
        argv.push_back(tool.c_str());

        for (size_t idx = 0U; idx < args.size(); ++idx)
        {
            argv.push_back(args[idx].c_str());
        }

        argv.push_back(nullptr);
        (void)fflush(stdout);
        MemWatch::run(MEMWATCH_LIMIT_KIB, argv.data(), result);

        const bool isAfter = DeviceInfo::readMemAvailableKib(afterKib);

        SupervisorLog::write("MemAvailable before/lowest during/after the build: %s/%s/%s KiB.", resImageMemText(true, beforeKib).c_str(), resImageMemText(result.hasMinAvailable, result.minAvailableKib).c_str(), resImageMemText(isAfter, afterKib).c_str());

        if (true == result.isKilled)
        {
            error   = JobSequence::ERROR_BUILD_FAILED;
            message = "mksquashfs was killed by the memory watch: MemAvailable dropped below " + std::to_string(MEMWATCH_LIMIT_KIB) + " KiB or could not be read (lowest " + resImageMemText(result.hasMinAvailable, result.minAvailableKib) + " KiB). Nothing was flashed.";
        }
        else if (0 != result.exitCode)
        {
            error   = JobSequence::ERROR_BUILD_FAILED;
            message = "Building the new res image failed (exit code " + std::to_string(result.exitCode) + "), see job.log.";
        }
        else
        {
            /* Built. */
        }
    }

    return error;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Get the folder of the staged files.
 *
 * @param[in] jobDir    Job directory
 *
 * @return Path
 */
static std::string resImageStageDir(const std::string& jobDir)
{
    return jobDir + "/" + JobPaths::STAGE_DIR;
}

/**
 * Format a MemAvailable value for the log.
 *
 * @param[in] isRead    Could the value be read?
 * @param[in] kib       Value in KiB
 *
 * @return Value or "unknown"
 */
static std::string resImageMemText(bool isRead, uint64_t kib)
{
    return (true == isRead) ? std::to_string(kib) : std::string("unknown");
}
