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
 * @brief  Test the TC002 pixel MCU protocol and session.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <string.h>
#include <McuProtocol.h>
#include <McuFrameParser.h>
#include <McuSession.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/**
 * Fake serial port and clock. Received bytes are scripted. If no byte is
 * left, a read waits for the whole timeout by advancing the fake clock.
 */
class FakePort : public ISerialPort, public IDelay
{
public:

    uint8_t  rx[64];    /**< Scripted bytes to receive. */
    size_t   rxSize;    /**< Number of scripted bytes. */
    size_t   rxPos;     /**< Next byte to receive. */
    size_t   writeCnt;  /**< Number of write calls. */
    uint8_t  lastTx[8]; /**< Last written data. */
    size_t   lastTxLen; /**< Length of the last written data. */
    uint32_t now;       /**< Fake time in ms. */

    FakePort() :
        ISerialPort(),
        IDelay(),
        rx(),
        rxSize(0U),
        rxPos(0U),
        writeCnt(0U),
        lastTx(),
        lastTxLen(0U),
        now(0U)
    {
    }

    void script(const uint8_t* data, size_t size)
    {
        memcpy(&rx[rxSize], data, size);
        rxSize += size;
    }

    bool write(const uint8_t* data, size_t size) final
    {
        ++writeCnt;
        lastTxLen = (sizeof(lastTx) < size) ? sizeof(lastTx) : size;
        memcpy(lastTx, data, lastTxLen);
        return true;
    }

    size_t read(uint8_t* data, size_t size, uint32_t timeoutMs) final
    {
        size_t cnt = 0U;

        if ((rxPos < rxSize) && (0U < size))
        {
            data[0U] = rx[rxPos];
            ++rxPos;
            cnt = 1U;
        }
        else
        {
            now += timeoutMs;
        }

        return cnt;
    }

    void delayMs(uint32_t ms) final
    {
        now += ms;
    }

    uint32_t nowMs() final
    {
        return now;
    }
};

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static size_t pushAll(McuFrameParser& parser, const uint8_t* data, size_t size);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Query version request, FF 55 11 00 01 65. */
static const uint8_t VERSION_QUERY[]         = { 0xFFU, 0x55U, 0x11U, 0x00U, 0x01U, 0x65U };

/**
 * Version reply "V1.0.17".
 * Constructed from the documented framing, unverified on device.
 */
static const uint8_t VERSION_REPLY[]         = { 0xFFU, 0x55U, 0x11U, 0x07U, 0x56U, 0x31U, 0x2EU, 0x30U, 0x2EU, 0x31U, 0x37U, 0x02U, 0xE7U };

/** Same as the version reply, but with a wrong checksum. */
static const uint8_t VERSION_REPLY_BAD_SUM[] = { 0xFFU, 0x55U, 0x11U, 0x07U, 0x56U, 0x31U, 0x2EU, 0x30U, 0x2EU, 0x31U, 0x37U, 0x02U, 0xE8U };

/** Unsolicited frame with cmd 01 and payload 00. */
static const uint8_t UNSOLICITED[]           = { 0xFFU, 0x55U, 0x01U, 0x01U, 0x00U, 0x01U, 0x56U };

/** ACK frame. */
static const uint8_t ACK[]                   = { 0xFFU, 0x55U, 0xFEU, 0x00U, 0x02U, 0x52U };

/** Query battery request, FF 55 03 00 01 57. */
static const uint8_t BATTERY_QUERY[]         = { 0xFFU, 0x55U, 0x03U, 0x00U, 0x01U, 0x57U };

/**
 * Battery reply: 75 %, raw voltage 0x0C1C.
 * Constructed from the documented framing, unverified on device.
 */
static const uint8_t BATTERY_REPLY[]         = { 0xFFU, 0x55U, 0x03U, 0x03U, 0x4BU, 0x0CU, 0x1CU, 0x01U, 0xCDU };

/** Battery reply with a state of charge of 101 %, raw voltage 0x0C1C. */
static const uint8_t BATTERY_REPLY_SOC_101[] = { 0xFFU, 0x55U, 0x03U, 0x03U, 0x65U, 0x0CU, 0x1CU, 0x01U, 0xE7U };

/** Battery reply with the state of charge only, the raw voltage is missing. */
static const uint8_t BATTERY_REPLY_SHORT[]   = { 0xFFU, 0x55U, 0x03U, 0x01U, 0x4BU, 0x01U, 0xA3U };

/** Query USB state request, FF 55 02 00 01 56. */
static const uint8_t USB_STATE_QUERY[]       = { 0xFFU, 0x55U, 0x02U, 0x00U, 0x01U, 0x56U };

/** USB state reply: 0x01. Constructed from the documented framing. */
static const uint8_t USB_STATE_REPLY[]       = { 0xFFU, 0x55U, 0x02U, 0x01U, 0x01U, 0x01U, 0x58U };

/** USB state reply with 2 bytes instead of 1. */
static const uint8_t USB_STATE_REPLY_LONG[]  = { 0xFFU, 0x55U, 0x02U, 0x02U, 0x01U, 0x00U, 0x01U, 0x59U };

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

/** Version query matches the documented bytes. */
static void testBuildVersionQuery()
{
    uint8_t buffer[8U];

    TEST_ASSERT_EQUAL_UINT32(sizeof(VERSION_QUERY), McuProtocol::buildVersionQuery(buffer, sizeof(buffer)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(VERSION_QUERY, buffer, sizeof(VERSION_QUERY));
}

/** The checksum is the big endian 16 bit sum of all bytes before it. */
static void testBuildFrameChecksum()
{
    const uint8_t payload[]  = { 0x01U };
    const uint8_t expected[] = { 0xFFU, 0x55U, 0x04U, 0x01U, 0x01U, 0x01U, 0x5AU };
    uint8_t       buffer[8U];

    TEST_ASSERT_EQUAL_UINT32(sizeof(expected), McuProtocol::buildFrame(0x04U, payload, sizeof(payload), buffer, sizeof(buffer)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, buffer, sizeof(expected));
}

/** Too small buffer. */
static void testBuildIntoTooSmallBufferFails()
{
    uint8_t buffer[8U];

    TEST_ASSERT_EQUAL_UINT32(0U, McuProtocol::buildVersionQuery(buffer, 5U));
}

/** Too long payload. */
static void testBuildPayloadTooLongFails()
{
    uint8_t payload[McuProtocol::MAX_PAYLOAD + 1U] = { 0U };
    uint8_t buffer[64U];

    TEST_ASSERT_EQUAL_UINT32(0U, McuProtocol::buildFrame(0x04U, payload, sizeof(payload), buffer, sizeof(buffer)));
}

/** Version reply is parsed. */
static void testParseVersionReply()
{
    McuFrameParser parser;
    size_t         idx = 0U;

    for (idx = 0U; idx < (sizeof(VERSION_REPLY) - 1U); ++idx)
    {
        TEST_ASSERT_FALSE(parser.push(VERSION_REPLY[idx]));
    }

    TEST_ASSERT_TRUE(parser.push(VERSION_REPLY[sizeof(VERSION_REPLY) - 1U]));
    TEST_ASSERT_EQUAL_UINT8(McuProtocol::CMD_VERSION, parser.getCmd());
    TEST_ASSERT_EQUAL_UINT8(7U, parser.getPayloadLen());
    TEST_ASSERT_EQUAL_UINT8_ARRAY("V1.0.17", parser.getPayload(), 7U);
}

/** ACK frame without payload. */
static void testParseAck()
{
    McuFrameParser parser;

    TEST_ASSERT_EQUAL_UINT32(1U, pushAll(parser, ACK, sizeof(ACK)));
    TEST_ASSERT_EQUAL_UINT8(0xFEU, parser.getCmd());
    TEST_ASSERT_EQUAL_UINT8(0U, parser.getPayloadLen());
}

/** Garbage in front of a frame is skipped. */
static void testParseResyncsAfterGarbage()
{
    const uint8_t  garbage[] = { 0x00U, 0xFFU, 0x12U };
    McuFrameParser parser;

    TEST_ASSERT_EQUAL_UINT32(0U, pushAll(parser, garbage, sizeof(garbage)));
    TEST_ASSERT_EQUAL_UINT32(1U, pushAll(parser, VERSION_REPLY, sizeof(VERSION_REPLY)));
    TEST_ASSERT_EQUAL_UINT8(7U, parser.getPayloadLen());
    TEST_ASSERT_EQUAL_UINT8_ARRAY("V1.0.17", parser.getPayload(), 7U);
}

/** A bad checksum drops the frame, the next frame is still parsed. */
static void testParseRejectsBadChecksum()
{
    McuFrameParser parser;

    TEST_ASSERT_EQUAL_UINT32(0U, pushAll(parser, VERSION_REPLY_BAD_SUM, sizeof(VERSION_REPLY_BAD_SUM)));
    TEST_ASSERT_EQUAL_UINT32(1U, pushAll(parser, VERSION_REPLY, sizeof(VERSION_REPLY)));
}

/** A too long length drops the frame, the next frame is still parsed. */
static void testParseRejectsTooLongLength()
{
    const uint8_t  tooLong[] = { 0xFFU, 0x55U, 0x11U, 0x21U };
    McuFrameParser parser;

    TEST_ASSERT_EQUAL_UINT32(0U, pushAll(parser, tooLong, sizeof(tooLong)));
    TEST_ASSERT_EQUAL_UINT32(1U, pushAll(parser, VERSION_REPLY, sizeof(VERSION_REPLY)));
}

/** A frame header inside a dropped frame is found again. */
static void testParserFindsFrameInsideDroppedBytes()
{
    /* The first header is followed by FF 55 as cmd and length, the length is too long. */
    const uint8_t  data[] = { 0xFFU, 0x55U, 0xFFU, 0x55U, 0x11U, 0x00U, 0x01U, 0x65U };
    McuFrameParser parser;

    TEST_ASSERT_EQUAL_UINT32(1U, pushAll(parser, data, sizeof(data)));
    TEST_ASSERT_EQUAL_UINT8(McuProtocol::CMD_VERSION, parser.getCmd());
    TEST_ASSERT_EQUAL_UINT8(0U, parser.getPayloadLen());
}

/** A truncated frame swallows the start of the next frame, which is still parsed. */
static void testParserTruncatedThenValid()
{
    const uint8_t  truncated[] = { 0xFFU, 0x55U, 0x11U, 0x07U, 0x56U, 0x31U };
    McuFrameParser parser;

    TEST_ASSERT_EQUAL_UINT32(0U, pushAll(parser, truncated, sizeof(truncated)));
    TEST_ASSERT_EQUAL_UINT32(1U, pushAll(parser, VERSION_REPLY, sizeof(VERSION_REPLY)));
    TEST_ASSERT_EQUAL_UINT8(McuProtocol::CMD_VERSION, parser.getCmd());
    TEST_ASSERT_EQUAL_UINT8(7U, parser.getPayloadLen());
    TEST_ASSERT_EQUAL_UINT8_ARRAY("V1.0.17", parser.getPayload(), 7U);
}

/** A valid frame inside a frame with bad checksum is parsed, the bytes after it too. */
static void testParserFrameInsideBadFrameAndFollowingFrame()
{
    /* Header with length 12: the ACK and the start of the version reply are its payload. */
    const uint8_t  start[] = { 0xFFU, 0x55U, 0x11U, 0x0CU };
    McuFrameParser parser;
    size_t         frames  = 0U;

    frames                += pushAll(parser, start, sizeof(start));
    frames                += pushAll(parser, ACK, sizeof(ACK));
    TEST_ASSERT_EQUAL_UINT32(0U, frames);

    /* The 6 remaining payload bytes and the checksum of the outer frame are taken from the version reply. */
    frames += pushAll(parser, VERSION_REPLY, 8U);
    TEST_ASSERT_EQUAL_UINT32(1U, frames);
    TEST_ASSERT_EQUAL_UINT8(0xFEU, parser.getCmd());

    frames += pushAll(parser, &VERSION_REPLY[8U], sizeof(VERSION_REPLY) - 8U);
    TEST_ASSERT_EQUAL_UINT32(2U, frames);
    TEST_ASSERT_EQUAL_UINT8(McuProtocol::CMD_VERSION, parser.getCmd());
    TEST_ASSERT_EQUAL_UINT8_ARRAY("V1.0.17", parser.getPayload(), 7U);
}

/** Reset drops the partially received frame. */
static void testParserResetDropsPartialFrame()
{
    McuFrameParser parser;

    TEST_ASSERT_EQUAL_UINT32(0U, pushAll(parser, VERSION_REPLY, sizeof(VERSION_REPLY) - 1U));
    parser.reset();
    TEST_ASSERT_FALSE(parser.push(VERSION_REPLY[sizeof(VERSION_REPLY) - 1U]));
    TEST_ASSERT_EQUAL_UINT32(1U, pushAll(parser, VERSION_REPLY, sizeof(VERSION_REPLY)));
}

/** Unsolicited frames are skipped and the version is stored. */
static void testSessionBeginSuccess()
{
    FakePort   port;
    McuSession session(port, port);

    port.script(UNSOLICITED, sizeof(UNSOLICITED));
    port.script(VERSION_REPLY, sizeof(VERSION_REPLY));

    TEST_ASSERT_TRUE(session.begin());
    TEST_ASSERT_EQUAL_STRING("V1.0.17", session.getVersion().c_str());
    TEST_ASSERT_EQUAL_UINT32(1U, port.writeCnt);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(VERSION_QUERY, port.lastTx, sizeof(VERSION_QUERY));
}

/** Without any reply, the query is sent three times. */
static void testSessionTimeoutGivesFalse()
{
    FakePort   port;
    McuSession session(port, port);

    TEST_ASSERT_FALSE(session.begin());
    TEST_ASSERT_EQUAL_UINT32(McuSession::RETRIES, port.writeCnt);
    TEST_ASSERT_EQUAL_UINT32(McuSession::RETRIES * McuSession::REPLY_TIMEOUT_MS, port.now);
    TEST_ASSERT_EQUAL_STRING("", session.getVersion().c_str());
}

/** A reply other than the version does not count as success. */
static void testSessionIgnoresAckOnly()
{
    FakePort   port;
    McuSession session(port, port);

    port.script(ACK, sizeof(ACK));

    TEST_ASSERT_FALSE(session.begin());
}

/** The clock wrap around does not break the timeout. */
static void testSessionClockWrap()
{
    FakePort   port;
    McuSession session(port, port);

    port.now = 0xFFFFFF00U;

    TEST_ASSERT_FALSE(session.begin());
    TEST_ASSERT_EQUAL_UINT32(McuSession::RETRIES, port.writeCnt);
}

/** Battery query matches the documented bytes. */
static void testBuildBatteryQuery()
{
    uint8_t buffer[8U];

    TEST_ASSERT_EQUAL_UINT32(sizeof(BATTERY_QUERY), McuProtocol::buildBatteryQuery(buffer, sizeof(buffer)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(BATTERY_QUERY, buffer, sizeof(BATTERY_QUERY));
}

/** Unsolicited frames are skipped and the state of charge is returned. */
static void testSessionQueryBatterySuccess()
{
    FakePort   port;
    McuSession session(port, port);
    uint8_t    stateOfCharge = 0U;
    uint16_t   rawVoltage    = 0U;

    port.script(UNSOLICITED, sizeof(UNSOLICITED));
    port.script(BATTERY_REPLY, sizeof(BATTERY_REPLY));

    TEST_ASSERT_TRUE(session.queryBattery(stateOfCharge, rawVoltage));
    TEST_ASSERT_EQUAL_UINT8(75U, stateOfCharge);
    TEST_ASSERT_EQUAL_UINT16(0x0C1CU, rawVoltage);
    TEST_ASSERT_EQUAL_UINT32(1U, port.writeCnt);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(BATTERY_QUERY, port.lastTx, sizeof(BATTERY_QUERY));
}

/** Without any reply, the query is sent once and the output is left untouched. */
static void testSessionQueryBatteryTimeout()
{
    FakePort   port;
    McuSession session(port, port);
    uint8_t    stateOfCharge = 42U;
    uint16_t   rawVoltage    = 4242U;

    TEST_ASSERT_FALSE(session.queryBattery(stateOfCharge, rawVoltage));
    TEST_ASSERT_EQUAL_UINT8(42U, stateOfCharge);
    TEST_ASSERT_EQUAL_UINT16(4242U, rawVoltage);
    TEST_ASSERT_EQUAL_UINT32(1U, port.writeCnt);
    TEST_ASSERT_EQUAL_UINT32(McuSession::REPLY_TIMEOUT_MS, port.now);
}

/** A version reply is not taken as battery reply. */
static void testSessionQueryBatteryIgnoresOtherReply()
{
    FakePort   port;
    McuSession session(port, port);
    uint8_t    stateOfCharge = 42U;
    uint16_t   rawVoltage    = 4242U;

    port.script(VERSION_REPLY, sizeof(VERSION_REPLY));

    TEST_ASSERT_FALSE(session.queryBattery(stateOfCharge, rawVoltage));
    TEST_ASSERT_EQUAL_UINT8(42U, stateOfCharge);
    TEST_ASSERT_EQUAL_UINT16(4242U, rawVoltage);
}

/** A state of charge above 100 % is limited to 100 %, not rejected. */
static void testSessionQueryBatteryLimitsSoc()
{
    FakePort   port;
    McuSession session(port, port);
    uint8_t    stateOfCharge = 42U;
    uint16_t   rawVoltage    = 0U;

    port.script(BATTERY_REPLY_SOC_101, sizeof(BATTERY_REPLY_SOC_101));

    TEST_ASSERT_TRUE(session.queryBattery(stateOfCharge, rawVoltage));
    TEST_ASSERT_EQUAL_UINT8(McuSession::SOC_MAX, stateOfCharge);
    TEST_ASSERT_EQUAL_UINT16(0x0C1CU, rawVoltage);
}

/** A reply with an unexpected length is rejected. */
static void testSessionQueryBatteryRejectsShortReply()
{
    FakePort   port;
    McuSession session(port, port);
    uint8_t    stateOfCharge = 42U;
    uint16_t   rawVoltage    = 4242U;

    port.script(BATTERY_REPLY_SHORT, sizeof(BATTERY_REPLY_SHORT));

    TEST_ASSERT_FALSE(session.queryBattery(stateOfCharge, rawVoltage));
    TEST_ASSERT_EQUAL_UINT8(42U, stateOfCharge);
    TEST_ASSERT_EQUAL_UINT16(4242U, rawVoltage);
}

/** USB state query matches the documented bytes. */
static void testBuildUsbStateQuery()
{
    uint8_t buffer[8U];

    TEST_ASSERT_EQUAL_UINT32(sizeof(USB_STATE_QUERY), McuProtocol::buildUsbStateQuery(buffer, sizeof(buffer)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(USB_STATE_QUERY, buffer, sizeof(USB_STATE_QUERY));
}

/** Unsolicited frames are skipped and the USB state is returned. */
static void testSessionQueryUsbStateSuccess()
{
    FakePort   port;
    McuSession session(port, port);
    uint8_t    usbState = 0U;

    port.script(UNSOLICITED, sizeof(UNSOLICITED));
    port.script(USB_STATE_REPLY, sizeof(USB_STATE_REPLY));

    TEST_ASSERT_TRUE(session.queryUsbState(usbState));
    TEST_ASSERT_EQUAL_UINT8(0x01U, usbState);
    TEST_ASSERT_EQUAL_UINT32(1U, port.writeCnt);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(USB_STATE_QUERY, port.lastTx, sizeof(USB_STATE_QUERY));
}

/** Without any reply, the query is sent once and the output is left untouched. */
static void testSessionQueryUsbStateTimeout()
{
    FakePort   port;
    McuSession session(port, port);
    uint8_t    usbState = 42U;

    TEST_ASSERT_FALSE(session.queryUsbState(usbState));
    TEST_ASSERT_EQUAL_UINT8(42U, usbState);
    TEST_ASSERT_EQUAL_UINT32(1U, port.writeCnt);
    TEST_ASSERT_EQUAL_UINT32(McuSession::REPLY_TIMEOUT_MS, port.now);
}

/** A battery reply is not taken as USB state reply. */
static void testSessionQueryUsbStateIgnoresOtherReply()
{
    FakePort   port;
    McuSession session(port, port);
    uint8_t    usbState = 42U;

    port.script(BATTERY_REPLY, sizeof(BATTERY_REPLY));

    TEST_ASSERT_FALSE(session.queryUsbState(usbState));
    TEST_ASSERT_EQUAL_UINT8(42U, usbState);
}

/** A reply with an unexpected length is rejected. */
static void testSessionQueryUsbStateRejectsLongReply()
{
    FakePort   port;
    McuSession session(port, port);
    uint8_t    usbState = 42U;

    port.script(USB_STATE_REPLY_LONG, sizeof(USB_STATE_REPLY_LONG));

    TEST_ASSERT_FALSE(session.queryUsbState(usbState));
    TEST_ASSERT_EQUAL_UINT8(42U, usbState);
}

/** Frames are received in their order, whatever command they have. */
static void testSessionReceiveFrameInOrder()
{
    FakePort       port;
    McuSession     session(port, port);
    McuFrameParser parser;

    port.script(USB_STATE_REPLY, sizeof(USB_STATE_REPLY));
    port.script(BATTERY_REPLY, sizeof(BATTERY_REPLY));

    TEST_ASSERT_TRUE(session.receiveFrame(parser, McuSession::REPLY_TIMEOUT_MS));
    TEST_ASSERT_EQUAL_UINT8(McuProtocol::CMD_USB_STATE, parser.getCmd());
    TEST_ASSERT_TRUE(session.receiveFrame(parser, McuSession::REPLY_TIMEOUT_MS));
    TEST_ASSERT_EQUAL_UINT8(McuProtocol::CMD_BATTERY, parser.getCmd());
    TEST_ASSERT_FALSE(session.receiveFrame(parser, 100U));
    TEST_ASSERT_EQUAL_UINT32(0U, port.writeCnt);
}

/** The decoders accept only their own command with the expected length. */
static void testSessionDecodeFrames()
{
    FakePort       port;
    McuSession     session(port, port);
    McuFrameParser parser;
    uint8_t        usbState      = 42U;
    uint8_t        stateOfCharge = 42U;
    uint16_t       rawVoltage    = 4242U;

    port.script(USB_STATE_REPLY, sizeof(USB_STATE_REPLY));
    port.script(BATTERY_REPLY_SOC_101, sizeof(BATTERY_REPLY_SOC_101));
    port.script(USB_STATE_REPLY_LONG, sizeof(USB_STATE_REPLY_LONG));

    TEST_ASSERT_TRUE(session.receiveFrame(parser, McuSession::REPLY_TIMEOUT_MS));
    TEST_ASSERT_FALSE(McuSession::decodeBattery(parser, stateOfCharge, rawVoltage));
    TEST_ASSERT_TRUE(McuSession::decodeUsbState(parser, usbState));
    TEST_ASSERT_EQUAL_UINT8(0x01U, usbState);

    TEST_ASSERT_TRUE(session.receiveFrame(parser, McuSession::REPLY_TIMEOUT_MS));
    TEST_ASSERT_FALSE(McuSession::decodeUsbState(parser, usbState));
    TEST_ASSERT_TRUE(McuSession::decodeBattery(parser, stateOfCharge, rawVoltage));
    TEST_ASSERT_EQUAL_UINT8(McuSession::SOC_MAX, stateOfCharge);
    TEST_ASSERT_EQUAL_UINT16(0x0C1CU, rawVoltage);

    usbState = 42U;
    TEST_ASSERT_TRUE(session.receiveFrame(parser, McuSession::REPLY_TIMEOUT_MS));
    TEST_ASSERT_FALSE(McuSession::decodeUsbState(parser, usbState));
    TEST_ASSERT_EQUAL_UINT8(42U, usbState);
}

/** The queries are sent without waiting for a reply. */
static void testSessionSendQueries()
{
    FakePort   port;
    McuSession session(port, port);

    TEST_ASSERT_TRUE(session.sendUsbStateQuery());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(USB_STATE_QUERY, port.lastTx, sizeof(USB_STATE_QUERY));
    TEST_ASSERT_TRUE(session.sendBatteryQuery());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(BATTERY_QUERY, port.lastTx, sizeof(BATTERY_QUERY));
    TEST_ASSERT_EQUAL_UINT32(2U, port.writeCnt);
    TEST_ASSERT_EQUAL_UINT32(0U, port.now);
}

/**
 * Main entry point.
 *
 * @param[in] argc  Number of arguments
 * @param[in] argv  Arguments
 *
 * @return Test result
 */
int main(int argc, char** argv)
{
    UNITY_BEGIN();

    RUN_TEST(testBuildVersionQuery);
    RUN_TEST(testBuildFrameChecksum);
    RUN_TEST(testBuildIntoTooSmallBufferFails);
    RUN_TEST(testBuildPayloadTooLongFails);
    RUN_TEST(testParseVersionReply);
    RUN_TEST(testParseAck);
    RUN_TEST(testParseResyncsAfterGarbage);
    RUN_TEST(testParseRejectsBadChecksum);
    RUN_TEST(testParseRejectsTooLongLength);
    RUN_TEST(testParserFindsFrameInsideDroppedBytes);
    RUN_TEST(testParserTruncatedThenValid);
    RUN_TEST(testParserFrameInsideBadFrameAndFollowingFrame);
    RUN_TEST(testParserResetDropsPartialFrame);
    RUN_TEST(testSessionBeginSuccess);
    RUN_TEST(testSessionTimeoutGivesFalse);
    RUN_TEST(testSessionIgnoresAckOnly);
    RUN_TEST(testSessionClockWrap);
    RUN_TEST(testBuildBatteryQuery);
    RUN_TEST(testSessionQueryBatterySuccess);
    RUN_TEST(testSessionQueryBatteryTimeout);
    RUN_TEST(testSessionQueryBatteryIgnoresOtherReply);
    RUN_TEST(testSessionQueryBatteryLimitsSoc);
    RUN_TEST(testSessionQueryBatteryRejectsShortReply);
    RUN_TEST(testBuildUsbStateQuery);
    RUN_TEST(testSessionQueryUsbStateSuccess);
    RUN_TEST(testSessionQueryUsbStateTimeout);
    RUN_TEST(testSessionQueryUsbStateIgnoresOtherReply);
    RUN_TEST(testSessionQueryUsbStateRejectsLongReply);
    RUN_TEST(testSessionReceiveFrameInOrder);
    RUN_TEST(testSessionDecodeFrames);
    RUN_TEST(testSessionSendQueries);

    return UNITY_END();
}

/**
 * Setup a test. This function will be called before every test by unity.
 */
extern void setUp(void)
{
    /* Not used. */
}

/**
 * Clean up test. This function will be called after every test by unity.
 */
extern void tearDown(void)
{
    /* Not used. */
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Push a byte sequence into the parser.
 *
 * @param[in] parser    Parser
 * @param[in] data      Bytes
 * @param[in] size      Number of bytes
 *
 * @return Number of pushes, which returned true.
 */
static size_t pushAll(McuFrameParser& parser, const uint8_t* data, size_t size)
{
    size_t frames = 0U;
    size_t idx    = 0U;

    for (idx = 0U; idx < size; ++idx)
    {
        if (true == parser.push(data[idx]))
        {
            ++frames;
        }
    }

    return frames;
}
