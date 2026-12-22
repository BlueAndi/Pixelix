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
 * @file   SineWave.cpp
 * @brief  Sine wave generator of the Ulanzi TC002 audio helper
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "SineWave.h"
#include "AudiodProtocol.h"

#include <math.h>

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

/** Full scale of a sine table entry. */
static const int32_t TABLE_FULL_SCALE = 32767;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

SineWave::SineWave(uint32_t sampleRate) :
    m_sampleRate(sampleRate),
    m_fadeSamples((sampleRate * FADE_TIME_MS) / 1000U),
    m_step(0U),
    m_amplitude(0),
    m_nextStep(0U),
    m_nextAmplitude(0),
    m_isChangePending(false),
    m_envelope(0U),
    m_phase(0U),
    m_table()
{
    const double PI  = 3.14159265358979323846;
    size_t       idx = 0U;

    /* A very low sample rate would have no fade at all, but the envelope divides by it. */
    if (0U == m_fadeSamples)
    {
        m_fadeSamples = 1U;
    }

    for (idx = 0U; idx < TABLE_SIZE; ++idx)
    {
        const double angle = (2.0 * PI * static_cast<double>(idx)) / static_cast<double>(TABLE_SIZE);

        m_table[idx]       = static_cast<int16_t>(lround(static_cast<double>(TABLE_FULL_SCALE) * sin(angle)));
    }
}

SineWave::~SineWave()
{
}

void SineWave::setTone(uint32_t frequency, uint16_t dutyCycle)
{
    uint32_t step      = toStep(frequency);
    int16_t  amplitude = AudiodProtocol::amplitude(dutyCycle);

    if ((0U == step) || (0 == amplitude))
    {
        step      = 0U;
        amplitude = 0;
    }

    /* Only the same audible tone keeps sounding. A silence always ends the
     * sounding tone, even if the same tone is set again before the next fill.
     */
    if ((0U == step) || (step != m_step) || (amplitude != m_amplitude))
    {
        m_isChangePending = true;
    }

    m_nextStep      = step;
    m_nextAmplitude = amplitude;
}

bool SineWave::isSilent() const
{
    return ((0U == m_envelope) && (0U == m_nextStep));
}

void SineWave::fill(int16_t* samples, size_t count)
{
    if (nullptr == samples)
    {
        /* Guard path: no destination to fill. */
    }
    else
    {
        size_t idx = 0U;

        for (idx = 0U; idx < count; ++idx)
        {
            samples[idx] = nextSample();
        }
    }
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

uint32_t SineWave::toStep(uint32_t frequency) const
{
    uint32_t step = 0U;

    if ((0U == frequency) || ((m_sampleRate / 2U) < frequency))
    {
        /* Silence: no frequency, or one which can not be represented. */
    }
    else
    {
        /* The frequency is at most half the sample rate, so the step is below 2^31. */
        step = static_cast<uint32_t>((static_cast<uint64_t>(frequency) << 32U) / static_cast<uint64_t>(m_sampleRate));
    }

    return step;
}

int16_t SineWave::nextSample()
{
    int16_t sample = 0;

    if (true == m_isChangePending)
    {
        if (0U < m_envelope)
        {
            --m_envelope;
        }
        else
        {
            /* The sounding tone faded out completely, the set tone starts at phase 0. */
            m_step            = m_nextStep;
            m_amplitude       = m_nextAmplitude;
            m_phase           = 0U;
            m_isChangePending = false;
        }
    }
    else if ((0U != m_step) && (m_fadeSamples > m_envelope))
    {
        ++m_envelope;
    }
    else
    {
        /* Steady tone or silence. */
        ;
    }

    if (0U != m_step)
    {
        const size_t tableIdx  = static_cast<size_t>(m_phase >> (32U - TABLE_BITS));
        int32_t      value     = (static_cast<int32_t>(m_table[tableIdx]) * static_cast<int32_t>(m_amplitude)) / TABLE_FULL_SCALE;

        value                  = (value * static_cast<int32_t>(m_envelope)) / static_cast<int32_t>(m_fadeSamples);
        sample                 = static_cast<int16_t>(value);

        /* The phase wraps around at the end of a period, which is intended. */
        m_phase               += m_step;
    }

    return sample;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
