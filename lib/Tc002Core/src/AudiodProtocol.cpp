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
 * @file   AudiodProtocol.cpp
 * @brief  Protocol between Pixelix and the audio helper of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "AudiodProtocol.h"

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

/** Content of the ready packet. */
static const uint8_t READY_PACKET[AudiodProtocol::READY_SIZE] = { 'R', 'D', 'Y', '1' };

/******************************************************************************
 * Public Methods
 *****************************************************************************/

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

size_t AudiodProtocol::encodeCommand(const Command& cmd, uint8_t* buffer, size_t size)
{
    size_t written = 0U;

    if ((nullptr == buffer) || (COMMAND_SIZE > size))
    {
        /* Guard path: no space for the packet. */
    }
    else
    {
        buffer[0U] = static_cast<uint8_t>(cmd.frequency & 0xFFU);
        buffer[1U] = static_cast<uint8_t>((cmd.frequency >> 8U) & 0xFFU);
        buffer[2U] = static_cast<uint8_t>((cmd.frequency >> 16U) & 0xFFU);
        buffer[3U] = static_cast<uint8_t>((cmd.frequency >> 24U) & 0xFFU);
        buffer[4U] = static_cast<uint8_t>(cmd.dutyCycle & 0xFFU);
        buffer[5U] = static_cast<uint8_t>((cmd.dutyCycle >> 8U) & 0xFFU);
        buffer[6U] = 0U;
        buffer[7U] = 0U;
        written    = COMMAND_SIZE;
    }

    return written;
}

bool AudiodProtocol::decodeCommand(const uint8_t* buffer, size_t len, Command& cmd)
{
    bool isValid = false;

    if ((nullptr == buffer) || (COMMAND_SIZE != len))
    {
        /* Guard path: not a command packet. */
    }
    else if ((0U != buffer[6U]) || (0U != buffer[7U]))
    {
        /* Guard path: the reserved field must be zero. */
    }
    else
    {
        cmd.frequency = static_cast<uint32_t>(buffer[0U]) | (static_cast<uint32_t>(buffer[1U]) << 8U) |
                        (static_cast<uint32_t>(buffer[2U]) << 16U) | (static_cast<uint32_t>(buffer[3U]) << 24U);
        cmd.dutyCycle = static_cast<uint16_t>(static_cast<uint16_t>(buffer[4U]) | (static_cast<uint16_t>(buffer[5U]) << 8U));
        isValid       = true;
    }

    return isValid;
}

bool AudiodProtocol::decodeLatest(const uint8_t* const* packets, const size_t* lengths, size_t count, Command& cmd)
{
    bool isAnyValid = false;

    if ((nullptr != packets) && (nullptr != lengths))
    {
        size_t idx = 0U;

        for (idx = 0U; idx < count; ++idx)
        {
            Command candidate = { 0U, 0U };

            if (true == decodeCommand(packets[idx], lengths[idx], candidate))
            {
                cmd        = candidate;
                isAnyValid = true;
            }
        }
    }

    return isAnyValid;
}

size_t AudiodProtocol::encodeReady(uint8_t* buffer, size_t size)
{
    size_t written = 0U;

    if ((nullptr == buffer) || (READY_SIZE > size))
    {
        /* Guard path: no space for the packet. */
    }
    else
    {
        (void)memcpy(buffer, READY_PACKET, READY_SIZE);
        written = READY_SIZE;
    }

    return written;
}

bool AudiodProtocol::isReady(const uint8_t* buffer, size_t len)
{
    bool isReadyPacket = false;

    if ((nullptr != buffer) && (READY_SIZE == len))
    {
        isReadyPacket = (0 == memcmp(buffer, READY_PACKET, READY_SIZE));
    }

    return isReadyPacket;
}

int16_t AudiodProtocol::amplitude(uint16_t dutyCycle)
{
    const uint32_t clipped = (MAX_DUTY_CYCLE < dutyCycle) ? MAX_DUTY_CYCLE : dutyCycle;

    return static_cast<int16_t>((static_cast<uint32_t>(FULL_SCALE_AMPLITUDE) * clipped) / MAX_DUTY_CYCLE);
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/
