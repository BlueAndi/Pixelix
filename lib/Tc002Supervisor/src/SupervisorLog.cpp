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
 * @file   SupervisorLog.cpp
 * @brief  Size-limited log of the supervisor
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "SupervisorLog.h"
#include "SystemOps.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/stat.h>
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

static void writeAll(int fd, const char* data, size_t size);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** File descriptor of the log file, negative if none is open. */
static int gLogFd             = -1;

/** Maximum length of a log line in byte, longer lines are cut. */
static const size_t LINE_SIZE = 512U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

bool SupervisorLog::open(const char* path)
{
    bool isSuccessful = false;

    close();

    if (nullptr != path)
    {
        gLogFd = ::open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);

        if (0 <= gLogFd)
        {
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

void SupervisorLog::close()
{
    if (0 <= gLogFd)
    {
        (void)::close(gLogFd);
        gLogFd = -1;
    }
}

void SupervisorLog::write(const char* format, ...)
{
    char           line[LINE_SIZE];
    const uint32_t uptimeMs = SystemOps::getUptimeMs();
    int            prefix   = snprintf(line, sizeof(line), "[%6u.%03u] ", static_cast<unsigned int>(uptimeMs / 1000U), static_cast<unsigned int>(uptimeMs % 1000U));
    size_t         length   = 0U;

    if (0 > prefix)
    {
        prefix = 0;
    }

    if (nullptr != format)
    {
        va_list args;
        int     text = 0;

        va_start(args, format);
        text = vsnprintf(&line[prefix], sizeof(line) - static_cast<size_t>(prefix), format, args); /* NOLINT(clang-analyzer-valist.Uninitialized) */
        va_end(args);

        if (0 < text)
        {
            length = static_cast<size_t>(prefix) + static_cast<size_t>(text);
        }
        else
        {
            length = static_cast<size_t>(prefix);
        }
    }

    /* Keep room for the line feed, a cut line ends with it too. */
    if ((sizeof(line) - 1U) < length)
    {
        length = sizeof(line) - 1U;
    }

    line[length] = '\n';
    ++length;

    if (0 <= gLogFd)
    {
        limitSize(gLogFd);
        writeAll(gLogFd, line, length);
    }

    writeAll(STDERR_FILENO, line, length);
}

void SupervisorLog::limitSize(int fd)
{
    struct stat info;

    if ((0 <= fd) && (0 == fstat(fd, &info)) && (MAX_SIZE < info.st_size))
    {
        (void)ftruncate(fd, 0);
    }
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
 * Write all data. Errors are ignored, a log must never stop the supervisor.
 *
 * @param[in] fd    File descriptor
 * @param[in] data  Data
 * @param[in] size  Number of bytes
 */
static void writeAll(int fd, const char* data, size_t size)
{
    size_t pos     = 0U;
    bool   isError = false;

    while ((false == isError) && (pos < size))
    {
        const ssize_t written = ::write(fd, &data[pos], size - pos);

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
