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
 * @file   ProcessRunner.cpp
 * @brief  Runs and stops an external program
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "ProcessRunner.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <Logging.h>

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

static void sleepMs(uint32_t ms);
static void runChild(const char* const* argv, int maxFd, pid_t parentPid);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/**
 * Upper bound of file descriptors, which the child closes. It bounds the
 * close loop, if the limit of open files is very high.
 */
static const long MAX_CLOSED_FD        = 65536;

/** Exit code of the child, if execv() fails (like the shell uses it). */
static const int EXEC_FAILED_EXIT_CODE = 127;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

ProcessRunner::ProcessRunner() :
    m_pid(-1)
{
}

ProcessRunner::~ProcessRunner()
{
    stop();
}

bool ProcessRunner::start(const char* const* argv)
{
    bool isSuccessful = false;

    if ((nullptr == argv) || (nullptr == argv[0]))
    {
        LOG_ERROR("No program to start.");
    }
    else
    {
        long        openMax   = sysconf(_SC_OPEN_MAX);
        pid_t       pid       = -1;
        const pid_t parentPid = getpid();

        /* Never leave a running child behind. */
        stop();

        /* Determined before fork(), because sysconf() is not async-signal-safe. */
        if ((0 > openMax) || (MAX_CLOSED_FD < openMax))
        {
            openMax = MAX_CLOSED_FD;
        }

        pid = fork();

        if (0 > pid)
        {
            LOG_ERROR("Failed to start %s: %s", argv[0], strerror(errno));
        }
        else if (0 == pid)
        {
            /* Child, it never returns. */
            runChild(argv, static_cast<int>(openMax), parentPid);
        }
        else
        {
            LOG_INFO("Started %s (pid %d).", argv[0], static_cast<int>(pid));

            m_pid        = pid;
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

void ProcessRunner::stop(uint32_t graceMs)
{
    if ((0 < m_pid) && (false == tryReap()))
    {
        uint32_t waitedMs = 0U;
        bool     isReaped = false;

        (void)kill(m_pid, SIGTERM);

        while ((false == isReaped) && (graceMs > waitedMs))
        {
            sleepMs(WAIT_POLL_PERIOD_MS);
            waitedMs += WAIT_POLL_PERIOD_MS;
            isReaped  = tryReap();
        }

        if (false == isReaped)
        {
            pid_t result = -1;

            LOG_WARNING("Process %d did not terminate, kill it.", static_cast<int>(m_pid));

            (void)kill(m_pid, SIGKILL);

            do
            {
                result = waitpid(m_pid, nullptr, 0);
            }
            while ((0 > result) && (EINTR == errno));
        }
    }

    m_pid = -1;
}

bool ProcessRunner::isRunning()
{
    return (0 < m_pid) && (false == tryReap());
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool ProcessRunner::tryReap()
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
            if (m_pid == result)
            {
                if (WIFEXITED(status))
                {
                    LOG_INFO("Process %d exited with %d.", static_cast<int>(m_pid), WEXITSTATUS(status));
                }
                else if (WIFSIGNALED(status))
                {
                    LOG_INFO("Process %d terminated by signal %d.", static_cast<int>(m_pid), WTERMSIG(status));
                }
                else
                {
                    ;
                }
            }
            else
            {
                /* ECHILD: someone else reaped it, it is gone anyway. */
                LOG_WARNING("Process %d is lost: %s", static_cast<int>(m_pid), strerror(errno));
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
 * Sleep for the given time. A signal interruption continues the sleep with
 * the remaining time.
 *
 * @param[in] ms    Time in milliseconds
 */
static void sleepMs(uint32_t ms)
{
    struct timespec request;
    struct timespec remaining;

    request.tv_sec  = static_cast<time_t>(ms / 1000U);
    request.tv_nsec = static_cast<long>((ms % 1000U) * 1000000U);

    while ((0 != nanosleep(&request, &remaining)) && (EINTR == errno))
    {
        request = remaining;
    }
}

/**
 * Prepare the child process and execute the program. It runs after fork()
 * and therefore only uses async-signal-safe functions. It never returns.
 *
 * @param[in] argv  Null-terminated argument vector
 * @param[in] maxFd Upper bound (exclusive) of the file descriptors to close
 * @param[in] parentPid Process id of the parent, captured before fork()
 */
static void runChild(const char* const* argv, int maxFd, pid_t parentPid)
{
    const int devNull = open("/dev/null", O_RDONLY);
    sigset_t  allSignals;
    int       fd;

    /* stdin from /dev/null, stdout and stderr are kept for the console log. */
    if (0 <= devNull)
    {
        (void)dup2(devNull, STDIN_FILENO);
    }
    else
    {
        (void)close(STDIN_FILENO);
    }

    /* Close every inherited file descriptor, like sockets and devices. */
    for (fd = STDERR_FILENO + 1; fd < maxFd; ++fd)
    {
        (void)close(fd);
    }

    /* The program shall start with default signal handling. The signal mask
     * and ignored signals would otherwise be inherited across execv().
     */
    {
        struct sigaction defaultAction;

        (void)memset(&defaultAction, 0, sizeof(defaultAction));
        defaultAction.sa_handler = SIG_DFL;
        (void)sigaction(SIGPIPE, &defaultAction, nullptr);
    }

    (void)sigemptyset(&allSignals);
    (void)sigprocmask(SIG_SETMASK, &allSignals, nullptr);

    /* The child shall not outlive the parent, even if the parent is killed.
     * The setting survives execv(). If the parent died before prctl(), the
     * signal is never sent, therefore the parent is checked afterwards.
     * Note, Linux sends it when the forking thread terminates; the network
     * worker thread, which starts the children, lives as long as Pixelix.
     */
    (void)prctl(PR_SET_PDEATHSIG, SIGTERM);

    if (parentPid != getppid())
    {
        _exit(EXEC_FAILED_EXIT_CODE);
    }

    /* execv() does not modify the arguments, the cast is required by its POSIX signature. */
    (void)execv(argv[0], const_cast<char* const*>(argv));

    _exit(EXEC_FAILED_EXIT_CODE);
}
