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
 * @file   WiFiClientSecure.h
 * @brief  TCP client with TLS for the native environment
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * Counterpart of the Arduino WiFiClientSecure, based on mbedTLS. It is used
 * for HTTPS and MQTTS. The certificate of the server is verified like on the
 * ESP32, unless setInsecure() is used.
 *
 * @addtogroup HAL_NATIVE
 *
 * @{
 */

#ifndef WIFICLIENTSECURE_H
#define WIFICLIENTSECURE_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <string>
#include "WiFiClient.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * TCP client with TLS. The socket stays non-blocking, the handshake and every
 * read and write wait on it until the configured timeouts elapse.
 *
 * An instance is used by one thread at a time.
 */
class WiFiClientSecure : public WiFiClient
{
public:

    /** The mbedTLS objects of a connection, see the implementation. */
    struct TlsState;

    /**
     * Constructs a client, which is not connected yet.
     */
    WiFiClientSecure();

    /**
     * Destroys the client and closes the connection.
     */
    virtual ~WiFiClientSecure();

    /**
     * Connect to the given host and perform the TLS handshake.
     *
     * The host name is sent as server name indication and is checked against
     * the certificate of the server, if the certificate is verified.
     *
     * @param[in] host  Host name or address.
     * @param[in] port  Port of the host.
     *
     * @return If successful connected, it will return 1 otherwise 0. In case
     *         of a failure the reason is logged and the socket is closed.
     */
    int connect(const char* host, uint16_t port) override;

    /* The overloads of the base class shall not be hidden by the one above. */
    using WiFiClient::connect;

    /**
     * Is the client connected?
     *
     * @return If connected, it will return 1 otherwise 0.
     */
    uint8_t connected() override;

    /**
     * Close the connection. The peer is notified, if possible.
     */
    void stop() override;

    /**
     * Get the number of bytes, which can be read without blocking.
     *
     * @return Number of available bytes.
     */
    int available() override;

    /**
     * Read the given number of bytes. It waits for data until the timeout elapses.
     *
     * @param[out] buffer   Data buffer
     * @param[in]  size     Data buffer size in byte
     *
     * @return Number of read bytes or -1 in case of an error.
     */
    int read(uint8_t* buffer, size_t size) override;

    /* The other overloads of the base class shall not be hidden by the one above. */
    using WiFiClient::read;

    /**
     * Write the given number of bytes.
     *
     * @param[in] buffer    Data buffer
     * @param[in] size      Data buffer size in byte
     *
     * @return Number of written bytes.
     */
    size_t write(const uint8_t* buffer, size_t size) override;

    /* The other overloads of the base class shall not be hidden by the one above. */
    using WiFiClient::write;

    /**
     * Set the max. time to wait for data resp. for a connection.
     *
     * Note, the Arduino WiFiClientSecure takes seconds here, in difference to
     * the WiFiClient which takes ms. The unit is kept, so a caller which is
     * written for the target behaves on the host in the same way.
     *
     * @param[in] timeout   Timeout in s.
     */
    void setTimeout(uint32_t timeout)
    {
        WiFiClient::setTimeout(timeout * 1000U);
    }

    /**
     * Set the max. time to wait for the TLS handshake. Default is 120 s.
     *
     * @param[in] timeout   Timeout in s.
     */
    void setHandshakeTimeout(uint32_t timeout)
    {
        m_handshakeTimeout = timeout * 1000U;
    }

    /**
     * Don't verify the certificate of the server.
     */
    void setInsecure();

    /**
     * Set the certificate of the certificate authority and verify the server
     * certificate with it. Without any certificate authority a verification
     * fails, like on the ESP32.
     *
     * @param[in] rootCA    Certificate in PEM format. It is copied.
     */
    void setCACert(const char* rootCA);

    /**
     * Set the client certificate.
     *
     * @param[in] clientCa  Certificate in PEM format. It is copied.
     */
    void setCertificate(const char* clientCa);

    /**
     * Set the private key of the client certificate.
     *
     * @param[in] privateKey    Private key in PEM format. It is copied.
     */
    void setPrivateKey(const char* privateKey);

private:

    /** Default max. time to wait for the TLS handshake in ms. */
    static const uint32_t DEFAULT_HANDSHAKE_TIMEOUT = 120000U;

    TlsState*             m_tls;              /**< The TLS objects, nullptr if not connected. */
    uint32_t              m_handshakeTimeout; /**< Max. time to wait for the TLS handshake in ms. */
    bool                  m_isInsecure;       /**< Don't verify the server certificate. */
    std::string           m_caCert;           /**< Certificate authority in PEM format. */
    std::string           m_clientCert;       /**< Client certificate in PEM format. */
    std::string           m_clientKey;        /**< Client private key in PEM format. */

    WiFiClientSecure(const WiFiClientSecure& client);
    WiFiClientSecure& operator=(const WiFiClientSecure& client);

    /**
     * Setup the TLS objects and perform the handshake on the connected socket.
     *
     * @param[in] host  Host name, used as server name indication.
     * @param[in] port  Port of the host, used for logging.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool handshake(const char* host, uint16_t port);

    /**
     * Release the TLS objects.
     */
    void release();

    /**
     * Read one byte without waiting. A byte is kept in m_peeked.
     */
    void probe();
};

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* WIFICLIENTSECURE_H */

/** @} */
