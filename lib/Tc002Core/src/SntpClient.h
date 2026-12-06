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
 * @file   SntpClient.h
 * @brief  SNTP client (NTPv4 client mode)
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef SNTP_CLIENT_H
#define SNTP_CLIENT_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <stddef.h>

#include "Tc002Io.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * SNTP client (RFC 4330) for an IPv4 interface. It is a polled state machine without
 * own thread. The caller has to call process() periodically.
 *
 * The caller provides the NTP-format transmit timestamp, derived from its current system time.
 * The server echoes it as origin timestamp, which is used to match a reply to its request.
 *
 * All time arithmetic is wrap-safe unsigned (milliseconds, uint32_t).
 */
class SntpClient
{
public:

    /** Time to wait for a reply in milliseconds. */
    static constexpr uint32_t REPLY_TIMEOUT_MS  = 5000U;

    /** Time between two successful synchronizations in milliseconds (2 hours). */
    static constexpr uint32_t SYNC_INTERVAL_MS  = 7200000U;

    /** Time to the next request after a failure in milliseconds. */
    static constexpr uint32_t RETRY_INTERVAL_MS = 60000U;

    /**
     * Constructs the client in stopped state.
     *
     * @param[in] port  UDP port. It must outlive the client.
     */
    explicit SntpClient(IUdpPort& port);

    /**
     * Destroys the client.
     */
    ~SntpClient()
    {
    }

    /**
     * Start (or restart) the client. The first request is sent immediately.
     *
     * @param[in] serverIp      Server IP address in host byte order
     * @param[in] nowMs         Current time in milliseconds
     * @param[in] txTimestamp   NTP-format transmit timestamp (seconds since 1900 in the upper 32 bits)
     */
    void start(uint32_t serverIp, uint32_t nowMs, uint64_t txTimestamp);

    /**
     * Stop the client. It sends nothing anymore. A pending time is dropped.
     */
    void stop();

    /**
     * Read all pending packets (without waiting) and handle the timers.
     *
     * @param[in] nowMs         Current time in milliseconds
     * @param[in] txTimestamp   NTP-format transmit timestamp, used if a request is sent
     */
    void process(uint32_t nowMs, uint64_t txTimestamp);

    /**
     * Take the time of the last valid reply. It is available once.
     *
     * @param[out] unixSec  Unix time in seconds
     * @param[out] usec     Microseconds
     *
     * @return If a time was pending, it returns true otherwise false.
     */
    bool takeTime(int64_t& unixSec, uint32_t& usec);

    /**
     * Did the last request fail (timeout or rejected reply)? It stays true until the next success.
     *
     * @return If failed, it returns true otherwise false.
     */
    bool hasFailed() const
    {
        return m_hasFailed;
    }

private:

    /** Client state. */
    enum State
    {
        STATE_STOPPED = 0, /**< Not running, nothing is sent. */
        STATE_WAITING,     /**< Request is sent, waiting for the reply. */
        STATE_IDLE         /**< Waiting for the next request. */
    };

    IUdpPort& m_port;      /**< UDP port */
    State     m_state;     /**< Current state */
    uint32_t  m_serverIp;  /**< Server IP address */
    uint64_t  m_txTs;      /**< Transmit timestamp of the pending request */
    uint32_t  m_refMs;     /**< Reference time of the current wait */
    uint32_t  m_waitMs;    /**< Wait time after the reference time */
    bool      m_hasFailed; /**< Did the last request fail? */
    bool      m_hasTime;   /**< Is a time pending? */
    int64_t   m_unixSec;   /**< Pending unix time in seconds */
    uint32_t  m_usec;      /**< Pending microseconds */

    SntpClient();
    SntpClient(const SntpClient& client);
    SntpClient& operator=(const SntpClient& client);

    void        receivePackets(uint32_t nowMs);
    bool        handleReply(const uint8_t* buffer, size_t size, uint32_t nowMs);
    void        sendRequest(uint32_t nowMs, uint64_t txTimestamp);
    void        finish(uint32_t refMs, uint32_t waitMs);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* SNTP_CLIENT_H */

/** @} */
