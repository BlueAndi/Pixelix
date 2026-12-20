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
 * @file   main.cpp
 * @brief  Supervisor of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "LinuxFileOps.h"
#include "MemWatch.h"
#include "MemWatchPolicy.h"
#include "MtdFlash.h"
#include "Supervisor.h"
#include "SupervisorLog.h"

#include <fcntl.h>
#include <string.h>
#include <string>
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

static void        ensureStandardFds();
static int         runCommand(int argc, char* argv[]);
static int         runMemWatch(int argc, char* argv[]);
static std::string stripTrailingSlash(const char* path);
static void        logFileOpsLine(const char* line);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Work directory of Pixelix. */
static const char* WORK_DIR        = "/data/pixelix";

/** Exit code: successful. */
static const int EXIT_CODE_OK      = 0;

/** Exit code: the command failed. */
static const int EXIT_CODE_ERROR   = 1;

/** Exit code: invalid command line. */
static const int EXIT_CODE_USAGE   = 2;

/** Minimum number of arguments of memwatch: program, "memwatch", limit, "--" and the command. */
static const int MEMWATCH_MIN_ARGC = 5;

/** Usage text. */
static const char* USAGE =
    "Usage:\n"
    "  supervisor                                   Supervise Pixelix in /data/pixelix\n"
    "  supervisor flash-read <mtd-dev> <out-file>   Read a MTD partition into a file\n"
    "  supervisor flash-write <image> <mtd-dev>     Erase, write and verify a MTD partition\n"
    "  supervisor flash-verify <image> <mtd-dev>    Compare a MTD partition with an image\n"
    "  supervisor apply-data <tar> <work-dir>       Merge a filesystem archive\n"
    "  supervisor memwatch <limit-KiB> -- <path> [args...]\n"
    "                                               Run a command, kill it if MemAvailable drops below the limit\n"
    "                                               Exit code: the one of the command, 125 killed, 126/127 not started\n";

/******************************************************************************
 * External Functions
 *****************************************************************************/

/**
 * Program entry point.
 *
 * @param[in] argc  Number of arguments
 * @param[in] argv  Arguments
 *
 * @return Exit code: 0 ok, 1 failure, 2 usage; memwatch see MemWatchPolicy
 */
int main(int argc, char* argv[])
{
    int exitCode = EXIT_CODE_USAGE;

    ensureStandardFds();
    LinuxFileOps::setLogFunc(logFileOpsLine);

    if (1 == argc)
    {
        Supervisor supervisor(WORK_DIR);

        supervisor.run();
        exitCode = EXIT_CODE_OK;
    }
    else if (0 == strcmp(argv[1], "memwatch"))
    {
        exitCode = runMemWatch(argc, argv);
    }
    else
    {
        exitCode = runCommand(argc, argv);
    }

    return exitCode;
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Make sure, that stdin, stdout and stderr are open, so no file of the
 * supervisor gets one of their numbers.
 */
static void ensureStandardFds()
{
    int fd = open("/dev/null", O_RDWR);

    /* Bounded: at most the three standard file descriptors are taken. */
    while ((0 <= fd) && (STDERR_FILENO >= fd))
    {
        fd = open("/dev/null", O_RDWR);
    }

    if (STDERR_FILENO < fd)
    {
        (void)close(fd);
    }
}

/**
 * Run a command of the command line.
 *
 * @param[in] argc  Number of arguments
 * @param[in] argv  Arguments
 *
 * @return Exit code: 0 ok, 1 failure, 2 usage
 */
static int runCommand(int argc, char* argv[])
{
    int  exitCode = EXIT_CODE_USAGE;
    bool isOk     = false;

    if (4 != argc)
    {
        /* Usage error. */
    }
    else if (0 == strcmp(argv[1], "flash-read"))
    {
        isOk     = MtdFlash::read(argv[2], argv[3]);
        exitCode = EXIT_CODE_ERROR;
    }
    else if (0 == strcmp(argv[1], "flash-write"))
    {
        isOk     = MtdFlash::write(argv[2], argv[3]);
        exitCode = EXIT_CODE_ERROR;
    }
    else if (0 == strcmp(argv[1], "flash-verify"))
    {
        isOk     = MtdFlash::verify(argv[2], argv[3]);
        exitCode = EXIT_CODE_ERROR;
    }
    else if (0 == strcmp(argv[1], "apply-data"))
    {
        isOk     = Supervisor::applyDataArchive(argv[2], stripTrailingSlash(argv[3]));
        exitCode = EXIT_CODE_ERROR;
    }
    else
    {
        /* Usage error. */
    }

    if (true == isOk)
    {
        exitCode = EXIT_CODE_OK;
    }
    else if (EXIT_CODE_USAGE == exitCode)
    {
        (void)write(STDERR_FILENO, USAGE, strlen(USAGE));
    }
    else
    {
        /* The failure is logged. */
    }

    return exitCode;
}

/**
 * Run the memwatch command: "memwatch <limit-KiB> -- <path> [args...]".
 *
 * @param[in] argc  Number of arguments
 * @param[in] argv  Arguments, argv[argc] is nullptr
 *
 * @return Exit code of the memory watch (see MemWatchPolicy), 2 usage
 */
static int runMemWatch(int argc, char* argv[])
{
    int      exitCode = EXIT_CODE_USAGE;
    uint64_t limitKib = 0U;

    if ((MEMWATCH_MIN_ARGC > argc) || (0 != strcmp(argv[3], "--")))
    {
        (void)write(STDERR_FILENO, USAGE, strlen(USAGE));
    }
    else if (false == MemWatchPolicy::parseLimitKib(argv[2], limitKib))
    {
        (void)write(STDERR_FILENO, USAGE, strlen(USAGE));
    }
    else
    {
        /* The argument vector of main() is null-terminated, the command takes its tail. */
        exitCode = MemWatch::run(limitKib, &argv[4]);
    }

    return exitCode;
}

/**
 * Remove trailing slashes of a path, the root directory stays "/".
 *
 * @param[in] path  Path
 *
 * @return Path without trailing slash
 */
static std::string stripTrailingSlash(const char* path)
{
    std::string result(path);

    while ((1U < result.size()) && ('/' == result[result.size() - 1U]))
    {
        result.pop_back();
    }

    return result;
}

/**
 * Write a failure of the file operations to the supervisor log.
 *
 * @param[in] line  Log line without line feed
 */
static void logFileOpsLine(const char* line)
{
    SupervisorLog::write("%s", line);
}
