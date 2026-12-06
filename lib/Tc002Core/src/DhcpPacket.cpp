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
 * @file   DhcpPacket.cpp
 * @brief  DHCP packet builder and parser
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "DhcpPacket.h"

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

static void     putU32(uint8_t* dst, uint32_t value);
static uint32_t getU32(const uint8_t* src);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Offset of the client hardware address. */
static const size_t OFFSET_CHADDR   = 28U;

/** Offset of the magic cookie. */
static const size_t OFFSET_COOKIE   = 236U;

/** Offset of the first option. */
static const size_t OFFSET_OPTIONS  = 240U;

/** Option: Pad */
static const uint8_t OPT_PAD        = 0U;

/** Option: Subnet mask */
static const uint8_t OPT_NETMASK    = 1U;

/** Option: Router */
static const uint8_t OPT_ROUTER     = 3U;

/** Option: Domain name server */
static const uint8_t OPT_DNS        = 6U;

/** Option: Hostname */
static const uint8_t OPT_HOSTNAME   = 12U;

/** Option: Requested IP address */
static const uint8_t OPT_REQ_IP     = 50U;

/** Option: Lease time */
static const uint8_t OPT_LEASE_TIME = 51U;

/** Option: Message type */
static const uint8_t OPT_MSG_TYPE   = 53U;

/** Option: Server identifier */
static const uint8_t OPT_SERVER_ID  = 54U;

/** Option: Parameter request list */
static const uint8_t OPT_PARAM_LIST = 55U;

/** Option: Renewal time (T1) */
static const uint8_t OPT_T1         = 58U;

/** Option: Rebinding time (T2) */
static const uint8_t OPT_T2         = 59U;

/** Option: End */
static const uint8_t OPT_END        = 255U;

/** Parameters requested from the server (option 55). */
static const uint8_t PARAM_LIST[]   = { OPT_NETMASK, OPT_ROUTER, OPT_DNS, OPT_LEASE_TIME, OPT_T1, OPT_T2 };

/** Magic cookie. */
static const uint8_t COOKIE[]       = { 0x63U, 0x82U, 0x53U, 0x63U };

/******************************************************************************
 * Public Methods
 *****************************************************************************/

size_t DhcpPacket::build(uint8_t msgType, uint32_t xid, const uint8_t mac[6], uint32_t ciaddr, uint32_t requestedIp, uint32_t serverId, const char* hostname, uint8_t* buffer, size_t size)
{
    size_t packetSize = 0U;

    if ((nullptr != buffer) && (nullptr != mac))
    {
        size_t hostnameLen = 0U;
        size_t needed      = OFFSET_OPTIONS + 3U + (2U + sizeof(PARAM_LIST)) + 1U;

        if (nullptr != hostname)
        {
            hostnameLen = strlen(hostname);
        }

        if (0U < hostnameLen)
        {
            needed += 2U + hostnameLen;
        }

        if (0U != requestedIp)
        {
            needed += 6U;
        }

        if (0U != serverId)
        {
            needed += 6U;
        }

        /* The length of an option is limited to one byte. */
        if ((needed <= size) && (255U >= hostnameLen))
        {
            size_t idx = OFFSET_OPTIONS;

            memset(buffer, 0, OFFSET_OPTIONS);

            buffer[0U] = 1U; /* op: BOOTREQUEST */
            buffer[1U] = 1U; /* htype: Ethernet */
            buffer[2U] = 6U; /* hlen */
            putU32(&buffer[4U], xid);
            buffer[10U] = 0x80U; /* flags: broadcast */
            putU32(&buffer[12U], ciaddr);
            memcpy(&buffer[OFFSET_CHADDR], mac, 6U);
            memcpy(&buffer[OFFSET_COOKIE], COOKIE, sizeof(COOKIE));

            buffer[idx++] = OPT_MSG_TYPE;
            buffer[idx++] = 1U;
            buffer[idx++] = msgType;

            buffer[idx++] = OPT_PARAM_LIST;
            buffer[idx++] = static_cast<uint8_t>(sizeof(PARAM_LIST));
            memcpy(&buffer[idx], PARAM_LIST, sizeof(PARAM_LIST));
            idx += sizeof(PARAM_LIST);

            if (0U < hostnameLen)
            {
                buffer[idx++] = OPT_HOSTNAME;
                buffer[idx++] = static_cast<uint8_t>(hostnameLen);
                memcpy(&buffer[idx], hostname, hostnameLen);
                idx += hostnameLen;
            }

            if (0U != requestedIp)
            {
                buffer[idx++] = OPT_REQ_IP;
                buffer[idx++] = 4U;
                putU32(&buffer[idx], requestedIp);
                idx += 4U;
            }

            if (0U != serverId)
            {
                buffer[idx++] = OPT_SERVER_ID;
                buffer[idx++] = 4U;
                putU32(&buffer[idx], serverId);
                idx += 4U;
            }

            buffer[idx++] = OPT_END;
            packetSize    = idx;
        }
    }

    return packetSize;
}

bool DhcpPacket::parse(const uint8_t* data, size_t size, uint32_t xid, const uint8_t mac[6], uint8_t& msgType, uint32_t& yiaddr, DhcpLease& lease)
{
    bool isValid = false;

    if ((nullptr != data) && (nullptr != mac) && (OFFSET_OPTIONS <= size) && (2U == data[0U]) &&
        (xid == getU32(&data[4U])) && (0 == memcmp(&data[OFFSET_CHADDR], mac, 6U)) &&
        (0 == memcmp(&data[OFFSET_COOKIE], COOKIE, sizeof(COOKIE))))
    {
        DhcpLease parsed;
        uint8_t   type    = 0U;
        size_t    idx     = OFFSET_OPTIONS;
        bool      isError = false;
        bool      isEnd   = false;

        memset(&parsed, 0, sizeof(parsed));

        while ((false == isEnd) && (false == isError) && (idx < size))
        {
            const uint8_t code = data[idx];

            ++idx;

            if (OPT_END == code)
            {
                isEnd = true;
            }
            else if (OPT_PAD != code)
            {
                if (idx >= size)
                {
                    isError = true;
                }
                else
                {
                    const size_t len = data[idx];

                    ++idx;

                    if ((idx + len) > size)
                    {
                        isError = true;
                    }
                    else
                    {
                        const uint8_t* value = &data[idx];

                        switch (code)
                        {
                        case OPT_MSG_TYPE:
                            if (1U <= len)
                            {
                                type = value[0U];
                            }
                            break;

                        case OPT_NETMASK:
                            if (4U <= len)
                            {
                                parsed.netmask = getU32(value);
                            }
                            break;

                        case OPT_ROUTER:
                            if (4U <= len)
                            {
                                parsed.router = getU32(value);
                            }
                            break;

                        case OPT_DNS:
                            if (4U <= len)
                            {
                                parsed.dns = getU32(value);
                            }
                            break;

                        case OPT_LEASE_TIME:
                            if (4U <= len)
                            {
                                parsed.leaseTimeS = getU32(value);
                            }
                            break;

                        case OPT_SERVER_ID:
                            if (4U <= len)
                            {
                                parsed.serverId = getU32(value);
                            }
                            break;

                        case OPT_T1:
                            if (4U <= len)
                            {
                                parsed.t1S = getU32(value);
                            }
                            break;

                        case OPT_T2:
                            if (4U <= len)
                            {
                                parsed.t2S = getU32(value);
                            }
                            break;

                        default:
                            break;
                        }

                        idx += len;
                    }
                }
            }
            else
            {
                /* Pad option, nothing to do. */
                ;
            }
        }

        if ((false == isError) && (0U != type))
        {
            parsed.ip = getU32(&data[16U]);
            yiaddr    = parsed.ip;
            msgType   = type;
            lease     = parsed;
            isValid   = true;
        }
    }

    return isValid;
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

/**
 * Write a 32 bit value in big-endian byte order.
 *
 * @param[out] dst      Destination (4 bytes)
 * @param[in]  value    Value in host byte order
 */
static void putU32(uint8_t* dst, uint32_t value)
{
    dst[0U] = static_cast<uint8_t>(value >> 24U);
    dst[1U] = static_cast<uint8_t>(value >> 16U);
    dst[2U] = static_cast<uint8_t>(value >> 8U);
    dst[3U] = static_cast<uint8_t>(value);
}

/**
 * Read a 32 bit value in big-endian byte order.
 *
 * @param[in] src   Source (4 bytes)
 *
 * @return Value in host byte order
 */
static uint32_t getU32(const uint8_t* src)
{
    return (static_cast<uint32_t>(src[0U]) << 24U) | (static_cast<uint32_t>(src[1U]) << 16U) |
           (static_cast<uint32_t>(src[2U]) << 8U) | static_cast<uint32_t>(src[3U]);
}
