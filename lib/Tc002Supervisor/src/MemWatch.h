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
 * @file   MemWatch.h
 * @brief  Memory watch of a command
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef MEM_WATCH_H
#define MEM_WATCH_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/** Result of a watched command. */
struct MemWatchResult
{
    bool     isKilled;        /**< Did the watch kill the command? */
    bool     hasMinAvailable; /**< Was at least one sample valid? */
    uint64_t minAvailableKib; /**< Lowest MemAvailable in KiB, 0 if no sample was valid */
    int      exitCode;        /**< Exit code of the watch, see MemWatchPolicy */

    /**
     * Constructs a result of a command, which did not run.
     */
    MemWatchResult() :
        isKilled(false),
        hasMinAvailable(false),
        minAvailableKib(0U),
        exitCode(0)
    {
    }
};

/**
 * Runs a command as child and kills it, if the available memory gets too low
 * ("supervisor memwatch <limit-KiB> -- <command> [args...]"). It replaces a
 * memory watch over a second adb shell: every adb shell needs a new thread of
 * adbd, which the kernel refuses with little free memory.
 *
 * The child keeps stdout and stderr of the watch, stdin is /dev/null. The
 * watch samples MemAvailable of /proc/meminfo every
 * MemWatchPolicy::SAMPLE_PERIOD_MS and kills the child (SIGKILL to its process
 * group), if the value is below the limit or can not be read. After the child
 * ended, the summary line of MemWatchPolicy is the only output of the watch on
 * stdout; its log lines go to stderr. The exit codes are documented at
 * MemWatchPolicy.
 */
class MemWatch
{
public:

    /**
     * Run a command and watch the memory until it ended. There is no timeout,
     * the command runs as long as it needs, unless the memory gets too low.
     *
     * @param[in] limitKib  Lowest allowed MemAvailable in KiB
     * @param[in] argv      Null-terminated argument vector of the command, argv[0] is its path
     *
     * @return Exit code, see MemWatchPolicy
     */
    static int run(uint64_t limitKib, const char* const* argv);

    /**
     * Run a command and watch the memory until it ended, like run(), and
     * report the result of the watch.
     *
     * @param[in]  limitKib Lowest allowed MemAvailable in KiB
     * @param[in]  argv     Null-terminated argument vector of the command, argv[0] is its path
     * @param[out] result   Result of the watch
     */
    static void run(uint64_t limitKib, const char* const* argv, MemWatchResult& result);

private:

    MemWatch();
    ~MemWatch();
    MemWatch(const MemWatch& watch);
    MemWatch& operator=(const MemWatch& watch);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* MEM_WATCH_H */

/** @} */
