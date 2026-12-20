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
 * @file   ChildProcess.h
 * @brief  Child process of the supervisor
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef CHILD_PROCESS_H
#define CHILD_PROCESS_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <sys/types.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Runs one program as child process. The child runs in its own session with
 * default signal handling, stdin from /dev/null and stdout/stderr redirected to
 * a given file. It is killed by the kernel, if the supervisor dies
 * (PR_SET_PDEATHSIG). A failed execv() is reported by start() through a
 * close-on-exec pipe, so it is distinguished reliably from a program, which
 * exits at once.
 */
class ChildProcess
{
public:

    /** Result of a start. */
    enum StartResult
    {
        START_OK = 0,      /**< The program runs. */
        START_FORK_FAILED, /**< No process could be created (e.g. out of memory). */
        START_EXEC_FAILED  /**< The program could not be executed (e.g. missing or invalid). */
    };

    /** Exit code of the child, if the program cannot be executed (like the shell uses it). */
    static constexpr int EXEC_FAILED_EXIT_CODE = 127;

    /** Result of a child, whose end could not be determined (see getResult()). */
    static constexpr int RESULT_UNKNOWN        = -255;

    /**
     * Constructs the instance without a child.
     */
    ChildProcess();

    /**
     * Destroys the instance and stops a running child.
     */
    ~ChildProcess();

    /**
     * Start a program. A running child is stopped before.
     *
     * @param[in] argv      Null-terminated argument vector, argv[0] is the path of the program
     * @param[in] workDir   Working directory of the program
     * @param[in] outputFd  File descriptor for stdout and stderr, a negative one keeps the ones of the supervisor
     *
     * @return Start result
     */
    StartResult start(const char* const* argv, const char* workDir, int outputFd);

    /**
     * Check without blocking, whether the child ended. The end is logged.
     *
     * @param[out] isExitCodeZero   Did the child exit with code 0? Only set if it ended.
     *
     * @return If the child ended (or there is none), it returns true otherwise false.
     */
    bool poll(bool& isExitCodeZero);

    /**
     * Wait until the child ended. After the timeout it is killed.
     *
     * @param[in] timeoutMs Timeout in ms
     *
     * @return If the child exited with code 0 in time, it returns true otherwise false.
     */
    bool waitExit(uint32_t timeoutMs);

    /**
     * Stop the child: SIGTERM, then SIGKILL after the grace time, each sent to
     * the process group of the child, so its own children end too. It blocks
     * until the child is reaped.
     *
     * @param[in] graceMs   Time in ms which the child gets to terminate
     */
    void stop(uint32_t graceMs);

    /**
     * Kill the child at once: SIGKILL to its process group, without a grace
     * time. It blocks until the child is reaped.
     */
    void killGroup();

    /**
     * Get the result of the last child, which ended.
     *
     * @return Exit code (>= 0), the negative number of the signal, which ended it, or RESULT_UNKNOWN.
     */
    int getResult() const
    {
        return m_result;
    }

    /**
     * Is there a child, which was not reaped yet?
     *
     * @return If there is one, it returns true otherwise false.
     */
    bool isRunning() const
    {
        return (0 < m_pid);
    }

    /**
     * Get the process id of the child.
     *
     * @return Process id, or -1 if there is no child.
     */
    pid_t getPid() const
    {
        return m_pid;
    }

private:

    /** Poll period while waiting for the end of the child in ms. */
    static constexpr uint32_t WAIT_POLL_PERIOD_MS = 10U;

    pid_t                     m_pid;    /**< Process id of the child, -1 if none */
    int                       m_result; /**< Result of the last child, which ended, see getResult() */

    /**
     * Reap the child without blocking.
     *
     * @param[out] isExitCodeZero   Did the child exit with code 0? Only set if it ended.
     *
     * @return If the child is gone, it returns true otherwise false.
     */
    bool tryReap(bool& isExitCodeZero);

    ChildProcess(const ChildProcess& process);
    ChildProcess& operator=(const ChildProcess& process);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* CHILD_PROCESS_H */

/** @} */
