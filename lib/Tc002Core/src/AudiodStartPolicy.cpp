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
 * @file   AudiodStartPolicy.cpp
 * @brief  Start policy of the Ulanzi TC002 audio helper
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "AudiodStartPolicy.h"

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

AudiodStartPolicy::AudiodStartPolicy() :
    m_failedStarts(0U),
    m_isReady(false),
    m_hasFailed(false),
    m_failedAtMs(0U)
{
}

AudiodStartPolicy::~AudiodStartPolicy()
{
}

bool AudiodStartPolicy::mayStart(uint32_t nowMs) const
{
    bool isAllowed = false;

    if (true == isGivenUp())
    {
        /* Guard path: given up until Pixelix restarts. */
    }
    else if (false == m_hasFailed)
    {
        isAllowed = true;
    }
    else
    {
        /* Unsigned arithmetic survives the wrap around of the millisecond counter. */
        isAllowed = (RETRY_DELAY_MS <= (nowMs - m_failedAtMs));
    }

    return isAllowed;
}

void AudiodStartPolicy::onStarted(uint32_t nowMs)
{
    (void)nowMs;

    m_isReady   = false;
    m_hasFailed = false;
}

void AudiodStartPolicy::onReady()
{
    m_isReady      = true;
    m_failedStarts = 0U;
}

void AudiodStartPolicy::onExit(uint32_t nowMs)
{
    if (false == m_isReady)
    {
        m_hasFailed  = true;
        m_failedAtMs = nowMs;

        if (MAX_FAILED_STARTS > m_failedStarts)
        {
            ++m_failedStarts;
        }
    }

    m_isReady = false;
}

bool AudiodStartPolicy::isGivenUp() const
{
    return (MAX_FAILED_STARTS <= m_failedStarts);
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
