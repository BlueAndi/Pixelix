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
 * @file   UdpSocket.cpp
 * @brief  Linux UDP socket
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "UdpSocket.h"

#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <time.h>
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

static uint64_t getMonotonicMs();
static bool     waitReadable(int fd, uint32_t timeoutMs);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/******************************************************************************
 * Public Methods
 *****************************************************************************/

UdpSocket::UdpSocket() :
    IUdpPort(),
    m_fd(-1),
    m_lastErrno(0)
{
}

UdpSocket::~UdpSocket()
{
    close();
}

bool UdpSocket::open(uint16_t localPort, const char* iface, bool isBroadcast)
{
    bool isSuccessful = false;

    close();

    m_fd = ::socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);

    if (0 > m_fd)
    {
        LOG_ERROR("Failed to create UDP socket: %s", strerror(errno));
    }
    else if (false == configure(iface, isBroadcast))
    {
        close();
    }
    else
    {
        struct sockaddr_in addr;

        (void)memset(&addr, 0, sizeof(addr));
        addr.sin_family      = AF_INET;
        addr.sin_port        = htons(localPort);
        addr.sin_addr.s_addr = htonl(INADDR_ANY);

        if (0 != ::bind(m_fd, reinterpret_cast<const struct sockaddr*>(&addr), sizeof(addr)))
        {
            LOG_ERROR("Failed to bind UDP socket to port %u: %s", static_cast<unsigned int>(localPort), strerror(errno));
            close();
        }
        else
        {
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

void UdpSocket::close()
{
    if (0 <= m_fd)
    {
        (void)::close(m_fd);
        m_fd = -1;
    }
}

bool UdpSocket::send(const uint8_t* data, size_t size, uint32_t dstIp, uint16_t dstPort)
{
    bool isSuccessful = false;

    if ((0 <= m_fd) && (nullptr != data))
    {
        struct sockaddr_in addr;
        ssize_t            result = -1;

        (void)memset(&addr, 0, sizeof(addr));
        addr.sin_family      = AF_INET;
        addr.sin_port        = htons(dstPort);
        addr.sin_addr.s_addr = htonl(dstIp);

        do
        {
            result = ::sendto(m_fd, data, size, 0, reinterpret_cast<const struct sockaddr*>(&addr), sizeof(addr));
        }
        while ((0 > result) && (EINTR == errno));

        if (0 > result)
        {
            LOG_WARNING("Failed to send UDP datagram: %s", strerror(errno));
        }
        else
        {
            isSuccessful = (size == static_cast<size_t>(result));
        }
    }

    return isSuccessful;
}

size_t UdpSocket::receive(uint8_t* data, size_t size, uint32_t& srcIp, uint16_t& srcPort, uint32_t timeoutMs)
{
    size_t receivedBytes = 0U;

    if ((0 <= m_fd) && (nullptr != data) && (0U < size))
    {
        const uint64_t deadline = getMonotonicMs() + timeoutMs;
        bool           isDone   = false;

        while (false == isDone)
        {
            const uint64_t now       = getMonotonicMs();
            const uint32_t remaining = (deadline > now) ? static_cast<uint32_t>(deadline - now) : 0U;

            if (false == waitReadable(m_fd, remaining))
            {
                isDone = true;
            }
            else
            {
                struct sockaddr_in addr;
                struct iovec       iov;
                struct msghdr      msg;
                ssize_t            result = -1;

                (void)memset(&addr, 0, sizeof(addr));
                (void)memset(&msg, 0, sizeof(msg));
                iov.iov_base    = data;
                iov.iov_len     = size;
                msg.msg_name    = &addr;
                msg.msg_namelen = sizeof(addr);
                msg.msg_iov     = &iov;
                msg.msg_iovlen  = 1U;

                result          = ::recvmsg(m_fd, &msg, MSG_DONTWAIT);

                if (0 > result)
                {
                    if ((EINTR == errno) || (EAGAIN == errno) || (EWOULDBLOCK == errno))
                    {
                        /* Spurious wake-up, wait the remaining time. */
                        isDone = (deadline <= getMonotonicMs());
                    }
                    else
                    {
                        /* Logged only, if the error changes, to avoid a log flood. */
                        if (errno != m_lastErrno)
                        {
                            LOG_WARNING("Failed to receive UDP datagram: %s", strerror(errno));
                            m_lastErrno = errno;
                        }

                        isDone = true;
                    }
                }
                else if (0 != (msg.msg_flags & MSG_TRUNC))
                {
                    LOG_WARNING("Dropped UDP datagram, which is larger than %u bytes.", static_cast<unsigned int>(size));
                    isDone = (deadline <= getMonotonicMs());
                }
                else if ((0 < result) && (AF_INET == addr.sin_family))
                {
                    srcIp         = ntohl(addr.sin_addr.s_addr);
                    srcPort       = ntohs(addr.sin_port);
                    receivedBytes = static_cast<size_t>(result);
                    m_lastErrno   = 0;
                    isDone        = true;
                }
                else
                {
                    /* Empty datagram or unexpected address family, ignore it. */
                    isDone = (deadline <= getMonotonicMs());
                }
            }
        }
    }

    return receivedBytes;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool UdpSocket::configure(const char* iface, bool isBroadcast) const
{
    bool      isSuccessful = false;
    const int enable       = 1;

    if (0 != setsockopt(m_fd, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(enable)))
    {
        LOG_ERROR("Failed to set SO_REUSEADDR: %s", strerror(errno));
    }
    else if ((true == isBroadcast) && (0 != setsockopt(m_fd, SOL_SOCKET, SO_BROADCAST, &enable, sizeof(enable))))
    {
        LOG_ERROR("Failed to set SO_BROADCAST: %s", strerror(errno));
    }
    else if ((nullptr != iface) && (0 != setsockopt(m_fd, SOL_SOCKET, SO_BINDTODEVICE, iface, static_cast<socklen_t>(strlen(iface) + 1U))))
    {
        LOG_ERROR("Failed to bind UDP socket to %s: %s", iface, strerror(errno));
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

/**
 * Get the monotonic time.
 *
 * @return Monotonic time in milliseconds.
 */
static uint64_t getMonotonicMs()
{
    struct timespec now;

    (void)clock_gettime(CLOCK_MONOTONIC, &now);

    return (static_cast<uint64_t>(now.tv_sec) * 1000U) + (static_cast<uint64_t>(now.tv_nsec) / 1000000U);
}

/**
 * Wait until the file descriptor is readable or the timeout elapsed.
 * A signal interruption continues the wait with the remaining time.
 *
 * @param[in] fd        File descriptor
 * @param[in] timeoutMs Maximum wait time in milliseconds
 *
 * @return If the file descriptor is readable, it returns true otherwise false.
 */
static bool waitReadable(int fd, uint32_t timeoutMs)
{
    bool           isReadable = false;
    bool           isDone     = false;
    const uint64_t deadline   = getMonotonicMs() + timeoutMs;

    while (false == isDone)
    {
        struct pollfd  pfd;
        const uint64_t now       = getMonotonicMs();
        const uint64_t remaining = (deadline > now) ? (deadline - now) : 0U;
        const int      timeout   = (static_cast<uint64_t>(INT32_MAX) < remaining) ? INT32_MAX : static_cast<int>(remaining);
        int            result    = 0;

        pfd.fd                   = fd;
        pfd.events               = POLLIN;
        pfd.revents              = 0;

        result                   = poll(&pfd, 1U, timeout);

        if ((0 > result) && (EINTR == errno))
        {
            /* Interrupted by a signal, wait the remaining time. */
            ;
        }
        else
        {
            isReadable = (0 < result) && (0 != (pfd.revents & POLLIN));
            isDone     = true;
        }
    }

    return isReadable;
}
