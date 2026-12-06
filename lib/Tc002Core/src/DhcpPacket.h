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
 * @file   DhcpPacket.h
 * @brief  DHCP packet builder and parser
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef DHCP_PACKET_H
#define DHCP_PACKET_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <stddef.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * DHCP lease parameters. IP addresses are in host byte order. A value of 0 means not present.
 */
struct DhcpLease
{
    uint32_t ip;         /**< Leased IP address */
    uint32_t netmask;    /**< Subnet mask */
    uint32_t router;     /**< First router */
    uint32_t dns;        /**< First DNS server */
    uint32_t serverId;   /**< DHCP server identifier */
    uint32_t leaseTimeS; /**< Lease time in seconds */
    uint32_t t1S;        /**< Renewal time in seconds */
    uint32_t t2S;        /**< Rebinding time in seconds */
};

/**
 * DHCP message types (option 53).
 */
namespace DhcpMsg
{
constexpr uint8_t DISCOVER = 1U; /**< DHCPDISCOVER */
constexpr uint8_t OFFER    = 2U; /**< DHCPOFFER */
constexpr uint8_t REQUEST  = 3U; /**< DHCPREQUEST */
constexpr uint8_t ACK      = 5U; /**< DHCPACK */
constexpr uint8_t NAK      = 6U; /**< DHCPNAK */
} // namespace DhcpMsg

/**
 * Builds and parses DHCP (RFC 2131) packets of an IPv4 client over Ethernet.
 */
class DhcpPacket
{
public:

    /** Maximum packet size in bytes. */
    static constexpr size_t MAX_SIZE      = 576U;

    /** UDP port of the DHCP client. */
    static constexpr uint16_t CLIENT_PORT = 68U;

    /** UDP port of the DHCP server. */
    static constexpr uint16_t SERVER_PORT = 67U;

    /**
     * Build a client packet. The broadcast flag is set.
     *
     * @param[in]  msgType      Message type, see DhcpMsg
     * @param[in]  xid          Transaction id
     * @param[in]  mac          Client hardware address (6 bytes)
     * @param[in]  ciaddr       Client IP address (host byte order), 0 if not bound
     * @param[in]  requestedIp  Requested IP address option (host byte order), omitted if 0
     * @param[in]  serverId     Server identifier option (host byte order), omitted if 0
     * @param[in]  hostname     Hostname option, omitted if nullptr or empty
     * @param[out] buffer       Packet buffer
     * @param[in]  size         Packet buffer size in bytes
     *
     * @return Packet size in bytes. If the buffer is too small, it returns 0.
     */
    static size_t build(uint8_t msgType, uint32_t xid, const uint8_t mac[6], uint32_t ciaddr, uint32_t requestedIp, uint32_t serverId, const char* hostname, uint8_t* buffer, size_t size);

    /**
     * Parse a server packet. The outputs are only modified on success.
     *
     * @param[in]  data     Packet
     * @param[in]  size     Packet size in bytes
     * @param[in]  xid      Expected transaction id
     * @param[in]  mac      Expected client hardware address (6 bytes)
     * @param[out] msgType  Message type, see DhcpMsg
     * @param[out] yiaddr   Your IP address (host byte order)
     * @param[out] lease    Lease parameters
     *
     * @return If the packet is a valid reply to the client, it returns true otherwise false.
     */
    static bool parse(const uint8_t* data, size_t size, uint32_t xid, const uint8_t mac[6], uint8_t& msgType, uint32_t& yiaddr, DhcpLease& lease);

private:

    DhcpPacket();
    ~DhcpPacket();
    DhcpPacket(const DhcpPacket& packet);
    DhcpPacket& operator=(const DhcpPacket& packet);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* DHCP_PACKET_H */

/** @} */
