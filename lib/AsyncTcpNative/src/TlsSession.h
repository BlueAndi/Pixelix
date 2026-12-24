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
 * @file   TlsSession.h
 * @brief  Non-blocking TLS server session
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup AsyncTcpNative
 *
 * @{
 */

#ifndef TLS_SESSION_H
#define TLS_SESSION_H

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stddef.h>
#include <stdint.h>
#include <mbedtls/ssl.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and classes
 *****************************************************************************/

class TlsServerContext;

/** Result of a TLS session operation. */
enum TlsResult
{
    TLS_RESULT_OK = 0,  /**< The operation is done. */
    TLS_RESULT_WANT_IO, /**< The operation needs the socket to be readable (or writable, see wantsWrite()). Call it again later. */
    TLS_RESULT_CLOSED,  /**< The peer closed the connection. */
    TLS_RESULT_ERROR    /**< A fatal error. The session is unusable and the connection shall be closed. */
};

/**
 * A TLS server session on top of a non-blocking socket. All operations return
 * immediately. If the socket can't read or write right now, they return
 * TLS_RESULT_WANT_IO and shall be repeated with the same arguments when the
 * socket is ready again.
 *
 * The session doesn't own the socket, the caller has to close it. Its server
 * context must outlive the session.
 *
 * The class is not thread safe. The caller has to serialize all calls.
 */
class TlsSession
{
public:

    /**
     * Constructs a not initialized session.
     */
    TlsSession();

    /**
     * Destroys the session. The socket is not closed.
     */
    ~TlsSession();

    /**
     * Initialize the session for a connected, non-blocking socket.
     * If the session was already initialized, it is initialized again.
     *
     * @param[in] context   The server context. It must be ready and outlive the session.
     * @param[in] sock      The connected socket, which is set to non-blocking mode.
     *
     * @return If successful, it returns true. Otherwise false.
     */
    bool init(const TlsServerContext& context, int sock);

    /**
     * Continue the handshake.
     *
     * @return TLS_RESULT_OK if the handshake is done, TLS_RESULT_WANT_IO if it
     *         needs to be continued, otherwise TLS_RESULT_CLOSED or TLS_RESULT_ERROR.
     */
    TlsResult handshake();

    /**
     * Read decrypted data.
     *
     * @param[out] buffer   Buffer for the data.
     * @param[in]  size     Buffer size in byte.
     * @param[out] received Number of received bytes. Only valid, if TLS_RESULT_OK is returned.
     *
     * @return TLS_RESULT_OK if data was received, TLS_RESULT_WANT_IO if no data is
     *         available yet, TLS_RESULT_CLOSED if the peer closed the connection,
     *         otherwise TLS_RESULT_ERROR.
     */
    TlsResult read(uint8_t* buffer, size_t size, size_t& received);

    /**
     * Encrypt and write data. The data may be written partly, which is reported by
     * the number of written bytes. If TLS_RESULT_WANT_IO is returned, the call must
     * be repeated with the same buffer and size.
     *
     * @param[in]  buffer   The data.
     * @param[in]  size     Number of bytes.
     * @param[out] written  Number of written bytes. Only valid, if TLS_RESULT_OK is returned.
     *
     * @return TLS_RESULT_OK if data was written, TLS_RESULT_WANT_IO if the socket
     *         can't take data yet, TLS_RESULT_CLOSED if the peer closed the connection,
     *         otherwise TLS_RESULT_ERROR.
     */
    TlsResult write(const uint8_t* buffer, size_t size, size_t& written);

    /**
     * Continue sending pending output, e.g. an alert or a handshake message,
     * which a read() couldn't send because of a full socket (see wantsWrite()).
     * Without pending output an empty application data record may be sent,
     * which is allowed by the TLS specification.
     *
     * Don't use it instead of repeating a write(), which returned
     * TLS_RESULT_WANT_IO. That write must be repeated with the same data.
     *
     * @return TLS_RESULT_OK if all output is sent, TLS_RESULT_WANT_IO if the socket
     *         can't take data yet, TLS_RESULT_CLOSED if the peer closed the connection,
     *         otherwise TLS_RESULT_ERROR.
     */
    TlsResult flush();

    /**
     * Send the close notify alert to the peer. It is best effort, because it
     * never blocks.
     */
    void closeNotify();

    /**
     * Is the handshake done?
     *
     * @return If done, it returns true. Otherwise false.
     */
    bool isHandshakeDone() const;

    /**
     * Is there decrypted data or a not yet processed record in the session? If so,
     * read() has to be called again, even if the socket is not readable.
     *
     * @return If data is buffered, it returns true. Otherwise false.
     */
    bool hasBufferedRxData() const;

    /**
     * Does the session wait for a writable socket? It is true, if the last
     * handshake, write or flush step or a read returned TLS_RESULT_WANT_IO because
     * of a full socket. A read never clears it, a successful handshake, write or
     * flush does.
     *
     * @return If the session waits for a writable socket, it returns true. Otherwise false.
     */
    bool wantsWrite() const;

private:

    mbedtls_ssl_context     m_ssl;             /**< TLS session. */
    const TlsServerContext* m_context;         /**< Server context of the initialized session, not owned. */
    int                     m_sock;            /**< Socket, not owned. */
    bool                    m_isInitialized;   /**< Is the session set up? */
    bool                    m_isHandshakeDone; /**< Is the handshake done? */
    bool                    m_wantsWrite;      /**< The last step waits for a writable socket. */

    /**
     * Release the mbedTLS session and unregister it from its server context.
     */
    void release();

    /**
     * Non-blocking send callback for mbedTLS.
     *
     * @param[in] ctx   The session.
     * @param[in] buf   Data to send.
     * @param[in] len   Number of bytes.
     *
     * @return Number of sent bytes or a mbedTLS error code.
     */
    static int sendCallback(void* ctx, const unsigned char* buf, size_t len);

    /**
     * Non-blocking receive callback for mbedTLS.
     *
     * @param[in]  ctx  The session.
     * @param[out] buf  Receive buffer.
     * @param[in]  len  Buffer size in byte.
     *
     * @return Number of received bytes, 0 if the peer closed the connection or a mbedTLS error code.
     */
    static int receiveCallback(void* ctx, unsigned char* buf, size_t len);

    /**
     * Map a mbedTLS result code to the session result. A WANT_WRITE sets the write state,
     * clearing it is up to the caller, because a read must not clear a pending write.
     *
     * @param[in] ret   The mbedTLS result code of a negative value.
     *
     * @return The session result.
     */
    TlsResult mapError(int ret);

    /**
     * Copy construction is not allowed, because mbedTLS references the session.
     */
    TlsSession(const TlsSession&);

    /**
     * Assignment is not allowed, because mbedTLS references the session.
     */
    TlsSession& operator=(const TlsSession&);
};

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* TLS_SESSION_H */

/** @} */
