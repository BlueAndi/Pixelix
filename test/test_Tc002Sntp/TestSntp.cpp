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
 * @brief  Test the SNTP client.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <string.h>
#include <vector>
#include <deque>
#include <SntpClient.h>
#include <Tc002Io.h>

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
 * Datagram record.
 */
struct Datagram
{
    std::vector<uint8_t> data; /**< Payload */
    uint32_t             ip;   /**< Destination or source IP address */
    uint16_t             port; /**< Destination or source port */
};

/**
 * Fake UDP port with a queue of incoming and a record of outgoing datagrams.
 */
class FakeUdpPort : public IUdpPort
{
public:

    FakeUdpPort() :
        m_sent(),
        m_incoming(),
        m_maxTimeoutMs(0U)
    {
    }

    bool send(const uint8_t* data, size_t size, uint32_t dstIp, uint16_t dstPort) final
    {
        Datagram datagram;

        datagram.data.assign(data, data + size);
        datagram.ip   = dstIp;
        datagram.port = dstPort;
        m_sent.push_back(datagram);

        return true;
    }

    size_t receive(uint8_t* data, size_t size, uint32_t& srcIp, uint16_t& srcPort, uint32_t timeoutMs) final
    {
        size_t received = 0U;

        if (m_maxTimeoutMs < timeoutMs)
        {
            m_maxTimeoutMs = timeoutMs;
        }

        if (false == m_incoming.empty())
        {
            const Datagram& datagram = m_incoming.front();

            received                 = datagram.data.size();
            if (size < received)
            {
                received = size;
            }
            memcpy(data, datagram.data.data(), received);
            srcIp   = datagram.ip;
            srcPort = datagram.port;
            m_incoming.pop_front();
        }

        return received;
    }

    std::vector<Datagram> m_sent;         /**< Sent datagrams */
    std::deque<Datagram>  m_incoming;     /**< Datagrams to receive */
    uint32_t              m_maxTimeoutMs; /**< Largest receive timeout used */
};

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void     testRequestFormat();
static void     testValidReply();
static void     testRejectOriginMismatch();
static void     testRejectKissOfDeath();
static void     testRejectStratumTooHigh();
static void     testRejectWrongMode();
static void     testRejectOldYear();
static void     testRejectForeignSource();
static void     testRejectedReplyRetriesAfterInterval();
static void     testTimeoutThenRetry();
static void     testResyncInterval();
static void     testFractionToMicros();
static void     testSuccessClearsFailure();
static void     testStopIsSilent();
static void     testTimeWrap();
static void     queueReply(FakeUdpPort& port, uint64_t origin, uint64_t transmit, uint8_t mode, uint8_t stratum, uint32_t srcIp = 0U, uint16_t srcPort = 123U);
static uint64_t ntp(uint64_t unixSec, uint32_t fraction);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** NTP server address. */
static const uint32_t SERVER_IP    = 0xC0A80101UL;

/** Transmit timestamp of the first request. */
static const uint64_t TX_TS        = 0xE8A1B2C300000001ULL;

/** Unix time 2026-01-01T00:00:00Z. */
static const uint64_t UNIX_2026    = 1767225600ULL;

/** Seconds between 1900 and 1970. */
static const uint64_t NTP_OFFSET_S = 2208988800ULL;

/******************************************************************************
 * External functions
 *****************************************************************************/

/**
 * Set up a test. This function will be called before every test by unity.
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

/**
 * Main entry point
 *
 * @param[in] argc  Number of arguments
 * @param[in] argv  Arguments
 *
 * @return Test result
 */
int main(int argc, char** argv)
{
    UNITY_BEGIN();

    RUN_TEST(testRequestFormat);
    RUN_TEST(testValidReply);
    RUN_TEST(testRejectOriginMismatch);
    RUN_TEST(testRejectKissOfDeath);
    RUN_TEST(testRejectStratumTooHigh);
    RUN_TEST(testRejectWrongMode);
    RUN_TEST(testRejectOldYear);
    RUN_TEST(testRejectForeignSource);
    RUN_TEST(testRejectedReplyRetriesAfterInterval);
    RUN_TEST(testTimeoutThenRetry);
    RUN_TEST(testResyncInterval);
    RUN_TEST(testFractionToMicros);
    RUN_TEST(testSuccessClearsFailure);
    RUN_TEST(testStopIsSilent);
    RUN_TEST(testTimeWrap);

    return UNITY_END();
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Build an NTP timestamp.
 *
 * @param[in] unixSec   Unix time in seconds
 * @param[in] fraction  Fraction of a second (1/2^32)
 *
 * @return NTP timestamp
 */
static uint64_t ntp(uint64_t unixSec, uint32_t fraction)
{
    return ((unixSec + NTP_OFFSET_S) << 32U) | fraction;
}

/**
 * Queue a server reply.
 *
 * @param[in] port      Fake port
 * @param[in] origin    Origin timestamp
 * @param[in] transmit  Transmit timestamp
 * @param[in] mode      Mode
 * @param[in] stratum   Stratum
 * @param[in] srcIp     Source IP address, 0 for the server
 * @param[in] srcPort   Source port
 */
static void queueReply(FakeUdpPort& port, uint64_t origin, uint64_t transmit, uint8_t mode, uint8_t stratum, uint32_t srcIp, uint16_t srcPort)
{
    Datagram datagram;

    datagram.data.assign(48U, 0U);
    datagram.data[0U] = static_cast<uint8_t>(0x20U | mode);
    datagram.data[1U] = stratum;

    for (size_t idx = 0U; idx < 8U; ++idx)
    {
        datagram.data[24U + idx] = static_cast<uint8_t>(origin >> (56U - (8U * idx)));
        datagram.data[40U + idx] = static_cast<uint8_t>(transmit >> (56U - (8U * idx)));
    }

    datagram.ip   = (0U == srcIp) ? SERVER_IP : srcIp;
    datagram.port = srcPort;
    port.m_incoming.push_back(datagram);
}

/**
 * The request is a 48 byte NTPv4 client packet with the transmit timestamp.
 */
static void testRequestFormat()
{
    FakeUdpPort port;
    SntpClient  client(port);

    client.start(SERVER_IP, 1000U, TX_TS);

    TEST_ASSERT_EQUAL_size_t(1U, port.m_sent.size());
    TEST_ASSERT_EQUAL_size_t(48U, port.m_sent[0U].data.size());
    TEST_ASSERT_EQUAL_HEX8(0x23U, port.m_sent[0U].data[0U]);
    TEST_ASSERT_EQUAL_HEX32(SERVER_IP, port.m_sent[0U].ip);
    TEST_ASSERT_EQUAL_UINT16(123U, port.m_sent[0U].port);

    for (size_t idx = 1U; idx < 40U; ++idx)
    {
        TEST_ASSERT_EQUAL_HEX8(0U, port.m_sent[0U].data[idx]);
    }

    for (size_t idx = 0U; idx < 8U; ++idx)
    {
        TEST_ASSERT_EQUAL_HEX8(static_cast<uint8_t>(TX_TS >> (56U - (8U * idx))), port.m_sent[0U].data[40U + idx]);
    }
}

/**
 * A valid reply yields the unix time once.
 */
static void testValidReply()
{
    FakeUdpPort port;
    SntpClient  client(port);
    int64_t     unixSec = 0;
    uint32_t    usec    = 99U;

    client.start(SERVER_IP, 1000U, TX_TS);
    queueReply(port, TX_TS, ntp(UNIX_2026, 0U), 4U, 2U);
    client.process(1100U, TX_TS + 1U);

    TEST_ASSERT_TRUE(client.takeTime(unixSec, usec));
    TEST_ASSERT_EQUAL_INT64(1767225600LL, unixSec);
    TEST_ASSERT_EQUAL_UINT32(0U, usec);
    TEST_ASSERT_FALSE(client.hasFailed());
    TEST_ASSERT_FALSE(client.takeTime(unixSec, usec));
    TEST_ASSERT_EQUAL_UINT32(0U, port.m_maxTimeoutMs);
}

/**
 * A reply with a foreign origin timestamp is ignored, the request times out.
 */
static void testRejectOriginMismatch()
{
    FakeUdpPort port;
    SntpClient  client(port);
    int64_t     unixSec = 0;
    uint32_t    usec    = 0U;

    client.start(SERVER_IP, 0U, TX_TS);
    queueReply(port, TX_TS + 1U, ntp(UNIX_2026, 0U), 4U, 2U);
    client.process(100U, TX_TS + 1U);

    TEST_ASSERT_FALSE(client.takeTime(unixSec, usec));
    TEST_ASSERT_FALSE(client.hasFailed());

    client.process(5000U, TX_TS + 1U);
    TEST_ASSERT_TRUE(client.hasFailed());
    TEST_ASSERT_FALSE(client.takeTime(unixSec, usec));
}

/**
 * Stratum 0 (kiss of death) is rejected.
 */
static void testRejectKissOfDeath()
{
    FakeUdpPort port;
    SntpClient  client(port);
    int64_t     unixSec = 0;
    uint32_t    usec    = 0U;

    client.start(SERVER_IP, 0U, TX_TS);
    queueReply(port, TX_TS, ntp(UNIX_2026, 0U), 4U, 0U);
    client.process(100U, TX_TS + 1U);

    TEST_ASSERT_FALSE(client.takeTime(unixSec, usec));
    TEST_ASSERT_TRUE(client.hasFailed());
}

/**
 * Stratum 16 is rejected, 15 is accepted.
 */
static void testRejectStratumTooHigh()
{
    FakeUdpPort port;
    SntpClient  client(port);
    int64_t     unixSec = 0;
    uint32_t    usec    = 0U;

    client.start(SERVER_IP, 0U, TX_TS);
    queueReply(port, TX_TS, ntp(UNIX_2026, 0U), 4U, 16U);
    client.process(100U, TX_TS + 1U);
    TEST_ASSERT_FALSE(client.takeTime(unixSec, usec));
    TEST_ASSERT_TRUE(client.hasFailed());

    client.start(SERVER_IP, 200U, TX_TS + 1U);
    queueReply(port, TX_TS + 1U, ntp(UNIX_2026, 0U), 4U, 15U);
    client.process(300U, TX_TS + 2U);
    TEST_ASSERT_TRUE(client.takeTime(unixSec, usec));
    TEST_ASSERT_FALSE(client.hasFailed());
}

/**
 * A reply with a mode other than 4 is rejected.
 */
static void testRejectWrongMode()
{
    FakeUdpPort port;
    SntpClient  client(port);
    int64_t     unixSec = 0;
    uint32_t    usec    = 0U;

    client.start(SERVER_IP, 0U, TX_TS);
    queueReply(port, TX_TS, ntp(UNIX_2026, 0U), 3U, 2U);
    client.process(100U, TX_TS + 1U);

    TEST_ASSERT_FALSE(client.takeTime(unixSec, usec));
    TEST_ASSERT_TRUE(client.hasFailed());
}

/**
 * A time before 2025 is rejected.
 */
static void testRejectOldYear()
{
    FakeUdpPort port;
    SntpClient  client(port);
    int64_t     unixSec = 0;
    uint32_t    usec    = 0U;

    client.start(SERVER_IP, 0U, TX_TS);
    queueReply(port, TX_TS, ntp(1577836800ULL, 0U), 4U, 2U); /* 2020-01-01 */
    client.process(100U, TX_TS + 1U);
    TEST_ASSERT_FALSE(client.takeTime(unixSec, usec));
    TEST_ASSERT_TRUE(client.hasFailed());

    /* The limit itself is accepted, one second before it is not. */
    client.start(SERVER_IP, 200U, TX_TS + 1U);
    queueReply(port, TX_TS + 1U, ntp(1735689599ULL, 0U), 4U, 2U);
    client.process(300U, TX_TS + 2U);
    TEST_ASSERT_FALSE(client.takeTime(unixSec, usec));

    client.start(SERVER_IP, 400U, TX_TS + 2U);
    queueReply(port, TX_TS + 2U, ntp(1735689600ULL, 0U), 4U, 2U);
    client.process(500U, TX_TS + 3U);
    TEST_ASSERT_TRUE(client.takeTime(unixSec, usec));
    TEST_ASSERT_EQUAL_INT64(1735689600LL, unixSec);
}

/**
 * A reply from another address or port is ignored.
 */
static void testRejectForeignSource()
{
    FakeUdpPort port;
    SntpClient  client(port);
    int64_t     unixSec = 0;
    uint32_t    usec    = 0U;

    client.start(SERVER_IP, 0U, TX_TS);
    queueReply(port, TX_TS, ntp(UNIX_2026, 0U), 4U, 2U, 0xC0A80199UL, 123U);
    queueReply(port, TX_TS, ntp(UNIX_2026, 0U), 4U, 2U, SERVER_IP, 5000U);
    client.process(100U, TX_TS + 1U);

    TEST_ASSERT_FALSE(client.takeTime(unixSec, usec));
    TEST_ASSERT_FALSE(client.hasFailed());
}

/**
 * After a rejected reply the next request follows after the retry interval.
 */
static void testRejectedReplyRetriesAfterInterval()
{
    FakeUdpPort port;
    SntpClient  client(port);

    client.start(SERVER_IP, 0U, TX_TS);
    queueReply(port, TX_TS, ntp(UNIX_2026, 0U), 4U, 0U);
    client.process(1000U, TX_TS + 1U);
    TEST_ASSERT_EQUAL_size_t(1U, port.m_sent.size());

    client.process(1000U + SntpClient::RETRY_INTERVAL_MS - 1U, TX_TS + 2U);
    TEST_ASSERT_EQUAL_size_t(1U, port.m_sent.size());

    client.process(1000U + SntpClient::RETRY_INTERVAL_MS, TX_TS + 3U);
    TEST_ASSERT_EQUAL_size_t(2U, port.m_sent.size());
}

/**
 * Without a reply the request times out and the next one follows after the retry interval.
 */
static void testTimeoutThenRetry()
{
    FakeUdpPort port;
    SntpClient  client(port);

    client.start(SERVER_IP, 0U, TX_TS);

    client.process(4999U, TX_TS + 1U);
    TEST_ASSERT_FALSE(client.hasFailed());

    client.process(5000U, TX_TS + 1U);
    TEST_ASSERT_TRUE(client.hasFailed());
    TEST_ASSERT_EQUAL_size_t(1U, port.m_sent.size());

    client.process(5000U + 60000U - 1U, TX_TS + 2U);
    TEST_ASSERT_EQUAL_size_t(1U, port.m_sent.size());

    client.process(5000U + 60000U, TX_TS + 3U);
    TEST_ASSERT_EQUAL_size_t(2U, port.m_sent.size());
    TEST_ASSERT_EQUAL_HEX8(static_cast<uint8_t>(TX_TS + 3U), port.m_sent[1U].data[47U]);
    TEST_ASSERT_TRUE(client.hasFailed());
}

/**
 * After a success the next request follows after the sync interval.
 */
static void testResyncInterval()
{
    FakeUdpPort port;
    SntpClient  client(port);

    client.start(SERVER_IP, 0U, TX_TS);
    queueReply(port, TX_TS, ntp(UNIX_2026, 0U), 4U, 2U);
    client.process(100U, TX_TS + 1U);
    TEST_ASSERT_EQUAL_size_t(1U, port.m_sent.size());

    client.process(100U + SntpClient::SYNC_INTERVAL_MS - 1U, TX_TS + 2U);
    TEST_ASSERT_EQUAL_size_t(1U, port.m_sent.size());

    client.process(100U + SntpClient::SYNC_INTERVAL_MS, TX_TS + 3U);
    TEST_ASSERT_EQUAL_size_t(2U, port.m_sent.size());
}

/**
 * Fraction 0x80000000 is half a second.
 */
static void testFractionToMicros()
{
    FakeUdpPort port;
    SntpClient  client(port);
    int64_t     unixSec = 0;
    uint32_t    usec    = 0U;

    client.start(SERVER_IP, 0U, TX_TS);
    queueReply(port, TX_TS, ntp(UNIX_2026, 0x80000000UL), 4U, 2U);
    client.process(100U, TX_TS + 1U);

    TEST_ASSERT_TRUE(client.takeTime(unixSec, usec));
    TEST_ASSERT_EQUAL_INT64(1767225600LL, unixSec);
    TEST_ASSERT_EQUAL_UINT32(500000U, usec);

    /* Largest fraction stays below one second. */
    client.start(SERVER_IP, 200U, TX_TS + 1U);
    queueReply(port, TX_TS + 1U, ntp(UNIX_2026, 0xFFFFFFFFUL), 4U, 2U);
    client.process(300U, TX_TS + 2U);
    TEST_ASSERT_TRUE(client.takeTime(unixSec, usec));
    TEST_ASSERT_EQUAL_UINT32(999999U, usec);
}

/**
 * A success after a failure clears the failure.
 */
static void testSuccessClearsFailure()
{
    FakeUdpPort port;
    SntpClient  client(port);
    int64_t     unixSec = 0;
    uint32_t    usec    = 0U;

    client.start(SERVER_IP, 0U, TX_TS);
    client.process(5000U, TX_TS + 1U);
    TEST_ASSERT_TRUE(client.hasFailed());

    client.process(65000U, TX_TS + 2U);
    queueReply(port, TX_TS + 2U, ntp(UNIX_2026, 0U), 4U, 2U);
    client.process(65100U, TX_TS + 3U);

    TEST_ASSERT_FALSE(client.hasFailed());
    TEST_ASSERT_TRUE(client.takeTime(unixSec, usec));
}

/**
 * A stopped client sends and receives nothing.
 */
static void testStopIsSilent()
{
    FakeUdpPort port;
    SntpClient  client(port);
    int64_t     unixSec = 0;
    uint32_t    usec    = 0U;

    client.start(SERVER_IP, 0U, TX_TS);
    client.stop();
    queueReply(port, TX_TS, ntp(UNIX_2026, 0U), 4U, 2U);
    client.process(100U, TX_TS + 1U);
    client.process(1000000U, TX_TS + 2U);

    TEST_ASSERT_EQUAL_size_t(1U, port.m_sent.size());
    TEST_ASSERT_EQUAL_size_t(1U, port.m_incoming.size());
    TEST_ASSERT_FALSE(client.takeTime(unixSec, usec));
}

/**
 * The timers work across the wrap-around of the millisecond counter.
 */
static void testTimeWrap()
{
    FakeUdpPort port;
    SntpClient  client(port);
    uint32_t    startMs = 0xFFFFFF00UL;

    client.start(SERVER_IP, startMs, TX_TS);

    client.process(startMs + 4999U, TX_TS + 1U);
    TEST_ASSERT_FALSE(client.hasFailed());
    client.process(startMs + 5000U, TX_TS + 1U);
    TEST_ASSERT_TRUE(client.hasFailed());

    client.process(startMs + 5000U + 59999U, TX_TS + 2U);
    TEST_ASSERT_EQUAL_size_t(1U, port.m_sent.size());
    client.process(startMs + 5000U + 60000U, TX_TS + 2U);
    TEST_ASSERT_EQUAL_size_t(2U, port.m_sent.size());
}
