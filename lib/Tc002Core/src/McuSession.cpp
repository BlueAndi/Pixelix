/* MIT License
 *
 * Copyright (c) 2019 - 2027 Andreas Merkle <web@blue-andi.de>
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
 * @file   McuSession.cpp
 * @brief  Pixel MCU session
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "McuSession.h"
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

McuSession::McuSession(ISerialPort& port, IDelay& delay) :
    m_port(port),
    m_delay(delay),
    m_version()
{
}

bool McuSession::begin()
{
    bool    isSuccessful = false;
    uint8_t attempt      = 0U;

    m_version            = "";

    for (attempt = 0U; (attempt < RETRIES) && (false == isSuccessful); ++attempt)
    {
        uint8_t      request[McuProtocol::FRAME_OVERHEAD];
        const size_t requestSize = McuProtocol::buildVersionQuery(request, sizeof(request));

        if ((0U < requestSize) && (true == m_port.write(request, requestSize)))
        {
            McuFrameParser parser;

            if (true == waitForReply(parser, McuProtocol::CMD_VERSION))
            {
                m_version    = String(reinterpret_cast<const char*>(parser.getPayload()), parser.getPayloadLen());
                isSuccessful = true;
            }
        }
    }

    return isSuccessful;
}

bool McuSession::queryBattery(uint8_t& stateOfCharge, uint16_t& rawVoltage)
{
    bool           isSuccessful = false;
    uint8_t        request[McuProtocol::FRAME_OVERHEAD];
    const size_t   requestSize = McuProtocol::buildBatteryQuery(request, sizeof(request));
    McuFrameParser parser;

    if (0U == requestSize)
    {
        /* Can't happen, the request buffer fits a frame without payload. */
    }
    else if (false == m_port.write(request, requestSize))
    {
        /* Serial port error, nothing to wait for. */
    }
    else if (false == waitForReply(parser, McuProtocol::CMD_BATTERY))
    {
        /* No reply. */
    }
    else
    {
        isSuccessful = decodeBattery(parser, stateOfCharge, rawVoltage);
    }

    return isSuccessful;
}

bool McuSession::queryUsbState(uint8_t& usbState)
{
    bool           isSuccessful = false;
    uint8_t        request[McuProtocol::FRAME_OVERHEAD];
    const size_t   requestSize = McuProtocol::buildUsbStateQuery(request, sizeof(request));
    McuFrameParser parser;

    if (0U == requestSize)
    {
        /* Can't happen, the request buffer fits a frame without payload. */
    }
    else if (false == m_port.write(request, requestSize))
    {
        /* Serial port error, nothing to wait for. */
    }
    else if (false == waitForReply(parser, McuProtocol::CMD_USB_STATE))
    {
        /* No reply. */
    }
    else
    {
        isSuccessful = decodeUsbState(parser, usbState);
    }

    return isSuccessful;
}

bool McuSession::sendUsbStateQuery()
{
    uint8_t      request[McuProtocol::FRAME_OVERHEAD];
    const size_t requestSize = McuProtocol::buildUsbStateQuery(request, sizeof(request));

    return (0U < requestSize) && (true == m_port.write(request, requestSize));
}

bool McuSession::sendBatteryQuery()
{
    uint8_t      request[McuProtocol::FRAME_OVERHEAD];
    const size_t requestSize = McuProtocol::buildBatteryQuery(request, sizeof(request));

    return (0U < requestSize) && (true == m_port.write(request, requestSize));
}

bool McuSession::receiveFrame(McuFrameParser& parser, uint32_t timeoutMs)
{
    bool           isReceived = false;
    const uint32_t start      = m_delay.nowMs();
    uint32_t       elapsed    = 0U;

    while ((false == isReceived) && (timeoutMs > elapsed))
    {
        uint8_t      byte = 0U;
        const size_t cnt  = m_port.read(&byte, sizeof(byte), timeoutMs - elapsed);

        if ((0U < cnt) && (true == parser.push(byte)))
        {
            isReceived = true;
        }

        elapsed = m_delay.nowMs() - start;
    }

    return isReceived;
}

bool McuSession::decodeUsbState(const McuFrameParser& parser, uint8_t& usbState)
{
    bool isValid = false;

    if ((McuProtocol::CMD_USB_STATE == parser.getCmd()) &&
        (McuProtocol::USB_STATE_REPLY_LEN == parser.getPayloadLen()))
    {
        usbState = parser.getPayload()[0U];
        isValid  = true;
    }

    return isValid;
}

bool McuSession::decodeBattery(const McuFrameParser& parser, uint8_t& stateOfCharge, uint16_t& rawVoltage)
{
    bool isValid = false;

    if ((McuProtocol::CMD_BATTERY == parser.getCmd()) &&
        (McuProtocol::BATTERY_REPLY_LEN == parser.getPayloadLen()))
    {
        const uint8_t* payload = parser.getPayload();

        /* A state of charge above 100 % is limited, not rejected, so the shown value doesn't get stale. */
        stateOfCharge          = (SOC_MAX < payload[0U]) ? SOC_MAX : payload[0U];
        rawVoltage             = static_cast<uint16_t>((static_cast<uint16_t>(payload[1U]) << 8U) | static_cast<uint16_t>(payload[2U]));
        isValid                = true;
    }

    return isValid;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool McuSession::waitForReply(McuFrameParser& parser, uint8_t cmd)
{
    bool           isReceived = false;
    const uint32_t start      = m_delay.nowMs();
    uint32_t       elapsed    = 0U;

    while ((false == isReceived) && (REPLY_TIMEOUT_MS > elapsed))
    {
        uint8_t      byte = 0U;
        const size_t cnt  = m_port.read(&byte, sizeof(byte), REPLY_TIMEOUT_MS - elapsed);

        if ((0U < cnt) && (true == parser.push(byte)) && (cmd == parser.getCmd()))
        {
            isReceived = true;
        }

        elapsed = m_delay.nowMs() - start;
    }

    return isReceived;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
