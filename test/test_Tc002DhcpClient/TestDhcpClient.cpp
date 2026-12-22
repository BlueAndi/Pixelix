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
 * @brief  Test the DHCP client state machine.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <string.h>
#include <vector>
#include <deque>
#include <DhcpClient.h>
#include <Tc002Io.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/** IP address 192.168.1.x in host byte order. */
#define IP(x) (0xC0A80100UL + (x))

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/**
 * Datagram record.
 */
struct Datagram
{
    std::vector<uint8_t> data;  /**< Payload */
    uint32_t             ip;    /**< Destination or source IP address */
    uint16_t             port;  /**< Destination or source port */
    uint32_t             nowMs; /**< Time of sending, only for sent datagrams */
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
        m_maxTimeoutMs(0U),
        m_nowMs(0U)
    {
    }

    bool send(const uint8_t* data, size_t size, uint32_t dstIp, uint16_t dstPort) final
    {
        Datagram datagram;

        datagram.data.assign(data, data + size);
        datagram.ip    = dstIp;
        datagram.port  = dstPort;
        datagram.nowMs = m_nowMs;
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
    uint32_t              m_nowMs;        /**< Time stamped to sent datagrams */
};

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void     testFullDora();
static void     testDiscoverRetransmission();
static void     testRequestRetransmissionFallsBackToSelecting();
static void     testRenewAtT1Unicast();
static void     testRebindAtT2Broadcast();
static void     testServerT1T2();
static void     testExpiryLosesLease();
static void     testNakRestarts();
static void     testNakWhileRenewing();
static void     testIgnoresForeignXid();
static void     testIgnoresOfferWhileRequesting();
static void     testStopIsSilent();
static void     testStopWhileBoundLosesLease();
static void     testRenewalAckSameIp();
static void     testRenewalAckOtherIp();
static void     testTimeWrap();
static void     queueReply(FakeUdpPort& port, uint8_t msgType, uint32_t xid, uint32_t yiaddr, uint32_t leaseS, uint32_t t1S, uint32_t t2S);
static uint8_t  msgTypeOf(const Datagram& datagram);
static bool     optionOf(const Datagram& datagram, uint8_t code, uint32_t& value);
static uint32_t ciaddrOf(const Datagram& datagram);
static void     bind(DhcpClient& client, FakeUdpPort& port, uint32_t nowMs, uint32_t yiaddr, uint32_t leaseS, uint32_t t1S, uint32_t t2S);
static void     advance(DhcpClient& client, FakeUdpPort& port, uint32_t fromMs, uint32_t toMs, uint32_t stepMs);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Client hardware address. */
static const uint8_t MAC[6]     = { 0x02U, 0x11U, 0x22U, 0x33U, 0x44U, 0x55U };

/** Transaction id. */
static const uint32_t XID       = 0x12345678UL;

/** DHCP server address. */
static const uint32_t SERVER_IP = 0xC0A80101UL;

/** Broadcast address. */
static const uint32_t BROADCAST = 0xFFFFFFFFUL;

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

    RUN_TEST(testFullDora);
    RUN_TEST(testDiscoverRetransmission);
    RUN_TEST(testRequestRetransmissionFallsBackToSelecting);
    RUN_TEST(testRenewAtT1Unicast);
    RUN_TEST(testRebindAtT2Broadcast);
    RUN_TEST(testServerT1T2);
    RUN_TEST(testExpiryLosesLease);
    RUN_TEST(testNakRestarts);
    RUN_TEST(testNakWhileRenewing);
    RUN_TEST(testIgnoresForeignXid);
    RUN_TEST(testIgnoresOfferWhileRequesting);
    RUN_TEST(testStopIsSilent);
    RUN_TEST(testStopWhileBoundLosesLease);
    RUN_TEST(testRenewalAckSameIp);
    RUN_TEST(testRenewalAckOtherIp);
    RUN_TEST(testTimeWrap);

    return UNITY_END();
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Queue a server reply for the client.
 *
 * @param[in] port      Fake port
 * @param[in] msgType   Message type
 * @param[in] xid       Transaction id
 * @param[in] yiaddr    Your IP address
 * @param[in] leaseS    Lease time in seconds, option omitted if 0
 * @param[in] t1S       Renewal time in seconds, option omitted if 0
 * @param[in] t2S       Rebinding time in seconds, option omitted if 0
 */
static void queueReply(FakeUdpPort& port, uint8_t msgType, uint32_t xid, uint32_t yiaddr, uint32_t leaseS, uint32_t t1S, uint32_t t2S)
{
    Datagram datagram;
    uint8_t  buffer[300U];
    size_t   idx = 240U;

    memset(buffer, 0, sizeof(buffer));
    buffer[0U] = 2U;
    buffer[1U] = 1U;
    buffer[2U] = 6U;

    for (uint8_t shift = 0U; shift < 4U; ++shift)
    {
        buffer[4U + shift]  = static_cast<uint8_t>(xid >> (24U - (8U * shift)));
        buffer[16U + shift] = static_cast<uint8_t>(yiaddr >> (24U - (8U * shift)));
    }

    memcpy(&buffer[28U], MAC, 6U);
    buffer[236U]  = 0x63U;
    buffer[237U]  = 0x82U;
    buffer[238U]  = 0x53U;
    buffer[239U]  = 0x63U;

    buffer[idx++] = 53U;
    buffer[idx++] = 1U;
    buffer[idx++] = msgType;

    if (DhcpMsg::NAK != msgType)
    {
        const uint32_t values[] = { SERVER_IP, leaseS, t1S, t2S };
        const uint8_t  codes[]  = { 54U, 51U, 58U, 59U };

        for (size_t opt = 0U; opt < 4U; ++opt)
        {
            if (0U != values[opt])
            {
                buffer[idx++] = codes[opt];
                buffer[idx++] = 4U;
                for (uint8_t shift = 0U; shift < 4U; ++shift)
                {
                    buffer[idx++] = static_cast<uint8_t>(values[opt] >> (24U - (8U * shift)));
                }
            }
        }
    }

    buffer[idx++] = 255U;

    datagram.data.assign(buffer, buffer + idx);
    datagram.ip    = SERVER_IP;
    datagram.port  = DhcpPacket::SERVER_PORT;
    datagram.nowMs = 0U;
    port.m_incoming.push_back(datagram);
}

/**
 * Get the message type of a datagram.
 *
 * @param[in] datagram  Datagram
 *
 * @return Message type or 0.
 */
static uint8_t msgTypeOf(const Datagram& datagram)
{
    uint32_t value = 0U;

    return optionOf(datagram, 53U, value) ? static_cast<uint8_t>(value) : 0U;
}

/**
 * Get an option value of a datagram. Options of 1 and 4 bytes are supported.
 *
 * @param[in]  datagram Datagram
 * @param[in]  code     Option code
 * @param[out] value    Option value
 *
 * @return If the option is present, it returns true otherwise false.
 */
static bool optionOf(const Datagram& datagram, uint8_t code, uint32_t& value)
{
    size_t idx     = 240U;
    bool   isFound = false;

    while ((false == isFound) && (idx + 1U < datagram.data.size()) && (255U != datagram.data[idx]))
    {
        const size_t len = datagram.data[idx + 1U];

        if (code == datagram.data[idx])
        {
            isFound = true;
            value   = 0U;
            for (size_t pos = 0U; pos < len; ++pos)
            {
                value = (value << 8U) | datagram.data[idx + 2U + pos];
            }
        }

        idx += 2U + len;
    }

    return isFound;
}

/**
 * Get the client IP address field of a datagram.
 *
 * @param[in] datagram  Datagram
 *
 * @return ciaddr in host byte order
 */
static uint32_t ciaddrOf(const Datagram& datagram)
{
    return (static_cast<uint32_t>(datagram.data[12U]) << 24U) | (static_cast<uint32_t>(datagram.data[13U]) << 16U) |
           (static_cast<uint32_t>(datagram.data[14U]) << 8U) | datagram.data[15U];
}

/**
 * Drive a client through DISCOVER, OFFER, REQUEST and ACK at the given time. Sent datagrams and
 * the gained event are consumed.
 *
 * @param[in] client    Client
 * @param[in] port      Fake port
 * @param[in] nowMs     Start time and time of the ACK
 * @param[in] yiaddr    Leased IP address
 * @param[in] leaseS    Lease time in seconds
 * @param[in] t1S       Renewal time in seconds, 0 if none
 * @param[in] t2S       Rebinding time in seconds, 0 if none
 */
static void bind(DhcpClient& client, FakeUdpPort& port, uint32_t nowMs, uint32_t yiaddr, uint32_t leaseS, uint32_t t1S, uint32_t t2S)
{
    bool isGained = false;

    port.m_nowMs  = nowMs;
    client.start(MAC, "pixelix", XID, nowMs);
    client.process(nowMs);
    queueReply(port, DhcpMsg::OFFER, XID, yiaddr, leaseS, t1S, t2S);
    client.process(nowMs);
    queueReply(port, DhcpMsg::ACK, XID, yiaddr, leaseS, t1S, t2S);
    client.process(nowMs);

    TEST_ASSERT_EQUAL(DhcpClient::STATE_BOUND, client.getState());
    TEST_ASSERT_TRUE(client.takeLeaseEvent(isGained));
    TEST_ASSERT_TRUE(isGained);
    port.m_sent.clear();
}

/**
 * Call process() repeatedly, the fake port stamps the sent datagrams with the time.
 *
 * @param[in] client    Client
 * @param[in] port      Fake port
 * @param[in] fromMs    First time, exclusive
 * @param[in] toMs      Last time, inclusive
 * @param[in] stepMs    Step in milliseconds
 */
static void advance(DhcpClient& client, FakeUdpPort& port, uint32_t fromMs, uint32_t toMs, uint32_t stepMs)
{
    for (uint32_t nowMs = fromMs + stepMs; nowMs != (toMs + stepMs); nowMs += stepMs)
    {
        port.m_nowMs = nowMs;
        client.process(nowMs);
    }
}

/**
 * Test the complete DISCOVER, OFFER, REQUEST, ACK sequence.
 */
static void testFullDora()
{
    FakeUdpPort port;
    DhcpClient  client(port);
    bool        isGained = false;
    uint32_t    value    = 0U;

    client.start(MAC, "pixelix", XID, 0U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_SELECTING, client.getState());
    TEST_ASSERT_FALSE(client.isBound());

    client.process(0U);
    TEST_ASSERT_EQUAL_UINT32(1U, port.m_sent.size());
    TEST_ASSERT_EQUAL_UINT8(DhcpMsg::DISCOVER, msgTypeOf(port.m_sent[0U]));
    TEST_ASSERT_EQUAL_UINT32(BROADCAST, port.m_sent[0U].ip);
    TEST_ASSERT_EQUAL_UINT16(67U, port.m_sent[0U].port);

    queueReply(port, DhcpMsg::OFFER, XID, IP(50U), 3600U, 0U, 0U);
    client.process(10U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_REQUESTING, client.getState());
    TEST_ASSERT_EQUAL_UINT32(2U, port.m_sent.size());
    TEST_ASSERT_EQUAL_UINT8(DhcpMsg::REQUEST, msgTypeOf(port.m_sent[1U]));
    TEST_ASSERT_EQUAL_UINT32(BROADCAST, port.m_sent[1U].ip);
    TEST_ASSERT_EQUAL_UINT32(0U, ciaddrOf(port.m_sent[1U]));
    TEST_ASSERT_TRUE(optionOf(port.m_sent[1U], 50U, value));
    TEST_ASSERT_EQUAL_UINT32(IP(50U), value);
    TEST_ASSERT_TRUE(optionOf(port.m_sent[1U], 54U, value));
    TEST_ASSERT_EQUAL_UINT32(SERVER_IP, value);
    TEST_ASSERT_FALSE(client.takeLeaseEvent(isGained));

    queueReply(port, DhcpMsg::ACK, XID, IP(50U), 3600U, 0U, 0U);
    client.process(20U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_BOUND, client.getState());
    TEST_ASSERT_TRUE(client.isBound());
    TEST_ASSERT_EQUAL_UINT32(IP(50U), client.getLease().ip);
    TEST_ASSERT_EQUAL_UINT32(SERVER_IP, client.getLease().serverId);
    TEST_ASSERT_EQUAL_UINT32(3600U, client.getLease().leaseTimeS);
    TEST_ASSERT_TRUE(client.takeLeaseEvent(isGained));
    TEST_ASSERT_TRUE(isGained);
    TEST_ASSERT_FALSE(client.takeLeaseEvent(isGained));
    TEST_ASSERT_EQUAL_UINT32(0U, port.m_maxTimeoutMs);
}

/**
 * Test the DISCOVER back-off.
 */
static void testDiscoverRetransmission()
{
    FakeUdpPort    port;
    DhcpClient     client(port);
    const uint32_t expected[] = { 0U, 4000U, 12000U, 28000U, 60000U, 124000U, 188000U };

    client.start(MAC, "pixelix", XID, 0U);
    port.m_nowMs = 0U;
    client.process(0U);
    advance(client, port, 0U, 190000U, 500U);

    TEST_ASSERT_EQUAL_UINT32(7U, port.m_sent.size());
    for (size_t idx = 0U; idx < 7U; ++idx)
    {
        TEST_ASSERT_EQUAL_UINT8(DhcpMsg::DISCOVER, msgTypeOf(port.m_sent[idx]));
        TEST_ASSERT_EQUAL_UINT32(expected[idx], port.m_sent[idx].nowMs);
    }
}

/**
 * Test the REQUEST back-off and the fallback to SELECTING.
 */
static void testRequestRetransmissionFallsBackToSelecting()
{
    FakeUdpPort    port;
    DhcpClient     client(port);
    const uint32_t expected[] = { 4000U, 12000U, 28000U, 60000U };

    client.start(MAC, "pixelix", XID, 0U);
    port.m_nowMs = 0U;
    client.process(0U);
    queueReply(port, DhcpMsg::OFFER, XID, IP(50U), 3600U, 0U, 0U);
    client.process(0U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_REQUESTING, client.getState());
    TEST_ASSERT_EQUAL_UINT32(2U, port.m_sent.size());
    port.m_sent.clear();

    /* The REQUEST at t=0 was cleared, so only the retransmissions remain. */
    advance(client, port, 0U, 123500U, 500U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_REQUESTING, client.getState());
    TEST_ASSERT_EQUAL_UINT32(4U, port.m_sent.size());
    for (size_t idx = 0U; idx < 4U; ++idx)
    {
        TEST_ASSERT_EQUAL_UINT8(DhcpMsg::REQUEST, msgTypeOf(port.m_sent[idx]));
        TEST_ASSERT_EQUAL_UINT32(expected[idx], port.m_sent[idx].nowMs);
    }

    advance(client, port, 123500U, 124000U, 500U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_SELECTING, client.getState());
    TEST_ASSERT_EQUAL_UINT32(5U, port.m_sent.size());
    TEST_ASSERT_EQUAL_UINT8(DhcpMsg::DISCOVER, msgTypeOf(port.m_sent[4U]));
    TEST_ASSERT_EQUAL_UINT32(124000U, port.m_sent[4U].nowMs);
}

/**
 * Test the unicast renewal at T1 (lease / 2) and its retransmission.
 */
static void testRenewAtT1Unicast()
{
    FakeUdpPort port;
    DhcpClient  client(port);
    uint32_t    value = 0U;

    bind(client, port, 1000U, IP(50U), 3600U, 0U, 0U);

    advance(client, port, 1000U, 1000U + 1799000U, 1000U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_BOUND, client.getState());
    TEST_ASSERT_EQUAL_UINT32(0U, port.m_sent.size());

    advance(client, port, 1000U + 1799000U, 1000U + 1800000U, 1000U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_RENEWING, client.getState());
    TEST_ASSERT_TRUE(client.isBound());
    TEST_ASSERT_EQUAL_UINT32(1U, port.m_sent.size());
    TEST_ASSERT_EQUAL_UINT8(DhcpMsg::REQUEST, msgTypeOf(port.m_sent[0U]));
    TEST_ASSERT_EQUAL_UINT32(SERVER_IP, port.m_sent[0U].ip);
    TEST_ASSERT_EQUAL_UINT16(67U, port.m_sent[0U].port);
    TEST_ASSERT_EQUAL_UINT32(IP(50U), ciaddrOf(port.m_sent[0U]));
    TEST_ASSERT_FALSE(optionOf(port.m_sent[0U], 50U, value));
    TEST_ASSERT_FALSE(optionOf(port.m_sent[0U], 54U, value));

    /* Retransmission every 60 s. */
    advance(client, port, 1000U + 1800000U, 1000U + 1860000U, 1000U);
    TEST_ASSERT_EQUAL_UINT32(2U, port.m_sent.size());
    TEST_ASSERT_EQUAL_UINT32(SERVER_IP, port.m_sent[1U].ip);
}

/**
 * Test the broadcast rebinding at T2 (lease * 7 / 8).
 */
static void testRebindAtT2Broadcast()
{
    FakeUdpPort port;
    DhcpClient  client(port);
    uint32_t    value = 0U;

    bind(client, port, 0U, IP(50U), 3600U, 0U, 0U);

    advance(client, port, 0U, 3149000U, 1000U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_RENEWING, client.getState());
    port.m_sent.clear();

    advance(client, port, 3149000U, 3150000U, 1000U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_REBINDING, client.getState());
    TEST_ASSERT_EQUAL_UINT32(1U, port.m_sent.size());
    TEST_ASSERT_EQUAL_UINT8(DhcpMsg::REQUEST, msgTypeOf(port.m_sent[0U]));
    TEST_ASSERT_EQUAL_UINT32(BROADCAST, port.m_sent[0U].ip);
    TEST_ASSERT_EQUAL_UINT32(IP(50U), ciaddrOf(port.m_sent[0U]));
    TEST_ASSERT_FALSE(optionOf(port.m_sent[0U], 54U, value));
}

/**
 * Test that the timers of the server are used.
 */
static void testServerT1T2()
{
    FakeUdpPort port;
    DhcpClient  client(port);

    bind(client, port, 0U, IP(50U), 3600U, 100U, 200U);
    TEST_ASSERT_EQUAL_UINT32(100U, client.getLease().t1S);
    TEST_ASSERT_EQUAL_UINT32(200U, client.getLease().t2S);

    advance(client, port, 0U, 99000U, 1000U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_BOUND, client.getState());
    advance(client, port, 99000U, 100000U, 1000U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_RENEWING, client.getState());
    advance(client, port, 100000U, 200000U, 1000U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_REBINDING, client.getState());
}

/**
 * Test that the lease is lost at its expiry.
 */
static void testExpiryLosesLease()
{
    FakeUdpPort port;
    DhcpClient  client(port);
    bool        isGained = true;

    bind(client, port, 0U, IP(50U), 3600U, 0U, 0U);

    advance(client, port, 0U, 3599000U, 1000U);
    TEST_ASSERT_TRUE(client.isBound());
    TEST_ASSERT_FALSE(client.takeLeaseEvent(isGained));
    port.m_sent.clear();

    advance(client, port, 3599000U, 3600000U, 1000U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_SELECTING, client.getState());
    TEST_ASSERT_FALSE(client.isBound());
    TEST_ASSERT_TRUE(client.takeLeaseEvent(isGained));
    TEST_ASSERT_FALSE(isGained);
    TEST_ASSERT_FALSE(client.takeLeaseEvent(isGained));
    TEST_ASSERT_EQUAL_UINT32(0U, client.getLease().ip);
    TEST_ASSERT_EQUAL_UINT32(1U, port.m_sent.size());
    TEST_ASSERT_EQUAL_UINT8(DhcpMsg::DISCOVER, msgTypeOf(port.m_sent[0U]));
}

/**
 * Test that a NAK in REQUESTING restarts with a DISCOVER.
 */
static void testNakRestarts()
{
    FakeUdpPort port;
    DhcpClient  client(port);
    bool        isGained = false;

    client.start(MAC, "pixelix", XID, 0U);
    client.process(0U);
    queueReply(port, DhcpMsg::OFFER, XID, IP(50U), 3600U, 0U, 0U);
    client.process(1U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_REQUESTING, client.getState());
    port.m_sent.clear();

    queueReply(port, DhcpMsg::NAK, XID, 0U, 0U, 0U, 0U);
    client.process(2U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_SELECTING, client.getState());
    TEST_ASSERT_EQUAL_UINT32(1U, port.m_sent.size());
    TEST_ASSERT_EQUAL_UINT8(DhcpMsg::DISCOVER, msgTypeOf(port.m_sent[0U]));
    TEST_ASSERT_FALSE(client.takeLeaseEvent(isGained));
}

/**
 * Test that a NAK while renewing loses the lease.
 */
static void testNakWhileRenewing()
{
    FakeUdpPort port;
    DhcpClient  client(port);
    bool        isGained = true;

    bind(client, port, 0U, IP(50U), 3600U, 0U, 0U);
    advance(client, port, 0U, 1800000U, 1000U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_RENEWING, client.getState());
    port.m_sent.clear();

    queueReply(port, DhcpMsg::NAK, XID, 0U, 0U, 0U, 0U);
    client.process(1801000U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_SELECTING, client.getState());
    TEST_ASSERT_TRUE(client.takeLeaseEvent(isGained));
    TEST_ASSERT_FALSE(isGained);
    TEST_ASSERT_EQUAL_UINT32(1U, port.m_sent.size());
    TEST_ASSERT_EQUAL_UINT8(DhcpMsg::DISCOVER, msgTypeOf(port.m_sent[0U]));
}

/**
 * Test that an OFFER with a foreign transaction id is ignored.
 */
static void testIgnoresForeignXid()
{
    FakeUdpPort port;
    DhcpClient  client(port);

    client.start(MAC, "pixelix", XID, 0U);
    client.process(0U);
    port.m_sent.clear();

    queueReply(port, DhcpMsg::OFFER, XID + 1U, IP(50U), 3600U, 0U, 0U);
    client.process(1U);

    TEST_ASSERT_EQUAL(DhcpClient::STATE_SELECTING, client.getState());
    TEST_ASSERT_EQUAL_UINT32(0U, port.m_sent.size());
    TEST_ASSERT_TRUE(port.m_incoming.empty());
}

/**
 * Test that a second OFFER is ignored while requesting.
 */
static void testIgnoresOfferWhileRequesting()
{
    FakeUdpPort port;
    DhcpClient  client(port);
    uint32_t    value = 0U;

    client.start(MAC, "pixelix", XID, 0U);
    client.process(0U);
    queueReply(port, DhcpMsg::OFFER, XID, IP(50U), 3600U, 0U, 0U);
    queueReply(port, DhcpMsg::OFFER, XID, IP(60U), 3600U, 0U, 0U);
    client.process(1U);

    TEST_ASSERT_EQUAL(DhcpClient::STATE_REQUESTING, client.getState());
    TEST_ASSERT_EQUAL_UINT32(2U, port.m_sent.size());
    TEST_ASSERT_TRUE(optionOf(port.m_sent[1U], 50U, value));
    TEST_ASSERT_EQUAL_UINT32(IP(50U), value);
}

/**
 * Test that a stopped client is silent.
 */
static void testStopIsSilent()
{
    FakeUdpPort port;
    DhcpClient  client(port);

    client.start(MAC, "pixelix", XID, 0U);
    client.process(0U);
    port.m_sent.clear();

    client.stop();
    TEST_ASSERT_EQUAL(DhcpClient::STATE_STOPPED, client.getState());
    queueReply(port, DhcpMsg::OFFER, XID, IP(50U), 3600U, 0U, 0U);
    client.process(100000U);
    client.process(200000U);

    TEST_ASSERT_EQUAL_UINT32(0U, port.m_sent.size());
    TEST_ASSERT_EQUAL(DhcpClient::STATE_STOPPED, client.getState());
}

/**
 * Test that stopping a bound client reports the lost lease.
 */
static void testStopWhileBoundLosesLease()
{
    FakeUdpPort port;
    DhcpClient  client(port);
    bool        isGained = true;

    bind(client, port, 0U, IP(50U), 3600U, 0U, 0U);
    client.stop();

    TEST_ASSERT_FALSE(client.isBound());
    TEST_ASSERT_TRUE(client.takeLeaseEvent(isGained));
    TEST_ASSERT_FALSE(isGained);
    TEST_ASSERT_FALSE(client.takeLeaseEvent(isGained));
}

/**
 * Test that a renewal ACK with the same IP address is no event and restarts the timers.
 */
static void testRenewalAckSameIp()
{
    FakeUdpPort port;
    DhcpClient  client(port);
    bool        isGained = false;

    bind(client, port, 0U, IP(50U), 3600U, 0U, 0U);
    advance(client, port, 0U, 1800000U, 1000U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_RENEWING, client.getState());
    port.m_sent.clear();

    queueReply(port, DhcpMsg::ACK, XID, IP(50U), 3600U, 0U, 0U);
    port.m_nowMs = 1801000U;
    client.process(1801000U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_BOUND, client.getState());
    TEST_ASSERT_FALSE(client.takeLeaseEvent(isGained));
    TEST_ASSERT_EQUAL_UINT32(0U, port.m_sent.size());

    /* The next renewal is relative to the new bound time. */
    advance(client, port, 1801000U, 1801000U + 1799000U, 1000U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_BOUND, client.getState());
    advance(client, port, 1801000U + 1799000U, 1801000U + 1800000U, 1000U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_RENEWING, client.getState());
}

/**
 * Test that a renewal ACK with another IP address is reported as one gained event.
 */
static void testRenewalAckOtherIp()
{
    FakeUdpPort port;
    DhcpClient  client(port);
    bool        isGained = false;

    bind(client, port, 0U, IP(50U), 3600U, 0U, 0U);
    advance(client, port, 0U, 1800000U, 1000U);

    queueReply(port, DhcpMsg::ACK, XID, IP(60U), 3600U, 0U, 0U);
    client.process(1801000U);

    TEST_ASSERT_EQUAL(DhcpClient::STATE_BOUND, client.getState());
    TEST_ASSERT_EQUAL_UINT32(IP(60U), client.getLease().ip);
    TEST_ASSERT_TRUE(client.takeLeaseEvent(isGained));
    TEST_ASSERT_TRUE(isGained);
    TEST_ASSERT_FALSE(client.takeLeaseEvent(isGained));
}

/**
 * Test the timers across the wrap around of the millisecond counter.
 */
static void testTimeWrap()
{
    FakeUdpPort    port;
    DhcpClient     client(port);
    const uint32_t boundMs = 0xFFFFF000UL;

    bind(client, port, boundMs, IP(50U), 100U, 0U, 0U);

    advance(client, port, boundMs, boundMs + 49000U, 1000U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_BOUND, client.getState());
    advance(client, port, boundMs + 49000U, boundMs + 50000U, 1000U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_RENEWING, client.getState());
    advance(client, port, boundMs + 50000U, boundMs + 87500U, 500U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_REBINDING, client.getState());
    advance(client, port, boundMs + 87500U, boundMs + 100000U, 500U);
    TEST_ASSERT_EQUAL(DhcpClient::STATE_SELECTING, client.getState());
}
