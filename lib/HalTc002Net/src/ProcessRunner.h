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
 * @file   ProcessRunner.h
 * @brief  Runs and stops an external program
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef PROCESS_RUNNER_H
#define PROCESS_RUNNER_H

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
 * Runs one external program as child process (e.g. wpa_supplicant, hostapd,
 * dnsmasq). The child inherits stdout and stderr, stdin is /dev/null and all
 * other file descriptors are closed. A started child is always reaped, so
 * no zombie is left. It is used by one thread at a time.
 */
class ProcessRunner
{
public:

    /** Default time in ms, which a child gets to terminate after SIGTERM. */
    static constexpr uint32_t DEFAULT_GRACE_MS = 2000U;

    /**
     * Constructs the process runner. No process is started yet.
     */
    ProcessRunner();

    /**
     * Destroys the process runner and stops a running child.
     */
    ~ProcessRunner();

    /**
     * Start the program. A still running child is stopped first.
     *
     * @param[in] argv  Null-terminated argument vector, argv[0] is the absolute
     *                  path of the program.
     *
     * @return If the child was created, it returns true otherwise false.
     *         A failing execv() is only visible as exit code 127 of the child.
     */
    bool start(const char* const* argv);

    /**
     * Stop the child: SIGTERM, wait up to the grace time, then SIGKILL.
     * The child is always reaped. Calling it without a child is a no-op.
     *
     * @param[in] graceMs   Time in ms, which the child gets to terminate.
     */
    void stop(uint32_t graceMs = DEFAULT_GRACE_MS);

    /**
     * Is the child running? A terminated child is reaped.
     *
     * @return If the child is running, it returns true otherwise false.
     */
    bool isRunning();

    /**
     * Get the process id of the child.
     *
     * @return Process id, -1 if no child was started or it was reaped.
     */
    pid_t getPid() const
    {
        return m_pid;
    }

private:

    /** Poll period in ms, while waiting for the child to terminate. */
    static constexpr uint32_t WAIT_POLL_PERIOD_MS = 10U;

    pid_t                     m_pid; /**< Process id of the child, -1 if none. */

    ProcessRunner(const ProcessRunner& runner);
    ProcessRunner& operator=(const ProcessRunner& runner);

    /**
     * Reap the child, if it terminated. It does not block.
     *
     * @return If the child is reaped or was never there, it returns true otherwise false.
     */
    bool tryReap();
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* PROCESS_RUNNER_H */

/** @} */
