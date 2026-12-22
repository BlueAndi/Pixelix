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
 * @file   SntpClient.cpp
 * @brief  SNTP client (NTPv4 client mode)
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "SntpClient.h"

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

static uint64_t readBe64(const uint8_t* data);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** NTP packet size in bytes. */
static const size_t PACKET_SIZE           = 48U;

/** NTP server port. */
static const uint16_t NTP_PORT            = 123U;

/** First byte of a client request: leap indicator 0, version 4, mode 3 (client). */
static const uint8_t REQUEST_FIRST_BYTE   = 0x23U;

/** Mode of a server reply. */
static const uint8_t MODE_SERVER          = 4U;

/** Maximum valid stratum. */
static const uint8_t MAX_STRATUM          = 15U;

/** Seconds between 1900-01-01 and 1970-01-01. */
static const int64_t NTP_TO_UNIX_OFFSET_S = 2208988800LL;

/** Unix time of 2025-01-01T00:00:00Z. Earlier times are rejected as implausible. */
static const int64_t MIN_UNIX_TIME_S      = 1735689600LL;

/** Offset of the origin timestamp in the packet. */
static const size_t ORIGIN_OFFSET         = 24U;

/** Offset of the transmit timestamp in the packet. */
static const size_t TRANSMIT_OFFSET       = 40U;

/** Maximum number of packets read per process() call. */
static const uint8_t MAX_PACKETS_PER_CALL = 8U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

SntpClient::SntpClient(IUdpPort& port) :
    m_port(port),
    m_state(STATE_STOPPED),
    m_serverIp(0U),
    m_txTs(0U),
    m_refMs(0U),
    m_waitMs(0U),
    m_hasFailed(false),
    m_hasTime(false),
    m_unixSec(0),
    m_usec(0U)
{
}

void SntpClient::start(uint32_t serverIp, uint32_t nowMs, uint64_t txTimestamp)
{
    m_serverIp  = serverIp;
    m_hasFailed = false;
    m_hasTime   = false;

    sendRequest(nowMs, txTimestamp);
}

void SntpClient::stop()
{
    m_state   = STATE_STOPPED;
    m_hasTime = false;
}

void SntpClient::process(uint32_t nowMs, uint64_t txTimestamp)
{
    if (STATE_STOPPED != m_state)
    {
        receivePackets(nowMs);

        if ((STATE_WAITING == m_state) && (REPLY_TIMEOUT_MS <= static_cast<uint32_t>(nowMs - m_refMs)))
        {
            m_hasFailed = true;
            finish(m_refMs + REPLY_TIMEOUT_MS, RETRY_INTERVAL_MS);
        }

        if ((STATE_IDLE == m_state) && (m_waitMs <= static_cast<uint32_t>(nowMs - m_refMs)))
        {
            sendRequest(nowMs, txTimestamp);
        }
    }
}

bool SntpClient::takeTime(int64_t& unixSec, uint32_t& usec)
{
    bool isAvailable = m_hasTime;

    if (true == isAvailable)
    {
        unixSec   = m_unixSec;
        usec      = m_usec;
        m_hasTime = false;
    }

    return isAvailable;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

/**
 * Read all pending packets without waiting and handle them, as long as a reply is awaited.
 *
 * @param[in] nowMs Current time in milliseconds
 */
void SntpClient::receivePackets(uint32_t nowMs)
{
    uint8_t buffer[PACKET_SIZE];
    bool    isDone = false;

    for (uint8_t count = 0U; (count < MAX_PACKETS_PER_CALL) && (false == isDone) && (STATE_WAITING == m_state); ++count)
    {
        uint32_t srcIp   = 0U;
        uint16_t srcPort = 0U;
        size_t   size    = m_port.receive(buffer, sizeof(buffer), srcIp, srcPort, 0U);

        if (0U == size)
        {
            isDone = true;
        }
        else if ((m_serverIp == srcIp) && (NTP_PORT == srcPort))
        {
            (void)handleReply(buffer, size, nowMs);
        }
        else
        {
            /* Not from the server, ignore it. */
        }
    }
}

/**
 * Validate a reply and take over its time. A reply with a foreign origin timestamp is
 * ignored. A reply to the pending request, which is not usable, ends the request as failure.
 *
 * @param[in] buffer    Reply
 * @param[in] size      Reply size in bytes
 * @param[in] nowMs     Current time in milliseconds
 *
 * @return If the reply was accepted, it returns true otherwise false.
 */
bool SntpClient::handleReply(const uint8_t* buffer, size_t size, uint32_t nowMs)
{
    bool isAccepted = false;

    if ((PACKET_SIZE <= size) && (m_txTs == readBe64(&buffer[ORIGIN_OFFSET])))
    {
        const uint64_t transmitTs = readBe64(&buffer[TRANSMIT_OFFSET]);
        const int64_t  unixSec    = static_cast<int64_t>(transmitTs >> 32U) - NTP_TO_UNIX_OFFSET_S;
        const uint8_t  mode       = buffer[0U] & 0x07U;
        const uint8_t  stratum    = buffer[1U];

        if ((MODE_SERVER == mode) && (0U < stratum) && (MAX_STRATUM >= stratum) && (MIN_UNIX_TIME_S <= unixSec))
        {
            const uint64_t fraction = transmitTs & 0xFFFFFFFFULL;

            m_unixSec               = unixSec;
            m_usec                  = static_cast<uint32_t>((fraction * 1000000ULL) >> 32U);
            m_hasTime               = true;
            m_hasFailed             = false;
            isAccepted              = true;
            finish(nowMs, SYNC_INTERVAL_MS);
        }
        else
        {
            m_hasFailed = true;
            finish(nowMs, RETRY_INTERVAL_MS);
        }
    }

    return isAccepted;
}

/**
 * Send a request and wait for the reply.
 *
 * @param[in] nowMs         Current time in milliseconds
 * @param[in] txTimestamp   NTP-format transmit timestamp
 */
void SntpClient::sendRequest(uint32_t nowMs, uint64_t txTimestamp)
{
    uint8_t packet[PACKET_SIZE];

    memset(packet, 0, sizeof(packet));
    packet[0U] = REQUEST_FIRST_BYTE;

    for (size_t idx = 0U; idx < 8U; ++idx)
    {
        packet[TRANSMIT_OFFSET + idx] = static_cast<uint8_t>(txTimestamp >> (56U - (8U * idx)));
    }

    m_txTs  = txTimestamp;
    m_state = STATE_WAITING;
    m_refMs = nowMs;

    /* If it is not sent, the timeout handles the retry. */
    (void)m_port.send(packet, sizeof(packet), m_serverIp, NTP_PORT);
}

/**
 * End the current request and wait for the next one.
 *
 * @param[in] refMs     Reference time of the wait
 * @param[in] waitMs    Wait time after the reference time
 */
void SntpClient::finish(uint32_t refMs, uint32_t waitMs)
{
    m_state  = STATE_IDLE;
    m_refMs  = refMs;
    m_waitMs = waitMs;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Read a 64 bit big endian value.
 *
 * @param[in] data  At least 8 bytes
 *
 * @return Value
 */
static uint64_t readBe64(const uint8_t* data)
{
    uint64_t value = 0U;

    for (size_t idx = 0U; idx < 8U; ++idx)
    {
        value = (value << 8U) | static_cast<uint64_t>(data[idx]);
    }

    return value;
}
