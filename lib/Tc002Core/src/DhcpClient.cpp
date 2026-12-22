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
 * @file   DhcpClient.cpp
 * @brief  DHCP client state machine
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "DhcpClient.h"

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

/** Broadcast address in host byte order. */
static const uint32_t BROADCAST_IP        = 0xFFFFFFFFUL;

/** First retransmission interval in milliseconds. It doubles with every transmission. */
static const uint32_t BACKOFF_BASE_MS     = 4000UL;

/** Maximum doubling steps: 4 s, 8 s, 16 s, 32 s, 64 s and then it stays at 64 s. */
static const uint8_t BACKOFF_MAX_SHIFT    = 4U;

/** Number of REQUEST transmissions in REQUESTING, after the last one with its wait time, the client gives up. */
static const uint8_t REQUESTING_MAX_SENDS = 5U;

/** Maximum retransmission interval in RENEWING and REBINDING in milliseconds. */
static const uint32_t LEASE_RETRY_MAX_MS  = 60000UL;

/** Minimum retransmission interval in RENEWING and REBINDING in milliseconds. */
static const uint32_t LEASE_RETRY_MIN_MS  = 1000UL;

/** Maximum number of packets read per process() call. */
static const uint8_t MAX_PACKETS_PER_CALL = 8U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

DhcpClient::DhcpClient(IUdpPort& port) :
    m_port(port),
    m_state(STATE_STOPPED),
    m_mac(),
    m_hostname(),
    m_xid(0U),
    m_offer(),
    m_lease(),
    m_hasLease(false),
    m_boundMs(0U),
    m_lastTxMs(0U),
    m_waitMs(0U),
    m_txCount(0U),
    m_sendNow(false),
    m_events(),
    m_eventCount(0U)
{
    memset(&m_offer, 0, sizeof(m_offer));
    memset(&m_lease, 0, sizeof(m_lease));
}

void DhcpClient::start(const uint8_t mac[6], const char* hostname, uint32_t xid, uint32_t nowMs)
{
    (void)nowMs;

    loseLease();

    memcpy(m_mac, mac, sizeof(m_mac));
    memset(m_hostname, 0, sizeof(m_hostname));
    if (nullptr != hostname)
    {
        strncpy(m_hostname, hostname, MAX_HOSTNAME_LEN);
    }

    m_xid     = xid;
    m_state   = STATE_SELECTING;
    m_txCount = 0U;
    m_sendNow = true;
    memset(&m_offer, 0, sizeof(m_offer));
}

void DhcpClient::stop()
{
    loseLease();

    m_state   = STATE_STOPPED;
    m_sendNow = false;
}

void DhcpClient::process(uint32_t nowMs)
{
    if (STATE_STOPPED != m_state)
    {
        receivePackets(nowMs);
        handleTimers(nowMs);
    }
}

bool DhcpClient::takeLeaseEvent(bool& isGained)
{
    bool isAvailable = false;

    if (0U < m_eventCount)
    {
        isGained = m_events[0U];

        for (size_t idx = 1U; idx < m_eventCount; ++idx)
        {
            m_events[idx - 1U] = m_events[idx];
        }

        --m_eventCount;
        isAvailable = true;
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
 * Read all pending packets without waiting and handle them.
 *
 * @param[in] nowMs Current time in milliseconds
 */
void DhcpClient::receivePackets(uint32_t nowMs)
{
    uint8_t buffer[DhcpPacket::MAX_SIZE];
    bool    isDone = false;

    for (uint8_t count = 0U; (count < MAX_PACKETS_PER_CALL) && (false == isDone); ++count)
    {
        uint32_t srcIp   = 0U;
        uint16_t srcPort = 0U;
        size_t   size    = m_port.receive(buffer, sizeof(buffer), srcIp, srcPort, 0U);

        if (0U == size)
        {
            isDone = true;
        }
        else
        {
            uint8_t   msgType = 0U;
            uint32_t  yiaddr  = 0U;
            DhcpLease lease;

            memset(&lease, 0, sizeof(lease));

            if (true == DhcpPacket::parse(buffer, size, m_xid, m_mac, msgType, yiaddr, lease))
            {
                handlePacket(msgType, yiaddr, lease, srcIp, nowMs);
            }
        }
    }
}

/**
 * Handle a valid server packet depending on the state.
 *
 * @param[in] msgType   Message type
 * @param[in] yiaddr    Your IP address
 * @param[in] lease     Lease parameters
 * @param[in] srcIp     Source IP address of the packet
 * @param[in] nowMs     Current time in milliseconds
 */
void DhcpClient::handlePacket(uint8_t msgType, uint32_t yiaddr, const DhcpLease& lease, uint32_t srcIp, uint32_t nowMs)
{
    DhcpLease parsed = lease;

    /* Without server identifier option, the packet source is the server. */
    if (0U == parsed.serverId)
    {
        parsed.serverId = srcIp;
    }

    switch (m_state)
    {
    case STATE_SELECTING:
        if ((DhcpMsg::OFFER == msgType) && (0U != yiaddr))
        {
            m_offer   = parsed;
            m_state   = STATE_REQUESTING;
            m_txCount = 0U;
            m_sendNow = true;
        }
        break;

    case STATE_REQUESTING:
    case STATE_RENEWING:
    case STATE_REBINDING:
        if (DhcpMsg::ACK == msgType)
        {
            if ((0U != parsed.ip) && (0U != parsed.leaseTimeS))
            {
                onAck(parsed, nowMs);
            }
        }
        else if (DhcpMsg::NAK == msgType)
        {
            loseLease();
            restartSelecting();
        }
        else
        {
            /* Ignore. */
            ;
        }
        break;

    case STATE_STOPPED:
    case STATE_BOUND:
    default:
        /* Ignore. */
        break;
    }
}

/**
 * Handle retransmissions, T1, T2 and the lease expiry.
 *
 * @param[in] nowMs Current time in milliseconds
 */
void DhcpClient::handleTimers(uint32_t nowMs)
{
    const bool isDue = ((nowMs - m_lastTxMs) >= m_waitMs);

    switch (m_state)
    {
    case STATE_SELECTING:
        if ((true == m_sendNow) || (true == isDue))
        {
            sendDiscover(nowMs);
        }
        break;

    case STATE_REQUESTING:
        if ((false == m_sendNow) && (true == isDue) && (REQUESTING_MAX_SENDS <= m_txCount))
        {
            /* No ACK after the last back-off step, start over. */
            restartSelecting();
            sendDiscover(nowMs);
        }
        else if ((true == m_sendNow) || (true == isDue))
        {
            sendRequest(nowMs);
        }
        else
        {
            /* Wait. */
            ;
        }
        break;

    case STATE_BOUND:
    case STATE_RENEWING:
    case STATE_REBINDING:
        handleLeaseTimers(nowMs);
        break;

    case STATE_STOPPED:
    default:
        break;
    }
}

/**
 * Handle the timers of a held lease. All times are relative to the bound time.
 *
 * @param[in] nowMs Current time in milliseconds
 */
void DhcpClient::handleLeaseTimers(uint32_t nowMs)
{
    const uint32_t elapsedMs = nowMs - m_boundMs;

    if (elapsedMs >= (m_lease.leaseTimeS * 1000UL))
    {
        loseLease();
        restartSelecting();
        sendDiscover(nowMs);
    }
    else if ((STATE_REBINDING != m_state) && (elapsedMs >= (m_lease.t2S * 1000UL)))
    {
        m_state   = STATE_REBINDING;
        m_txCount = 0U;
        sendRequest(nowMs);
    }
    else if ((STATE_BOUND == m_state) && (elapsedMs >= (m_lease.t1S * 1000UL)))
    {
        m_state   = STATE_RENEWING;
        m_txCount = 0U;
        sendRequest(nowMs);
    }
    else if ((STATE_BOUND != m_state) && ((nowMs - m_lastTxMs) >= m_waitMs))
    {
        sendRequest(nowMs);
    }
    else
    {
        /* Wait. */
        ;
    }
}

/**
 * Take over the lease of an ACK. The timers are derived from the bound time. If the server
 * provides no T1 and T2, they are lease / 2 and lease * 7 / 8. All times are capped and
 * kept in the order T1 <= T2 <= lease.
 *
 * @param[in] lease Lease of the ACK
 * @param[in] nowMs Current time in milliseconds
 */
void DhcpClient::onAck(const DhcpLease& lease, uint32_t nowMs)
{
    DhcpLease  effective = lease;
    const bool isNew     = ((false == m_hasLease) || (m_lease.ip != lease.ip));

    if (MAX_LEASE_TIME_S < effective.leaseTimeS)
    {
        effective.leaseTimeS = MAX_LEASE_TIME_S;
    }

    if ((0U == effective.t2S) || (effective.leaseTimeS < effective.t2S))
    {
        effective.t2S = (effective.leaseTimeS * 7U) / 8U;
    }

    if (0U == effective.t1S)
    {
        effective.t1S = effective.leaseTimeS / 2U;
    }

    if (effective.t2S < effective.t1S)
    {
        effective.t1S = effective.t2S;
    }

    m_lease    = effective;
    m_hasLease = true;
    m_boundMs  = nowMs;
    m_state    = STATE_BOUND;
    m_txCount  = 0U;
    m_sendNow  = false;

    if (true == isNew)
    {
        pushEvent(true);
    }
}

/**
 * Go back to SELECTING with a new transaction id. The DISCOVER is sent at once by the timer handling.
 */
void DhcpClient::restartSelecting()
{
    ++m_xid;
    m_state   = STATE_SELECTING;
    m_txCount = 0U;
    m_sendNow = true;
    memset(&m_offer, 0, sizeof(m_offer));
}

/**
 * Drop the lease, if one is held, and report it as lost.
 */
void DhcpClient::loseLease()
{
    if (true == m_hasLease)
    {
        memset(&m_lease, 0, sizeof(m_lease));
        m_hasLease = false;
        pushEvent(false);
    }
}

/**
 * Append a lease event. If the queue is full, the oldest event is dropped.
 *
 * @param[in] isGained  true: lease gained, false: lease lost
 */
void DhcpClient::pushEvent(bool isGained)
{
    if (EVENT_QUEUE_SIZE <= m_eventCount)
    {
        for (size_t idx = 1U; idx < m_eventCount; ++idx)
        {
            m_events[idx - 1U] = m_events[idx];
        }

        --m_eventCount;
    }

    m_events[m_eventCount] = isGained;
    ++m_eventCount;
}

/**
 * Build and send a client packet.
 *
 * @param[in] msgType       Message type
 * @param[in] ciaddr        Client IP address, 0 if not bound
 * @param[in] requestedIp   Requested IP address option, omitted if 0
 * @param[in] serverId      Server identifier option, omitted if 0
 * @param[in] dstIp         Destination IP address
 */
void DhcpClient::send(uint8_t msgType, uint32_t ciaddr, uint32_t requestedIp, uint32_t serverId, uint32_t dstIp)
{
    uint8_t      buffer[DhcpPacket::MAX_SIZE];
    const size_t size = DhcpPacket::build(msgType, m_xid, m_mac, ciaddr, requestedIp, serverId, m_hostname, buffer, sizeof(buffer));

    if (0U < size)
    {
        /* A failed transmission is handled by the retransmission. */
        (void)m_port.send(buffer, size, dstIp, DhcpPacket::SERVER_PORT);
    }
}

/**
 * Send a DISCOVER broadcast and schedule the retransmission.
 *
 * @param[in] nowMs Current time in milliseconds
 */
void DhcpClient::sendDiscover(uint32_t nowMs)
{
    send(DhcpMsg::DISCOVER, 0U, 0U, 0U, BROADCAST_IP);

    m_lastTxMs = nowMs;
    m_sendNow  = false;

    if (UINT8_MAX > m_txCount)
    {
        ++m_txCount;
    }

    setBackoffWait();
}

/**
 * Send a REQUEST depending on the state and schedule the retransmission.
 *
 * REQUESTING: Broadcast with requested IP address and server identifier.
 * RENEWING:   Unicast to the server, ciaddr set.
 * REBINDING:  Broadcast, ciaddr set.
 *
 * @param[in] nowMs Current time in milliseconds
 */
void DhcpClient::sendRequest(uint32_t nowMs)
{
    m_lastTxMs = nowMs;
    m_sendNow  = false;

    if (UINT8_MAX > m_txCount)
    {
        ++m_txCount;
    }

    if (STATE_REQUESTING == m_state)
    {
        send(DhcpMsg::REQUEST, 0U, m_offer.ip, m_offer.serverId, BROADCAST_IP);
        setBackoffWait();
    }
    else
    {
        const uint32_t dstIp = ((STATE_RENEWING == m_state) && (0U != m_lease.serverId)) ? m_lease.serverId : BROADCAST_IP;

        send(DhcpMsg::REQUEST, m_lease.ip, 0U, 0U, dstIp);
        setLeaseRetryWait(nowMs);
    }
}

/**
 * Set the wait time after a transmission in SELECTING and REQUESTING: 4 s, 8 s, 16 s, 32 s, 64 s,
 * then it stays at 64 s. It depends on the number of transmissions.
 */
void DhcpClient::setBackoffWait()
{
    uint8_t shift = (0U < m_txCount) ? static_cast<uint8_t>(m_txCount - 1U) : 0U;

    if (BACKOFF_MAX_SHIFT < shift)
    {
        shift = BACKOFF_MAX_SHIFT;
    }

    m_waitMs = BACKOFF_BASE_MS << shift;
}

/**
 * Set the wait time after a transmission in RENEWING and REBINDING. It is 60 s or half of
 * the remaining time to the next deadline (T2 in RENEWING, expiry in REBINDING) if that is
 * shorter, but at least 1 s.
 *
 * @param[in] nowMs Current time in milliseconds
 */
void DhcpClient::setLeaseRetryWait(uint32_t nowMs)
{
    const uint32_t elapsedMs   = nowMs - m_boundMs;
    const uint32_t deadlineMs  = ((STATE_RENEWING == m_state) ? m_lease.t2S : m_lease.leaseTimeS) * 1000UL;
    const uint32_t remainingMs = (deadlineMs > elapsedMs) ? (deadlineMs - elapsedMs) : 0U;
    uint32_t       waitMs      = remainingMs / 2U;

    if (LEASE_RETRY_MAX_MS < waitMs)
    {
        waitMs = LEASE_RETRY_MAX_MS;
    }

    if (LEASE_RETRY_MIN_MS > waitMs)
    {
        waitMs = LEASE_RETRY_MIN_MS;
    }

    m_waitMs = waitMs;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
