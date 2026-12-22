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
 * @file   BuzzerDrv.h
 * @brief  Buzzer driver for the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * The Ulanzi TC002 has no buzzer, but a speaker. Its tones are played by the
 * audio helper pixelix-audiod, see AudiodClient.
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef BUZZER_DRV_H
#define BUZZER_DRV_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <IBuzzerDrv.h>

#include "AudiodClient.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Buzzer driver for the Ulanzi TC002, which plays the tones through the speaker.
 *
 * Not thread safe: the melody service serializes the calls with its mutex,
 * but they come from the main loop and from the web or MQTT context.
 */
class BuzzerDrv : public IBuzzerDrv
{
public:

    /**
     * Constructs the buzzer driver.
     */
    BuzzerDrv();

    /**
     * Destroys the buzzer driver.
     */
    virtual ~BuzzerDrv();

    /**
     * Initialize the buzzer driver: start the audio helper, so it is ready
     * before the first tone.
     *
     * @param[in] buzzerOut Pin of the buzzer. Unused, the TC002 has none.
     */
    void init(const DOutPin& buzzerOut) final;

    /**
     * Stop the tone.
     */
    void stop() final;

    /**
     * Play a tone with the given frequency and the last duty cycle.
     *
     * @param[in] freq  Frequency in Hz
     */
    void play(uint32_t freq) final;

    /**
     * Play a tone with the given frequency and duty cycle.
     *
     * @param[in] freq  Frequency in Hz
     * @param[in] dc    Duty cycle in digits [0; 1023], the full volume is
     *                  reached at AudiodProtocol::MAX_DUTY_CYCLE.
     */
    void play(uint32_t freq, uint16_t dc) final;

    /**
     * Change the duty cycle of the current tone.
     *
     * @param[in] dc    Duty cycle in digits [0; 1023]
     */
    void changeDutyCycle(uint16_t dc) final;

private:

    AudiodClient m_client;    /**< Client of the audio helper. */
    uint32_t     m_frequency; /**< Frequency of the current tone in Hz, 0 means silence. */
    uint16_t     m_dutyCycle; /**< Last duty cycle in digits. */

    BuzzerDrv(const BuzzerDrv& drv);
    BuzzerDrv& operator=(const BuzzerDrv& drv);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* BUZZER_DRV_H */

/** @} */
