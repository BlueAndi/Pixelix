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
 * @file   AudiodClient.cpp
 * @brief  Client of the Ulanzi TC002 audio helper
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "AudiodClient.h"
#include "AudiodImage.h"

#include <AudiodProtocol.h>
#include <Logging.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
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

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Runtime directory of Pixelix. */
static const char RUNTIME_DIR[]    = "/tmp/pixelix";

/** Path of the audio helper. */
static const char HELPER_PATH[]    = "/tmp/pixelix/pixelix-audiod";

/** Temporary path, while the helper is written. */
static const char HELPER_TMP[]     = "/tmp/pixelix/pixelix-audiod.tmp";

/** File descriptor number of the socket in the helper. */
static const int HELPER_FD         = 3;

/** Command line argument of the socket file descriptor. */
static const char HELPER_FD_TEXT[] = "3";

/** Exit code of the child, if executing the helper failed. */
static const int EXEC_FAILED       = 127;

/** Upper bound (exclusive) of the file descriptors, which the child closes, if the system does not tell. */
static const int MAX_CLOSE_FD      = 1024;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

AudiodClient::AudiodClient() :
    m_policy(),
    m_fd(-1),
    m_pid(-1),
    m_isUnpacked(false),
    m_isGivenUp(false)
{
}

AudiodClient::~AudiodClient()
{
    if (0 <= m_fd)
    {
        /* The helper sees the end of file, plays the queued samples and exits. */
        (void)close(m_fd);
        m_fd = -1;
    }

    if (0 < m_pid)
    {
        int status = 0;

        (void)waitpid(m_pid, &status, 0);
        m_pid = -1;
    }
}

void AudiodClient::begin()
{
    m_isUnpacked = unpack();

    if (true == m_isUnpacked)
    {
        start(nowMs());
    }
}

void AudiodClient::send(uint32_t frequency, uint16_t dutyCycle)
{
    const uint32_t now       = nowMs();
    const bool     isAudible = (0U < frequency) && (0U < dutyCycle);

    service(now);

    if ((0 > m_pid) && (true == isAudible) && (true == m_isUnpacked) && (true == m_policy.mayStart(now)))
    {
        start(now);
    }

    if (0 <= m_fd)
    {
        uint8_t                       packet[AudiodProtocol::COMMAND_SIZE];
        const AudiodProtocol::Command cmd  = { frequency, dutyCycle };
        const size_t                  size = AudiodProtocol::encodeCommand(cmd, packet, sizeof(packet));
        const ssize_t                 sent = ::send(m_fd, packet, size, MSG_DONTWAIT | MSG_NOSIGNAL);

        if (static_cast<ssize_t>(size) == sent)
        {
            /* Sent. */
        }
        else if ((0 > sent) && ((EAGAIN == errno) || (EWOULDBLOCK == errno)))
        {
            /* The helper is busy: a lost note is better than a blocked main loop. */
        }
        else
        {
            handleExit(now);
        }
    }
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool AudiodClient::unpack()
{
    bool isSuccessful = false;
    int  fd           = -1;

    if ((0 != mkdir(RUNTIME_DIR, 0755)) && (EEXIST != errno))
    {
        LOG_ERROR("Failed to create %s: %s", RUNTIME_DIR, strerror(errno));
    }
    else
    {
        fd = open(HELPER_TMP, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0700);

        if (0 > fd)
        {
            LOG_ERROR("Failed to create %s: %s", HELPER_TMP, strerror(errno));
        }
        else
        {
            size_t written = 0U;
            bool   isError = false;

            while ((AUDIOD_IMAGE_SIZE > written) && (false == isError))
            {
                const ssize_t ret = write(fd, &AUDIOD_IMAGE[written], AUDIOD_IMAGE_SIZE - written);

                if (0 < ret)
                {
                    written += static_cast<size_t>(ret);
                }
                else if ((0 > ret) && (EINTR == errno))
                {
                    /* Interrupted, try again. */
                }
                else
                {
                    isError = true;
                }
            }

            /* The rename replaces a helper, which may still run, without touching its file. */
            if ((true == isError) || (0 != fchmod(fd, 0700)) || (0 != close(fd)) || (0 != rename(HELPER_TMP, HELPER_PATH)))
            {
                LOG_ERROR("Failed to write %s: %s", HELPER_PATH, strerror(errno));
                (void)unlink(HELPER_TMP);
            }
            else
            {
                isSuccessful = true;
            }
        }
    }

    return isSuccessful;
}

void AudiodClient::start(uint32_t nowMs)
{
    int sockets[2] = { -1, -1 };

    if (0 != socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sockets))
    {
        LOG_ERROR("Failed to create the audio helper socket: %s", strerror(errno));
    }
    else
    {
        /* Determined before fork(), because sysconf() and getpid() are used
         * to prepare the child, which may only call async-signal-safe functions.
         */
        const long  openMax   = sysconf(_SC_OPEN_MAX);
        const int   maxFd     = ((0L < openMax) && (MAX_CLOSE_FD > openMax)) ? static_cast<int>(openMax) : MAX_CLOSE_FD;
        const pid_t parentPid = getpid();
        const pid_t pid       = fork();

        if (0 > pid)
        {
            LOG_ERROR("Failed to start the audio helper: %s", strerror(errno));
            (void)close(sockets[0]);
            (void)close(sockets[1]);
        }
        else if (0 == pid)
        {
            /* Child: only async-signal-safe calls until execv(). */
            const char* const argv[] = { HELPER_PATH, "--fd", HELPER_FD_TEXT, nullptr };
            sigset_t          allSignals;
            int               fd = 0;

            /* The helper shall not outlive Pixelix. Linux sends the signal
             * when the forking thread terminates: the helper is started by the
             * main loop (board init and the melody service), which lives as
             * long as Pixelix. If Pixelix died before prctl(), the signal is
             * never sent, therefore the parent is checked afterwards.
             */
            (void)prctl(PR_SET_PDEATHSIG, SIGTERM);

            if (parentPid != getppid())
            {
                _exit(EXEC_FAILED);
            }

            /* dup2() clears the close-on-exec flag of the copy, but it does
             * nothing if the socket has already the target number.
             */
            if (HELPER_FD == sockets[1])
            {
                (void)fcntl(HELPER_FD, F_SETFD, 0);
            }
            else
            {
                (void)dup2(sockets[1], HELPER_FD);
            }

            /* Close every other inherited file descriptor. Sockets of the web
             * server or the MQTT client are not close-on-exec; a copy in the
             * long-lived helper would keep their connections open after
             * Pixelix closed them.
             */
            for (fd = HELPER_FD + 1; fd < maxFd; ++fd)
            {
                (void)close(fd);
            }

            /* A signal mask of the forking thread would be inherited across execv(). */
            (void)sigemptyset(&allSignals);
            (void)sigprocmask(SIG_SETMASK, &allSignals, nullptr);

            /* execv() does not modify the arguments, the cast is required by its POSIX signature. */
            (void)execv(HELPER_PATH, const_cast<char* const*>(argv));
            _exit(EXEC_FAILED);
        }
        else
        {
            (void)close(sockets[1]);
            (void)fcntl(sockets[0], F_SETFL, O_NONBLOCK);

            m_fd  = sockets[0];
            m_pid = pid;
            m_policy.onStarted(nowMs);

            LOG_INFO("Audio helper started (pid %d).", static_cast<int>(pid));
        }
    }
}

void AudiodClient::service(uint32_t nowMs)
{
    if (0 <= m_fd)
    {
        uint8_t packet[AudiodProtocol::READY_SIZE + 1U];
        bool    isPending = true;

        while ((true == isPending) && (0 <= m_fd))
        {
            const ssize_t received = recv(m_fd, packet, sizeof(packet), MSG_DONTWAIT);

            if (0 < received)
            {
                if (true == AudiodProtocol::isReady(packet, static_cast<size_t>(received)))
                {
                    m_policy.onReady();
                    LOG_INFO("Audio helper ready.");
                }
            }
            else if ((0 > received) && ((EAGAIN == errno) || (EWOULDBLOCK == errno) || (EINTR == errno)))
            {
                isPending = false;
            }
            else
            {
                /* End of file or a broken socket: the helper is gone. */
                handleExit(nowMs);
            }
        }
    }
}

void AudiodClient::handleExit(uint32_t nowMs)
{
    int status = 0;

    if (0 <= m_fd)
    {
        (void)close(m_fd);
        m_fd = -1;
    }

    if (0 < m_pid)
    {
        /* The socket is gone, so the helper is useless. It may still run, if
         * only its socket broke.
         */
        if (0 == waitpid(m_pid, &status, WNOHANG))
        {
            (void)kill(m_pid, SIGKILL);
            (void)waitpid(m_pid, &status, 0);
        }

        LOG_WARNING("Audio helper exited (status 0x%X).", static_cast<unsigned int>(status));
        m_pid = -1;
    }

    m_policy.onExit(nowMs);

    if ((true == m_policy.isGivenUp()) && (false == m_isGivenUp))
    {
        LOG_ERROR("Audio helper failed to start %u times, the speaker stays silent.", static_cast<unsigned int>(AudiodStartPolicy::MAX_FAILED_STARTS));
        m_isGivenUp = true;
    }
}

uint32_t AudiodClient::nowMs()
{
    struct timespec now;

    (void)clock_gettime(CLOCK_MONOTONIC, &now);

    /* The truncation to 32 bit wraps around, which the start policy handles. */
    return static_cast<uint32_t>((static_cast<uint64_t>(now.tv_sec) * 1000U) + (static_cast<uint64_t>(now.tv_nsec) / 1000000U));
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
