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
 * @file   WpaCtrlSocket.cpp
 * @brief  Client of the wpa_supplicant control interface
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "WpaCtrlSocket.h"

#include <atomic>
#include <dirent.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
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
static void     removeStaleClientSockets();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Number of the next client socket, which makes its path unique within the process. */
static std::atomic<uint32_t> gClientSocketNumber{ 0U };

/** Are the client socket files of ended processes removed? */
static std::atomic<bool> gIsCleanedUp{ false };

/******************************************************************************
 * Public Methods
 *****************************************************************************/

WpaCtrlSocket::WpaCtrlSocket() :
    m_reqFd(-1),
    m_evtFd(-1),
    m_reqPath(),
    m_evtPath(),
    m_serverPath(),
    m_isAttached(false)
{
}

WpaCtrlSocket::~WpaCtrlSocket()
{
    close();
}

bool WpaCtrlSocket::open(const char* ctrlDir, const char* iface)
{
    bool isSuccessful = false;

    close();

    if ((nullptr == ctrlDir) || (nullptr == iface))
    {
        LOG_ERROR("Invalid control interface.");
    }
    else
    {
        const int length = snprintf(m_serverPath, sizeof(m_serverPath), "%s/%s", ctrlDir, iface);

        if ((0 > length) || (sizeof(m_serverPath) <= static_cast<size_t>(length)))
        {
            LOG_ERROR("Control interface path is too long.");
        }
        else if ((0 != mkdir(CLIENT_DIR, 0755)) && (EEXIST != errno))
        {
            LOG_ERROR("Failed to create %s: %s", CLIENT_DIR, strerror(errno));
        }
        else
        {
            /* Once per process is enough, a process of this program which
             * ended without close() (quick_exit, kill) left its files behind.
             */
            if (false == gIsCleanedUp.exchange(true))
            {
                removeStaleClientSockets();
            }

            m_reqFd = openSocket(m_serverPath, "req", m_reqPath);

            if (0 <= m_reqFd)
            {
                m_evtFd = openSocket(m_serverPath, "evt", m_evtPath);
            }

            if ((0 <= m_reqFd) && (0 <= m_evtFd))
            {
                isSuccessful = true;
            }
        }
    }

    if (false == isSuccessful)
    {
        close();
    }

    return isSuccessful;
}

void WpaCtrlSocket::close()
{
    if ((true == m_isAttached) && (0 <= m_evtFd))
    {
        static const char DETACH[] = "DETACH";

        /* Best effort, the reply is not awaited. Otherwise wpa_supplicant
         * keeps the client attached, until sending fails.
         */
        (void)sendMessage(m_evtFd, DETACH, sizeof(DETACH) - 1U);
    }

    m_isAttached = false;

    closeSocket(m_reqFd, m_reqPath);
    closeSocket(m_evtFd, m_evtPath);
    m_serverPath[0] = '\0';
}

bool WpaCtrlSocket::request(const String& command, String& reply, uint32_t timeoutMs)
{
    bool isSuccessful = false;

    if (0 <= m_reqFd)
    {
        /* Only the command name is logged, the arguments may contain a passphrase. */
        const int    nameEnd = command.indexOf(' ');
        const String name    = (0 > nameEnd) ? command : command.substring(0U, static_cast<unsigned int>(nameEnd));

        /* A late reply of a previous request would be taken as reply otherwise. */
        discardPending(m_reqFd);

        if (false == sendMessage(m_reqFd, command.c_str(), command.length()))
        {
            LOG_ERROR("Failed to send %s: %s", name.c_str(), strerror(errno));
        }
        else if (false == receiveMessage(m_reqFd, reply, timeoutMs, true))
        {
            LOG_WARNING("No reply for %s.", name.c_str());

            /* Its late reply would be taken as reply of the next request otherwise. */
            (void)reopenRequestSocket();
        }
        else
        {
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

bool WpaCtrlSocket::attach()
{
    bool isSuccessful = false;

    if (0 <= m_evtFd)
    {
        static const char ATTACH[] = "ATTACH";
        String            reply;

        discardPending(m_evtFd);

        if (false == sendMessage(m_evtFd, ATTACH, sizeof(ATTACH) - 1U))
        {
            LOG_ERROR("Failed to send ATTACH: %s", strerror(errno));
        }
        else if (false == receiveMessage(m_evtFd, reply, ATTACH_TIMEOUT_MS, true))
        {
            LOG_ERROR("No reply for ATTACH.");
        }
        else if (false == reply.startsWith("OK"))
        {
            LOG_ERROR("ATTACH failed: %s", reply.c_str());
        }
        else
        {
            m_isAttached = true;
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

bool WpaCtrlSocket::readEvent(String& message, uint32_t timeoutMs)
{
    bool isSuccessful = false;

    if (0 <= m_evtFd)
    {
        isSuccessful = receiveMessage(m_evtFd, message, timeoutMs, false);
    }

    return isSuccessful;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

int WpaCtrlSocket::openSocket(const char* serverPath, const char* suffix, char (&clientPath)[SOCKET_PATH_SIZE])
{
    int                fd     = -1;
    const uint32_t     number = gClientSocketNumber.fetch_add(1U);
    struct sockaddr_un client;
    int                length = 0;

    (void)memset(&client, 0, sizeof(client));
    length        = snprintf(client.sun_path, sizeof(client.sun_path), "%s/wpa_ctrl_%d_%u_%s", CLIENT_DIR, static_cast<int>(getpid()), static_cast<unsigned int>(number), suffix);
    clientPath[0] = '\0';

    if ((0 > length) || (sizeof(client.sun_path) <= static_cast<size_t>(length)))
    {
        LOG_ERROR("Client socket path is too long.");
    }
    else
    {
        fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);

        if (0 > fd)
        {
            LOG_ERROR("Failed to create control socket: %s", strerror(errno));
        }
        else
        {
            struct sockaddr_un server;

            (void)memset(&server, 0, sizeof(server));
            client.sun_family = AF_UNIX;
            server.sun_family = AF_UNIX;
            (void)strncpy(server.sun_path, serverPath, sizeof(server.sun_path));

            /* Remove a stale socket file, e.g. of a crashed process with the same pid. */
            (void)unlink(client.sun_path);

            if (0 != bind(fd, reinterpret_cast<const struct sockaddr*>(&client), sizeof(client)))
            {
                LOG_ERROR("Failed to bind %s: %s", client.sun_path, strerror(errno));
                (void)::close(fd);
                fd = -1;
            }
            else
            {
                (void)strncpy(clientPath, client.sun_path, SOCKET_PATH_SIZE);

                if (0 != connect(fd, reinterpret_cast<const struct sockaddr*>(&server), sizeof(server)))
                {
                    LOG_ERROR("Failed to connect to %s: %s", serverPath, strerror(errno));
                    closeSocket(fd, clientPath);
                }
            }
        }
    }

    return fd;
}

bool WpaCtrlSocket::reopenRequestSocket()
{
    bool isSuccessful = false;

    closeSocket(m_reqFd, m_reqPath);

    if ('\0' != m_serverPath[0])
    {
        m_reqFd = openSocket(m_serverPath, "req", m_reqPath);

        if (0 <= m_reqFd)
        {
            isSuccessful = true;
        }
        else
        {
            LOG_ERROR("Failed to replace the request socket.");
        }
    }

    return isSuccessful;
}

void WpaCtrlSocket::closeSocket(int& fd, char (&clientPath)[SOCKET_PATH_SIZE])
{
    if (0 <= fd)
    {
        (void)::close(fd);
        fd = -1;
    }

    if ('\0' != clientPath[0])
    {
        (void)unlink(clientPath);
        clientPath[0] = '\0';
    }
}

bool WpaCtrlSocket::sendMessage(int fd, const char* message, size_t size)
{
    ssize_t result = -1;

    do
    {
        result = send(fd, message, size, 0);
    }
    while ((0 > result) && (EINTR == errno));

    return (0 <= result) && (size == static_cast<size_t>(result));
}

bool WpaCtrlSocket::receiveMessage(int fd, String& message, uint32_t timeoutMs, bool isUnsolicitedSkipped)
{
    bool           isReceived = false;
    bool           isDone     = false;
    const uint64_t deadline   = getMonotonicMs() + timeoutMs;
    char           buffer[MESSAGE_MAX_SIZE + 1U];

    while (false == isDone)
    {
        const uint64_t now       = getMonotonicMs();
        const uint32_t remaining = (deadline > now) ? static_cast<uint32_t>(deadline - now) : 0U;

        if (false == waitReadable(fd, remaining))
        {
            isDone = true;
        }
        else
        {
            const ssize_t result = recv(fd, buffer, MESSAGE_MAX_SIZE, MSG_DONTWAIT);

            if (0 < result)
            {
                buffer[static_cast<size_t>(result)] = '\0';

                if ((true == isUnsolicitedSkipped) && ('<' == buffer[0]))
                {
                    /* Unsolicited event on the request socket, wait for the reply within the remaining time. */
                    isDone = (deadline <= getMonotonicMs());
                }
                else
                {
                    message    = String(buffer, static_cast<size_t>(result));
                    isReceived = true;
                    isDone     = true;
                }
            }
            else if ((0 > result) && ((EINTR == errno) || (EAGAIN == errno) || (EWOULDBLOCK == errno)))
            {
                /* Try again within the remaining time. */
                isDone = (deadline <= getMonotonicMs());
            }
            else
            {
                isDone = true;
            }
        }
    }

    return isReceived;
}

void WpaCtrlSocket::discardPending(int fd)
{
    char    buffer[64];
    ssize_t result = 0;

    /* A datagram is discarded completely, even if it is larger than the buffer. */
    do
    {
        result = recv(fd, buffer, sizeof(buffer), MSG_DONTWAIT);
    }
    while ((0 < result) || ((0 > result) && (EINTR == errno)));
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

/**
 * Remove the client socket files of processes which do not exist anymore.
 * They are left behind, if a process ended without closing its sockets,
 * e.g. by quick_exit() on a restart or by a kill.
 * The files of the own process are kept.
 */
static void removeStaleClientSockets()
{
    static const char PREFIX[] = "wpa_ctrl_";
    DIR*              dir      = opendir(WpaCtrlSocket::CLIENT_DIR);

    if (nullptr != dir)
    {
        const struct dirent* entry = readdir(dir);

        while (nullptr != entry)
        {
            if (0 == strncmp(entry->d_name, PREFIX, sizeof(PREFIX) - 1U))
            {
                char*      end = nullptr;
                const long pid = strtol(&entry->d_name[sizeof(PREFIX) - 1U], &end, 10);

                /* Only names like wpa_ctrl_<pid>_..., of a process that no longer exists. */
                if ((0L < pid) && ('_' == *end) && (static_cast<long>(getpid()) != pid) &&
                    (0 != kill(static_cast<pid_t>(pid), 0)) && (ESRCH == errno))
                {
                    char      path[sizeof(sockaddr_un::sun_path)];
                    const int length = snprintf(path, sizeof(path), "%s/%s", WpaCtrlSocket::CLIENT_DIR, entry->d_name);

                    if ((0 < length) && (sizeof(path) > static_cast<size_t>(length)))
                    {
                        (void)unlink(path);
                    }
                }
            }

            entry = readdir(dir);
        }

        (void)closedir(dir);
    }
}
