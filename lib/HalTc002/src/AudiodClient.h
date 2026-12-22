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
 * @file   AudiodClient.h
 * @brief  Client of the Ulanzi TC002 audio helper
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * The audio helper pixelix-audiod is embedded into the program, because it
 * must be linked dynamically against the glibc of the device. The client
 * writes it to /tmp/pixelix, starts it with one end of a SOCK_SEQPACKET
 * socket pair, and sends it one command per tone change. A missing or
 * failing helper never disturbs Pixelix: the tones are dropped then.
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef AUDIOD_CLIENT_H
#define AUDIOD_CLIENT_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <sys/types.h>
#include <AudiodStartPolicy.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Starts the audio helper and sends it the tone commands.
 *
 * Not thread safe: the caller serializes the calls. On the TC002 the melody
 * service does that with its mutex, but the calls come from the main loop and
 * from the web or MQTT context.
 */
class AudiodClient
{
public:

    /**
     * Constructs the client without a helper.
     */
    AudiodClient();

    /**
     * Destroys the client. Closing the socket ends the helper, which is reaped.
     */
    ~AudiodClient();

    /**
     * Write the helper to the device and start it. Called once at boot, so
     * the helper is ready before the first tone.
     */
    void begin();

    /**
     * Send a tone command. Starts the helper again, if it is gone and the
     * start policy allows it. A command, which can not be sent at once, is dropped.
     *
     * @param[in] frequency Frequency in Hz, 0 means silence
     * @param[in] dutyCycle Duty cycle in digits, 0 means silence
     */
    void send(uint32_t frequency, uint16_t dutyCycle);

private:

    AudiodStartPolicy m_policy;     /**< Decides when the helper may be started. */
    int               m_fd;         /**< Socket to the helper, -1 if none. */
    pid_t             m_pid;        /**< Process id of the helper, -1 if none. */
    bool              m_isUnpacked; /**< Was the helper written to the device? */
    bool              m_isGivenUp;  /**< Was giving up already reported? */

    AudiodClient(const AudiodClient& client);
    AudiodClient& operator=(const AudiodClient& client);

    /**
     * Write the embedded helper to the device. The file is written under a
     * temporary name and renamed, so a running helper is never overwritten.
     *
     * @return If successful, it returns true otherwise false.
     */
    bool unpack();

    /**
     * Start the helper with a new socket pair.
     *
     * @param[in] nowMs Current time in ms
     */
    void start(uint32_t nowMs);

    /**
     * Read the ready packet and detect a helper, which is gone.
     *
     * @param[in] nowMs Current time in ms
     */
    void service(uint32_t nowMs);

    /**
     * Close the socket, reap the helper and tell the start policy.
     *
     * @param[in] nowMs Current time in ms
     */
    void handleExit(uint32_t nowMs);

    /**
     * Get the monotonic time.
     *
     * @return Time in ms, wraps around
     */
    static uint32_t nowMs();
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* AUDIOD_CLIENT_H */

/** @} */
