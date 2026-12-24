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
 * @brief  Detached device jobs: lock, status file and acknowledges
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "JobRunner.h"
#include "ChildProcess.h"
#include "DeviceInfo.h"
#include "JobPaths.h"
#include "InitServices.h"
#include "SupervisorLog.h"
#include "SystemOps.h"

#include <DeviceText.h>
#include <JobPolicy.h>
#include <LinuxFileOps.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

/** Upper bound (exclusive) of the file descriptors, which the job process closes. */
static const int MAX_FD        = 1024;

/** Byte, which the job process sends to the starter after its first status. */
static const char READY_BYTE   = 'R';

/** Program, which reboots the device. */
static const char* REBOOT_PATH = "/bin/reboot";

/******************************************************************************
 * Public Methods
 *****************************************************************************/

int JobRunner::start(const JobRequest& request)
{
    int exitCode = EXIT_FAILED;

    if (false == LinuxFileOps::makeDirectories(request.jobDir))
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
    const bool  isRead = DeviceInfo::readText(jobDir + "/" + JobPaths::STATUS_NAME, text);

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
    m_steps(m_request, m_status),
    m_isRebootDue(false)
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
    if ((true == LinuxFileOps::writeFileSafe(jobPath(JobPaths::LOCK_NAME), pidText.c_str(), pidText.size())) && (true == writeStatus()))
    {
        isStarted = (1 == write(readyFd, &READY_BYTE, 1U));
    }

    (void)close(readyFd);
    isOk = isStarted;

    while ((true == isOk) && (JobStep::Done != step) && (MAX_STEPS > count))
    {
        isOk = executeStep(step);
        step = JobSequence::nextStep(m_request, step, m_steps.isImageIdentical());
        ++count;
    }

    if ((true == isOk) && (JobStep::Done != step))
    {
        fail(JobSequence::ERROR_INTERNAL, "The job has too many steps.");
        isOk = false;
    }

    m_steps.removeWorkFiles();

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
        m_steps.restoreBootAttempts();
        (void)InitServices::startAll();
    }
    else
    {
        SupervisorLog::write("res was touched, the services stay stopped.");
    }

    (void)writeStatus();
    SupervisorLog::write("Job %s ended: %s %s", m_status.job.c_str(), m_status.state.c_str(), m_status.error.c_str());

    /* The reboot follows the final status, the client sees done first. */
    if ((true == isOk) && (true == m_isRebootDue))
    {
        SystemOps::sleepMs(REBOOT_DELAY_MS);
        reboot();
    }

    (void)LinuxFileOps::removeFile(jobPath(JobPaths::LOCK_NAME));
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
            isOk = m_steps.checkInput();
            break;

        case JobStep::StopServices:
            isOk = m_steps.stopServices();
            break;

        case JobStep::ReadRes:
            isOk = m_steps.readRes();
            break;

        case JobStep::CheckBackup:
            isOk = m_steps.checkBackup();
            break;

        case JobStep::WaitBackupPulled:
        case JobStep::WaitPackagePushed:
        case JobStep::WaitBackupPushed:
            isOk = waitAck(step);
            break;

        case JobStep::RemoveBackup:
            m_steps.removeBackup();
            isOk = true;
            break;

        case JobStep::PushPixelix:
            isOk = m_steps.pushPixelix();
            break;

        case JobStep::StartServices:
            isOk = m_steps.startServices();
            break;

        case JobStep::BuildImage:
            isOk = m_steps.buildImage();
            break;

        case JobStep::CheckImage:
            isOk = m_steps.checkImage();
            break;

        case JobStep::Flash:
            isOk = flash();
            break;

        case JobStep::CheckMemory:
            isOk = m_steps.checkMemory();
            break;

        case JobStep::CheckRestore:
            isOk = m_steps.checkRestore();
            break;

        case JobStep::WipeData:
            isOk = m_steps.wipeData();
            break;

        case JobStep::Reboot:
            /* The reboot runs after the final status. */
            m_isRebootDue = true;
            isOk          = true;
            break;

        default:
            fail(JobSequence::ERROR_INTERNAL, "Unknown step.");
            break;
        }
    }

    return isOk;
}

bool JobRunner::waitAck(JobStep step)
{
    const char*       token   = JobSequence::waitToken(step);
    const std::string path    = jobPath(std::string(JobPaths::ACK_PREFIX) + token);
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
            fail(JobSequence::ERROR_ACK_TIMEOUT, std::string("No acknowledge ") + token + " within " + std::to_string(JobPolicy::ACK_TIMEOUT_MS / 1000U) + " s.");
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

bool JobRunner::flash()
{
    bool isOk = false;

    /* The client offers the restore, once the status says started: it is written before the first erase. */
    JobSequence::markFlashStarted(m_status);

    if (false == writeStatus())
    {
        m_status.flash = JobSequence::FLASH_NONE;
        fail(JobSequence::ERROR_INTERNAL, "Failed to write the status file, nothing was flashed.");
    }
    else
    {
        isOk = m_steps.flash();

        if (true == isOk)
        {
            JobSequence::markFlashWritten(m_status);
        }
    }

    return isOk;
}

void JobRunner::reboot()
{
    const char*  argv[] = { REBOOT_PATH, nullptr };
    ChildProcess rebooter;
    bool         isOk = false;

    sync();
    SupervisorLog::write("Rebooting.");

    if (ChildProcess::START_OK == rebooter.start(argv, "/", -1))
    {
        isOk = rebooter.waitExit(REBOOT_TIMEOUT_MS);
    }

    if (false == isOk)
    {
        m_status.message = (JobSequence::FLASH_WRITTEN == m_status.flash) ? "res was written and verified, but the reboot command failed: power-cycle the device." : "The reboot command failed: power-cycle the device.";
        SupervisorLog::write("%s", m_status.message.c_str());
        (void)writeStatus();
    }
}

void JobRunner::fail(const char* error, const std::string& message)
{
    m_steps.fail(error, message);
}

bool JobRunner::writeStatus()
{
    const std::string text = m_status.serialize();

    return LinuxFileOps::writeFileSafe(jobPath(JobPaths::STATUS_NAME), text.c_str(), text.size());
}

bool JobRunner::takeLock(const std::string& jobDir, int& exitCode)
{
    const std::string  lockPath = jobDir + "/" + JobPaths::LOCK_NAME;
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
    const bool  isLock = DeviceInfo::readText(jobDir + "/" + JobPaths::LOCK_NAME, text);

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

    (void)LinuxFileOps::removeFile(jobDir + "/" + JobPaths::STATUS_NAME);

    /* A killed job leaves its working files behind. */
    JobSteps::removeWorkFiles(jobDir);

    if (nullptr != dir)
    {
        const size_t   prefixLen = strlen(JobPaths::ACK_PREFIX);
        struct dirent* entry     = readdir(dir);

        /* Bounded by the entries of the job directory. */
        while (nullptr != entry)
        {
            if (0 == strncmp(entry->d_name, JobPaths::ACK_PREFIX, prefixLen))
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
            (void)LinuxFileOps::removeFile(request.jobDir + "/" + JobPaths::LOCK_NAME);
        }

        (void)fprintf(stderr, "The job did not start, see %s/%s.\n", request.jobDir.c_str(), JobPaths::LOG_NAME);
    }

    return exitCode;
}

void JobRunner::detachIo(const std::string& jobDir, int keepFd)
{
    const std::string logPath = jobDir + "/" + JobPaths::LOG_NAME;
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
