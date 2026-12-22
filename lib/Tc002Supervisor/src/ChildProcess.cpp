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
 * @file   ChildProcess.cpp
 * @brief  Child process of the supervisor
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "ChildProcess.h"
#include "SupervisorLog.h"
#include "SystemOps.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <sys/prctl.h>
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

/** Information for the child between fork() and execv(). */
typedef struct
{
    const char* const* argv;      /**< Argument vector */
    const char*        workDir;   /**< Working directory */
    int                outputFd;  /**< File descriptor for stdout and stderr, negative to keep them */
    int                errorFd;   /**< Write end of the error pipe */
    int                maxFd;     /**< Upper bound (exclusive) of the file descriptors to close */
    pid_t              parentPid; /**< Process id of the supervisor */
} ChildSetup;

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void runChild(const ChildSetup& setup);
static void reportError(int fd, int error);
static void reapBlocking(pid_t pid, int* status);
static int  toResult(int status);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/**
 * Upper bound of file descriptors, which the child closes. It bounds the
 * close loop, if the limit of open files is very high.
 */
static const long MAX_CLOSED_FD          = 1024;

/** Signals, which the child gets with default handling. */
static const int CHILD_DEFAULT_SIGNALS[] = { SIGTERM, SIGINT, SIGHUP, SIGPIPE, SIGCHLD };

/******************************************************************************
 * Public Methods
 *****************************************************************************/

ChildProcess::ChildProcess() :
    m_pid(-1),
    m_result(RESULT_UNKNOWN)
{
}

ChildProcess::~ChildProcess()
{
    stop(0U);
}

ChildProcess::StartResult ChildProcess::start(const char* const* argv, const char* workDir, int outputFd)
{
    StartResult result = START_EXEC_FAILED;
    int         errorPipe[2U];

    stop(0U);

    if ((nullptr == argv) || (nullptr == argv[0]) || (nullptr == workDir))
    {
        SupervisorLog::write("No program to start.");
    }
    else if (0 != pipe2(errorPipe, O_CLOEXEC))
    {
        SupervisorLog::write("Failed to create a pipe: %s", strerror(errno));
        result = START_FORK_FAILED;
    }
    else
    {
        long       openMax = sysconf(_SC_OPEN_MAX);
        ChildSetup setup;
        pid_t      pid = -1;

        /* Determined before fork(), because sysconf() is not async-signal-safe. */
        if ((0 > openMax) || (MAX_CLOSED_FD < openMax))
        {
            openMax = MAX_CLOSED_FD;
        }

        setup.argv      = argv;
        setup.workDir   = workDir;
        setup.outputFd  = outputFd;
        setup.errorFd   = errorPipe[1U];
        setup.maxFd     = static_cast<int>(openMax);
        setup.parentPid = getpid();

        pid             = fork();

        if (0 > pid)
        {
            SupervisorLog::write("Failed to start %s: %s", argv[0], strerror(errno));
            result = START_FORK_FAILED;
        }
        else if (0 == pid)
        {
            /* Child, it never returns. */
            runChild(setup);
        }
        else
        {
            int     childError = 0;
            ssize_t count      = -1;

            (void)close(errorPipe[1U]);

            /* End of file: execv() succeeded and closed the pipe. */
            do
            {
                count = read(errorPipe[0U], &childError, sizeof(childError));
            }
            while ((0 > count) && (EINTR == errno));

            if (static_cast<ssize_t>(sizeof(childError)) == count)
            {
                SupervisorLog::write("Failed to execute %s: %s", argv[0], strerror(childError));
                reapBlocking(pid, nullptr);
            }
            else
            {
                SupervisorLog::write("Started %s (pid %d).", argv[0], static_cast<int>(pid));
                m_pid  = pid;
                result = START_OK;
            }
        }

        (void)close(errorPipe[0U]);

        if (0 > pid)
        {
            (void)close(errorPipe[1U]);
        }
    }

    return result;
}

bool ChildProcess::poll(bool& isExitCodeZero)
{
    return tryReap(isExitCodeZero);
}

bool ChildProcess::waitExit(uint32_t timeoutMs)
{
    bool     isExitCodeZero = false;
    bool     isReaped       = tryReap(isExitCodeZero);
    uint32_t waitedMs       = 0U;

    while ((false == isReaped) && (timeoutMs > waitedMs))
    {
        SystemOps::sleepMs(WAIT_POLL_PERIOD_MS);
        waitedMs += WAIT_POLL_PERIOD_MS;
        isReaped  = tryReap(isExitCodeZero);
    }

    if (false == isReaped)
    {
        stop(0U);
        isExitCodeZero = false;
    }

    return isExitCodeZero;
}

void ChildProcess::stop(uint32_t graceMs)
{
    bool isExitCodeZero = false;

    if ((0 < m_pid) && (false == tryReap(isExitCodeZero)))
    {
        uint32_t waitedMs = 0U;
        bool     isReaped = false;

        /* The child leads its own process group, its children are stopped too. The group exists here:
         * start() sets m_pid only after the error pipe was closed by the successful execv(), which
         * the child reaches only after its setsid().
         */
        (void)kill(-m_pid, SIGTERM);

        while ((false == isReaped) && (graceMs > waitedMs))
        {
            SystemOps::sleepMs(WAIT_POLL_PERIOD_MS);
            waitedMs += WAIT_POLL_PERIOD_MS;
            isReaped  = tryReap(isExitCodeZero);
        }

        if (false == isReaped)
        {
            if (0U < graceMs)
            {
                SupervisorLog::write("Process %d did not terminate, kill it.", static_cast<int>(m_pid));
            }

            (void)kill(-m_pid, SIGKILL);
            reapBlocking(m_pid, nullptr);
            SupervisorLog::write("Process %d killed.", static_cast<int>(m_pid));
            m_result = -SIGKILL;
        }
    }

    m_pid = -1;
}

void ChildProcess::killGroup()
{
    bool isExitCodeZero = false;

    if ((0 < m_pid) && (false == tryReap(isExitCodeZero)))
    {
        int status = 0;

        /* The group exists, see stop(). */
        (void)kill(-m_pid, SIGKILL);
        reapBlocking(m_pid, &status);
        m_result = toResult(status);
        SupervisorLog::write("Process %d killed.", static_cast<int>(m_pid));
        m_pid = -1;
    }
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool ChildProcess::tryReap(bool& isExitCodeZero)
{
    bool isReaped = true;

    if (0 < m_pid)
    {
        int   status = 0;
        pid_t result = -1;

        do
        {
            result = waitpid(m_pid, &status, WNOHANG);
        }
        while ((0 > result) && (EINTR == errno));

        if (0 == result)
        {
            /* Still running. */
            isReaped = false;
        }
        else
        {
            isExitCodeZero = false;
            m_result       = RESULT_UNKNOWN;

            if (m_pid != result)
            {
                /* ECHILD: someone else reaped it, it is gone anyway. */
                SupervisorLog::write("Process %d is lost: %s", static_cast<int>(m_pid), strerror(errno));
            }
            else if (WIFEXITED(status))
            {
                SupervisorLog::write("Process %d exited with %d.", static_cast<int>(m_pid), WEXITSTATUS(status));
                isExitCodeZero = (0 == WEXITSTATUS(status));
                m_result       = toResult(status);
            }
            else if (WIFSIGNALED(status))
            {
                SupervisorLog::write("Process %d terminated by signal %d.", static_cast<int>(m_pid), WTERMSIG(status));
                m_result = toResult(status);
            }
            else
            {
                SupervisorLog::write("Process %d ended.", static_cast<int>(m_pid));
            }

            m_pid = -1;
        }
    }

    return isReaped;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Prepare the child process and execute the program. It runs after fork()
 * and therefore only uses async-signal-safe functions. It never returns.
 *
 * @param[in] setup Information of the parent
 */
static void runChild(const ChildSetup& setup)
{
    const int devNull = open("/dev/null", O_RDWR);
    sigset_t  allSignals;
    size_t    idx;
    int       fd;

    /* The child shall not outlive the supervisor, even if the supervisor is
     * killed. The setting survives execv(). If the parent died before
     * prctl(), the signal is never sent, therefore the parent is checked
     * afterwards.
     */
    (void)prctl(PR_SET_PDEATHSIG, SIGKILL);

    if (setup.parentPid != getppid())
    {
        _exit(ChildProcess::EXEC_FAILED_EXIT_CODE);
    }

    /* Own session: a hangup of the terminal of the supervisor (e.g. adb) does not reach the child. */
    (void)setsid();

    /* Default signal handling, the supervisor ignores some of them. */
    for (idx = 0U; idx < (sizeof(CHILD_DEFAULT_SIGNALS) / sizeof(CHILD_DEFAULT_SIGNALS[0U])); ++idx)
    {
        struct sigaction defaultAction;

        (void)memset(&defaultAction, 0, sizeof(defaultAction));
        defaultAction.sa_handler = SIG_DFL;
        (void)sigaction(CHILD_DEFAULT_SIGNALS[idx], &defaultAction, nullptr);
    }

    (void)sigemptyset(&allSignals);
    (void)sigprocmask(SIG_SETMASK, &allSignals, nullptr);

    /* stdin from /dev/null, stdout and stderr into the log. */
    if (0 <= devNull)
    {
        (void)dup2(devNull, STDIN_FILENO);
    }

    if (0 <= setup.outputFd)
    {
        (void)dup2(setup.outputFd, STDOUT_FILENO);
        (void)dup2(setup.outputFd, STDERR_FILENO);
    }

    /* Close every inherited file descriptor except the error pipe. */
    for (fd = STDERR_FILENO + 1; fd < setup.maxFd; ++fd)
    {
        if (setup.errorFd != fd)
        {
            (void)close(fd);
        }
    }

    if (0 != chdir(setup.workDir))
    {
        reportError(setup.errorFd, errno);
    }
    else
    {
        /* execv() does not modify the arguments, the cast is required by its POSIX signature. */
        (void)execv(setup.argv[0], const_cast<char* const*>(setup.argv));

        reportError(setup.errorFd, errno);
    }

    _exit(ChildProcess::EXEC_FAILED_EXIT_CODE);
}

/**
 * Report an error of the child to the parent.
 *
 * @param[in] fd    Write end of the error pipe
 * @param[in] error Error number
 */
static void reportError(int fd, int error)
{
    ssize_t count = -1;

    do
    {
        count = write(fd, &error, sizeof(error));
    }
    while ((0 > count) && (EINTR == errno));
}

/**
 * Reap a process and wait for it.
 *
 * @param[in]  pid      Process id
 * @param[out] status   Exit status, may be nullptr
 */
static void reapBlocking(pid_t pid, int* status)
{
    pid_t result = -1;

    do
    {
        result = waitpid(pid, status, 0);
    }
    while ((0 > result) && (EINTR == errno));
}

/**
 * Convert a wait status into a result.
 *
 * @param[in] status    Wait status of waitpid()
 *
 * @return Exit code (>= 0), the negative signal number or ChildProcess::RESULT_UNKNOWN.
 */
static int toResult(int status)
{
    int result = ChildProcess::RESULT_UNKNOWN;

    if (WIFEXITED(status))
    {
        result = WEXITSTATUS(status);
    }
    else if (WIFSIGNALED(status))
    {
        result = -WTERMSIG(status);
    }
    else
    {
        /* Unknown end. */
    }

    return result;
}
