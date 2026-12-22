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
 * @file   Audiod.h
 * @brief  Audio helper of the Ulanzi TC002, which plays the tones of Pixelix
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef AUDIOD_H
#define AUDIOD_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <signal.h>
#include <stdint.h>
#include <AudiodProtocol.h>
#include <SquareWave.h>

#include "AmpGpio.h"
#include "MiAo.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Plays the tone commands of Pixelix through the speaker.
 */
class Audiod
{
public:

    /** Exit code: normal end. */
    static constexpr int EXIT_OK           = 0;

    /** Exit code: the audio output could not be initialized. */
    static constexpr int EXIT_AUDIO_FAILED = 2;

    /**
     * Constructs the helper.
     *
     * @param[in] isStopRequested   Flag, which a signal handler sets to stop the helper
     */
    explicit Audiod(const volatile sig_atomic_t& isStopRequested);

    /**
     * Destroys the helper.
     */
    ~Audiod();

    /**
     * Initialize the audio output, report ready on the socket as soon as the
     * output accepted the first frame, and play its
     * commands until the socket is closed or a stop is requested. Frames are
     * sent continuously, silence while no tone is active, so the output
     * never runs empty.
     *
     * @param[in] fd    Socket (SOCK_SEQPACKET) to Pixelix
     *
     * @return EXIT_OK or EXIT_AUDIO_FAILED
     */
    int run(int fd);

    /**
     * Play a 440 Hz tone at full volume for 500 ms.
     *
     * @return EXIT_OK or EXIT_AUDIO_FAILED
     */
    int selfTest();

private:

    /** Maximum number of packets, which are read in one go. */
    static constexpr size_t MAX_PACKETS            = 16U;

    /** Number of failed frames in a row, after which the helper exits instead of spinning. */
    static constexpr uint32_t    MAX_SEND_FAILURES = 10U;

    const volatile sig_atomic_t& m_isStopRequested; /**< Stop flag of the signal handler. */
    MiAo                         m_ao;              /**< Audio output. */
    AmpGpio                      m_amp;             /**< Amplifier enable. */
    SquareWave                   m_wave;            /**< Tone generator. */
    bool                         m_isClosed;        /**< Did Pixelix close the socket? */

    Audiod(const Audiod& audiod);
    Audiod& operator=(const Audiod& audiod);

    /**
     * Open the audio output and switch the amplifier on. Both stay on until
     * closeOutput(), because every restart of them swallows the beginning of
     * the next tone.
     *
     * @return If successful, it returns true otherwise false.
     */
    bool openOutput();

    /**
     * Close the amplifier and the audio output.
     */
    void closeOutput();

    /**
     * Read every pending packet without blocking and apply the latest valid command.
     * Detects the closed socket.
     *
     * @param[in] fd    Socket
     */
    void drain(int fd);

    /**
     * Play one frame of the current tone, which is silence if no tone is active.
     * Blocks until the audio output accepted it.
     *
     * @return If the audio output accepted the frame, it returns true otherwise false.
     */
    bool playFrame();
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* AUDIOD_H */

/** @} */
