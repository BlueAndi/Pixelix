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
 * @file   EvdevInput.cpp
 * @brief  Linux input event device reader
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "EvdevInput.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <linux/input.h>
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

/**
 * Event record, like the kernel delivers it on the 32 bit ARM target.
 *
 * The struct input_event of <linux/input.h> is not used, because its layout
 * depends on the time_t size of the C library (musl has a 64 bit time_t),
 * while the kernel 4.9 of the device writes a 32 bit timestamp, which results
 * in 16 bytes per record.
 */
struct EvdevRecord
{
    uint32_t sec;   /**< Timestamp, seconds. */
    uint32_t usec;  /**< Timestamp, microseconds. */
    uint16_t type;  /**< Event type. */
    uint16_t code;  /**< Event code. */
    int32_t  value; /**< Event value. */
};

static_assert(16U == sizeof(EvdevRecord), "The event record of the device kernel has 16 bytes.");

/******************************************************************************
 * Prototypes
 *****************************************************************************/

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** List of the input devices. */
static const char* INPUT_DEVICES_PATH = "/proc/bus/input/devices";

/** Line prefix of the device name. */
static const char* NAME_PREFIX        = "N: Name=\"";

/** Line prefix of the device handlers. */
static const char* HANDLERS_PREFIX    = "H: Handlers=";

/** Prefix of the event handler. */
static const char* EVENT_PREFIX       = "event";

/** Max. length of a line, which is evaluated. Longer lines are skipped. */
static const size_t LINE_SIZE         = 256U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

EvdevInput::EvdevInput() :
    m_fd(-1)
{
}

EvdevInput::~EvdevInput()
{
    close();
}

bool EvdevInput::open(const char* deviceName, const char* fallbackPath)
{
    bool isSuccessful = false;

    close();

    if ((nullptr == deviceName) || (nullptr == fallbackPath))
    {
        LOG_ERROR("Invalid input device parameters.");
    }
    else
    {
        char path[PATH_SIZE];

        if (false == findDevice(deviceName, path, sizeof(path)))
        {
            LOG_WARNING("Input device \"%s\" not found, using %s.", deviceName, fallbackPath);
            (void)snprintf(path, sizeof(path), "%s", fallbackPath);
        }

        m_fd = ::open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);

        if (0 > m_fd)
        {
            LOG_ERROR("Failed to open input device \"%s\" (%s): %s", deviceName, path, strerror(errno));
        }
        else
        {
            LOG_INFO("Input device \"%s\" is %s.", deviceName, path);
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

bool EvdevInput::readEvent(uint16_t& type, uint16_t& code, int32_t& value, uint32_t timeoutMs)
{
    bool isSuccessful = false;

    if (0 <= m_fd)
    {
        struct pollfd pfd;
        const int     timeout = (static_cast<uint32_t>(INT32_MAX) < timeoutMs) ? INT32_MAX : static_cast<int>(timeoutMs);

        pfd.fd                = m_fd;
        pfd.events            = POLLIN;
        pfd.revents           = 0;

        if (0 < poll(&pfd, 1U, timeout))
        {
            EvdevRecord   record;
            const ssize_t result = ::read(m_fd, &record, sizeof(record));

            /* The kernel delivers whole records only. */
            if ((0 < result) && (sizeof(record) == static_cast<size_t>(result)))
            {
                type         = record.type;
                code         = record.code;
                value        = record.value;
                isSuccessful = true;
            }
        }
    }

    return isSuccessful;
}

bool EvdevInput::readKeyState(uint8_t* bits, size_t size)
{
    bool isSuccessful = false;

    if ((0 <= m_fd) && (nullptr != bits) && (0U < size))
    {
        (void)memset(bits, 0, size);

        /* The kernel copies at most size bytes and returns their number. */
        if (0 <= ioctl(m_fd, EVIOCGKEY(size), bits))
        {
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

void EvdevInput::close()
{
    if (0 <= m_fd)
    {
        (void)::close(m_fd);
        m_fd = -1;
    }
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool EvdevInput::findDevice(const char* deviceName, char* path, size_t pathSize)
{
    bool  isFound = false;
    FILE* fd      = fopen(INPUT_DEVICES_PATH, "r");

    if (nullptr != fd)
    {
        char   expectedName[LINE_SIZE];
        char   line[LINE_SIZE];
        bool   isNameMatch    = false;
        bool   isContinuation = false;
        size_t expectedLength = 0U;

        /* The device block starts with the name line, the handlers follow. */
        (void)snprintf(expectedName, sizeof(expectedName), "%s%s\"", NAME_PREFIX, deviceName);
        expectedLength = strlen(expectedName);

        while ((false == isFound) && (nullptr != fgets(line, sizeof(line), fd)))
        {
            const size_t length          = strlen(line);
            const bool   isLineStart     = (false == isContinuation);
            const bool   isLineCompleted = (0U < length) && ('\n' == line[length - 1U]);

            isContinuation               = (false == isLineCompleted);

            if (false == isLineStart)
            {
                /* Rest of a long line, which is not evaluated. */
                ;
            }
            else if ('\n' == line[0])
            {
                /* An empty line ends the device block. */
                isNameMatch = false;
            }
            else if (0 == strncmp(line, NAME_PREFIX, strlen(NAME_PREFIX)))
            {
                isNameMatch = (0 == strncmp(line, expectedName, expectedLength));
            }
            else if ((true == isNameMatch) && (0 == strncmp(line, HANDLERS_PREFIX, strlen(HANDLERS_PREFIX))))
            {
                char* savePtr = nullptr;
                char* token   = strtok_r(&line[strlen(HANDLERS_PREFIX)], " \n", &savePtr);

                while ((false == isFound) && (nullptr != token))
                {
                    if (0 == strncmp(token, EVENT_PREFIX, strlen(EVENT_PREFIX)))
                    {
                        (void)snprintf(path, pathSize, "/dev/input/%s", token);
                        isFound = true;
                    }
                    else
                    {
                        token = strtok_r(nullptr, " \n", &savePtr);
                    }
                }
            }
            else
            {
                /* Other device information is not needed. */
                ;
            }
        }

        (void)fclose(fd);
    }

    return isFound;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
