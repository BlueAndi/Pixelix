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
 * @file   JobRunner.cpp
 * @brief  Detached device jobs: lock, status file, acknowledges and steps
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "JobRunner.h"
#include "ChildProcess.h"
#include "DeviceInfo.h"
#include "MtdFlash.h"
#include "Services.h"
#include "Supervisor.h"
#include "SupervisorLog.h"
#include "SystemOps.h"

#include <BackupMeta.h>
#include <BootPolicy.h>
#include <DeviceText.h>
#include <JobPolicy.h>
#include <LinuxFileOps.h>
#include <ResRules.h>
#include <Sha256.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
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

/** Work directory of Pixelix and its parts. */
static const char* WORK_DIR                 = "/data/pixelix";
static const char* BIN_DIR                  = "/data/pixelix/bin";
static const char* STATE_DIR                = "/data/pixelix/state";
static const char* BOOT_ATTEMPTS_PATH       = "/data/pixelix/state/boot-attempts";

/** Web update state of the replaced program: a pushed program must not be rolled back to or replaced by them. */
static const char* const WEB_UPDATE_STATE[] = { "/data/pixelix/bin/program.prev", "/data/pixelix/bin/program.failed", "/data/pixelix/state/update-pending" };

/** Program copy of the developer run script, removed to free RAM. */
static const char* RUN_SCRIPT_PROGRAM       = "/tmp/pixelix/program";

/** EasyUI.cfg of the mounted res. */
static const char* RES_CFG_PATH             = "/res/etc/EasyUI.cfg";

/** Files of the job directory. */
static const char* LOCK_NAME                = "lock";
static const char* STATUS_NAME              = "status";
static const char* LOG_NAME                 = "job.log";
static const char* BACKUP_NAME              = "backup.bin";
static const char* BACKUP_META_NAME         = "backup.json";
static const char* LISTING_NAME             = "res-listing.txt";
static const char* UNSQUASHFS_NAME          = "unsquashfs";
static const char* ACK_PREFIX               = "ack-";

/** Files of the package, in the folder pkg of the job directory. */
static const char* const PACKAGE_FILES[]    = { "supervisor", "program", "data.tar" };

/** Index of the data archive in PACKAGE_FILES. */
static const size_t PACKAGE_DATA_IDX        = 2U;

/** MemAvailable in KiB, which reading res into the RAM disk needs (the restore limit of milestone 3). */
static const uint64_t READ_MEM_KIB          = 8192U + (ResRules::RES_SIZE / 1024U);

/** Free space in KiB, which must remain in the RAM disk besides the backup. */
static const uint64_t TMP_RESERVE_KIB       = 1024U;

/** Free space in KiB, which must remain on /data besides the pushed files. */
static const uint64_t DATA_RESERVE_KIB      = 1024U;

/** Upper bound (exclusive) of the file descriptors, which the job process closes. */
static const int MAX_FD                     = 1024;

/** Byte, which the job process sends to the starter after its first status. */
static const char READY_BYTE                = 'R';

/******************************************************************************
 * Public Methods
 *****************************************************************************/

int JobRunner::start(const JobRequest& request)
{
    int exitCode = EXIT_FAILED;

    if (false == JobSequence::isSupported(request.kind))
    {
        (void)fprintf(stderr, "The job %s is not supported by this supervisor.\n", JobSequence::jobName(request.kind));
    }
    else if (false == LinuxFileOps::makeDirectories(request.jobDir))
    {
        (void)fprintf(stderr, "Failed to create %s.\n", request.jobDir.c_str());
    }
    else if (false == takeLock(request.jobDir, exitCode))
    {
        (void)fprintf(stderr, "%s\n", (EXIT_BUSY == exitCode) ? JobSequence::ERROR_BUSY : "Failed to take the job lock.");
    }
    else
    {
        removeOldFiles(request.jobDir);
        exitCode = detach(request);
    }

    return exitCode;
}

bool JobRunner::readStatus(const std::string& jobDir, JobStatus& status)
{
    std::string text;
    int32_t     pid    = 0;
    const bool  isRead = DeviceInfo::readText(jobDir + "/" + STATUS_NAME, text);

    if (true == isRead)
    {
        const bool isAlive = (true == readLockPid(jobDir, pid)) && (true == isProcessAlive(pid));

        (void)JobStatus::parse(text, status);
        JobSequence::markEnded(status, isAlive);
    }

    return isRead;
}

int JobRunner::printStatus(const std::string& jobDir)
{
    int       exitCode = EXIT_FAILED;
    JobStatus status;

    if (true == readStatus(jobDir, status))
    {
        const std::string text = status.serialize();

        (void)fwrite(text.data(), 1U, text.size(), stdout);
        exitCode = EXIT_OK;
    }
    else
    {
        (void)fprintf(stderr, "No job status in %s.\n", jobDir.c_str());
    }

    return exitCode;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

JobRunner::JobRunner(const JobRequest& request) :
    m_request(request),
    m_status(JobSequence::startStatus(request)),
    m_mtdChar(),
    m_mtdBlock()
{
}

JobRunner::~JobRunner()
{
}

void JobRunner::run(int readyFd)
{
    const std::string pidText   = std::to_string(getpid()) + "\n";
    JobStep           step      = JobSequence::firstStep(m_request);
    bool              isStarted = false;
    bool              isOk      = false;
    size_t            count     = 0U;

    SupervisorLog::write("Job %s started.", m_status.job.c_str());

    /* The lock gets the PID of the job process, then the starter may return. */
    if ((true == LinuxFileOps::writeFileSafe(jobPath(LOCK_NAME), pidText.c_str(), pidText.size())) && (true == writeStatus()))
    {
        isStarted = (1 == write(readyFd, &READY_BYTE, 1U));
    }

    (void)close(readyFd);
    isOk = isStarted;

    while ((true == isOk) && (JobStep::Done != step) && (MAX_STEPS > count))
    {
        isOk = executeStep(step);
        step = JobSequence::nextStep(m_request, step);
        ++count;
    }

    if ((true == isOk) && (JobStep::Done != step))
    {
        fail(JobSequence::ERROR_INTERNAL, "The job has too many steps.");
        isOk = false;
    }

    removeWorkFiles();

    if (false == isStarted)
    {
        /* The starter reports the failure, nothing was changed on the device. */
        fail(JobSequence::ERROR_INTERNAL, "The job could not start.");
    }
    else if (true == isOk)
    {
        JobSequence::finish(m_status);
    }
    else if (true == JobSequence::isServiceRestartAllowed(m_status))
    {
        (void)Services::startAll();
    }
    else
    {
        SupervisorLog::write("res was touched, the services stay stopped.");
    }

    (void)writeStatus();
    (void)LinuxFileOps::removeFile(jobPath(LOCK_NAME));
    SupervisorLog::write("Job %s ended: %s %s", m_status.job.c_str(), m_status.state.c_str(), m_status.error.c_str());
}

bool JobRunner::executeStep(JobStep step)
{
    bool isOk = false;

    JobSequence::enterStep(m_status, step);
    SupervisorLog::write("Step %s %s", m_status.step.c_str(), m_status.wait.c_str());

    if (false == writeStatus())
    {
        fail(JobSequence::ERROR_INTERNAL, "Failed to write the status file.");
    }
    else
    {
        switch (step)
        {
        case JobStep::CheckInput:
            isOk = checkInput();
            break;

        case JobStep::StopServices:
            isOk = stopServices();
            break;

        case JobStep::ReadRes:
            isOk = readRes();
            break;

        case JobStep::CheckBackup:
            isOk = checkBackup();
            break;

        case JobStep::WaitBackupPulled:
        case JobStep::WaitPackagePushed:
            isOk = waitAck(step);
            break;

        case JobStep::RemoveBackup:
            (void)LinuxFileOps::removeFile(jobPath(BACKUP_NAME));
            (void)LinuxFileOps::removeFile(jobPath(BACKUP_META_NAME));
            isOk = true;
            break;

        case JobStep::PushPixelix:
            isOk = pushPixelix();
            break;

        case JobStep::StartServices:
            isOk = Services::startAll();

            if (false == isOk)
            {
                fail(JobSequence::ERROR_INTERNAL, "A service did not start, power-cycle the device.");
            }
            break;

        default:
            fail(JobSequence::ERROR_INTERNAL, "Unknown step.");
            break;
        }
    }

    return isOk;
}

bool JobRunner::checkInput()
{
    bool isOk = false;

    if (false == DeviceInfo::readMac(m_status.mac))
    {
        fail(JobSequence::ERROR_INTERNAL, "Could not read the MAC address of wlan0.");
    }
    else if (JobKind::Update == m_request.kind)
    {
        isOk = true;

        for (size_t idx = 0U; (idx < (sizeof(PACKAGE_FILES) / sizeof(PACKAGE_FILES[0U]))) && (true == isOk); ++idx)
        {
            isOk = LinuxFileOps::exists(jobPath(std::string("pkg/") + PACKAGE_FILES[idx]));

            if (false == isOk)
            {
                fail(JobSequence::ERROR_INPUT_MISSING, std::string("The package lacks ") + PACKAGE_FILES[idx] + ".");
            }
        }
    }
    else if (0 != access(jobPath(UNSQUASHFS_NAME).c_str(), X_OK))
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

bool JobRunner::stopServices()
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

bool JobRunner::readRes()
{
    const std::string backupPath = jobPath(BACKUP_NAME);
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

bool JobRunner::checkBackup()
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

            isOk                   = LinuxFileOps::writeFileSafe(jobPath(BACKUP_META_NAME), text.c_str(), text.size());

            if (false == isOk)
            {
                fail(JobSequence::ERROR_INTERNAL, "Writing backup.json failed.");
            }
        }

        SupervisorLog::write("res lists %u entries, SHA-256 %s, pristine %d.", static_cast<unsigned int>(entries.size()), m_status.sha256.c_str(), (true == m_status.pristine) ? 1 : 0);
    }

    return isOk;
}

bool JobRunner::hashBackup(bool& isSquashfs)
{
    bool      isRead = false;
    const int fd     = open(jobPath(BACKUP_NAME).c_str(), O_RDONLY | O_CLOEXEC);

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

bool JobRunner::listRes(std::string& listing)
{
    bool              isOk        = false;
    const std::string listingPath = jobPath(LISTING_NAME);
    const std::string tool        = jobPath(UNSQUASHFS_NAME);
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

bool JobRunner::waitAck(JobStep step)
{
    const char*       token   = JobSequence::waitToken(step);
    const std::string path    = jobPath(std::string(ACK_PREFIX) + token);
    const uint32_t    startMs = SystemOps::getUptimeMs();
    bool              isOk    = false;
    bool              isDone  = false;
    bool              isSeen  = false;
    std::string       seen;

    /* Bounded by the acknowledge timeout. */
    while (false == isDone)
    {
        std::string content;

        if ((true == LinuxFileOps::exists(path)) && (true == DeviceInfo::readText(path, content)))
        {
            if (true == JobPolicy::isAckValid(token, content, m_status.sha256))
            {
                isOk   = true;
                isDone = true;
            }
            else if ((true == isSeen) && (seen == content))
            {
                /* The same content in two polls: the client finished writing it. */
                fail(JobSequence::ERROR_ACK_MISMATCH, std::string("The acknowledge ") + token + " does not match.");
                isDone = true;
            }
            else
            {
                isSeen = true;
                seen   = content;
            }
        }

        if ((false == isDone) && (true == JobPolicy::isAckTimedOut(startMs, SystemOps::getUptimeMs())))
        {
            fail(JobSequence::ERROR_ACK_TIMEOUT, std::string("No acknowledge ") + token + " within 600 s.");
            isDone = true;
        }

        if (false == isDone)
        {
            SystemOps::sleepMs(ACK_POLL_MS);
        }
    }

    (void)LinuxFileOps::removeFile(path);

    return isOk;
}

bool JobRunner::pushPixelix()
{
    const size_t packageCount = sizeof(PACKAGE_FILES) / sizeof(PACKAGE_FILES[0U]);
    uint64_t     totalBytes   = 0U;
    uint64_t     freeKib      = 0U;
    bool         isOk         = true;
    char         counter[16U];
    const int    counterLen = bootPolicyFormatAttempts(0, counter, static_cast<int>(sizeof(counter)));

    for (size_t idx = 0U; (idx < packageCount) && (true == isOk); ++idx)
    {
        uint64_t size  = 0U;

        isOk           = LinuxFileOps::getFileSize(jobPath(std::string("pkg/") + PACKAGE_FILES[idx]), size);
        totalBytes    += size;
    }

    const uint64_t neededKib = ((totalBytes + 1023U) / 1024U) + DATA_RESERVE_KIB;

    if (false == isOk)
    {
        fail(JobSequence::ERROR_INPUT_MISSING, "The package is incomplete.");
    }
    else if ((true == DeviceInfo::readFreeKib("/data", freeKib)) && (neededKib > freeKib))
    {
        fail(JobSequence::ERROR_NO_SPACE, "/data has " + std::to_string(freeKib) + " KiB free, " + std::to_string(neededKib) + " KiB needed.");
        isOk = false;
    }
    else if ((false == LinuxFileOps::makeDirectories(BIN_DIR)) || (false == LinuxFileOps::makeDirectories(STATE_DIR)))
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
        else if (false == Supervisor::applyDataArchive(jobPath(std::string("pkg/") + PACKAGE_FILES[PACKAGE_DATA_IDX]), WORK_DIR))
        {
            fail(JobSequence::ERROR_INTERNAL, "Merging the data archive failed.");
            isOk = false;
        }
        else if ((0 >= counterLen) || (false == LinuxFileOps::writeFileSafe(BOOT_ATTEMPTS_PATH, counter, static_cast<size_t>(counterLen))))
        {
            fail(JobSequence::ERROR_INTERNAL, "Resetting the boot attempt counter failed.");
            isOk = false;
        }
        else
        {
            LinuxFileOps::syncDirectory(STATE_DIR);
        }
    }

    return isOk;
}

bool JobRunner::installFile(const char* name)
{
    const std::string source = jobPath(std::string("pkg/") + name);
    const std::string target = std::string(BIN_DIR) + "/" + name;
    const std::string temp   = target + ".new";
    bool              isOk   = (true == LinuxFileOps::copyFile(source, temp, 0755)) && (true == LinuxFileOps::renameFile(temp, target));

    if (false == isOk)
    {
        (void)LinuxFileOps::removeFile(temp);
    }

    LinuxFileOps::syncDirectory(BIN_DIR);

    return isOk;
}

void JobRunner::fail(const char* error, const std::string& message)
{
    SupervisorLog::write("Failed (%s): %s", error, message.c_str());
    JobSequence::fail(m_status, error, message);
}

bool JobRunner::writeStatus()
{
    const std::string text = m_status.serialize();

    return LinuxFileOps::writeFileSafe(jobPath(STATUS_NAME), text.c_str(), text.size());
}

void JobRunner::removeWorkFiles()
{
    (void)LinuxFileOps::removeFile(jobPath(BACKUP_NAME));
    (void)LinuxFileOps::removeFile(jobPath(BACKUP_META_NAME));
    (void)LinuxFileOps::removeFile(jobPath(LISTING_NAME));

    for (size_t idx = 0U; idx < (sizeof(PACKAGE_FILES) / sizeof(PACKAGE_FILES[0U])); ++idx)
    {
        (void)LinuxFileOps::removeFile(jobPath(std::string("pkg/") + PACKAGE_FILES[idx]));
    }
}

bool JobRunner::takeLock(const std::string& jobDir, int& exitCode)
{
    const std::string  lockPath = jobDir + "/" + LOCK_NAME;
    const std::string  pidText  = std::to_string(getpid()) + "\n";
    const std::string  tmpPath  = lockPath + "." + std::to_string(getpid());
    int32_t            pid      = 0;
    const bool         isLock   = readLockPid(jobDir, pid);
    const bool         isAlive  = (true == isLock) && (true == isProcessAlive(pid));
    const LockDecision decision = JobPolicy::decideLock(isLock, pid, isAlive);
    bool               isTaken  = false;

    exitCode                    = EXIT_FAILED;

    if (LockDecision::Busy == decision)
    {
        exitCode = EXIT_BUSY;
    }
    else
    {
        if (LockDecision::TakeOverStale == decision)
        {
            SupervisorLog::write("Take over the stale job lock of PID %d.", static_cast<int>(pid));
            (void)LinuxFileOps::removeFile(lockPath);
        }

        /* The lock is created with its content in one step: link() of a complete file fails, if the lock exists. */
        if (true == LinuxFileOps::writeFileSafe(tmpPath, pidText.c_str(), pidText.size()))
        {
            if (0 == link(tmpPath.c_str(), lockPath.c_str()))
            {
                isTaken = true;
            }
            else if (EEXIST == errno)
            {
                exitCode = EXIT_BUSY;
            }
            else
            {
                SupervisorLog::write("Failed to create %s: %s", lockPath.c_str(), strerror(errno));
            }

            (void)LinuxFileOps::removeFile(tmpPath);
        }
    }

    return isTaken;
}

bool JobRunner::readLockPid(const std::string& jobDir, int32_t& pid)
{
    std::string text;
    const bool  isLock = DeviceInfo::readText(jobDir + "/" + LOCK_NAME, text);

    pid                = 0;

    if (true == isLock)
    {
        const std::string trimmed = DeviceText::trim(text);
        char*             end     = nullptr;
        const long        value   = strtol(trimmed.c_str(), &end, 10);

        if ((false == trimmed.empty()) && (nullptr != end) && ('\0' == *end) && (0L < value) && (INT32_MAX >= value))
        {
            pid = static_cast<int32_t>(value);
        }
    }

    return isLock;
}

bool JobRunner::isProcessAlive(int32_t pid)
{
    return (0 < pid) && ((0 == kill(static_cast<pid_t>(pid), 0)) || (EPERM == errno));
}

void JobRunner::removeOldFiles(const std::string& jobDir)
{
    DIR* dir = opendir(jobDir.c_str());

    (void)LinuxFileOps::removeFile(jobDir + "/" + STATUS_NAME);

    if (nullptr != dir)
    {
        const size_t   prefixLen = strlen(ACK_PREFIX);
        struct dirent* entry     = readdir(dir);

        /* Bounded by the entries of the job directory. */
        while (nullptr != entry)
        {
            if (0 == strncmp(entry->d_name, ACK_PREFIX, prefixLen))
            {
                (void)LinuxFileOps::removeFile(jobDir + "/" + entry->d_name);
            }

            entry = readdir(dir);
        }

        (void)closedir(dir);
    }
}

int JobRunner::detach(const JobRequest& request)
{
    int   exitCode = EXIT_FAILED;
    int   fds[2U]  = { -1, -1 };
    pid_t child    = -1;

    if (0 == pipe2(fds, O_CLOEXEC))
    {
        child = fork();
    }

    if (0 == child)
    {
        /* First child: new session, then fork again, so the job is no session leader and never gets a terminal. */
        pid_t grandChild = -1;

        (void)close(fds[0U]);
        (void)setsid();
        grandChild = fork();

        if (0 == grandChild)
        {
            JobRunner runner(request);

            detachIo(request.jobDir, fds[1U]);
            runner.run(fds[1U]);
        }

        _exit((0 <= grandChild) ? EXIT_OK : EXIT_FAILED);
    }
    else if (0 < child)
    {
        struct pollfd entry;
        char          byte = '\0';
        int           status;

        (void)close(fds[1U]);
        (void)waitpid(child, &status, 0);

        entry.fd      = fds[0U];
        entry.events  = POLLIN;
        entry.revents = 0;

        if ((0 < poll(&entry, 1U, static_cast<int>(START_TIMEOUT_MS))) && (1 == read(fds[0U], &byte, 1U)) && (READY_BYTE == byte))
        {
            exitCode = EXIT_OK;
        }

        (void)close(fds[0U]);
    }
    else
    {
        if (0 <= fds[0U])
        {
            (void)close(fds[0U]);
            (void)close(fds[1U]);
        }
    }

    if (EXIT_OK != exitCode)
    {
        int32_t pid = 0;

        /* Remove the lock of the starter, if the job process did not take it over. */
        if ((true == readLockPid(request.jobDir, pid)) && (static_cast<int32_t>(getpid()) == pid))
        {
            (void)LinuxFileOps::removeFile(request.jobDir + "/" + LOCK_NAME);
        }

        (void)fprintf(stderr, "The job did not start, see %s/%s.\n", request.jobDir.c_str(), LOG_NAME);
    }

    return exitCode;
}

void JobRunner::detachIo(const std::string& jobDir, int keepFd)
{
    const std::string logPath = jobDir + "/" + LOG_NAME;
    const int         devNull = open("/dev/null", O_RDONLY);
    const int         logFd   = open(logPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);

    (void)chdir("/");
    (void)umask(022);

    /* No PR_SET_PDEATHSIG: the job must survive the end of the adb shell. */
    (void)signal(SIGHUP, SIG_IGN);
    (void)signal(SIGPIPE, SIG_IGN);

    if (0 <= devNull)
    {
        (void)dup2(devNull, STDIN_FILENO);
    }

    if (0 <= logFd)
    {
        (void)dup2(logFd, STDOUT_FILENO);
        (void)dup2(logFd, STDERR_FILENO);
    }

    for (int fd = STDERR_FILENO + 1; fd < MAX_FD; ++fd)
    {
        if (keepFd != fd)
        {
            (void)close(fd);
        }
    }
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
