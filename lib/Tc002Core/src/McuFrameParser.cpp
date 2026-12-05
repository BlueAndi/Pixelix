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
 * @file   McuFrameParser.cpp
 * @brief  Byte-wise frame parser of the pixel MCU protocol
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "McuFrameParser.h"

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

McuFrameParser::McuFrameParser() :
    m_state(STATE_HEADER_1),
    m_cmd(0U),
    m_payload(),
    m_payloadLen(0U),
    m_received(0U),
    m_sum(0U),
    m_sumHi(0U)
{
}

bool McuFrameParser::push(uint8_t byte)
{
    bool complete = false;

    switch (m_state)
    {
    case STATE_HEADER_1:
        if (0xFFU == byte)
        {
            m_state = STATE_HEADER_2;
        }
        break;

    case STATE_HEADER_2:
        if (0x55U == byte)
        {
            m_sum   = static_cast<uint16_t>(0xFFU + 0x55U);
            m_state = STATE_CMD;
        }
        else if (0xFFU != byte)
        {
            m_state = STATE_HEADER_1;
        }
        else
        {
            /* Another 0xFF could be the start of the header. */
        }
        break;

    case STATE_CMD:
        m_cmd   = byte;
        m_sum   = static_cast<uint16_t>(m_sum + byte);
        m_state = STATE_LEN;
        break;

    case STATE_LEN:
        if (McuProtocol::MAX_PAYLOAD < byte)
        {
            m_state = STATE_HEADER_1;
        }
        else
        {
            m_payloadLen = byte;
            m_received   = 0U;
            m_sum        = static_cast<uint16_t>(m_sum + byte);
            m_state      = (0U == byte) ? STATE_SUM_HI : STATE_PAYLOAD;
        }
        break;

    case STATE_PAYLOAD:
        m_payload[m_received] = byte;
        ++m_received;
        m_sum = static_cast<uint16_t>(m_sum + byte);

        if (m_payloadLen <= m_received)
        {
            m_state = STATE_SUM_HI;
        }
        break;

    case STATE_SUM_HI:
        m_sumHi = byte;
        m_state = STATE_SUM_LO;
        break;

    case STATE_SUM_LO:
        complete = (m_sum == static_cast<uint16_t>((static_cast<uint16_t>(m_sumHi) << 8U) | byte));
        m_state  = STATE_HEADER_1;
        break;

    default:
        m_state = STATE_HEADER_1;
        break;
    }

    return complete;
}

void McuFrameParser::reset()
{
    m_state = STATE_HEADER_1;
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
