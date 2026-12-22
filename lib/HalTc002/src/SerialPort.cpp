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
 * @file   SerialPort.cpp
 * @brief  Linux serial port to the pixel MCU
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "SerialPort.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <Logging.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/* The musl C library defines the non-POSIX baudrates in <termios.h>, so the
 * termios2/BOTHER interface is not necessary.
 */
#ifndef B1500000
#error "B1500000 is not available, termios2 with BOTHER is required."
#endif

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

SerialPort::SerialPort() :
    ISerialPort(),
    m_fd(-1)
{
}

SerialPort::~SerialPort()
{
    if (0 <= m_fd)
    {
        (void)::close(m_fd);
        m_fd = -1;
    }
}

bool SerialPort::open()
{
    bool isSuccessful = false;

    if (0 <= m_fd)
    {
        /* Already open. */
        isSuccessful = true;
    }
    else
    {
        /* Opened non-blocking, so a missing carrier never blocks the open. */
        m_fd = ::open(DEVICE_PATH, O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);

        if (0 > m_fd)
        {
            LOG_ERROR("Failed to open %s: %s", DEVICE_PATH, strerror(errno));
        }
        else if (false == configure())
        {
            LOG_ERROR("Failed to configure %s: %s", DEVICE_PATH, strerror(errno));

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

bool SerialPort::write(const uint8_t* data, size_t size)
{
    bool isSuccessful = false;

    if ((0 <= m_fd) && (nullptr != data))
    {
        size_t offset   = 0U;
        bool   isFailed = false;

        /* Each loop either writes at least one byte or fails. */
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

size_t SerialPort::read(uint8_t* data, size_t size, uint32_t timeoutMs)
{
    size_t readBytes = 0U;

    if ((0 <= m_fd) && (nullptr != data) && (0U < size))
    {
        struct pollfd pfd;
        const int     timeout = (static_cast<uint32_t>(INT32_MAX) < timeoutMs) ? INT32_MAX : static_cast<int>(timeoutMs);

        pfd.fd                = m_fd;
        pfd.events            = POLLIN;
        pfd.revents           = 0;

        if (0 < poll(&pfd, 1U, timeout))
        {
            const ssize_t result = ::read(m_fd, data, size);

            if (0 < result)
            {
                readBytes = static_cast<size_t>(result);
            }
        }
    }

    return readBytes;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool SerialPort::configure() const
{
    bool           isSuccessful = false;
    struct termios tty;
    const int      flags = fcntl(m_fd, F_GETFL);

    if (0 > flags)
    {
        LOG_ERROR("Failed to get the file status flags.");
    }
    /* The write shall block, the read waits with poll(). */
    else if (0 > fcntl(m_fd, F_SETFL, flags & ~O_NONBLOCK))
    {
        LOG_ERROR("Failed to set the file status flags.");
    }
    else if (0 != tcgetattr(m_fd, &tty))
    {
        LOG_ERROR("Failed to get the terminal attributes.");
    }
    else
    {
        /* Raw mode: no input/output processing, no echo, no signals. */
        tty.c_iflag     &= ~static_cast<tcflag_t>(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON | IXOFF | IXANY);
        tty.c_oflag     &= ~static_cast<tcflag_t>(OPOST);
        tty.c_lflag     &= ~static_cast<tcflag_t>(ECHO | ECHONL | ICANON | ISIG | IEXTEN);

        /* 8N1, no hardware flow control, receiver on, no modem control. */
        tty.c_cflag     &= ~static_cast<tcflag_t>(CSIZE | PARENB | CSTOPB | CRTSCTS);
        tty.c_cflag     |= static_cast<tcflag_t>(CS8 | CREAD | CLOCAL);

        /* A read returns immediately, the waiting is done with poll(). */
        tty.c_cc[VMIN]   = 0U;
        tty.c_cc[VTIME]  = 0U;

        if ((0 != cfsetispeed(&tty, B1500000)) || (0 != cfsetospeed(&tty, B1500000)))
        {
            LOG_ERROR("Failed to set the baudrate.");
        }
        else if (0 != tcsetattr(m_fd, TCSANOW, &tty))
        {
            LOG_ERROR("Failed to set the terminal attributes.");
        }
        else
        {
            /* Discard everything, which was received before. */
            (void)tcflush(m_fd, TCIOFLUSH);
            isSuccessful = true;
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
