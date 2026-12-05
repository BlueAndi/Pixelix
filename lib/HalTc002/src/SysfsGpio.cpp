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
 * @file   SysfsGpio.cpp
 * @brief  Linux sysfs GPIO output
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "SysfsGpio.h"
#include "SystemDelay.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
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

static bool writeFile(const char* path, const char* text);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Max. length of a sysfs path, including the string termination. */
static const size_t PATH_SIZE = 64U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

SysfsGpio::SysfsGpio(uint8_t gpioNo) :
    IGpioOut(),
    m_gpioNo(gpioNo),
    m_valueFd(-1),
    m_isWriteError(false)
{
}

SysfsGpio::~SysfsGpio()
{
    if (0 <= m_valueFd)
    {
        (void)::close(m_valueFd);
        m_valueFd = -1;
    }
}

bool SysfsGpio::open()
{
    bool isSuccessful = false;

    if (0 <= m_valueFd)
    {
        /* Already open. */
        isSuccessful = true;
    }
    else if (false == exportGpio())
    {
        LOG_ERROR("Failed to export GPIO %u.", m_gpioNo);
    }
    else if (false == configureOutput())
    {
        LOG_ERROR("Failed to configure GPIO %u as output.", m_gpioNo);
    }
    else
    {
        char path[PATH_SIZE];

        (void)snprintf(path, sizeof(path), "/sys/class/gpio/gpio%u/value", m_gpioNo);
        m_valueFd = ::open(path, O_WRONLY | O_CLOEXEC);

        if (0 > m_valueFd)
        {
            LOG_ERROR("Failed to open %s: %s", path, strerror(errno));
        }
        else
        {
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

void SysfsGpio::write(bool level)
{
    if (0 <= m_valueFd)
    {
        const char value     = (true == level) ? '1' : '0';

        /* The sysfs attribute is written from its begin every time. */
        const bool isWritten = (1 == pwrite(m_valueFd, &value, 1U, 0));

        /* Log only the changes, to avoid flooding the log. */
        if ((false == isWritten) && (false == m_isWriteError))
        {
            LOG_ERROR("Failed to write GPIO %u: %s", m_gpioNo, strerror(errno));
        }
        else if ((true == isWritten) && (true == m_isWriteError))
        {
            LOG_INFO("Writing GPIO %u recovered.", m_gpioNo);
        }
        else
        {
            ;
        }

        m_isWriteError = (false == isWritten);
    }
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool SysfsGpio::exportGpio() const
{
    bool isSuccessful = false;
    char path[PATH_SIZE];

    (void)snprintf(path, sizeof(path), "/sys/class/gpio/gpio%u", m_gpioNo);

    if (0 == access(path, F_OK))
    {
        /* Already exported. */
        isSuccessful = true;
    }
    else
    {
        char number[PATH_SIZE];

        (void)snprintf(number, sizeof(number), "%u", m_gpioNo);
        isSuccessful = writeFile("/sys/class/gpio/export", number);
    }

    return isSuccessful;
}

bool SysfsGpio::configureOutput() const
{
    bool        isSuccessful = false;
    uint8_t     attempt      = 0U;
    char        path[PATH_SIZE];
    SystemDelay delay;

    (void)snprintf(path, sizeof(path), "/sys/class/gpio/gpio%u/direction", m_gpioNo);

    /* "high" configures the output and sets the initial level in one step,
     * so the latch never glitches low.
     */
    while ((DIRECTION_ATTEMPTS > attempt) && (false == isSuccessful))
    {
        if (0U < attempt)
        {
            delay.delayMs(DIRECTION_RETRY_DELAY_MS);
        }

        isSuccessful = writeFile(path, "high");
        ++attempt;
    }

    return isSuccessful;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Write a text to a file, e.g. a sysfs attribute.
 *
 * @param[in] path  File path
 * @param[in] text  Text to write
 *
 * @return If the whole text was written, it will return true otherwise false.
 */
static bool writeFile(const char* path, const char* text)
{
    bool      isSuccessful = false;
    const int fd           = open(path, O_WRONLY | O_CLOEXEC);

    if (0 <= fd)
    {
        const size_t  length  = strlen(text);
        const ssize_t written = write(fd, text, length);

        if ((0 <= written) && (length == static_cast<size_t>(written)))
        {
            isSuccessful = true;
        }

        (void)close(fd);
    }

    return isSuccessful;
}
