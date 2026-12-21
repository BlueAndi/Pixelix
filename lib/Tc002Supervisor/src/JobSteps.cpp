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
 * @file   JobSteps.cpp
 * @brief  Steps of the device jobs: read, check and push
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "JobSteps.h"
#include "ChildProcess.h"
#include "DeviceInfo.h"
#include "JobPaths.h"
#include "MtdFlash.h"
#include "Services.h"
#include "Supervisor.h"
#include "SupervisorLog.h"

#include <BackupMeta.h>
#include <BootPolicy.h>
#include <LinuxFileOps.h>
#include <ResRules.h>
#include <Sha256.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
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

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Web update state of the replaced program: a pushed program must not be rolled back to or replaced by them. */
static const char* const WEB_UPDATE_STATE[] = { "/data/pixelix/bin/program.prev", "/data/pixelix/bin/program.failed", "/data/pixelix/state/update-pending" };

/** Program copy of the developer run script, removed to free RAM. */
static const char* RUN_SCRIPT_PROGRAM       = "/tmp/pixelix/program";

/** EasyUI.cfg of the mounted res. */
static const char* RES_CFG_PATH             = "/res/etc/EasyUI.cfg";

/** Files of the package, in the folder pkg of the job directory. */
static const char* const PACKAGE_FILES[]    = { "supervisor", "program", "data.tar" };

/** Number of PACKAGE_FILES. */
static const size_t PACKAGE_COUNT           = sizeof(PACKAGE_FILES) / sizeof(PACKAGE_FILES[0U]);

/** Index of the data archive in PACKAGE_FILES. */
static const size_t PACKAGE_DATA_IDX        = 2U;

/** MemAvailable in KiB, which reading res into the RAM disk needs (the restore limit of milestone 3). */
static const uint64_t READ_MEM_KIB          = 8192U + (ResRules::RES_SIZE / 1024U);

/** Free space in KiB, which must remain in the RAM disk besides the backup. */
static const uint64_t TMP_RESERVE_KIB       = 1024U;

/** Free space in KiB, which must remain on /data besides the pushed files. */
static const uint64_t DATA_RESERVE_KIB      = 1024U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

JobSteps::~JobSteps()
{
}

bool JobSteps::checkInput()
{
    bool isOk = false;

    if (false == DeviceInfo::readMac(m_status.mac))
    {
        fail(JobSequence::ERROR_INTERNAL, "Could not read the MAC address of wlan0.");
    }
    else if (JobKind::Update == m_request.kind)
    {
        isOk = true;

        for (size_t idx = 0U; (idx < PACKAGE_COUNT) && (true == isOk); ++idx)
        {
            isOk = LinuxFileOps::exists(packagePath(PACKAGE_FILES[idx]));

            if (false == isOk)
            {
                fail(JobSequence::ERROR_INPUT_MISSING, std::string("The package lacks ") + PACKAGE_FILES[idx] + ".");
            }
        }
    }
    else if (0 != access(jobPath(JobPaths::UNSQUASHFS_NAME).c_str(), X_OK))
    {
        fail(JobSequence::ERROR_INPUT_MISSING, "unsquashfs is missing in the job directory.");
    }
    else if (false == DeviceInfo::findResMtd(m_mtdChar, m_mtdBlock))
    {
        fail(JobSequence::ERROR_INTERNAL, "The MTD device of res was not found.");
    }
    else
    {
        isOk = true;
    }

    return isOk;
}

bool JobSteps::stopServices()
{
    const bool isOk = Services::stop(nullptr, 0U);

    /* The program copy of the run script is not needed while the apps are stopped and frees about 1.2 MB of RAM. */
    (void)LinuxFileOps::removeFile(RUN_SCRIPT_PROGRAM);

    if (false == isOk)
    {
        fail(JobSequence::ERROR_INTERNAL, "A service did not stop, see job.log.");
    }

    return isOk;
}

bool JobSteps::readRes()
{
    const std::string backupPath = jobPath(JobPaths::BACKUP_NAME);
    const uint64_t    neededKib  = (ResRules::RES_SIZE / 1024U) + TMP_RESERVE_KIB;
    uint64_t          memKib     = 0U;
    uint64_t          freeKib    = 0U;
    uint64_t          size       = 0U;
    bool              isOk       = false;

    if ((false == DeviceInfo::readMemAvailableKib(memKib)) || (READ_MEM_KIB > memKib))
    {
        fail(JobSequence::ERROR_NO_MEMORY, "MemAvailable is " + std::to_string(memKib) + " KiB, " + std::to_string(READ_MEM_KIB) + " KiB needed to read res.");
    }
    else if ((false == DeviceInfo::readFreeKib(m_request.jobDir, freeKib)) || (neededKib > freeKib))
    {
        fail(JobSequence::ERROR_NO_SPACE, "The job directory has " + std::to_string(freeKib) + " KiB free, " + std::to_string(neededKib) + " KiB needed.");
    }
    else if (false == MtdFlash::read(m_mtdChar.c_str(), backupPath.c_str()))
    {
        fail(JobSequence::ERROR_INTERNAL, "Reading res failed.");
    }
    else if ((false == LinuxFileOps::getFileSize(backupPath, size)) || (ResRules::RES_SIZE != size))
    {
        fail(JobSequence::ERROR_INTERNAL, "Reading res gave " + std::to_string(size) + " bytes instead of " + std::to_string(ResRules::RES_SIZE) + ".");
    }
    else if (false == MtdFlash::verify(backupPath.c_str(), m_mtdChar.c_str()))
    {
        fail(JobSequence::ERROR_INTERNAL, "Two reads of res differ, no backup.");
    }
    else
    {
        m_status.size = static_cast<uint32_t>(size);
        isOk          = true;
    }

    return isOk;
}

bool JobSteps::checkBackup()
{
    bool        isOk       = false;
    bool        isSquashfs = false;
    std::string listing;
    std::string cfgText;

    if (false == hashBackup(isSquashfs))
    {
        fail(JobSequence::ERROR_INTERNAL, "The backup could not be read.");
    }
    else if (false == isSquashfs)
    {
        fail(JobSequence::ERROR_NOT_SQUASHFS, "The res partition holds no squashfs, no backup.");
    }
    else if (false == listRes(listing))
    {
        fail(JobSequence::ERROR_INTERNAL, "Listing res with unsquashfs failed, see job.log.");
    }
    else if (false == DeviceInfo::readText(RES_CFG_PATH, cfgText))
    {
        fail(JobSequence::ERROR_INTERNAL, "Reading EasyUI.cfg of res failed.");
    }
    else
    {
        const std::map<std::string, ListingEntry> entries    = ResRules::parseListing(listing);
        const bool                                hasBootLib = (0U < entries.count(ResRules::BOOT_LIB_ENTRY));
        const bool                                isComplete = (0U < entries.count(ResRules::STOCK_LIB_ENTRY)) && (0U < entries.count(ResRules::CFG_ENTRY));

        m_status.pristine                                    = (true == ResRules::isPristineCfg(cfgText)) && (false == hasBootLib);

        if (false == isComplete)
        {
            fail(JobSequence::ERROR_UNKNOWN_RES, "The listing of res lacks lib/libzkgui.so or etc/EasyUI.cfg.");
        }
        else
        {
            const std::string text = BackupMeta::serialize(m_status.mac, m_status.sha256, m_status.pristine);

            isOk                   = LinuxFileOps::writeFileSafe(jobPath(JobPaths::BACKUP_META_NAME), text.c_str(), text.size());

            if (false == isOk)
            {
                fail(JobSequence::ERROR_INTERNAL, "Writing backup.json failed.");
            }
        }

        SupervisorLog::write("res lists %u entries, SHA-256 %s, pristine %d.", static_cast<unsigned int>(entries.size()), m_status.sha256.c_str(), (true == m_status.pristine) ? 1 : 0);
    }

    return isOk;
}

void JobSteps::removeBackup()
{
    (void)LinuxFileOps::removeFile(jobPath(JobPaths::BACKUP_NAME));
    (void)LinuxFileOps::removeFile(jobPath(JobPaths::BACKUP_META_NAME));
}

bool JobSteps::pushPixelix()
{
    uint64_t  totalBytes = 0U;
    uint64_t  freeKib    = 0U;
    bool      isOk       = true;
    char      counter[16U];
    const int counterLen = bootPolicyFormatAttempts(0, counter, static_cast<int>(sizeof(counter)));

    for (size_t idx = 0U; (idx < PACKAGE_COUNT) && (true == isOk); ++idx)
    {
        uint64_t size  = 0U;

        isOk           = LinuxFileOps::getFileSize(packagePath(PACKAGE_FILES[idx]), size);
        totalBytes    += size;
    }

    const uint64_t neededKib = ((totalBytes + 1023U) / 1024U) + DATA_RESERVE_KIB;

    if (false == isOk)
    {
        fail(JobSequence::ERROR_INPUT_MISSING, "The package is incomplete.");
    }
    else if ((true == DeviceInfo::readFreeKib(JobPaths::DATA_MOUNT, freeKib)) && (neededKib > freeKib))
    {
        fail(JobSequence::ERROR_NO_SPACE, "/data has " + std::to_string(freeKib) + " KiB free, " + std::to_string(neededKib) + " KiB needed.");
        isOk = false;
    }
    else if ((false == LinuxFileOps::makeDirectories(JobPaths::BIN_DIR)) || (false == LinuxFileOps::makeDirectories(JobPaths::STATE_DIR)))
    {
        fail(JobSequence::ERROR_INTERNAL, "Creating the work directory failed.");
        isOk = false;
    }
    else
    {
        for (size_t idx = 0U; idx < (sizeof(WEB_UPDATE_STATE) / sizeof(WEB_UPDATE_STATE[0U])); ++idx)
        {
            (void)LinuxFileOps::removeFile(WEB_UPDATE_STATE[idx]);
        }

        if ((false == installFile(PACKAGE_FILES[0U])) || (false == installFile(PACKAGE_FILES[1U])))
        {
            fail(JobSequence::ERROR_INTERNAL, "Copying program or supervisor into the work directory failed.");
            isOk = false;
        }
        else if (false == Supervisor::applyDataArchive(packagePath(PACKAGE_FILES[PACKAGE_DATA_IDX]), JobPaths::WORK_DIR))
        {
            fail(JobSequence::ERROR_INTERNAL, "Merging the data archive failed.");
            isOk = false;
        }
        else if ((0 >= counterLen) || (false == LinuxFileOps::writeFileSafe(JobPaths::BOOT_ATTEMPTS_PATH, counter, static_cast<size_t>(counterLen))))
        {
            fail(JobSequence::ERROR_INTERNAL, "Resetting the boot attempt counter failed.");
            isOk = false;
        }
        else
        {
            LinuxFileOps::syncDirectory(JobPaths::STATE_DIR);
        }
    }

    return isOk;
}

bool JobSteps::startServices()
{
    const bool isOk = Services::startAll();

    if (false == isOk)
    {
        fail(JobSequence::ERROR_INTERNAL, "A service did not start, power-cycle the device.");
    }

    return isOk;
}

void JobSteps::removeWorkFiles()
{
    removeBackup();
    (void)LinuxFileOps::removeFile(jobPath(JobPaths::LISTING_NAME));

    for (size_t idx = 0U; idx < PACKAGE_COUNT; ++idx)
    {
        (void)LinuxFileOps::removeFile(packagePath(PACKAGE_FILES[idx]));
    }
}

void JobSteps::fail(const char* error, const std::string& message)
{
    SupervisorLog::write("Failed (%s): %s", error, message.c_str());
    JobSequence::fail(m_status, error, message);
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool JobSteps::hashBackup(bool& isSquashfs)
{
    bool      isRead = false;
    const int fd     = open(jobPath(JobPaths::BACKUP_NAME).c_str(), O_RDONLY | O_CLOEXEC);

    if (0 <= fd)
    {
        struct stat info;

        if ((0 == fstat(fd, &info)) && (0 < info.st_size))
        {
            const size_t size = static_cast<size_t>(info.st_size);
            /* The backup lives in the RAM disk: the mapping uses its pages, no second copy in RAM. */
            void* data        = mmap(nullptr, size, PROT_READ, MAP_SHARED, fd, 0);

            if (MAP_FAILED != data)
            {
                const uint8_t* bytes = static_cast<const uint8_t*>(data);
                SquashfsInfo   squashfs;
                Sha256         sha;

                isSquashfs = ResRules::squashfsInfo(bytes, size, squashfs);
                sha.update(bytes, size);
                m_status.sha256 = sha.finishHex();
                isRead          = true;
                (void)munmap(data, size);
            }
        }

        (void)close(fd);
    }

    return isRead;
}

bool JobSteps::listRes(std::string& listing)
{
    bool              isOk        = false;
    const std::string listingPath = jobPath(JobPaths::LISTING_NAME);
    const std::string tool        = jobPath(JobPaths::UNSQUASHFS_NAME);
    const char*       argv[]      = { tool.c_str(), "-lln", m_mtdBlock.c_str(), nullptr };
    const int         fd          = open(listingPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);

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

bool JobSteps::installFile(const char* name)
{
    const std::string source = packagePath(name);
    const std::string target = std::string(JobPaths::BIN_DIR) + "/" + name;
    const std::string temp   = target + ".new";
    bool              isOk   = (true == LinuxFileOps::copyFile(source, temp, 0755)) && (true == LinuxFileOps::renameFile(temp, target));

    if (false == isOk)
    {
        (void)LinuxFileOps::removeFile(temp);
    }

    LinuxFileOps::syncDirectory(JobPaths::BIN_DIR);

    return isOk;
}

std::string JobSteps::packagePath(const char* name) const
{
    return jobPath(std::string(JobPaths::PACKAGE_DIR) + "/" + name);
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
