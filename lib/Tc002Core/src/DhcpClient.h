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
 * @file   DhcpClient.h
 * @brief  DHCP client state machine
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef DHCP_CLIENT_H
#define DHCP_CLIENT_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <stddef.h>

#include "DhcpPacket.h"
#include "Tc002Io.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * DHCP client (RFC 2131) for an IPv4 interface. It is a polled state machine without
 * own thread. The caller has to call process() periodically.
 *
 * All time arithmetic is wrap-safe unsigned (milliseconds, uint32_t). Lease timers are
 * limited to MAX_LEASE_TIME_S, so a lease timer never exceeds half of the counter range.
 */
class DhcpClient
{
public:

    /**
     * Client state.
     */
    enum State
    {
        STATE_STOPPED = 0, /**< Not running, nothing is sent. */
        STATE_SELECTING,   /**< DISCOVER is sent, waiting for an OFFER. */
        STATE_REQUESTING,  /**< REQUEST is sent, waiting for an ACK. */
        STATE_BOUND,       /**< Lease is valid, waiting for T1. */
        STATE_RENEWING,    /**< T1 elapsed, REQUEST is sent unicast to the server. */
        STATE_REBINDING    /**< T2 elapsed, REQUEST is broadcast. */
    };

    /** Maximum lease, T1 and T2 time in seconds (about 23 days). Longer times are capped. */
    static constexpr uint32_t MAX_LEASE_TIME_S = 2000000UL;

    /**
     * Constructs the client in stopped state.
     *
     * @param[in] port  UDP port bound to the DHCP client port. It must outlive the client.
     */
    explicit DhcpClient(IUdpPort& port);

    /**
     * Destroys the client.
     */
    ~DhcpClient()
    {
    }

    /**
     * Start (or restart) the client. The first DISCOVER is sent by the next process() call.
     * If a lease is held, it is reported as lost.
     *
     * @param[in] mac       Hardware address (6 bytes)
     * @param[in] hostname  Hostname option, may be nullptr. It is truncated to fit.
     * @param[in] xid       Initial transaction id
     * @param[in] nowMs     Current time in milliseconds
     */
    void start(const uint8_t mac[6], const char* hostname, uint32_t xid, uint32_t nowMs);

    /**
     * Stop the client. It sends nothing anymore. If a lease is held, it is reported as lost.
     */
    void stop();

    /**
     * Read all pending packets (without waiting) and handle the timers.
     *
     * @param[in] nowMs Current time in milliseconds
     */
    void process(uint32_t nowMs);

    /**
     * Get the current state.
     *
     * @return State
     */
    State getState() const
    {
        return m_state;
    }

    /**
     * Is a lease held? This is the case in the states BOUND, RENEWING and REBINDING, because
     * the address is valid until the lease expires.
     *
     * @return If a lease is held, it returns true otherwise false.
     */
    bool isBound() const
    {
        return m_hasLease;
    }

    /**
     * Get the lease. The IP address, T1 and T2 are the effective values, which are
     * derived from the lease time if the server provided none. It is all zero without a lease.
     *
     * @return Lease
     */
    const DhcpLease& getLease() const
    {
        return m_lease;
    }

    /**
     * Take the oldest pending lease event. An event is created when a lease is gained
     * (first ACK) or lost (expiry, NAK, stop, restart). A renewal ACK with the same IP address
     * is no event. An ACK with a different IP address is reported as one "gained" event
     * with the new lease, the implicit loss of the old one is not reported separately.
     *
     * @param[out] isGained true: lease gained, false: lease lost
     *
     * @return If an event was pending, it returns true otherwise false.
     */
    bool takeLeaseEvent(bool& isGained);

private:

    /** Maximum number of pending lease events. If it overflows, the oldest is dropped. */
    static constexpr size_t EVENT_QUEUE_SIZE = 4U;

    /** Maximum hostname length without terminator. */
    static constexpr size_t MAX_HOSTNAME_LEN = 63U;

    IUdpPort&               m_port;                            /**< UDP port */
    State                   m_state;                           /**< Current state */
    uint8_t                 m_mac[6U];                         /**< Hardware address */
    char                    m_hostname[MAX_HOSTNAME_LEN + 1U]; /**< Hostname */
    uint32_t                m_xid;                             /**< Transaction id */
    DhcpLease               m_offer;                           /**< Accepted offer */
    DhcpLease               m_lease;                           /**< Current lease */
    bool                    m_hasLease;                        /**< Is a lease held? */
    uint32_t                m_boundMs;                         /**< Time of the ACK */
    uint32_t                m_lastTxMs;                        /**< Time of the last transmission */
    uint32_t                m_waitMs;                          /**< Time to wait after the last transmission */
    uint8_t                 m_txCount;                         /**< Transmissions in the current state */
    bool                    m_sendNow;                         /**< Transmit with the next process() call */
    bool                    m_events[EVENT_QUEUE_SIZE];        /**< Pending lease events (true: gained) */
    size_t                  m_eventCount;                      /**< Number of pending lease events */

    DhcpClient();
    DhcpClient(const DhcpClient& client);
    DhcpClient& operator=(const DhcpClient& client);

    void        receivePackets(uint32_t nowMs);
    void        handlePacket(uint8_t msgType, uint32_t yiaddr, const DhcpLease& lease, uint32_t srcIp, uint32_t nowMs);
    void        handleTimers(uint32_t nowMs);
    void        handleLeaseTimers(uint32_t nowMs);
    void        onAck(const DhcpLease& lease, uint32_t nowMs);
    void        restartSelecting();
    void        loseLease();
    void        pushEvent(bool isGained);
    void        send(uint8_t msgType, uint32_t ciaddr, uint32_t requestedIp, uint32_t serverId, uint32_t dstIp);
    void        sendDiscover(uint32_t nowMs);
    void        sendRequest(uint32_t nowMs);
    void        setBackoffWait();
    void        setLeaseRetryWait(uint32_t nowMs);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* DHCP_CLIENT_H */

/** @} */
