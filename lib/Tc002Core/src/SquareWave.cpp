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
 * @file   SquareWave.cpp
 * @brief  Square wave generator of the Ulanzi TC002 audio helper
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "SquareWave.h"
#include "AudiodProtocol.h"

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

/******************************************************************************
 * Public Methods
 *****************************************************************************/

SquareWave::SquareWave(uint32_t sampleRate) :
    m_sampleRate(sampleRate),
    m_frequency(0U),
    m_amplitude(0),
    m_phase(0U)
{
}

SquareWave::~SquareWave()
{
}

void SquareWave::setTone(uint32_t frequency, uint16_t dutyCycle)
{
    if (frequency != m_frequency)
    {
        m_phase = 0U;
    }

    m_frequency = frequency;
    m_amplitude = AudiodProtocol::amplitude(dutyCycle);
}

bool SquareWave::isSilent() const
{
    const bool isAboveNyquist = ((m_sampleRate / 2U) < m_frequency);

    return ((0U == m_frequency) || (0 == m_amplitude) || (true == isAboveNyquist));
}

void SquareWave::fill(int16_t* samples, size_t count)
{
    if (nullptr == samples)
    {
        /* Guard path: no destination to fill. */
    }
    else if (true == isSilent())
    {
        size_t idx = 0U;

        for (idx = 0U; idx < count; ++idx)
        {
            samples[idx] = 0;
        }

        /* The next tone starts at a zero crossing, which avoids a click. */
        m_phase = 0U;
    }
    else
    {
        const int16_t high = m_amplitude;
        const int16_t low  = static_cast<int16_t>(-m_amplitude);
        size_t        idx  = 0U;

        for (idx = 0U; idx < count; ++idx)
        {
            /* The phase is below the sample rate, so twice of it fits into 32 bit for every sample rate up to 2 GHz. */
            samples[idx]  = ((2U * m_phase) < m_sampleRate) ? high : low;

            m_phase      += m_frequency;

            if (m_phase >= m_sampleRate)
            {
                m_phase -= m_sampleRate;
            }
        }
    }
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
