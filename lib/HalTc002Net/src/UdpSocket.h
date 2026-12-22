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
 * @file   UdpSocket.h
 * @brief  Linux UDP socket
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef UDP_SOCKET_H
#define UDP_SOCKET_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <stddef.h>
#include <Tc002Io.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * IPv4 UDP socket, optionally bound to a network interface. It is used by
 * one thread at a time.
 */
class UdpSocket : public IUdpPort
{
public:

    /**
     * Constructs the UDP socket. No socket is opened yet.
     */
    UdpSocket();

    /**
     * Destroys the UDP socket and closes it.
     */
    ~UdpSocket();

    /**
     * Open the socket and bind it to the local port on all addresses.
     * An already open socket is closed first.
     *
     * @param[in] localPort     Local port, 0 selects an ephemeral port.
     * @param[in] iface         Network interface to bind to (SO_BINDTODEVICE),
     *                          nullptr for no binding.
     * @param[in] isBroadcast   If true, sending to broadcast addresses is enabled.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool open(uint16_t localPort, const char* iface, bool isBroadcast);

    /**
     * Close the socket. Calling it on a closed socket is a no-op.
     */
    void close();

    /**
     * Send a datagram.
     *
     * @param[in] data      Data to send
     * @param[in] size      Number of bytes
     * @param[in] dstIp     Destination IP address in host byte order
     * @param[in] dstPort   Destination port
     *
     * @return If the datagram was sent, it returns true otherwise false.
     */
    bool send(const uint8_t* data, size_t size, uint32_t dstIp, uint16_t dstPort) final;

    /**
     * Receive a datagram. It waits until a datagram is available or the timeout elapsed.
     *
     * @param[out] data         Receive buffer
     * @param[in]  size         Buffer size in bytes
     * @param[out] srcIp        Source IP address in host byte order
     * @param[out] srcPort      Source port
     * @param[in]  timeoutMs    Maximum wait time in milliseconds
     *
     * @return Number of received bytes, 0 on timeout or error. A truncated
     *         datagram (larger than the buffer) is dropped.
     */
    size_t receive(uint8_t* data, size_t size, uint32_t& srcIp, uint16_t& srcPort, uint32_t timeoutMs) final;

    /**
     * Get the file descriptor of the socket, e.g. to wait with poll() for
     * datagrams together with other file descriptors.
     *
     * @return File descriptor, -1 if closed.
     */
    int getFd() const
    {
        return m_fd;
    }

private:

    int m_fd;        /**< File descriptor of the socket, -1 if closed. */
    int m_lastErrno; /**< Last logged receive error, 0 if none. */

    UdpSocket(const UdpSocket& socket);
    UdpSocket& operator=(const UdpSocket& socket);

    /**
     * Configure the socket options of the opened socket.
     *
     * @param[in] iface         Network interface to bind to, nullptr for no binding.
     * @param[in] isBroadcast   If true, sending to broadcast addresses is enabled.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool configure(const char* iface, bool isBroadcast) const;
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* UDP_SOCKET_H */

/** @} */
