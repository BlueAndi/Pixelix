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
 * @file   MemWatch.cpp
 * @brief  Memory watch of a command
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "MemWatch.h"
#include "ChildProcess.h"
#include "MemWatchPolicy.h"
#include "SupervisorLog.h"
#include "SystemOps.h"
#include "UploadStager.h"

#include <errno.h>
#include <fcntl.h>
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

static int  watchChild(ChildProcess& child, MemWatchPolicy& policy);
static void sample(ChildProcess& child, MemWatchPolicy& policy);
static bool readMemAvailableKib(uint64_t& kib);
static void writeStdout(const char* data, size_t size);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Memory information of the kernel. */
static const char* MEMINFO_PATH         = "/proc/meminfo";

/** Size of the read buffer of the memory information in byte, MemAvailable is in its 3rd line. */
static const size_t MEMINFO_BUFFER_SIZE = 512U;

/** Period in ms, in which the end of the child is checked. */
static const uint32_t POLL_PERIOD_MS    = 50U;

/** Working directory of the command: the one of the watch. */
static const char* COMMAND_WORK_DIR     = ".";

/******************************************************************************
 * Public Methods
 *****************************************************************************/

int MemWatch::run(uint64_t limitKib, const char* const* argv)
{
    MemWatchResult result;

    run(limitKib, argv, result);

    return result.exitCode;
}

void MemWatch::run(uint64_t limitKib, const char* const* argv, MemWatchResult& result)
{
    MemWatchPolicy                  policy(limitKib);
    ChildProcess                    child;
    const ChildProcess::StartResult startResult = child.start(argv, COMMAND_WORK_DIR, -1);
    int                             childResult = MemWatchPolicy::EXIT_CODE_EXEC_FAILED;
    char                            summary[MemWatchPolicy::SUMMARY_SIZE];
    size_t                          length   = 0U;
    int                             exitCode = 0;

    if (ChildProcess::START_OK == startResult)
    {
        childResult = watchChild(child, policy);
    }
    else if (ChildProcess::START_FORK_FAILED == startResult)
    {
        childResult = MemWatchPolicy::EXIT_CODE_FORK_FAILED;
    }
    else
    {
        /* The command could not be executed, it is logged. */
    }

    exitCode = policy.getExitCode(childResult);
    length   = policy.formatSummary(summary, sizeof(summary), childResult);
    writeStdout(summary, length);

    result.isKilled        = policy.isKilled();
    result.hasMinAvailable = policy.hasMinAvailable();
    result.minAvailableKib = policy.getMinAvailableKib();
    result.exitCode        = exitCode;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Watch the running child until it ended. The loop is bounded by the child:
 * it ends by itself or is killed after a sample below the limit.
 *
 * @param[in] child     Running child
 * @param[in] policy    Policy of the watch
 *
 * @return Result of the child: exit code or negative signal number
 */
static int watchChild(ChildProcess& child, MemWatchPolicy& policy)
{
    bool     isEnded        = false;
    bool     isExitCodeZero = false;
    uint32_t sinceSampleMs  = MemWatchPolicy::SAMPLE_PERIOD_MS;

    while (false == isEnded)
    {
        /* The first sample is taken at once. */
        if (MemWatchPolicy::SAMPLE_PERIOD_MS <= sinceSampleMs)
        {
            sinceSampleMs = 0U;
            sample(child, policy);
        }

        isEnded = child.poll(isExitCodeZero);

        if (false == isEnded)
        {
            SystemOps::sleepMs(POLL_PERIOD_MS);
            sinceSampleMs += POLL_PERIOD_MS;
        }
    }

    return child.getResult();
}

/**
 * Take one memory sample and kill the child, if the policy requests it.
 *
 * @param[in] child     Running child
 * @param[in] policy    Policy of the watch
 */
static void sample(ChildProcess& child, MemWatchPolicy& policy)
{
    uint64_t   availableKib = 0U;
    const bool isValid      = readMemAvailableKib(availableKib);

    if (true == policy.onSample(isValid, availableKib))
    {
        if (false == isValid)
        {
            SupervisorLog::write("MemAvailable could not be read, kill process %d.", static_cast<int>(child.getPid()));
        }
        else
        {
            SupervisorLog::write("MemAvailable %u KiB is below the limit, kill process %d.", static_cast<unsigned int>(availableKib), static_cast<int>(child.getPid()));
        }

        child.killGroup();
    }
}

/**
 * Read MemAvailable of /proc/meminfo.
 *
 * @param[out] kib  MemAvailable in KiB, only written on success
 *
 * @return If it was read, it returns true otherwise false.
 */
static bool readMemAvailableKib(uint64_t& kib)
{
    bool      isRead = false;
    const int fd     = open(MEMINFO_PATH, O_RDONLY | O_CLOEXEC);

    if (0 <= fd)
    {
        char     buffer[MEMINFO_BUFFER_SIZE];
        uint64_t bytes = 0U;
        ssize_t  count = -1;

        do
        {
            count = read(fd, buffer, sizeof(buffer) - 1U);
        }
        while ((0 > count) && (EINTR == errno));

        (void)close(fd);

        if (0 < count)
        {
            buffer[count] = '\0';

            if (true == UploadStager::parseMemAvailable(buffer, bytes))
            {
                kib    = bytes / 1024U;
                isRead = true;
            }
        }
    }

    return isRead;
}

/**
 * Write all data to stdout. Errors are ignored, the exit code tells the result.
 *
 * @param[in] data  Data
 * @param[in] size  Number of bytes
 */
static void writeStdout(const char* data, size_t size)
{
    size_t pos     = 0U;
    bool   isError = false;

    while ((false == isError) && (pos < size))
    {
        const ssize_t written = write(STDOUT_FILENO, &data[pos], size - pos);

        if (0 < written)
        {
            pos += static_cast<size_t>(written);
        }
        else if ((0 > written) && (EINTR == errno))
        {
            /* Interrupted by a signal, try again. */
        }
        else
        {
            isError = true;
        }
    }
}
