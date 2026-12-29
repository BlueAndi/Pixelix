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
 * @file   McuProtocol.cpp
 * @brief  Frame builder of the pixel MCU protocol
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "McuProtocol.h"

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

size_t McuProtocol::buildFrame(uint8_t cmd, const uint8_t* payload, size_t payloadLen, uint8_t* buffer, size_t size)
{
    size_t frameSize = 0U;

    if ((nullptr != buffer) && (MAX_PAYLOAD >= payloadLen) && ((nullptr != payload) || (0U == payloadLen)) &&
        ((payloadLen + FRAME_OVERHEAD) <= size))
    {
        uint16_t sum = 0U;
        size_t   idx = 0U;

        buffer[0U]   = 0xFFU;
        buffer[1U]   = 0x55U;
        buffer[2U]   = cmd;
        buffer[3U]   = static_cast<uint8_t>(payloadLen);

        for (idx = 0U; idx < payloadLen; ++idx)
        {
            buffer[4U + idx] = payload[idx];
        }

        frameSize = 4U + payloadLen;

        for (idx = 0U; idx < frameSize; ++idx)
        {
            sum = static_cast<uint16_t>(sum + buffer[idx]);
        }

        buffer[frameSize]       = static_cast<uint8_t>(sum >> 8U);
        buffer[frameSize + 1U]  = static_cast<uint8_t>(sum & 0xFFU);
        frameSize              += 2U;
    }

    return frameSize;
}

size_t McuProtocol::buildVersionQuery(uint8_t* buffer, size_t size)
{
    return buildFrame(CMD_VERSION, nullptr, 0U, buffer, size);
}

size_t McuProtocol::buildBatteryQuery(uint8_t* buffer, size_t size)
{
    return buildFrame(CMD_BATTERY, nullptr, 0U, buffer, size);
}

size_t McuProtocol::buildUsbStateQuery(uint8_t* buffer, size_t size)
{
    return buildFrame(CMD_USB_STATE, nullptr, 0U, buffer, size);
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
