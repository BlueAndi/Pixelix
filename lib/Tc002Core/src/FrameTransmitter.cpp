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
 * @file   FrameTransmitter.cpp
 * @brief  Frame transmitter of the Ulanzi TC002 LED matrix
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "FrameTransmitter.h"
#include "FrameEncoder.h"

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

FrameTransmitter::FrameTransmitter(IGpioOut& latch, ISpiOut& spi, IDelay& delay) :
    m_latch(latch),
    m_spi(spi),
    m_delay(delay),
    m_lastStart(0U),
    m_hasLast(false)
{
}

bool FrameTransmitter::transmit(const uint8_t* frame)
{
    bool result = false;

    if (nullptr != frame)
    {
        if (true == m_hasLast)
        {
            const uint32_t elapsed = m_delay.nowMs() - m_lastStart;

            if (MIN_FRAME_INTERVAL_MS > elapsed)
            {
                m_delay.delayMs(MIN_FRAME_INTERVAL_MS - elapsed);
            }
        }

        m_lastStart = m_delay.nowMs();
        m_hasLast   = true;

        m_latch.write(false);
        m_delay.delayMs(1U);
        result = m_spi.write(frame, Tc002Frame::FRAME_SIZE);
        m_delay.delayMs(1U);
        m_latch.write(true);
    }

    return result;
}

void FrameTransmitter::stop()
{
    m_latch.write(true);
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
