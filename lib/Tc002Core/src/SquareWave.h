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
 * @file   SquareWave.h
 * @brief  Square wave generator of the Ulanzi TC002 audio helper
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef SQUARE_WAVE_H
#define SQUARE_WAVE_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <stddef.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Generates a 16 bit mono square wave. Its amplitude follows the duty cycle,
 * see AudiodProtocol::amplitude().
 */
class SquareWave
{
public:

    /**
     * Constructs a silent generator.
     *
     * @param[in] sampleRate    Sample rate in Hz
     */
    explicit SquareWave(uint32_t sampleRate);

    /**
     * Destroys the generator.
     */
    ~SquareWave();

    /**
     * Set the tone. A changed frequency starts at phase 0, which is the
     * high half period, so the tone starts without a click.
     *
     * @param[in] frequency Frequency in Hz, 0 means silence
     * @param[in] dutyCycle Duty cycle in digits, 0 means silence
     */
    void setTone(uint32_t frequency, uint16_t dutyCycle);

    /**
     * Is the generator silent? It is, if the frequency or the duty cycle is 0,
     * or the frequency is above half the sample rate.
     *
     * @return If silent, it returns true otherwise false.
     */
    bool isSilent() const;

    /**
     * Fill a buffer with the next samples. A silent generator fills zeros.
     *
     * @param[out]  samples Sample buffer
     * @param[in]   count   Number of samples
     */
    void fill(int16_t* samples, size_t count);

private:

    uint32_t m_sampleRate; /**< Sample rate in Hz. */
    uint32_t m_frequency;  /**< Frequency in Hz. */
    int16_t  m_amplitude;  /**< Amplitude of the current tone. */
    uint32_t m_phase;      /**< Phase in units of 1 / sample rate of a period, [0; sample rate). */

    SquareWave(const SquareWave& wave);
    SquareWave& operator=(const SquareWave& wave);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* SQUARE_WAVE_H */

/** @} */
