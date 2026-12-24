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
 * @file   FS.cpp
 * @brief  Arduino stuff for test
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "FS.h"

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

static bool isSafeComponent(const char* component, size_t length, bool isWindowsHost);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

fs::FS NativeFS;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

size_t fs::File::size() const
{
    size_t fileSize = 0U;

    /* A directory has no file handle, therefore its size is always 0. */
    if (nullptr != m_fd)
    {
        size_t currPos = position();

        if (0 == fseek(m_fd.get(), 0, SEEK_END))
        {
            long pos = ftell(m_fd.get());

            if (0 <= pos)
            {
                fileSize = pos;
            }

            (void)fseek(m_fd.get(), currPos, SEEK_SET);
        }
    }

    return fileSize;
}

size_t fs::File::write(uint8_t data)
{
    return write(&data, sizeof(data));
}

size_t fs::File::write(const uint8_t* buf, size_t size)
{
    size_t written = 0U;

    if ((nullptr != m_fd) &&
        (nullptr != buf))
    {
        written = fwrite(buf, 1U, size, m_fd.get());
    }

    return written;
}

int fs::File::available()
{
    int    remaining = 0;
    size_t currPos   = position();
    size_t fileSize  = size();

    if (currPos < fileSize)
    {
        remaining = static_cast<int>(fileSize - currPos);
    }

    return remaining;
}

int fs::File::peek()
{
    int data = -1;

    if (nullptr != m_fd)
    {
        data = fgetc(m_fd.get());

        if (EOF != data)
        {
            (void)ungetc(data, m_fd.get());
        }
        else
        {
            data = -1;
        }
    }

    return data;
}

void fs::File::flush()
{
    if (nullptr != m_fd)
    {
        (void)fflush(m_fd.get());
    }
}

time_t fs::File::getLastWrite()
{
    std::string fullPath = toHostPath(m_path);
    struct stat info;
    time_t      lastWrite = 0;

    if (0 == stat(fullPath.c_str(), &info))
    {
        lastWrite = info.st_mtime;
    }

    return lastWrite;
}

fs::File fs::File::openNextFile(const char* mode)
{
    File file;

    if (nullptr != m_dir)
    {
        struct dirent* entry = readdir(m_dir.get());

        /* Skip the current and the parent directory. */
        while ((nullptr != entry) &&
               ((0 == strcmp(".", entry->d_name)) ||
                   (0 == strcmp("..", entry->d_name))))
        {
            entry = readdir(m_dir.get());
        }

        if (nullptr != entry)
        {
            std::string entryPath = m_path;

            if ((false == entryPath.empty()) &&
                ('/' != entryPath[entryPath.length() - 1U]))
            {
                entryPath += "/";
            }

            entryPath            += entry->d_name;

            std::string fullPath  = toHostPath(entryPath);
            struct stat info;

            if ((0 == stat(fullPath.c_str(), &info)) &&
                (0 != (info.st_mode & S_IFDIR)))
            {
                DIR* dir = opendir(fullPath.c_str());

                file     = File(nullptr, dir, entryPath, m_rootPath);
            }
            else
            {
                std::string binaryMode = toBinaryMode(mode);
                FILE*       fd         = fopen(fullPath.c_str(), binaryMode.c_str());

                if (nullptr != fd)
                {
                    file = File(fd, nullptr, entryPath, m_rootPath);
                }
            }
        }
    }

    return file;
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

std::string fs::toBinaryMode(const char* mode)
{
    std::string result;

    if (nullptr != mode)
    {
        size_t index = 0U;

        /* The mode may contain a 'b' or a 't' at any position after the first
         * character. Both are removed and the binary mode is appended, which
         * keeps the rest of the mode untouched.
         */
        while ('\0' != mode[index])
        {
            if (('b' != mode[index]) &&
                ('t' != mode[index]))
            {
                result += mode[index];
            }

            ++index;
        }
    }

    if (true == result.empty())
    {
        /* Guard: without a mode the file can not be opened at all. */
        result = "r";
    }

    result += 'b';

    return result;
}

bool fs::isSafePath(const char* path, bool isWindowsHost)
{
    bool   isSafe         = (nullptr != path);
    bool   isEnd          = (false == isSafe);
    size_t idx            = 0U;
    size_t componentBegin = 0U;

    while (false == isEnd)
    {
        const char character = path[idx];

        if (('\0' == character) ||
            ('/' == character))
        {
            isSafe         = isSafeComponent(&path[componentBegin], idx - componentBegin, isWindowsHost);

            componentBegin = idx + 1U;
            isEnd          = ('\0' == character) || (false == isSafe);
        }
        else if ((true == isWindowsHost) &&
                 (('\\' == character) || (':' == character)))
        {
            /* Windows treats a backslash as separator and a colon as drive or stream separator. */
            isSafe = false;
            isEnd  = true;
        }
        else
        {
            /* Part of a component. */
        }

        ++idx;
    }

    return isSafe;
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Is the path component safe?
 * The parent directory is not, on a Windows host also a component with a
 * trailing dot or space (except the current directory), because Windows
 * removes them. The current directory never leaves the root path.
 * An empty component (double separator) is safe.
 *
 * @param[in] component     Begin of the component, not terminated.
 * @param[in] length        Length of the component.
 * @param[in] isWindowsHost Apply the additional rules of a Windows host.
 *
 * @return If safe, it will return true otherwise false.
 */
static bool isSafeComponent(const char* component, size_t length, bool isWindowsHost)
{
    bool isSafe = true;

    if ((1U == length) &&
        ('.' == component[0U]))
    {
        /* Current directory. */
    }
    else if ((2U == length) &&
             ('.' == component[0U]) &&
             ('.' == component[1U]))
    {
        isSafe = false;
    }
    else if ((true == isWindowsHost) &&
             (0U < length) &&
             (('.' == component[length - 1U]) || (' ' == component[length - 1U])))
    {
        isSafe = false;
    }
    else
    {
        /* Regular name. */
    }

    return isSafe;
}
