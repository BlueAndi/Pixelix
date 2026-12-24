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
 * @brief  Steps of the device jobs: read, check, build, push and flash
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "JobSteps.h"
#include "DeviceInfo.h"
#include "JobPaths.h"
#include "MtdFlash.h"
#include "ResImage.h"
#include "InitServices.h"
#include "Supervisor.h"
#include "SupervisorLog.h"
#include "SupervisorVersion.h"

#include <BackupMeta.h>
#include <BootPolicy.h>
#include <JobPolicy.h>
#include <LinuxFileOps.h>
#include <Sha256.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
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

static int  jobStepsRemoveEntry(const char* path, const struct stat* info, int type, struct FTW* walk);
static bool jobStepsRemoveTree(const char* path);
static void jobStepsRemoveDirFiles(const std::string& dirPath);
static bool jobStepsIsError(const char* error, const char* code);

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

/** MemAvailable in KiB, which the read of res into the RAM disk needs (backup, install): the res image plus room for the adb shells of the client after the copy landed in the RAM disk. */
static const uint64_t READ_RES_MEM_KIB      = (ResRules::RES_SIZE / 1024U) + 4096U;

/** MemAvailable in KiB, which the restore needs before the PC pushes the backup into the RAM disk (milestone 3 value). */
static const uint64_t RESTORE_MEM_KIB       = 8192U + (ResRules::RES_SIZE / 1024U);

/** Free space in KiB, which must remain in the RAM disk besides the backup. */
static const uint64_t TMP_RESERVE_KIB       = 1024U;

/** Upper bound of the open directories, while the work directory is removed. */
static const int MAX_WALK_FDS               = 16;

/** Upper bound of the entries of the package folder. */
static const size_t MAX_PACKAGE_ENTRIES     = 64U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

JobSteps::~JobSteps()
{
}

bool JobSteps::checkInput()
{
    bool isOk = false;

    if (JobKind::Update == m_request.kind)
    {
        /* The update does not touch res, it needs neither the MAC nor the MTD device. */
        isOk = checkPackage();
    }
    else if (false == DeviceInfo::readMac(m_status.mac))
    {
        fail(JobSequence::ERROR_INTERNAL, "Could not read the MAC address of wlan0.");
    }
    else if (false == checkTools())
    {
        /* The failure is in the status. */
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
    const char* const* extra      = nullptr;
    size_t             extraCount = 0U;
    bool               isOk       = false;

    if (JobKind::Install == m_request.kind)
    {
        extra      = InitServices::BUILD_SERVICES;
        extraCount = InitServices::BUILD_SERVICES_COUNT;
    }
    else if (JobKind::Restore == m_request.kind)
    {
        extra      = InitServices::RESTORE_SERVICES;
        extraCount = InitServices::RESTORE_SERVICES_COUNT;
    }
    else
    {
        /* Only the app services. */
    }

    /* The restart of the services below is no boot attempt, remember the counter. */
    saveBootAttempts();

    isOk = InitServices::stop(extra, extraCount);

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

    if ((false == DeviceInfo::readMemAvailableKib(memKib)) || (READ_RES_MEM_KIB > memKib))
    {
        fail(JobSequence::ERROR_NO_MEMORY, "MemAvailable is " + std::to_string(memKib) + " KiB, " + std::to_string(READ_RES_MEM_KIB) + " KiB needed to read res.");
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
    uint64_t    size       = 0U;
    std::string listing;
    std::string cfgText;

    if (false == hashBackup(isSquashfs, size))
    {
        fail(JobSequence::ERROR_INTERNAL, "The backup could not be read.");
    }
    else if (false == isSquashfs)
    {
        fail(JobSequence::ERROR_NOT_SQUASHFS, "The res partition holds no squashfs, no backup.");
    }
    else if (false == ResImage::list(jobPath(JobPaths::UNSQUASHFS_NAME), m_mtdBlock, jobPath(JobPaths::LISTING_NAME), listing))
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

        /* The image build needs the listing and EasyUI.cfg of the current res. */
        m_resEntries = entries;
        m_cfgText    = cfgText;
    }

    return isOk;
}

void JobSteps::removeBackup()
{
    (void)LinuxFileOps::removeFile(jobPath(JobPaths::BACKUP_NAME));
    (void)LinuxFileOps::removeFile(jobPath(JobPaths::BACKUP_META_NAME));
}

bool JobSteps::buildImage()
{
    std::string message;
    const char* error = ResImage::build(m_request.jobDir, m_resEntries, m_cfgText, m_resInfo.mkfsTime, message);

    if (nullptr != error)
    {
        fail(error, message);
    }

    return (nullptr == error);
}

bool JobSteps::checkImage()
{
    std::string listing;
    std::string message;
    const char* error = ResImage::check(m_request.jobDir, m_resEntries, m_resInfo.imageSize(), m_mtdChar, m_isImageIdentical, listing, message);

    if (nullptr != error)
    {
        fail(error, message);
    }
    else if (true == m_request.isDryRun)
    {
        SupervisorLog::write("Dry run: nothing was flashed or pushed to /data/pixelix. Listing of the new image:");
        (void)fwrite(listing.data(), 1U, listing.size(), stdout);
        (void)fflush(stdout);
    }
    else
    {
        /* The image is flashed later. */
    }

    return (nullptr == error);
}

bool JobSteps::pushPixelix()
{
    uint64_t  sizes[PACKAGE_COUNT] = { 0U };
    uint64_t  freeKib              = 0U;
    bool      isOk                 = true;
    char      counter[16U];
    const int counterLen = bootPolicyFormatAttempts(0, counter, static_cast<int>(sizeof(counter)));

    for (size_t idx = 0U; (idx < PACKAGE_COUNT) && (true == isOk); ++idx)
    {
        isOk = LinuxFileOps::getFileSize(packagePath(PACKAGE_FILES[idx]), sizes[idx]);
    }

    /* The steps replace existing content one after the other, the largest one decides. */
    const uint64_t neededBytes = JobPolicy::pushNeededBytes(sizes[0U], sizes[1U], sizes[PACKAGE_DATA_IDX]);
    const uint64_t neededKib   = (neededBytes + 1023U) / 1024U;

    if (false == isOk)
    {
        fail(JobSequence::ERROR_INPUT_MISSING, "The package is incomplete.");
    }
    else if (false == DeviceInfo::readFreeKib(JobPaths::DATA_MOUNT, freeKib))
    {
        fail(JobSequence::ERROR_NO_SPACE, "Reading the free space of /data failed, " + std::to_string(neededKib) + " KiB needed.");
        isOk = false;
    }
    else if (neededKib > freeKib)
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

        /* The versions of the old installation do not apply any longer. */
        (void)LinuxFileOps::removeFile(JobPaths::SUPERVISOR_VERSION_PATH);
        (void)LinuxFileOps::removeFile(JobPaths::PROGRAM_VERSION_PATH);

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
            writeVersions();
            LinuxFileOps::syncDirectory(JobPaths::STATE_DIR);
            m_isCounterReset = true;
        }
    }

    return isOk;
}

bool JobSteps::checkMemory()
{
    const uint64_t neededKib = (ResRules::RES_SIZE / 1024U) + TMP_RESERVE_KIB;
    uint64_t       memKib    = 0U;
    uint64_t       freeKib   = 0U;
    bool           isOk      = false;

    /* The backup in the RAM disk must leave adbd about 8 MiB. */
    if ((false == DeviceInfo::readMemAvailableKib(memKib)) || (RESTORE_MEM_KIB > memKib))
    {
        fail(JobSequence::ERROR_NO_MEMORY, "Not enough memory for the restore: MemAvailable " + std::to_string(memKib) + " KiB, " + std::to_string(RESTORE_MEM_KIB) + " KiB needed.");
    }
    else if ((false == DeviceInfo::readFreeKib(m_request.jobDir, freeKib)) || (neededKib > freeKib))
    {
        fail(JobSequence::ERROR_NO_SPACE, "Not enough free space in the job directory: " + std::to_string(freeKib) + " KiB free, " + std::to_string(neededKib) + " KiB needed.");
    }
    else
    {
        isOk = true;
    }

    return isOk;
}

bool JobSteps::checkRestore()
{
    bool        isOk       = false;
    bool        isSquashfs = false;
    uint64_t    size       = 0U;
    std::string json;
    BackupMeta  meta;

    if ((false == LinuxFileOps::exists(jobPath(JobPaths::BACKUP_NAME))) || (false == DeviceInfo::readText(jobPath(JobPaths::BACKUP_META_NAME), json)))
    {
        fail(JobSequence::ERROR_INPUT_MISSING, "backup.bin or backup.json is missing in the job directory.");
    }
    else if (false == BackupMeta::parse(json, meta))
    {
        fail(JobSequence::ERROR_INPUT_MISSING, "backup.json is invalid.");
    }
    else if (false == hashBackup(isSquashfs, size))
    {
        fail(JobSequence::ERROR_INTERNAL, "The backup could not be read.");
    }
    else
    {
        /* The checksum is checked first and is never overridable, then the image, then MAC and pristine. */
        const char* error = BackupMeta::checkRestore(meta, m_status.mac, m_status.sha256, m_request.isForce);

        m_status.pristine = meta.pristine;
        m_status.size     = static_cast<uint32_t>(size);

        if (true == jobStepsIsError(error, BackupMeta::RESTORE_CHECKSUM))
        {
            fail(error, "The SHA-256 of backup.bin (" + m_status.sha256 + ") differs from backup.json.");
        }
        else if ((ResRules::RES_SIZE != size) || (false == isSquashfs))
        {
            fail(JobSequence::ERROR_NOT_SQUASHFS, "backup.bin is no res backup.");
        }
        else if (true == jobStepsIsError(error, BackupMeta::RESTORE_MAC))
        {
            fail(error, "The backup belongs to the device " + meta.mac + ", not to " + m_status.mac + " (--force accepts it).");
        }
        else if (true == jobStepsIsError(error, BackupMeta::RESTORE_NOT_PRISTINE))
        {
            fail(error, "The backup was taken with Pixelix installed, it is not the stock res (--force accepts it).");
        }
        else if (nullptr != error)
        {
            fail(error, "The backup may not be restored.");
        }
        else
        {
            SupervisorLog::write("Backup SHA-256 %s, MAC %s, pristine %d, force %d.", m_status.sha256.c_str(), meta.mac.c_str(), (true == meta.pristine) ? 1 : 0, (true == m_request.isForce) ? 1 : 0);
            isOk = true;
        }
    }

    return isOk;
}

bool JobSteps::flash()
{
    const std::string image = (JobKind::Install == m_request.kind) ? std::string(JobPaths::NEW_IMAGE_PATH) : jobPath(JobPaths::BACKUP_NAME);
    bool              isOk  = false;
    sigset_t          blocked;
    sigset_t          previous;

    /* A running flash is never interrupted: res would stay half written. SIGKILL can not be blocked. */
    (void)sigemptyset(&blocked);
    (void)sigaddset(&blocked, SIGTERM);
    (void)sigaddset(&blocked, SIGINT);
    (void)sigaddset(&blocked, SIGQUIT);
    (void)sigaddset(&blocked, SIGHUP);
    (void)sigprocmask(SIG_BLOCK, &blocked, &previous);

    SupervisorLog::write("Writing %s to %s.", image.c_str(), m_mtdChar.c_str());
    isOk = MtdFlash::write(image.c_str(), m_mtdChar.c_str());

    (void)sigprocmask(SIG_SETMASK, &previous, nullptr);

    if (false == isOk)
    {
        fail(JobSequence::ERROR_FLASH_FAILED, "FLASHING res FAILED, res may be half written: do not reboot the device, restore the backup.");
    }
    else
    {
        SupervisorLog::write("res written and verified.");
    }

    return isOk;
}

bool JobSteps::wipeData()
{
    const bool isOk = jobStepsRemoveTree(JobPaths::WORK_DIR);

    if (false == isOk)
    {
        fail(JobSequence::ERROR_INTERNAL, "Removing /data/pixelix failed, res is restored: reboot the device.");
    }
    else
    {
        SupervisorLog::write("%s removed.", JobPaths::WORK_DIR);
    }

    return isOk;
}

bool JobSteps::startServices()
{
    /* The counter is written back before zkswe starts, which counts a boot attempt. */
    restoreBootAttempts();

    const bool isOk = InitServices::startAll();

    if (false == isOk)
    {
        fail(JobSequence::ERROR_INTERNAL, "A service did not start, power-cycle the device.");
    }

    return isOk;
}

void JobSteps::removeWorkFiles(const std::string& jobDir)
{
    (void)LinuxFileOps::removeFile(jobDir + "/" + JobPaths::BACKUP_NAME);
    (void)LinuxFileOps::removeFile(jobDir + "/" + JobPaths::BACKUP_META_NAME);
    (void)LinuxFileOps::removeFile(jobDir + "/" + JobPaths::LISTING_NAME);
    jobStepsRemoveDirFiles(jobDir + "/" + JobPaths::PACKAGE_DIR);
    ResImage::remove(jobDir);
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

void JobSteps::saveBootAttempts()
{
    std::string text;

    m_savedAttempts = -1;

    if (true == DeviceInfo::readText(JobPaths::BOOT_ATTEMPTS_PATH, text))
    {
        const int attempts = bootPolicyParseAttempts(text.c_str(), static_cast<int>(text.size()));

        /* An invalid text parses as exhausted, which is not restored. */
        if (BOOT_POLICY_MAX_ATTEMPTS > attempts)
        {
            m_savedAttempts = attempts;
        }
    }
}

void JobSteps::restoreBootAttempts()
{
    const int32_t attempts = JobPolicy::attemptsToRestore(m_savedAttempts, m_isCounterReset);

    if (0 <= attempts)
    {
        char      text[16U];
        const int length = bootPolicyFormatAttempts(static_cast<int>(attempts), text, static_cast<int>(sizeof(text)));

        if ((0 >= length) || (false == LinuxFileOps::writeFileSafe(JobPaths::BOOT_ATTEMPTS_PATH, text, static_cast<size_t>(length))))
        {
            SupervisorLog::write("Restoring the boot attempt counter failed.");
        }
        else
        {
            LinuxFileOps::syncDirectory(JobPaths::STATE_DIR);
        }
    }
}

bool JobSteps::checkTools()
{
    bool isOk = false;

    if ((JobKind::Restore != m_request.kind) && (0 != access(jobPath(JobPaths::UNSQUASHFS_NAME).c_str(), X_OK)))
    {
        fail(JobSequence::ERROR_INPUT_MISSING, "unsquashfs is missing in the job directory.");
    }
    else if ((JobKind::Install == m_request.kind) && (0 != access(jobPath(JobPaths::MKSQUASHFS_NAME).c_str(), X_OK)))
    {
        fail(JobSequence::ERROR_INPUT_MISSING, "mksquashfs is missing in the job directory.");
    }
    else if ((JobKind::Install == m_request.kind) && (false == LinuxFileOps::exists(jobPath(JobPaths::BOOT_LIB_NAME))))
    {
        fail(JobSequence::ERROR_INPUT_MISSING, "libpixelix-boot.so is missing in the job directory.");
    }
    else
    {
        isOk = true;
    }

    return isOk;
}

bool JobSteps::checkPackage()
{
    bool isOk = true;

    for (size_t idx = 0U; (idx < PACKAGE_COUNT) && (true == isOk); ++idx)
    {
        isOk = LinuxFileOps::exists(packagePath(PACKAGE_FILES[idx]));

        if (false == isOk)
        {
            fail(JobSequence::ERROR_INPUT_MISSING, std::string("The package lacks ") + PACKAGE_FILES[idx] + ".");
        }
    }

    return isOk;
}

bool JobSteps::hashBackup(bool& isSquashfs, uint64_t& size)
{
    bool      isRead = false;
    const int fd     = open(jobPath(JobPaths::BACKUP_NAME).c_str(), O_RDONLY | O_CLOEXEC);

    isSquashfs       = false;
    size             = 0U;

    if (0 <= fd)
    {
        struct stat info;

        if ((0 == fstat(fd, &info)) && (0 < info.st_size))
        {
            const size_t length = static_cast<size_t>(info.st_size);
            /* The backup lives in the RAM disk: the mapping uses its pages, no second copy in RAM. */
            void* data          = mmap(nullptr, length, PROT_READ, MAP_SHARED, fd, 0);

            if (MAP_FAILED != data)
            {
                const uint8_t* bytes = static_cast<const uint8_t*>(data);
                Sha256         sha;

                isSquashfs = ResRules::squashfsInfo(bytes, length, m_resInfo);
                sha.update(bytes, length);
                m_status.sha256 = sha.finishHex();
                size            = static_cast<uint64_t>(length);
                isRead          = true;
                (void)munmap(data, length);
            }
        }

        (void)close(fd);
    }

    return isRead;
}

void JobSteps::writeVersions()
{
    const size_t versionLen = strlen(SUPERVISOR_PIXELIX_VERSION);

    /* The pushed program and supervisor come from the package of this job's supervisor, so they have its version. */
    if (0U == versionLen)
    {
        SupervisorLog::write("The supervisor has no version, the installed versions stay unknown.");
    }
    else if ((false == LinuxFileOps::writeFileSafe(JobPaths::SUPERVISOR_VERSION_PATH, SUPERVISOR_PIXELIX_VERSION, versionLen)) ||
             (false == LinuxFileOps::writeFileSafe(JobPaths::PROGRAM_VERSION_PATH, SUPERVISOR_PIXELIX_VERSION, versionLen)))
    {
        SupervisorLog::write("Writing the version files failed, the installed versions stay unknown.");
        (void)LinuxFileOps::removeFile(JobPaths::SUPERVISOR_VERSION_PATH);
        (void)LinuxFileOps::removeFile(JobPaths::PROGRAM_VERSION_PATH);
    }
    else
    {
        SupervisorLog::write("Installed version %s.", SUPERVISOR_PIXELIX_VERSION);
    }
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

/**
 * Remove one entry of a tree walk; directories come after their content.
 *
 * @param[in] path  Path of the entry
 * @param[in] info  File status (not used)
 * @param[in] type  Type of the entry (not used)
 * @param[in] walk  Walk position (not used)
 *
 * @return 0 to continue, -1 to stop the walk
 */
static int jobStepsRemoveEntry(const char* path, const struct stat* info, int type, struct FTW* walk)
{
    int result = 0;

    (void)info;
    (void)type;
    (void)walk;

    if (0 != remove(path))
    {
        SupervisorLog::write("Failed to remove %s: %s", path, strerror(errno));
        result = -1;
    }

    return result;
}

/**
 * Remove a directory tree, like rm -rf. Symbolic links are removed, not followed.
 *
 * @param[in] path  Directory
 *
 * @return If the tree is gone, it returns true otherwise false.
 */
static bool jobStepsRemoveTree(const char* path)
{
    bool isGone = (false == LinuxFileOps::exists(path));

    if (false == isGone)
    {
        const int result = nftw(path, jobStepsRemoveEntry, MAX_WALK_FDS, FTW_DEPTH | FTW_PHYS);

        isGone           = (0 == result) && (false == LinuxFileOps::exists(path));
    }

    return isGone;
}

/**
 * Remove every file of a directory, which may be missing; the directory stays.
 *
 * @param[in] dirPath   Directory
 */
static void jobStepsRemoveDirFiles(const std::string& dirPath)
{
    DIR* dir = opendir(dirPath.c_str());

    if (nullptr != dir)
    {
        struct dirent* entry = readdir(dir);
        size_t         count = 0U;

        /* Bounded by the entries of the directory and MAX_PACKAGE_ENTRIES. */
        while ((nullptr != entry) && (MAX_PACKAGE_ENTRIES > count))
        {
            if ((0 != strcmp(entry->d_name, ".")) && (0 != strcmp(entry->d_name, "..")))
            {
                (void)LinuxFileOps::removeFile(dirPath + "/" + entry->d_name);
            }

            ++count;
            entry = readdir(dir);
        }

        (void)closedir(dir);
    }
}

/**
 * Is an error code a given one?
 *
 * @param[in] error Error code, may be nullptr
 * @param[in] code  Expected error code
 *
 * @return If equal, it returns true otherwise false.
 */
static bool jobStepsIsError(const char* error, const char* code)
{
    return (nullptr != error) && (0 == strcmp(error, code));
}
