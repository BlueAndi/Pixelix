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
 * @file   SineWave.h
 * @brief  Sine wave generator of the Ulanzi TC002 audio helper
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef SINE_WAVE_H
#define SINE_WAVE_H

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
 * Generates a 16 bit mono sine wave. Its amplitude follows the duty cycle,
 * see AudiodProtocol::amplitude().
 *
 * Every tone fades in, and it fades out before it stops or changes, so the
 * joins between the notes do not click. A tone, which is set again while it
 * plays, keeps sounding. A silence in between, even if it is replaced before
 * the next fill, lets the same tone start again, as repeated notes need it.
 */
class SineWave
{
public:

    /** Duration of a fade in or out in ms. */
    static constexpr uint32_t FADE_TIME_MS = 4U;

    /**
     * Constructs a silent generator.
     *
     * @param[in] sampleRate    Sample rate in Hz
     */
    explicit SineWave(uint32_t sampleRate);

    /**
     * Destroys the generator.
     */
    ~SineWave();

    /**
     * Set the tone. A different tone or a silence starts after the playing
     * tone faded out. A new tone starts at phase 0 and fades in.
     *
     * @param[in] frequency Frequency in Hz, 0 means silence
     * @param[in] dutyCycle Duty cycle in digits, 0 means silence
     */
    void setTone(uint32_t frequency, uint16_t dutyCycle);

    /**
     * Is the generator silent? It is, if no tone sounds, not even fading out,
     * and the set tone is silence: its frequency or its duty cycle is 0, or its
     * frequency is above half the sample rate.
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

    /** Number of bits of the sine table index. */
    static constexpr uint32_t TABLE_BITS = 10U;

    /** Number of entries of the sine table, which cover one period. */
    static constexpr size_t TABLE_SIZE   = static_cast<size_t>(1U) << TABLE_BITS;

    uint32_t                m_sampleRate;        /**< Sample rate in Hz. */
    uint32_t                m_fadeSamples;       /**< Number of samples of a fade in or out, at least 1. */
    uint32_t                m_step;              /**< Phase increment per sample of the sounding tone, 0 means silence. */
    int16_t                 m_amplitude;         /**< Amplitude of the sounding tone. */
    uint32_t                m_nextStep;          /**< Phase increment per sample of the set tone, 0 means silence. */
    int16_t                 m_nextAmplitude;     /**< Amplitude of the set tone. */
    bool                    m_isChangePending;   /**< Shall the sounding tone fade out and the set tone start? */
    uint32_t                m_envelope;          /**< Envelope of the sounding tone [0; m_fadeSamples]. */
    uint32_t                m_phase;             /**< Phase of the sounding tone, the 32 bit range is one period. */
    int16_t                 m_table[TABLE_SIZE]; /**< One period of a full scale sine. */

    SineWave(const SineWave& wave);
    SineWave& operator=(const SineWave& wave);

    /**
     * Get the phase increment per sample of a frequency.
     *
     * @param[in] frequency Frequency in Hz
     *
     * @return Phase increment, 0 if the frequency is 0 or above half the sample rate.
     */
    uint32_t toStep(uint32_t frequency) const;

    /**
     * Advance the envelope and the phase by one sample.
     *
     * @return Sample
     */
    int16_t nextSample();
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* SINE_WAVE_H */

/** @} */
