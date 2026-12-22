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

#include <string.h>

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
    m_sumHi(0U),
    m_frame(),
    m_frameLen(0U),
    m_pending(),
    m_pendingLen(0U)
{
}

bool McuFrameParser::push(uint8_t byte)
{
    bool   complete  = false;
    size_t parsedCnt = 0U;

    /* The pending bytes never exceed one frame, see MAX_PENDING. */
    if (MAX_PENDING > m_pendingLen)
    {
        m_pending[m_pendingLen] = byte;
        ++m_pendingLen;
    }

    /* Parse until a frame completes. Bytes left behind are parsed by the next push. */
    while ((false == complete) && (m_pendingLen > parsedCnt))
    {
        const StepResult result = step(m_pending[parsedCnt]);

        ++parsedCnt;

        if (STEP_RESULT_COMPLETE == result)
        {
            complete = true;
        }
        else if (STEP_RESULT_DROPPED == result)
        {
            replayDroppedFrame(parsedCnt);
            parsedCnt = 0U;
        }
        else
        {
            /* Byte consumed, continue. */
        }
    }

    m_pendingLen -= parsedCnt;
    (void)memmove(m_pending, &m_pending[parsedCnt], m_pendingLen);

    return complete;
}

void McuFrameParser::reset()
{
    m_state      = STATE_HEADER_1;
    m_frameLen   = 0U;
    m_pendingLen = 0U;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

McuFrameParser::StepResult McuFrameParser::step(uint8_t byte)
{
    StepResult result = STEP_RESULT_CONTINUE;

    /* Every byte after the first header byte belongs to the current frame. */
    if ((STATE_HEADER_1 != m_state) && (MAX_FRAME_SIZE > m_frameLen))
    {
        m_frame[m_frameLen] = byte;
        ++m_frameLen;
    }

    switch (m_state)
    {
    case STATE_HEADER_1:
        if (0xFFU == byte)
        {
            m_frame[0U] = byte;
            m_frameLen  = 1U;
            m_state     = STATE_HEADER_2;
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
            m_frameLen = 0U;
            m_state    = STATE_HEADER_1;
        }
        else
        {
            /* Another 0xFF could be the start of the header. */
            m_frameLen = 1U;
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
            result  = STEP_RESULT_DROPPED;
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
        if (m_sum == static_cast<uint16_t>((static_cast<uint16_t>(m_sumHi) << 8U) | byte))
        {
            m_frameLen = 0U;
            result     = STEP_RESULT_COMPLETE;
        }
        else
        {
            result = STEP_RESULT_DROPPED;
        }
        m_state = STATE_HEADER_1;
        break;

    default:
        m_frameLen = 0U;
        m_state    = STATE_HEADER_1;
        break;
    }

    return result;
}

void McuFrameParser::replayDroppedFrame(size_t parsedCnt)
{
    const size_t unparsedCnt = m_pendingLen - parsedCnt;
    size_t       replayCnt   = 0U;

    if (HEADER_SIZE < m_frameLen)
    {
        replayCnt = m_frameLen - HEADER_SIZE;
    }

    /* Can't happen, because a dropped frame and the unparsed bytes never
     * exceed the pending buffer. If it would, the oldest bytes are lost.
     */
    if (MAX_PENDING < (replayCnt + unparsedCnt))
    {
        replayCnt = MAX_PENDING - unparsedCnt;
    }

    /* The bytes after the header of the dropped frame are parsed first, then the unparsed ones. */
    (void)memmove(&m_pending[replayCnt], &m_pending[parsedCnt], unparsedCnt);
    (void)memcpy(m_pending, &m_frame[m_frameLen - replayCnt], replayCnt);

    m_pendingLen = replayCnt + unparsedCnt;
    m_frameLen   = 0U;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
