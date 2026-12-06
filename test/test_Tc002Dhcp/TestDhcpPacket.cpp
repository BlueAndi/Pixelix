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
 * @brief  Test the DHCP packet codec.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <string.h>
#include <DhcpPacket.h>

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

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void   testBuildDiscoverHeader();
static void   testBuildRequestOptions();
static void   testBuildTooSmallBuffer();
static void   testParseOffer();
static void   testParseAckWithT1T2();
static void   testParseRejectsWrongXid();
static void   testParseRejectsWrongMac();
static void   testParseRejectsBadCookie();
static void   testParseRejectsTruncatedOption();
static void   testParseNak();
static size_t buildReply(uint8_t* buffer, uint8_t msgType, const uint8_t* extraOptions, size_t extraSize);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Client hardware address. */
static const uint8_t MAC[6] = { 0x02U, 0x11U, 0x22U, 0x33U, 0x44U, 0x55U };

/** Transaction id. */
static const uint32_t XID   = 0x12345678UL;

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

    RUN_TEST(testBuildDiscoverHeader);
    RUN_TEST(testBuildRequestOptions);
    RUN_TEST(testBuildTooSmallBuffer);
    RUN_TEST(testParseOffer);
    RUN_TEST(testParseAckWithT1T2);
    RUN_TEST(testParseRejectsWrongXid);
    RUN_TEST(testParseRejectsWrongMac);
    RUN_TEST(testParseRejectsBadCookie);
    RUN_TEST(testParseRejectsTruncatedOption);
    RUN_TEST(testParseNak);

    return UNITY_END();
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Build a reply with a fixed header (yiaddr 192.168.1.50), the message type option and extra options.
 *
 * @param[out] buffer       Buffer, at least 300 bytes
 * @param[in]  msgType      Message type
 * @param[in]  extraOptions Further options, may be nullptr
 * @param[in]  extraSize    Size of the further options in bytes
 *
 * @return Packet size in bytes
 */
static size_t buildReply(uint8_t* buffer, uint8_t msgType, const uint8_t* extraOptions, size_t extraSize)
{
    size_t idx = 240U;

    memset(buffer, 0, 300U);
    buffer[0U]  = 2U;
    buffer[1U]  = 1U;
    buffer[2U]  = 6U;
    buffer[4U]  = 0x12U;
    buffer[5U]  = 0x34U;
    buffer[6U]  = 0x56U;
    buffer[7U]  = 0x78U;
    buffer[16U] = 192U;
    buffer[17U] = 168U;
    buffer[18U] = 1U;
    buffer[19U] = 50U;
    memcpy(&buffer[28U], MAC, 6U);
    buffer[236U]  = 0x63U;
    buffer[237U]  = 0x82U;
    buffer[238U]  = 0x53U;
    buffer[239U]  = 0x63U;

    buffer[idx++] = 53U;
    buffer[idx++] = 1U;
    buffer[idx++] = msgType;

    if (nullptr != extraOptions)
    {
        memcpy(&buffer[idx], extraOptions, extraSize);
        idx += extraSize;
    }

    buffer[idx++] = 255U;

    return idx;
}

/**
 * Test the header of a DISCOVER.
 */
static void testBuildDiscoverHeader()
{
    uint8_t buffer[DhcpPacket::MAX_SIZE];
    size_t  size = DhcpPacket::build(DhcpMsg::DISCOVER, XID, MAC, 0U, 0U, 0U, nullptr, buffer, sizeof(buffer));

    TEST_ASSERT_GREATER_THAN_UINT32(240U, size);
    TEST_ASSERT_EQUAL_UINT8(1U, buffer[0U]);
    TEST_ASSERT_EQUAL_UINT8(1U, buffer[1U]);
    TEST_ASSERT_EQUAL_UINT8(6U, buffer[2U]);
    TEST_ASSERT_EQUAL_UINT8(0U, buffer[3U]);
    TEST_ASSERT_EQUAL_UINT8(0x12U, buffer[4U]);
    TEST_ASSERT_EQUAL_UINT8(0x34U, buffer[5U]);
    TEST_ASSERT_EQUAL_UINT8(0x56U, buffer[6U]);
    TEST_ASSERT_EQUAL_UINT8(0x78U, buffer[7U]);
    TEST_ASSERT_EQUAL_UINT8(0x80U, buffer[10U]);
    TEST_ASSERT_EQUAL_UINT8(0x00U, buffer[11U]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(MAC, &buffer[28U], 6U);
    TEST_ASSERT_EQUAL_UINT8(0x63U, buffer[236U]);
    TEST_ASSERT_EQUAL_UINT8(0x82U, buffer[237U]);
    TEST_ASSERT_EQUAL_UINT8(0x53U, buffer[238U]);
    TEST_ASSERT_EQUAL_UINT8(0x63U, buffer[239U]);
    TEST_ASSERT_EQUAL_UINT8(53U, buffer[240U]);
    TEST_ASSERT_EQUAL_UINT8(1U, buffer[241U]);
    TEST_ASSERT_EQUAL_UINT8(1U, buffer[242U]);

    /* Parameter request list follows. */
    TEST_ASSERT_EQUAL_UINT8(55U, buffer[243U]);
    TEST_ASSERT_EQUAL_UINT8(6U, buffer[244U]);
    TEST_ASSERT_EQUAL_UINT8(1U, buffer[245U]);
    TEST_ASSERT_EQUAL_UINT8(59U, buffer[250U]);

    /* Terminated with the end option. */
    TEST_ASSERT_EQUAL_UINT8(255U, buffer[size - 1U]);
}

/**
 * Test the options of a REQUEST.
 */
static void testBuildRequestOptions()
{
    uint8_t buffer[DhcpPacket::MAX_SIZE];
    size_t  size        = DhcpPacket::build(DhcpMsg::REQUEST, XID, MAC, 0U, IP(50U), IP(1U), "pixelix", buffer, sizeof(buffer));
    size_t  idx         = 240U;
    bool    hasHostname = false;
    bool    hasReqIp    = false;
    bool    hasServerId = false;

    TEST_ASSERT_GREATER_THAN_UINT32(240U, size);
    TEST_ASSERT_EQUAL_UINT8(3U, buffer[242U]);

    while ((idx < size) && (255U != buffer[idx]))
    {
        const uint8_t code = buffer[idx];
        const uint8_t len  = buffer[idx + 1U];

        if (12U == code)
        {
            hasHostname = true;
            TEST_ASSERT_EQUAL_UINT8(7U, len);
            TEST_ASSERT_EQUAL_MEMORY("pixelix", &buffer[idx + 2U], 7U);
        }
        else if (50U == code)
        {
            const uint8_t expected[] = { 192U, 168U, 1U, 50U };

            hasReqIp                 = true;
            TEST_ASSERT_EQUAL_UINT8(4U, len);
            TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, &buffer[idx + 2U], 4U);
        }
        else if (54U == code)
        {
            const uint8_t expected[] = { 192U, 168U, 1U, 1U };

            hasServerId              = true;
            TEST_ASSERT_EQUAL_UINT8(4U, len);
            TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, &buffer[idx + 2U], 4U);
        }
        else
        {
            ;
        }

        idx += 2U + len;
    }

    TEST_ASSERT_TRUE(hasHostname);
    TEST_ASSERT_TRUE(hasReqIp);
    TEST_ASSERT_TRUE(hasServerId);
    TEST_ASSERT_EQUAL_UINT32(size - 1U, idx);
}

/**
 * Test a buffer, which is too small.
 */
static void testBuildTooSmallBuffer()
{
    uint8_t buffer[DhcpPacket::MAX_SIZE];

    TEST_ASSERT_EQUAL_UINT32(0U, DhcpPacket::build(DhcpMsg::DISCOVER, XID, MAC, 0U, 0U, 0U, nullptr, buffer, 239U));
    TEST_ASSERT_EQUAL_UINT32(0U, DhcpPacket::build(DhcpMsg::DISCOVER, XID, MAC, 0U, 0U, 0U, nullptr, buffer, 250U));
}

/**
 * Test an OFFER.
 */
static void testParseOffer()
{
    const uint8_t options[] = {
        1U, 4U, 255U, 255U, 255U, 0U, /* netmask */
        3U,
        4U,
        192U,
        168U,
        1U,
        1U, /* router */
        6U,
        8U,
        192U,
        168U,
        1U,
        1U,
        8U,
        8U,
        8U,
        8U, /* dns */
        51U,
        4U,
        0U,
        1U,
        0x51U,
        0x80U, /* 86400 */
        54U,
        4U,
        192U,
        168U,
        1U,
        1U /* server id */
    };
    uint8_t   buffer[300U];
    size_t    size    = buildReply(buffer, DhcpMsg::OFFER, options, sizeof(options));
    uint8_t   msgType = 0U;
    uint32_t  yiaddr  = 0U;
    DhcpLease lease;

    memset(&lease, 0, sizeof(lease));

    TEST_ASSERT_TRUE(DhcpPacket::parse(buffer, size, XID, MAC, msgType, yiaddr, lease));
    TEST_ASSERT_EQUAL_UINT8(DhcpMsg::OFFER, msgType);
    TEST_ASSERT_EQUAL_UINT32(IP(50U), yiaddr);
    TEST_ASSERT_EQUAL_UINT32(IP(50U), lease.ip);
    TEST_ASSERT_EQUAL_UINT32(0xFFFFFF00UL, lease.netmask);
    TEST_ASSERT_EQUAL_UINT32(IP(1U), lease.router);
    TEST_ASSERT_EQUAL_UINT32(IP(1U), lease.dns);
    TEST_ASSERT_EQUAL_UINT32(86400U, lease.leaseTimeS);
    TEST_ASSERT_EQUAL_UINT32(IP(1U), lease.serverId);
    TEST_ASSERT_EQUAL_UINT32(0U, lease.t1S);
    TEST_ASSERT_EQUAL_UINT32(0U, lease.t2S);
}

/**
 * Test an ACK with renewal and rebinding time.
 */
static void testParseAckWithT1T2()
{
    const uint8_t options[] = {
        0U, /* pad */
        58U,
        4U,
        0U,
        0U,
        0x0EU,
        0x10U, /* 3600 */
        59U,
        4U,
        0U,
        0U,
        0x18U,
        0x9CU /* 6300 */
    };
    uint8_t   buffer[300U];
    size_t    size    = buildReply(buffer, DhcpMsg::ACK, options, sizeof(options));
    uint8_t   msgType = 0U;
    uint32_t  yiaddr  = 0U;
    DhcpLease lease;

    TEST_ASSERT_TRUE(DhcpPacket::parse(buffer, size, XID, MAC, msgType, yiaddr, lease));
    TEST_ASSERT_EQUAL_UINT8(DhcpMsg::ACK, msgType);
    TEST_ASSERT_EQUAL_UINT32(3600U, lease.t1S);
    TEST_ASSERT_EQUAL_UINT32(6300U, lease.t2S);
}

/**
 * Test a wrong transaction id.
 */
static void testParseRejectsWrongXid()
{
    uint8_t   buffer[300U];
    size_t    size    = buildReply(buffer, DhcpMsg::OFFER, nullptr, 0U);
    uint8_t   msgType = 0U;
    uint32_t  yiaddr  = 0U;
    DhcpLease lease;

    TEST_ASSERT_FALSE(DhcpPacket::parse(buffer, size, XID + 1U, MAC, msgType, yiaddr, lease));
}

/**
 * Test a wrong client hardware address.
 */
static void testParseRejectsWrongMac()
{
    const uint8_t otherMac[6] = { 0x02U, 0x11U, 0x22U, 0x33U, 0x44U, 0x56U };
    uint8_t       buffer[300U];
    size_t        size    = buildReply(buffer, DhcpMsg::OFFER, nullptr, 0U);
    uint8_t       msgType = 0U;
    uint32_t      yiaddr  = 0U;
    DhcpLease     lease;

    TEST_ASSERT_FALSE(DhcpPacket::parse(buffer, size, XID, otherMac, msgType, yiaddr, lease));
}

/**
 * Test a wrong magic cookie.
 */
static void testParseRejectsBadCookie()
{
    uint8_t   buffer[300U];
    size_t    size    = buildReply(buffer, DhcpMsg::OFFER, nullptr, 0U);
    uint8_t   msgType = 0U;
    uint32_t  yiaddr  = 0U;
    DhcpLease lease;

    buffer[239U] = 0x64U;

    TEST_ASSERT_FALSE(DhcpPacket::parse(buffer, size, XID, MAC, msgType, yiaddr, lease));
}

/**
 * Test an option, whose length runs past the packet end, and other malformed packets.
 */
static void testParseRejectsTruncatedOption()
{
    const uint8_t options[] = { 51U, 4U, 0U, 1U }; /* Only 2 of 4 value bytes. */
    uint8_t       buffer[300U];
    size_t        size    = buildReply(buffer, DhcpMsg::OFFER, options, sizeof(options));
    uint8_t       msgType = 0U;
    uint32_t      yiaddr  = 0U;
    DhcpLease     lease;

    /* The end option is taken as option value, so the option runs past the end. */
    TEST_ASSERT_FALSE(DhcpPacket::parse(buffer, size - 1U, XID, MAC, msgType, yiaddr, lease));

    /* Too small for a header. */
    TEST_ASSERT_FALSE(DhcpPacket::parse(buffer, 239U, XID, MAC, msgType, yiaddr, lease));

    /* Missing message type option. */
    buffer[240U] = 0U;
    buffer[241U] = 0U;
    buffer[242U] = 0U;
    TEST_ASSERT_FALSE(DhcpPacket::parse(buffer, 243U, XID, MAC, msgType, yiaddr, lease));

    /* Wrong op (BOOTREQUEST). */
    size       = buildReply(buffer, DhcpMsg::OFFER, nullptr, 0U);
    buffer[0U] = 1U;
    TEST_ASSERT_FALSE(DhcpPacket::parse(buffer, size, XID, MAC, msgType, yiaddr, lease));
}

/**
 * Test a NAK.
 */
static void testParseNak()
{
    uint8_t   buffer[300U];
    size_t    size    = buildReply(buffer, DhcpMsg::NAK, nullptr, 0U);
    uint8_t   msgType = 0U;
    uint32_t  yiaddr  = 0U;
    DhcpLease lease;

    TEST_ASSERT_TRUE(DhcpPacket::parse(buffer, size, XID, MAC, msgType, yiaddr, lease));
    TEST_ASSERT_EQUAL_UINT8(DhcpMsg::NAK, msgType);
}
