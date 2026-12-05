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
 * @file   SpiDev.cpp
 * @brief  Linux spidev SPI output
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "SpiDev.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/spi/spidev.h>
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

SpiDev::SpiDev() :
    ISpiOut(),
    m_fd(-1)
{
}

SpiDev::~SpiDev()
{
    if (0 <= m_fd)
    {
        (void)::close(m_fd);
        m_fd = -1;
    }
}

bool SpiDev::open()
{
    bool isSuccessful = false;

    if (0 <= m_fd)
    {
        /* Already open. */
        isSuccessful = true;
    }
    else
    {
        m_fd = ::open(DEVICE_PATH, O_RDWR | O_CLOEXEC);

        if (0 > m_fd)
        {
            LOG_ERROR("Failed to open %s: %s", DEVICE_PATH, strerror(errno));
        }
        else if (false == configure())
        {
            LOG_ERROR("Failed to configure %s.", DEVICE_PATH);

            (void)::close(m_fd);
            m_fd = -1;
        }
        else
        {
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

bool SpiDev::write(const uint8_t* data, size_t size)
{
    bool isSuccessful = false;

    if ((0 <= m_fd) && (nullptr != data))
    {
        size_t offset   = 0U;
        bool   isFailed = false;

        /* Each loop either transfers at least one byte or fails. */
        while ((size > offset) && (false == isFailed))
        {
            const ssize_t written = ::write(m_fd, &data[offset], size - offset);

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
                isFailed = true;
            }
        }

        isSuccessful = (size == offset);
    }

    return isSuccessful;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool SpiDev::configure() const
{
    bool     isSuccessful = false;
    uint8_t  mode         = MODE;
    uint8_t  bitsPerWord  = BITS_PER_WORD;
    uint32_t speedHz      = SPEED_HZ;

    if (0 > ioctl(m_fd, SPI_IOC_WR_MODE, &mode))
    {
        LOG_ERROR("Failed to set the SPI mode: %s", strerror(errno));
    }
    else if (0 > ioctl(m_fd, SPI_IOC_WR_BITS_PER_WORD, &bitsPerWord))
    {
        LOG_ERROR("Failed to set the SPI word size: %s", strerror(errno));
    }
    else if (0 > ioctl(m_fd, SPI_IOC_WR_MAX_SPEED_HZ, &speedHz))
    {
        LOG_ERROR("Failed to set the SPI clock: %s", strerror(errno));
    }
    else
    {
        isSuccessful = true;
    }

    return isSuccessful;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
