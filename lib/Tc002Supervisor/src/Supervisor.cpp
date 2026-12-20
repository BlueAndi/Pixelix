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
 * @file   Supervisor.cpp
 * @brief  Supervisor of Pixelix on the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "Supervisor.h"
#include "LinuxFileOps.h"
#include "SupervisorLog.h"
#include "SystemOps.h"

#include <BootPolicy.h>
#include <DataMerger.h>
#include <ElfCheck.h>
#include <TarReader.h>
#include <Tc002UpdatePaths.h>

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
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

/**
 * Tar sink, which accepts everything. It is used to validate an archive
 * completely before anything is changed.
 */
class NullTarSink : public ITarSink
{
public:

    /**
     * Constructs the sink.
     */
    NullTarSink() :
        ITarSink()
    {
    }

    /**
     * Destroys the sink.
     */
    ~NullTarSink() override
    {
    }

    /**
     * A directory was found.
     *
     * @param[in] path  Path without trailing slash
     *
     * @return Always true
     */
    bool onDirectory(const std::string& path) final
    {
        (void)path;
        return true;
    }

    /**
     * A file starts.
     *
     * @param[in] path  Path
     * @param[in] size  File size in byte
     *
     * @return Always true
     */
    bool onFileBegin(const std::string& path, uint32_t size) final
    {
        (void)path;
        (void)size;
        return true;
    }

    /**
     * File content.
     *
     * @param[in] data  Data
     * @param[in] size  Number of bytes
     *
     * @return Always true
     */
    bool onFileData(const uint8_t* data, size_t size) final
    {
        (void)data;
        (void)size;
        return true;
    }

    /**
     * The file ended.
     *
     * @return Always true
     */
    bool onFileEnd() final
    {
        return true;
    }

private:

    NullTarSink(const NullTarSink& sink);
    NullTarSink& operator=(const NullTarSink& sink);
};

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void onStopSignal(int signalNumber);
static void installSignalHandlers();
static void restoreDefaultSignals();
static bool feedArchive(const std::string& tarPath, TarReader& reader);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Set by SIGTERM or SIGINT: stop Pixelix and exit. */
static volatile sig_atomic_t gIsStopRequested = 0;

/** Runtime directory in RAM. */
static const char* RUNTIME_DIR                = "/tmp/pixelix";

/** Log of the supervisor. */
static const char* SUPERVISOR_LOG_PATH        = "/tmp/pixelix/supervisor.log";

/** Log of Pixelix (stdout and stderr). */
static const char* PROGRAM_LOG_PATH           = "/tmp/pixelix/program.log";

/** Firmware, which Pixelix staged for the next start. */
static const char* STAGED_PROGRAM_PATH        = Tc002UpdatePaths::STAGED_PROGRAM_PATH;

/** Filesystem archive, which Pixelix staged for the next start. */
static const char* STAGED_DATA_PATH           = Tc002UpdatePaths::STAGED_DATA_PATH;

/** File name of Pixelix. */
static const char* PROGRAM_NAME               = "program";

/** File name of the previous Pixelix. */
static const char* PREVIOUS_NAME              = "program.prev";

/** File name of the new Pixelix during the rotation. */
static const char* NEW_NAME                   = "program.new";

/** File name of a rolled back Pixelix. */
static const char* FAILED_NAME                = "program.failed";

/** File name of the boot attempt counter of the bootstrap library. */
static const char* BOOT_ATTEMPTS_NAME         = "boot-attempts";

/** File name of the marker of an update, which was not healthy yet. */
static const char* UPDATE_PENDING_NAME        = "update-pending";

/** Size of the archive read buffer in byte. */
static const size_t ARCHIVE_BUFFER_SIZE       = 4096U;

/** Archive read buffer, the supervisor is single threaded. */
static uint8_t gArchiveBuffer[ARCHIVE_BUFFER_SIZE];

/******************************************************************************
 * Public Methods
 *****************************************************************************/

Supervisor::Supervisor(const std::string& workDir) :
    m_workDir(workDir),
    m_binDir(workDir + "/bin"),
    m_stateDir(workDir + "/state"),
    m_policy(),
    m_child(),
    m_programLogFd(-1),
    m_state(STATE_WAITING),
    m_restartAtMs(0U),
    m_startMs(0U),
    m_usbCheckIdx(0U),
    m_usbChildPid(-1),
    m_usbChildStartMs(0U),
    m_isUsbChildKilled(false)
{
}

Supervisor::~Supervisor()
{
    m_child.stop(STOP_GRACE_MS);

    if (0 <= m_programLogFd)
    {
        (void)close(m_programLogFd);
        m_programLogFd = -1;
    }
}

void Supervisor::run()
{
    installSignalHandlers();
    setup();

    (void)applyStagedUpdates();
    beginPolicy();

    /* Ruling R23: zkdaemon reflashes the res partition from /mnt/storage/update.img and reboots, if the app
     * does not report sys.zkapp.state=running early in the boot. Report it before Pixelix starts.
     */
    reportAppRunning();
    startProgram();

    while (0 == gIsStopRequested)
    {
        SystemOps::sleepMs(TICK_MS);

        if (0 == gIsStopRequested)
        {
            process(SystemOps::getUptimeMs());
        }
    }

    SupervisorLog::write("Stop requested, stop Pixelix.");
    m_child.stop(STOP_GRACE_MS);
    SupervisorLog::write("Supervisor stopped.");
}

bool Supervisor::applyDataArchive(const std::string& tarPath, const std::string& workDir)
{
    bool        isSuccessful = false;
    NullTarSink nullSink;
    TarReader   checkReader;

    /* Validate the whole archive first, nothing is changed by an invalid one. */
    checkReader.begin(nullSink);

    if (false == feedArchive(tarPath, checkReader))
    {
        SupervisorLog::write("Filesystem archive %s is invalid, it is not applied.", tarPath.c_str());
    }
    else
    {
        LinuxFileOps ops;
        DataMerger   merger(ops, workDir);
        TarReader    mergeReader;
        bool         isOk = merger.begin();

        if (true == isOk)
        {
            mergeReader.begin(merger);
            isOk = feedArchive(tarPath, mergeReader);
        }

        if (true == isOk)
        {
            isOk = merger.finish();
        }

        if (false == isOk)
        {
            merger.abort();
            SupervisorLog::write("Failed to merge %s into %s.", tarPath.c_str(), workDir.c_str());
        }
        else
        {
            SupervisorLog::write("Filesystem archive %s merged into %s.", tarPath.c_str(), workDir.c_str());
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

void Supervisor::setup()
{
    (void)LinuxFileOps::makeDirectories(RUNTIME_DIR);

    if (false == SupervisorLog::open(SUPERVISOR_LOG_PATH))
    {
        SupervisorLog::write("Failed to open %s: %s", SUPERVISOR_LOG_PATH, strerror(errno));
    }

    SupervisorLog::write("Supervisor started (pid %d), work directory %s.", static_cast<int>(getpid()), m_workDir.c_str());

    m_programLogFd = open(PROGRAM_LOG_PATH, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);

    if (0 > m_programLogFd)
    {
        SupervisorLog::write("Failed to open %s: %s", PROGRAM_LOG_PATH, strerror(errno));
    }

    (void)LinuxFileOps::makeDirectories(m_stateDir);

    /* Part files of uploads, which ended with Pixelix, would only occupy the RAM disk. */
    (void)LinuxFileOps::removeFile(Tc002UpdatePaths::STAGED_PROGRAM_PART_PATH);
    (void)LinuxFileOps::removeFile(Tc002UpdatePaths::STAGED_DATA_PART_PATH);

    m_startMs     = SystemOps::getUptimeMs();
    m_usbCheckIdx = 0U;
}

void Supervisor::process(uint32_t nowMs)
{
    processUsb(nowMs);

    SupervisorLog::limitSize(m_programLogFd);

    if (STATE_RUNNING == m_state)
    {
        bool isExitCodeZero = false;

        if (true == m_child.poll(isExitCodeZero))
        {
            handleExit(isExitCodeZero, nowMs);
        }
        else if (true == m_policy.checkHealthy(nowMs))
        {
            onHealthy();
        }
        else
        {
            /* Pixelix runs. */
        }
    }
    else if (0 <= static_cast<int32_t>(nowMs - m_restartAtMs))
    {
        startProgram();
    }
    else
    {
        /* Wait for the restart. */
    }
}

void Supervisor::processUsb(uint32_t nowMs)
{
    if (0 < m_usbChildPid)
    {
        int         status = 0;
        const pid_t result = waitpid(static_cast<pid_t>(m_usbChildPid), &status, WNOHANG);

        if (static_cast<pid_t>(m_usbChildPid) == result)
        {
            if ((true == WIFEXITED(status)) && (0 == WEXITSTATUS(status)))
            {
                SupervisorLog::write("USB reconnected.");
            }
            else
            {
                SupervisorLog::write("USB reconnect failed (status 0x%x).", static_cast<unsigned int>(status));
            }

            m_usbChildPid = -1;
        }
        else if (0 > result)
        {
            SupervisorLog::write("USB reconnect process %d is lost: %s", m_usbChildPid, strerror(errno));
            m_usbChildPid = -1;
        }
        else if ((false == m_isUsbChildKilled) && (USB_RECONNECT_TIMEOUT_MS <= (nowMs - m_usbChildStartMs)))
        {
            /* Blocked in a sysfs write: it is reaped by a later poll, if it ever ends. */
            SupervisorLog::write("USB reconnect process %d hangs, kill it.", m_usbChildPid);
            (void)kill(static_cast<pid_t>(m_usbChildPid), SIGKILL);
            m_isUsbChildKilled = true;
        }
        else
        {
            /* The reconnect runs. */
        }
    }
    else if ((USB_CHECK_COUNT > m_usbCheckIdx) && (USB_CHECK_MS[m_usbCheckIdx] <= (nowMs - m_startMs)))
    {
        ++m_usbCheckIdx;

        if (false == SystemOps::isUsbHostLost())
        {
            SupervisorLog::write("USB check %u: host connected, nothing to do.", static_cast<unsigned int>(m_usbCheckIdx));
        }
        else
        {
            m_usbChildPid      = SystemOps::startUsbReconnect();
            m_usbChildStartMs  = nowMs;
            m_isUsbChildKilled = false;

            if (0 > m_usbChildPid)
            {
                SupervisorLog::write("USB check %u: host lost, reconnect not started: %s", static_cast<unsigned int>(m_usbCheckIdx), strerror(errno));
            }
            else
            {
                SupervisorLog::write("USB check %u: host lost, reconnect started (pid %d).", static_cast<unsigned int>(m_usbCheckIdx), m_usbChildPid);
            }
        }
    }
    else
    {
        /* No USB check due. */
    }
}

bool Supervisor::applyStagedUpdates()
{
    const bool isFirmwareUpdated = applyStagedFirmware();

    applyStagedData();

    return isFirmwareUpdated;
}

bool Supervisor::applyStagedFirmware()
{
    bool              isUpdated = false;
    const std::string newPath   = binPath(NEW_NAME);

    /* A leftover of an interrupted rotation. */
    if (true == LinuxFileOps::exists(newPath))
    {
        SupervisorLog::write("Remove the leftover %s.", newPath.c_str());
        (void)LinuxFileOps::removeFile(newPath);
    }

    if (false == LinuxFileOps::exists(STAGED_PROGRAM_PATH))
    {
        /* No firmware update. */
    }
    else
    {
        SupervisorLog::write("Firmware update %s found.", STAGED_PROGRAM_PATH);

        if ((true == isStagedFirmwareValid(STAGED_PROGRAM_PATH)) && (true == LinuxFileOps::copyFile(STAGED_PROGRAM_PATH, newPath, 0755)))
        {
            isUpdated = rotateFirmware(newPath);
        }
        else
        {
            SupervisorLog::write("Firmware update rejected.");
        }

        (void)LinuxFileOps::removeFile(STAGED_PROGRAM_PATH);
    }

    return isUpdated;
}

bool Supervisor::rotateFirmware(const std::string& newPath)
{
    bool              isRotated   = false;
    bool              isMoved     = false;
    const std::string programPath = binPath(PROGRAM_NAME);

    (void)LinuxFileOps::removeFile(binPath(FAILED_NAME));

    /* A program, which was never healthy, does not replace the last good one. */
    if (true == LinuxFileOps::exists(statePath(UPDATE_PENDING_NAME)))
    {
        SupervisorLog::write("The current update was never healthy, keep %s.", PREVIOUS_NAME);
    }
    else if (true == LinuxFileOps::exists(programPath))
    {
        isMoved = LinuxFileOps::renameFile(programPath, binPath(PREVIOUS_NAME));
    }
    else
    {
        /* No current program. */
    }

    /* The marker is created before the new program is in place, so an
     * interruption leads to a rollback and not to an unchecked program.
     */
    if (false == LinuxFileOps::writeFileSafe(statePath(UPDATE_PENDING_NAME), nullptr, 0U))
    {
        SupervisorLog::write("Failed to mark the update as pending, the update is rejected.");

        if (true == isMoved)
        {
            (void)LinuxFileOps::renameFile(binPath(PREVIOUS_NAME), programPath);
        }

        (void)LinuxFileOps::removeFile(newPath);
    }
    else
    {
        LinuxFileOps::syncDirectory(m_stateDir);

        if (true == LinuxFileOps::renameFile(newPath, programPath))
        {
            SupervisorLog::write("Firmware update installed.");
            isRotated = true;
        }
        else
        {
            (void)LinuxFileOps::removeFile(newPath);
        }
    }

    LinuxFileOps::syncDirectory(m_binDir);

    return isRotated;
}

bool Supervisor::isStagedFirmwareValid(const std::string& stagedPath) const
{
    bool     isValid = false;
    uint8_t  header[ElfCheck::HEADER_SIZE];
    uint64_t size      = 0U;
    uint64_t freeSpace = 0U;

    if ((false == LinuxFileOps::readHeader(stagedPath, header, sizeof(header))) || (false == ElfCheck::isArmExecutable(header, sizeof(header))))
    {
        SupervisorLog::write("%s is no ARM executable.", stagedPath.c_str());
    }
    else if (false == LinuxFileOps::getFileSize(stagedPath, size))
    {
        SupervisorLog::write("Size of %s is unknown.", stagedPath.c_str());
    }
    else if (false == LinuxFileOps::getFreeSpace(m_binDir, freeSpace))
    {
        SupervisorLog::write("Free space of %s is unknown.", m_binDir.c_str());
    }
    else if (freeSpace < (size + Tc002UpdatePaths::PROGRAM_DATA_RESERVE))
    {
        SupervisorLog::write("Not enough space for %s: %llu bytes needed, %llu bytes free.", stagedPath.c_str(), static_cast<unsigned long long>(size + Tc002UpdatePaths::PROGRAM_DATA_RESERVE), static_cast<unsigned long long>(freeSpace));
    }
    else
    {
        isValid = true;
    }

    return isValid;
}

void Supervisor::applyStagedData()
{
    if (true == LinuxFileOps::exists(STAGED_DATA_PATH))
    {
        uint64_t size      = 0U;
        uint64_t freeSpace = 0U;

        SupervisorLog::write("Filesystem update %s found.", STAGED_DATA_PATH);

        /* The archive size is an upper bound of the space, which the merge needs at once. */
        if (false == LinuxFileOps::getFileSize(STAGED_DATA_PATH, size))
        {
            SupervisorLog::write("Size of %s is unknown, it is not applied.", STAGED_DATA_PATH);
        }
        else if (false == LinuxFileOps::getFreeSpace(m_workDir, freeSpace))
        {
            SupervisorLog::write("Free space of %s is unknown, %s is not applied.", m_workDir.c_str(), STAGED_DATA_PATH);
        }
        else if (freeSpace < (size + Tc002UpdatePaths::ARCHIVE_DATA_RESERVE))
        {
            SupervisorLog::write("Not enough space for %s: %llu bytes needed, %llu bytes free, it is not applied.", STAGED_DATA_PATH, static_cast<unsigned long long>(size + Tc002UpdatePaths::ARCHIVE_DATA_RESERVE), static_cast<unsigned long long>(freeSpace));
        }
        else
        {
            (void)applyDataArchive(STAGED_DATA_PATH, m_workDir);
        }

        (void)LinuxFileOps::removeFile(STAGED_DATA_PATH);
    }
}

void Supervisor::beginPolicy()
{
    const bool isUpdatePending = LinuxFileOps::exists(statePath(UPDATE_PENDING_NAME));
    const bool hasPrevious     = LinuxFileOps::exists(binPath(PREVIOUS_NAME));

    SupervisorLog::write("Update pending: %s, previous program: %s.", (true == isUpdatePending) ? "yes" : "no", (true == hasPrevious) ? "yes" : "no");

    m_policy.begin(isUpdatePending, hasPrevious);
}

void Supervisor::startProgram()
{
    const std::string         previousPath = binPath(PREVIOUS_NAME);
    ChildProcess::StartResult result       = startFile(binPath(PROGRAM_NAME));

    if ((ChildProcess::START_EXEC_FAILED == result) && (true == LinuxFileOps::exists(previousPath)))
    {
        if (true == m_policy.isUpdatePending())
        {
            SupervisorLog::write("The update cannot be executed.");
            rollback();
            result = startFile(binPath(PROGRAM_NAME));
        }
        else
        {
            SupervisorLog::write("Try the previous program.");
            result = startFile(previousPath);
        }
    }

    if (ChildProcess::START_OK == result)
    {
        m_policy.onStarted(SystemOps::getUptimeMs());
        m_state = STATE_RUNNING;
    }
    else if (ChildProcess::START_FORK_FAILED == result)
    {
        waitForRestart(SystemOps::getUptimeMs(), FORK_RETRY_MS);
    }
    else if (0 != gIsStopRequested)
    {
        /* The supervisor stops, the stock application must not replace it. */
        SupervisorLog::write("No program can be executed.");
        m_state = STATE_WAITING;
    }
    else
    {
        SupervisorLog::write("No program can be executed.");

        restoreDefaultSignals();
        SystemOps::execUlanziFallback();
        installSignalHandlers();

        /* Still here, so not even the stock application could be started. */
        waitForRestart(SystemOps::getUptimeMs(), FALLBACK_RETRY_MS);
    }
}

ChildProcess::StartResult Supervisor::startFile(const std::string& path)
{
    const char* argv[] = { path.c_str(), "--work-dir", m_workDir.c_str(), nullptr };

    return m_child.start(argv, m_workDir.c_str(), m_programLogFd);
}

void Supervisor::handleExit(bool isExitCodeZero, uint32_t nowMs)
{
    uint32_t                         backoffMs = 0U;
    const SupervisorPolicy::Decision decision  = m_policy.onExit(isExitCodeZero, nowMs, backoffMs);

    /* Exit code 0 is a restart request: apply the staged updates, also if the
     * restart is delayed. A new firmware is a pending update with the old one
     * as previous program, so the policy starts again.
     */
    if ((true == isExitCodeZero) && (SupervisorPolicy::DECISION_ROLLBACK != decision))
    {
        SupervisorLog::write("Restart requested.");

        if (true == applyStagedUpdates())
        {
            beginPolicy();
        }
    }

    switch (decision)
    {
    case SupervisorPolicy::DECISION_RESTART_NOW:
        startProgram();
        break;

    case SupervisorPolicy::DECISION_RESTART_AFTER_BACKOFF:
        SupervisorLog::write("Restart in %u ms.", static_cast<unsigned int>(backoffMs));
        waitForRestart(nowMs, backoffMs);
        break;

    case SupervisorPolicy::DECISION_ROLLBACK:
        SupervisorLog::write("The update failed %u times.", static_cast<unsigned int>(SupervisorPolicy::MAX_FAILED_STARTS));
        rollback();
        startProgram();
        break;

    default:
        waitForRestart(nowMs, SupervisorPolicy::BACKOFF_MAX_MS);
        break;
    }
}

void Supervisor::onHealthy()
{
    char      text[16U];
    const int length = bootPolicyFormatAttempts(0, text, static_cast<int>(sizeof(text)));

    SupervisorLog::write("Pixelix is healthy.");

    if ((0 >= length) || (false == LinuxFileOps::writeFileSafe(statePath(BOOT_ATTEMPTS_NAME), text, static_cast<size_t>(length))))
    {
        SupervisorLog::write("Failed to reset the boot attempts.");
    }

    (void)LinuxFileOps::removeFile(statePath(UPDATE_PENDING_NAME));
    LinuxFileOps::syncDirectory(m_stateDir);

    /* Already set at the start (ruling R23), repeated here, because it is harmless. */
    reportAppRunning();
}

void Supervisor::reportAppRunning()
{
    /* SystemOps::setProperty() logs the result. */
    (void)SystemOps::setProperty("sys.zkapp.state", "running");
}

void Supervisor::rollback()
{
    const std::string programPath  = binPath(PROGRAM_NAME);
    const std::string previousPath = binPath(PREVIOUS_NAME);

    if (false == LinuxFileOps::exists(previousPath))
    {
        SupervisorLog::write("No %s to roll back to, keep %s.", PREVIOUS_NAME, PROGRAM_NAME);
    }
    else
    {
        SupervisorLog::write("Roll back to %s.", PREVIOUS_NAME);

        (void)LinuxFileOps::renameFile(programPath, binPath(FAILED_NAME));
        (void)LinuxFileOps::renameFile(previousPath, programPath);
        LinuxFileOps::syncDirectory(m_binDir);
    }

    (void)LinuxFileOps::removeFile(statePath(UPDATE_PENDING_NAME));
    LinuxFileOps::syncDirectory(m_stateDir);

    m_policy.onRolledBack();
}

void Supervisor::waitForRestart(uint32_t nowMs, uint32_t delayMs)
{
    m_restartAtMs = nowMs + delayMs;
    m_state       = STATE_WAITING;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Signal handler of SIGTERM and SIGINT.
 *
 * @param[in] signalNumber  Signal number
 */
static void onStopSignal(int signalNumber)
{
    (void)signalNumber;
    gIsStopRequested = 1;
}

/**
 * Install the signal handling of the supervisor: SIGTERM and SIGINT request
 * the stop, SIGHUP (e.g. adb disconnect) and SIGPIPE are ignored, SIGCHLD
 * keeps the default.
 */
static void installSignalHandlers()
{
    struct sigaction action;

    (void)memset(&action, 0, sizeof(action));
    (void)sigemptyset(&action.sa_mask);

    action.sa_handler = onStopSignal;
    (void)sigaction(SIGTERM, &action, nullptr);
    (void)sigaction(SIGINT, &action, nullptr);

    action.sa_handler = SIG_IGN;
    (void)sigaction(SIGHUP, &action, nullptr);
    (void)sigaction(SIGPIPE, &action, nullptr);
}

/**
 * Restore the default signal handling, e.g. before another program is
 * executed in this process.
 */
static void restoreDefaultSignals()
{
    struct sigaction action;
    sigset_t         noSignals;

    (void)memset(&action, 0, sizeof(action));
    (void)sigemptyset(&action.sa_mask);
    action.sa_handler = SIG_DFL;

    (void)sigaction(SIGTERM, &action, nullptr);
    (void)sigaction(SIGINT, &action, nullptr);
    (void)sigaction(SIGHUP, &action, nullptr);
    (void)sigaction(SIGPIPE, &action, nullptr);

    (void)sigemptyset(&noSignals);
    (void)sigprocmask(SIG_SETMASK, &noSignals, nullptr);
}

/**
 * Feed a whole archive file into a tar reader.
 *
 * @param[in] tarPath   Path of the archive
 * @param[in] reader    Tar reader, already started with its sink
 *
 * @return If the archive was read without error up to its end, it returns true otherwise false.
 */
static bool feedArchive(const std::string& tarPath, TarReader& reader)
{
    bool      isOk = false;
    const int fd   = open(tarPath.c_str(), O_RDONLY | O_CLOEXEC);

    if (0 > fd)
    {
        SupervisorLog::write("Failed to open %s: %s", tarPath.c_str(), strerror(errno));
    }
    else
    {
        bool isDone = false;

        isOk        = true;

        while ((true == isOk) && (false == isDone) && (false == reader.isComplete()))
        {
            const ssize_t count = LinuxFileOps::readSome(fd, gArchiveBuffer, sizeof(gArchiveBuffer));

            if (0 > count)
            {
                SupervisorLog::write("Failed to read %s: %s", tarPath.c_str(), strerror(errno));
                isOk = false;
            }
            else if (0 == count)
            {
                isDone = true;
            }
            else
            {
                isOk = reader.feed(gArchiveBuffer, static_cast<size_t>(count));
            }
        }

        (void)close(fd);

        if ((true == isOk) && (false == reader.isComplete()))
        {
            SupervisorLog::write("%s ends before the end of the archive.", tarPath.c_str());
            isOk = false;
        }
    }

    return isOk;
}
