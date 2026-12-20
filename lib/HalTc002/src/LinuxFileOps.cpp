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
 * @file   LinuxFileOps.cpp
 * @brief  File operations on Linux, used by the supervisor and by Pixelix on the TC002
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "LinuxFileOps.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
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

static bool syncAndClose(int fd);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Size of the copy buffer in byte. */
static const size_t COPY_BUFFER_SIZE = 16U * 1024U;

/** Copy buffer of copyFile() and readText(), see the class note about threads. */
static uint8_t gCopyBuffer[COPY_BUFFER_SIZE];

/** Suffix of a temporary file. */
static const char* TMP_SUFFIX         = ".tmp";

/** Log function, which receives the failures. */
static LinuxFileOps::LogFunc gLogFunc = nullptr;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

LinuxFileOps::LinuxFileOps() :
    IFileOps(),
    m_fd(-1),
    m_path()
{
}

LinuxFileOps::~LinuxFileOps()
{
    if (0 <= m_fd)
    {
        (void)::close(m_fd);
        m_fd = -1;
    }
}

bool LinuxFileOps::makeDirs(const std::string& path)
{
    return makeDirectories(path);
}

bool LinuxFileOps::openWrite(const std::string& path)
{
    bool isSuccessful = false;

    if (0 <= m_fd)
    {
        (void)::close(m_fd);
    }

    m_fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);

    if (0 > m_fd)
    {
        logFailure("Failed to create %s: %s", path.c_str(), strerror(errno));
    }
    else
    {
        m_path       = path;
        isSuccessful = true;
    }

    return isSuccessful;
}

bool LinuxFileOps::write(const uint8_t* data, size_t size)
{
    bool isSuccessful = false;

    if (0 > m_fd)
    {
        /* No open file. */
    }
    else if (false == writeAll(m_fd, data, size))
    {
        logFailure("Failed to write %s: %s", m_path.c_str(), strerror(errno));
    }
    else
    {
        isSuccessful = true;
    }

    return isSuccessful;
}

bool LinuxFileOps::closeWrite()
{
    bool isSuccessful = false;

    if (0 <= m_fd)
    {
        isSuccessful = syncAndClose(m_fd);
        m_fd         = -1;

        if (false == isSuccessful)
        {
            logFailure("Failed to sync %s: %s", m_path.c_str(), strerror(errno));
        }
    }

    return isSuccessful;
}

bool LinuxFileOps::rename(const std::string& from, const std::string& to)
{
    return renameFile(from, to);
}

bool LinuxFileOps::remove(const std::string& path)
{
    return removeFile(path);
}

bool LinuxFileOps::readText(const std::string& path, std::string& text)
{
    bool      isSuccessful = false;
    const int fd           = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);

    text.clear();

    if (0 <= fd)
    {
        bool isDone = false;

        while (false == isDone)
        {
            const ssize_t count = readSome(fd, gCopyBuffer, sizeof(gCopyBuffer));

            if (0 > count)
            {
                isDone = true;
            }
            else if (0 == count)
            {
                isSuccessful = true;
                isDone       = true;
            }
            else if (MAX_TEXT_SIZE < (text.size() + static_cast<size_t>(count)))
            {
                isDone = true;
            }
            else
            {
                (void)text.append(reinterpret_cast<const char*>(gCopyBuffer), static_cast<size_t>(count));
            }
        }

        (void)::close(fd);
    }

    return isSuccessful;
}

bool LinuxFileOps::exists(const std::string& path)
{
    struct stat info;

    return (0 == stat(path.c_str(), &info));
}

bool LinuxFileOps::makeDirectories(const std::string& path)
{
    bool   isSuccessful = true;
    size_t pos          = 1U;

    /* Create every parent, then the directory itself. */
    while ((true == isSuccessful) && (pos <= path.size()))
    {
        const bool isEnd = (path.size() == pos);

        if ((true == isEnd) || ('/' == path[pos]))
        {
            const std::string part = path.substr(0U, pos);

            if ((0 != mkdir(part.c_str(), 0755)) && (EEXIST != errno))
            {
                logFailure("Failed to create %s: %s", part.c_str(), strerror(errno));
                isSuccessful = false;
            }
        }

        ++pos;
    }

    return isSuccessful;
}

bool LinuxFileOps::removeFile(const std::string& path)
{
    bool isSuccessful = true;

    if ((0 != unlink(path.c_str())) && (ENOENT != errno))
    {
        logFailure("Failed to remove %s: %s", path.c_str(), strerror(errno));
        isSuccessful = false;
    }

    return isSuccessful;
}

bool LinuxFileOps::renameFile(const std::string& from, const std::string& to)
{
    bool isSuccessful = true;

    if (0 != ::rename(from.c_str(), to.c_str()))
    {
        logFailure("Failed to rename %s to %s: %s", from.c_str(), to.c_str(), strerror(errno));
        isSuccessful = false;
    }

    return isSuccessful;
}

bool LinuxFileOps::copyFile(const std::string& from, const std::string& to, mode_t mode)
{
    bool      isSuccessful = false;
    const int fdIn         = ::open(from.c_str(), O_RDONLY | O_CLOEXEC);

    if (0 > fdIn)
    {
        logFailure("Failed to open %s: %s", from.c_str(), strerror(errno));
    }
    else
    {
        const int fdOut = ::open(to.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, mode);

        if (0 > fdOut)
        {
            logFailure("Failed to create %s: %s", to.c_str(), strerror(errno));
        }
        else
        {
            bool isDone = false;
            bool isOk   = (0 == fchmod(fdOut, mode));

            while ((true == isOk) && (false == isDone))
            {
                const ssize_t count = readSome(fdIn, gCopyBuffer, sizeof(gCopyBuffer));

                if (0 > count)
                {
                    isOk = false;
                }
                else if (0 == count)
                {
                    isDone = true;
                }
                else
                {
                    isOk = writeAll(fdOut, gCopyBuffer, static_cast<size_t>(count));
                }
            }

            if (false == syncAndClose(fdOut))
            {
                isOk = false;
            }

            if (false == isOk)
            {
                logFailure("Failed to copy %s to %s: %s", from.c_str(), to.c_str(), strerror(errno));
                (void)removeFile(to);
            }
            else
            {
                isSuccessful = true;
            }
        }

        (void)::close(fdIn);
    }

    return isSuccessful;
}

bool LinuxFileOps::writeFileSafe(const std::string& path, const char* text, size_t size)
{
    bool              isSuccessful = false;
    const std::string tmpPath      = path + TMP_SUFFIX;
    const int         fd           = ::open(tmpPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);

    if (0 > fd)
    {
        logFailure("Failed to create %s: %s", tmpPath.c_str(), strerror(errno));
    }
    else
    {
        bool isOk = true;

        if ((nullptr != text) && (0U < size))
        {
            isOk = writeAll(fd, reinterpret_cast<const uint8_t*>(text), size);
        }

        if (false == syncAndClose(fd))
        {
            isOk = false;
        }

        if (false == isOk)
        {
            logFailure("Failed to write %s: %s", tmpPath.c_str(), strerror(errno));
            (void)removeFile(tmpPath);
        }
        else
        {
            isSuccessful = renameFile(tmpPath, path);
        }
    }

    return isSuccessful;
}

bool LinuxFileOps::readHeader(const std::string& path, uint8_t* buffer, size_t size)
{
    bool      isSuccessful = false;
    const int fd           = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);

    if ((0 <= fd) && (nullptr != buffer))
    {
        size_t pos    = 0U;
        bool   isDone = false;

        while ((false == isDone) && (pos < size))
        {
            const ssize_t count = readSome(fd, &buffer[pos], size - pos);

            if (0 < count)
            {
                pos += static_cast<size_t>(count);
            }
            else
            {
                isDone = true;
            }
        }

        isSuccessful = (size == pos);
    }

    if (0 <= fd)
    {
        (void)::close(fd);
    }

    return isSuccessful;
}

bool LinuxFileOps::getFileSize(const std::string& path, uint64_t& size)
{
    bool        isSuccessful = false;
    struct stat info;

    if ((0 == stat(path.c_str(), &info)) && (0 <= info.st_size))
    {
        size         = static_cast<uint64_t>(info.st_size);
        isSuccessful = true;
    }

    return isSuccessful;
}

bool LinuxFileOps::getFreeSpace(const std::string& path, uint64_t& bytes)
{
    bool           isSuccessful = false;
    struct statvfs info;

    if (0 == statvfs(path.c_str(), &info))
    {
        bytes        = static_cast<uint64_t>(info.f_bavail) * static_cast<uint64_t>(info.f_frsize);
        isSuccessful = true;
    }

    return isSuccessful;
}

void LinuxFileOps::syncDirectory(const std::string& path)
{
    const int fd = ::open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);

    if (0 <= fd)
    {
        (void)fsync(fd);
        (void)::close(fd);
    }
}

bool LinuxFileOps::writeAll(int fd, const uint8_t* data, size_t size)
{
    bool   isSuccessful = (nullptr != data) || (0U == size);
    size_t pos          = 0U;

    while ((true == isSuccessful) && (pos < size))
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
            isSuccessful = false;
        }
    }

    return isSuccessful;
}

ssize_t LinuxFileOps::readSome(int fd, uint8_t* buffer, size_t size)
{
    ssize_t count = -1;

    do
    {
        count = ::read(fd, buffer, size);
    }
    while ((0 > count) && (EINTR == errno));

    return count;
}

void LinuxFileOps::setLogFunc(LogFunc logFunc)
{
    gLogFunc = logFunc;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

void LinuxFileOps::logFailure(const char* format, ...)
{
    const LogFunc logFunc = gLogFunc;

    if ((nullptr != logFunc) && (nullptr != format))
    {
        char    line[MAX_LOG_LINE_SIZE];
        va_list args;

        va_start(args, format);
        (void)vsnprintf(line, sizeof(line), format, args); /* NOLINT(clang-analyzer-valist.Uninitialized) */
        va_end(args);

        logFunc(line);
    }
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Sync and close a file.
 *
 * @param[in] fd    File descriptor
 *
 * @return If both succeeded, it returns true otherwise false.
 */
static bool syncAndClose(int fd)
{
    const bool isSynced = (0 == fsync(fd));
    const bool isClosed = (0 == ::close(fd));

    return (true == isSynced) && (true == isClosed);
}
