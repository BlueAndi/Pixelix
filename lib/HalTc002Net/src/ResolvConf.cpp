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
 * @file   ResolvConf.cpp
 * @brief  DNS resolver configuration
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "ResolvConf.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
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

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/******************************************************************************
 * Public Methods
 *****************************************************************************/

bool ResolvConf::m_isBindMounted = false;

bool ResolvConf::apply(uint32_t dnsIp)
{
    bool isSuccessful = false;
    char content[32]; /* "nameserver 255.255.255.255\n" needs 28 characters. */

    (void)snprintf(content,
        sizeof(content),
        "nameserver %u.%u.%u.%u\n",
        static_cast<unsigned int>((dnsIp >> 24U) & 0xFFU),
        static_cast<unsigned int>((dnsIp >> 16U) & 0xFFU),
        static_cast<unsigned int>((dnsIp >> 8U) & 0xFFU),
        static_cast<unsigned int>(dnsIp & 0xFFU));

    if (0U == dnsIp)
    {
        LOG_ERROR("Invalid DNS server address.");
    }
    else if (true == m_isBindMounted)
    {
        /* The mount is in place, only the content changes. */
        const int error = writeFile(RUNTIME_PATH, content);

        if (0 != error)
        {
            LOG_ERROR("Failed to write %s: %s", RUNTIME_PATH, strerror(error));
        }
        else
        {
            isSuccessful = true;
        }
    }
    else
    {
        const int error = writeFile(SYSTEM_PATH, content);

        if (0 == error)
        {
            isSuccessful = true;
        }
        else if ((EROFS == error) || (EACCES == error) || (ENOENT == error))
        {
            LOG_INFO("%s is not writeable (%s), use %s.", SYSTEM_PATH, strerror(error), RUNTIME_PATH);

            isSuccessful = applyByBindMount(content);
        }
        else
        {
            LOG_ERROR("Failed to write %s: %s", SYSTEM_PATH, strerror(error));
        }
    }

    return isSuccessful;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

int ResolvConf::writeFile(const char* path, const char* content)
{
    int       error = 0;
    const int fd    = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);

    if (0 > fd)
    {
        error = errno;
    }
    else
    {
        const size_t size   = strlen(content);
        size_t       offset = 0U;

        /* Each loop either writes at least one byte or fails. */
        while ((size > offset) && (0 == error))
        {
            const ssize_t written = write(fd, &content[offset], size - offset);

            if (0 < written)
            {
                offset += static_cast<size_t>(written);
            }
            else if ((0 > written) && (EINTR == errno))
            {
                /* Interrupted by a signal, try again. */
                ;
            }
            else
            {
                error = (0 > written) ? errno : EIO;
            }
        }

        if ((0 != close(fd)) && (0 == error))
        {
            error = errno;
        }
    }

    return error;
}

bool ResolvConf::applyByBindMount(const char* content)
{
    bool isSuccessful = false;

    if ((0 != mkdir(RUNTIME_DIR, 0755)) && (EEXIST != errno))
    {
        LOG_ERROR("Failed to create %s: %s", RUNTIME_DIR, strerror(errno));
    }
    else
    {
        const int error = writeFile(RUNTIME_PATH, content);

        if (0 != error)
        {
            LOG_ERROR("Failed to write %s: %s", RUNTIME_PATH, strerror(error));
        }
        /* The mount target must exist, it can not be created on a read-only filesystem. */
        else if (0 != mount(RUNTIME_PATH, SYSTEM_PATH, nullptr, MS_BIND, nullptr))
        {
            LOG_ERROR("Failed to bind-mount %s over %s: %s", RUNTIME_PATH, SYSTEM_PATH, strerror(errno));
        }
        else
        {
            LOG_INFO("Bind-mounted %s over %s.", RUNTIME_PATH, SYSTEM_PATH);

            m_isBindMounted = true;
            isSuccessful    = true;
        }
    }

    return isSuccessful;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
