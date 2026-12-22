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
 * @file   Audiod.cpp
 * @brief  Audio helper of the Ulanzi TC002, which plays the tones of Pixelix
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "Audiod.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>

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

/** Frequency of the self test in Hz. */
static const uint32_t SELF_TEST_FREQUENCY = 440U;

/** Duration of the self test in ms. */
static const uint32_t SELF_TEST_MS        = 500U;

/** Receive buffer size: one byte more than a command, so a larger packet is detected. */
static const size_t RECEIVE_SIZE          = AudiodProtocol::COMMAND_SIZE + 1U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

Audiod::Audiod(const volatile sig_atomic_t& isStopRequested) :
    m_isStopRequested(isStopRequested),
    m_ao(),
    m_amp(),
    m_wave(AudiodProtocol::SAMPLE_RATE),
    m_isClosed(false)
{
}

Audiod::~Audiod()
{
    closeOutput();
}

int Audiod::run(int fd)
{
    int exitCode = EXIT_AUDIO_FAILED;

    if (false == openOutput())
    {
        /* Guard path: reported by openOutput(). */
    }
    else if (false == playFrame())
    {
        /* Guard path: the output does not take frames. The helper exits before
         * it reports ready, so Pixelix counts it as a failed start.
         */
        fprintf(stderr, "audiod: The audio output does not accept frames.\n");
    }
    else
    {
        uint8_t       ready[AudiodProtocol::READY_SIZE];
        const size_t  readySize = AudiodProtocol::encodeReady(ready, sizeof(ready));
        const ssize_t sent      = send(fd, ready, readySize, MSG_NOSIGNAL);
        uint32_t      failures  = 0U;

        if (static_cast<ssize_t>(readySize) != sent)
        {
            fprintf(stderr, "audiod: Failed to report ready: %s\n", strerror(errno));
        }
        else
        {
            exitCode = EXIT_OK;

            /* A failing output returns at once, so the loop would spin. */
            while ((0 == m_isStopRequested) && (false == m_isClosed) && (MAX_SEND_FAILURES > failures))
            {
                drain(fd);

                if (true == playFrame())
                {
                    failures = 0U;
                }
                else
                {
                    ++failures;
                }
            }

            if (MAX_SEND_FAILURES <= failures)
            {
                fprintf(stderr, "audiod: The audio output failed %u times in a row.\n", static_cast<unsigned int>(failures));
                exitCode = EXIT_AUDIO_FAILED;
            }
        }
    }

    closeOutput();

    return exitCode;
}

int Audiod::selfTest()
{
    int exitCode = EXIT_AUDIO_FAILED;

    if (false == openOutput())
    {
        /* Guard path: reported by openOutput(). */
    }
    else
    {
        const uint32_t toneFrames = (AudiodProtocol::SAMPLE_RATE * SELF_TEST_MS) / (1000U * MiAo::FRAME_POINTS);
        uint32_t       idx        = 0U;

        m_wave.setTone(SELF_TEST_FREQUENCY, AudiodProtocol::MAX_DUTY_CYCLE);

        for (idx = 0U; (idx < toneFrames) && (0 == m_isStopRequested); ++idx)
        {
            (void)playFrame();
        }

        exitCode = EXIT_OK;
    }

    closeOutput();

    return exitCode;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool Audiod::openOutput()
{
    bool isSuccessful = false;

    if (false == m_ao.open())
    {
        /* Guard path: reported by MiAo. */
    }
    else if (false == m_amp.open())
    {
        m_ao.close();
    }
    else
    {
        m_amp.set(true);
        isSuccessful = true;
    }

    return isSuccessful;
}

void Audiod::closeOutput()
{
    m_amp.close();
    m_ao.close();
}

void Audiod::drain(int fd)
{
    uint8_t        buffers[MAX_PACKETS][RECEIVE_SIZE];
    const uint8_t* packets[MAX_PACKETS];
    size_t         lengths[MAX_PACKETS];
    bool           isPending = true;

    while ((true == isPending) && (false == m_isClosed))
    {
        size_t count = 0U;

        while ((true == isPending) && (MAX_PACKETS > count))
        {
            /* MSG_TRUNC returns the real length, so a larger packet is not mistaken for a command. */
            const ssize_t received = recv(fd, buffers[count], RECEIVE_SIZE, MSG_DONTWAIT | MSG_TRUNC);

            if (0 < received)
            {
                packets[count] = buffers[count];
                lengths[count] = static_cast<size_t>(received);
                ++count;
            }
            else if ((0 > received) && ((EAGAIN == errno) || (EWOULDBLOCK == errno) || (EINTR == errno)))
            {
                isPending = false;
            }
            else
            {
                /* End of file or a broken socket: Pixelix is gone. */
                m_isClosed = true;
                isPending  = false;
            }
        }

        if (0U < count)
        {
            AudiodProtocol::Command cmd = { 0U, 0U };

            if (true == AudiodProtocol::decodeLatest(packets, lengths, count, cmd))
            {
                m_wave.setTone(cmd.frequency, cmd.dutyCycle);
            }
        }
    }
}

bool Audiod::playFrame()
{
    int16_t samples[MiAo::FRAME_POINTS];

    m_wave.fill(samples, MiAo::FRAME_POINTS);

    return m_ao.sendFrame(samples, MiAo::FRAME_POINTS);
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
