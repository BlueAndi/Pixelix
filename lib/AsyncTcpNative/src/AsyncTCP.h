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
 * @file   AsyncTCP.h
 * @brief  Asynchronous TCP for the native environment
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * Counterpart of the AsyncTCP library, which the webserver is based on. It
 * provides the very same interface, but on top of sockets instead of lwIP.
 *
 * Like the target, every callback is called from one single thread. The
 * webserver is written for that guarantee and would corrupt its internal state
 * if the callbacks of different clients would run concurrently.
 *
 * The transmit path is the exception. Beside the event loop thread, the
 * application thread writes to a client as well, e.g. a websocket response is
 * sent from the application task. Therefore the transmit buffer and everything
 * derived from it is protected by a mutex, see AsyncClient::m_txMutex.
 *
 * A connection is closed by the event loop thread only. If the application
 * thread closes a client or its send fails, the close is just requested and
 * performed by the event loop thread. Otherwise the disconnect handler would
 * destroy the client in the application thread, while the event loop still
 * works with it.
 *
 * @addtogroup TEST
 *
 * @{
 */

#ifndef ASYNC_TCP_H
#define ASYNC_TCP_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/* The webserver checks with #ifndef, therefore the switch must not be defined
 * at all, if HTTPS is disabled.
 */
#if defined(CONFIG_WEB_HTTPS) && (0 != CONFIG_WEB_HTTPS)
#define ASYNC_TCP_SSL_ENABLED 1
#endif /* defined(CONFIG_WEB_HTTPS) && (0 != CONFIG_WEB_HTTPS) */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <stddef.h>
#include <functional>
#include <mutex>
#include <atomic>

/* Note, Arduino.h is deliberately not included here. It defines the F() macro
 * and a boolean type, which collide with the Windows SDK headers that winsock
 * pulls in. See SocketCompat.hpp, which must be included before Arduino.h.
 */
#include <IPAddress.h>
#include <lwip/tcpbase.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/** Copy the data, which shall be written. */
#define ASYNC_WRITE_FLAG_COPY (0x01U)

/** Send the data more, which shall be written. */
#define ASYNC_WRITE_FLAG_MORE (0x02U)

#if ASYNC_TCP_SSL_ENABLED

/** Max. number of concurrent TLS sessions. Further connections are closed at accept. */
#ifndef CONFIG_TLS_MAX_SESSIONS
#define CONFIG_TLS_MAX_SESSIONS (8U)
#endif /* CONFIG_TLS_MAX_SESSIONS */

#endif /* ASYNC_TCP_SSL_ENABLED */

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

class AsyncClient;

#if ASYNC_TCP_SSL_ENABLED

class TlsServerContext;
class TlsSession;

/**
 * Handler which loads a TLS file, e.g. the certificate or the private key.
 * It allocates the buffer with malloc() and returns its size, 0 means failure.
 * The server releases the buffer with free().
 */
typedef std::function<int(void* arg, const char* filename, uint8_t** buf)> AcSSlFileHandler;

#endif /* ASYNC_TCP_SSL_ENABLED */

/** Handler which is called after a connection is established or closed. */
typedef std::function<void(void*, AsyncClient*)> AcConnectHandler;

/** Handler which is called after data is acknowledged by the peer. */
typedef std::function<void(void*, AsyncClient*, size_t len, uint32_t time)> AcAckHandler;

/** Handler which is called in case of an error. */
typedef std::function<void(void*, AsyncClient*, int8_t error)> AcErrorHandler;

/** Handler which is called after data is received. */
typedef std::function<void(void*, AsyncClient*, void* data, size_t len)> AcDataHandler;

/** Handler which is called after a timeout. */
typedef std::function<void(void*, AsyncClient*, uint32_t time)> AcTimeoutHandler;

/**
 * A single asynchronous TCP connection.
 */
class AsyncClient
{
public:

    /**
     * Constructs a client for the given socket.
     *
     * @param[in] sock  Socket of an accepted connection.
     */
    AsyncClient(int sock = -1);

#if ASYNC_TCP_SSL_ENABLED

    /**
     * Constructs a TLS server client for the given socket.
     * If the TLS session can't be set up, the socket is closed and the client
     * is disconnected, see connected().
     *
     * @param[in] sock          Socket of an accepted connection.
     * @param[in] tlsContext    TLS server context, which must outlive the client.
     *                          If nullptr, it is a plain client.
     */
    AsyncClient(int sock, const TlsServerContext* tlsContext);

#endif /* ASYNC_TCP_SSL_ENABLED */

    /**
     * Destroys the client.
     */
    ~AsyncClient();

    /**
     * Add data to the transmit buffer, but don't send it yet.
     *
     * @param[in] data      Data buffer
     * @param[in] size      Data buffer size in byte
     * @param[in] apiFlags  Write flags
     *
     * @return Number of accepted bytes.
     */
    size_t add(const char* data, size_t size, uint8_t apiFlags = ASYNC_WRITE_FLAG_COPY);

    /**
     * Send the data in the transmit buffer.
     *
     * @return If successful send, it will return true otherwise false.
     */
    bool send();

    /**
     * Add data to the transmit buffer and send it.
     *
     * @param[in] data      Data buffer
     * @param[in] size      Data buffer size in byte
     * @param[in] apiFlags  Write flags
     *
     * @return Number of written bytes.
     */
    size_t write(const char* data, size_t size, uint8_t apiFlags = ASYNC_WRITE_FLAG_COPY);

    /**
     * Add a string to the transmit buffer and send it.
     *
     * @param[in] data  Zero terminated string
     *
     * @return Number of written bytes.
     */
    size_t write(const char* data);

    /**
     * Get the free space of the transmit buffer.
     *
     * @return Free space in byte
     */
    size_t space() const;

    /**
     * Can data be sent?
     *
     * @return If data can be sent, it will return true otherwise false.
     */
    bool canSend() const;

    /**
     * Close the connection gracefully.
     * Data in the transmit buffer is sent first, like lwIP does on the
     * target, otherwise e.g. the end of a webserver response is lost on a
     * slow link. The event loop closes the connection as soon as the buffer
     * is empty, the peer is lost or TX_FLUSH_TIMEOUT elapsed.
     * Without pending data it behaves like abort().
     */
    void close();

    /**
     * Close the connection.
     *
     * @param[in] now   Close it immediately or not.
     */
    void close(bool now)
    {
        (void)now;

        close();
    }

    /**
     * Close the connection immediately.
     */
    void stop()
    {
        close();
    }

    /**
     * Abort the connection, pending transmit data is discarded.
     * In the event loop thread the connection is closed immediately and the
     * disconnect handler is called. In any other thread the close is just
     * requested and performed by the event loop thread afterwards.
     *
     * @return Always -1, like the AsyncTCP counterpart.
     */
    int8_t abort();

    /**
     * Can the client be released?
     *
     * @return If the client can be released, it will return true otherwise false.
     */
    bool free() const;

    /**
     * Is the connection established?
     *
     * @return If the connection is established, it will return true otherwise false.
     */
    bool connected() const;

    /**
     * Is the connection closed?
     *
     * @return If the connection is closed, it will return true otherwise false.
     */
    bool disconnected() const;

    /**
     * Get the TCP state of the connection.
     *
     * @return TCP state
     */
    uint8_t state() const;

    /**
     * Get the TCP state of the connection as string.
     *
     * @return TCP state
     */
    const char* stateToString() const;

    /**
     * Enable or disable the nagle algorithm.
     *
     * @param[in] noDelay   Disable the nagle algorithm or not.
     */
    void setNoDelay(bool noDelay);

    /**
     * Is the nagle algorithm disabled?
     *
     * @return If the nagle algorithm is disabled, it will return true otherwise false.
     */
    bool getNoDelay() const;

    /**
     * Set the timeout for receiving data.
     *
     * @param[in] timeout   Timeout in s.
     */
    void setRxTimeout(uint32_t timeout);

    /**
     * Get the timeout for receiving data.
     *
     * @return Timeout in s.
     */
    uint32_t getRxTimeout() const;

    /**
     * Acknowledge the received data later.
     */
    void ackLater()
    {
        m_isAckPending = true;
    }

    /**
     * Acknowledge the given number of received bytes.
     *
     * @param[in] len   Number of bytes.
     *
     * @return Number of acknowledged bytes.
     */
    size_t ack(size_t len)
    {
        m_isAckPending = false;

        return len;
    }

    /**
     * Get the IP address of the peer.
     *
     * @return IP address
     */
    IPAddress remoteIP() const;

    /**
     * Get the port of the peer.
     *
     * @return Port number
     */
    uint16_t remotePort() const;

    /**
     * Get the local IP address.
     *
     * @return IP address
     */
    IPAddress localIP() const;

    /**
     * Get the local port.
     *
     * @return Port number
     */
    uint16_t localPort() const;

    /**
     * Set the handler which is called after the connection is established.
     *
     * @param[in] cb    The handler.
     * @param[in] arg   User specific argument.
     */
    void onConnect(AcConnectHandler cb, void* arg = nullptr);

    /**
     * Set the handler which is called after the connection is closed.
     *
     * @param[in] cb    The handler.
     * @param[in] arg   User specific argument.
     */
    void onDisconnect(AcConnectHandler cb, void* arg = nullptr);

    /**
     * Set the handler which is called after data is acknowledged.
     *
     * @param[in] cb    The handler.
     * @param[in] arg   User specific argument.
     */
    void onAck(AcAckHandler cb, void* arg = nullptr);

    /**
     * Set the handler which is called in case of an error.
     *
     * @param[in] cb    The handler.
     * @param[in] arg   User specific argument.
     */
    void onError(AcErrorHandler cb, void* arg = nullptr);

    /**
     * Set the handler which is called after data is received.
     *
     * @param[in] cb    The handler.
     * @param[in] arg   User specific argument.
     */
    void onData(AcDataHandler cb, void* arg = nullptr);

    /**
     * Set the handler which is called after a timeout.
     *
     * @param[in] cb    The handler.
     * @param[in] arg   User specific argument.
     */
    void onTimeout(AcTimeoutHandler cb, void* arg = nullptr);

    /**
     * Set the handler which is called periodically.
     *
     * @param[in] cb    The handler.
     * @param[in] arg   User specific argument.
     */
    void onPoll(AcConnectHandler cb, void* arg = nullptr);

    /**
     * Process the connection. Called by the event loop only.
     * A requested close is performed here.
     *
     * @param[in] isReadable    Is data available?
     * @param[in] isWritable    Can data be written?
     */
    void process(bool isReadable, bool isWritable);

    /**
     * Is a close requested by another thread, which the event loop shall
     * perform? Called by the event loop only.
     *
     * @return If a close is requested, it will return true otherwise false.
     */
    bool isCloseRequested() const
    {
        return m_isCloseRequested;
    }

    /**
     * Notify the poll handler. Called by the event loop only.
     */
    void notifyPoll();

    /**
     * Notify the ack handler about the data, which was sent since the last
     * notification. Called by the event loop only.
     */
    void notifyAck();

    /**
     * Is there data sent, which is not acknowledged yet? Called by the event
     * loop only.
     *
     * @return If a notification is pending, it will return true otherwise false.
     */
    bool hasPendingAck() const;

    /**
     * Get the socket. Called by the event loop only.
     *
     * @return Socket
     */
    int getSocket() const
    {
        return m_socket;
    }

    /**
     * Is there data pending to be sent? Called by the event loop only.
     *
     * @return If data is pending, it will return true otherwise false.
     */
    bool hasPendingTxData() const;

#if ASYNC_TCP_SSL_ENABLED

    /**
     * Is there received data buffered in the TLS session, which shall be
     * processed even if the socket is not readable? Called by the event loop
     * only.
     *
     * @return If data is buffered, it will return true otherwise false.
     */
    bool hasBufferedRxData() const;

    /**
     * Get the number of active TLS sessions of all clients.
     *
     * @return Number of TLS sessions.
     */
    static uint32_t getTlsSessionCount()
    {
        return s_tlsSessionCount;
    }

#endif /* ASYNC_TCP_SSL_ENABLED */

private:

    /** Max. size of the transmit buffer in byte. */
    static const size_t TX_BUFFER_SIZE     = 5744U;

    /** Max. size of a single receive in byte. */
    static const size_t RX_BUFFER_SIZE     = 1436U;

    /** Max. time in ms to send the pending data of a gracefully closed connection. */
    static const uint32_t TX_FLUSH_TIMEOUT = 2000U;

#if ASYNC_TCP_SSL_ENABLED

    /** Max. time in ms after the accept to complete the TLS handshake. */
    static const uint32_t TLS_HANDSHAKE_TIMEOUT = 10000U;

    /** Number of active TLS sessions of all clients. */
    static std::atomic<uint32_t> s_tlsSessionCount;

#endif /* ASYNC_TCP_SSL_ENABLED */

    std::atomic<int>      m_socket;                   /**< Socket of the connection. Read by every thread, written by the event loop thread only, see handleDisconnect(). */
    std::atomic<bool>     m_isCloseRequested;         /**< Is a close requested, which the event loop thread shall perform? */
    std::atomic<uint32_t> m_closeRequestTime;         /**< Timestamp in ms of the close request, see TX_FLUSH_TIMEOUT. */
    bool                  m_isNoDelay;                /**< Is the nagle algorithm disabled? */
    bool                  m_isAckPending;             /**< Shall the received data be acknowledged later? */
    uint32_t              m_rxTimeout;                /**< Timeout for receiving data in s. */
    uint32_t              m_lastRxTime;               /**< Timestamp of the last received data in ms. */
    mutable std::mutex    m_txMutex;                  /**< Protects the transmit buffer and its state. Never call a handler while it is locked, otherwise the application may deadlock. */
    char                  m_txBuffer[TX_BUFFER_SIZE]; /**< Transmit buffer. Protected by m_txMutex. */
    size_t                m_txBufferLength;           /**< Number of bytes in the transmit buffer. Protected by m_txMutex. */
    size_t                m_pendingAck;               /**< Number of sent bytes, which are not notified to the ack handler yet. Protected by m_txMutex. */

    AcConnectHandler      m_connectHandler;    /**< Handler for a established connection. */
    void*                 m_connectArg;        /**< User argument of the connect handler. */
    AcConnectHandler      m_disconnectHandler; /**< Handler for a closed connection. */
    void*                 m_disconnectArg;     /**< User argument of the disconnect handler. */
    AcAckHandler          m_ackHandler;        /**< Handler for acknowledged data. */
    void*                 m_ackArg;            /**< User argument of the ack handler. */
    AcErrorHandler        m_errorHandler;      /**< Handler for an error. */
    void*                 m_errorArg;          /**< User argument of the error handler. */
    AcDataHandler         m_dataHandler;       /**< Handler for received data. */
    void*                 m_dataArg;           /**< User argument of the data handler. */
    AcTimeoutHandler      m_timeoutHandler;    /**< Handler for a timeout. */
    void*                 m_timeoutArg;        /**< User argument of the timeout handler. */
    AcConnectHandler      m_pollHandler;       /**< Handler which is called periodically. */
    void*                 m_pollArg;           /**< User argument of the poll handler. */

#if ASYNC_TCP_SSL_ENABLED

    TlsSession* m_tls;              /**< TLS session or nullptr for a plain client. Used with m_txMutex locked, released by the event loop thread only. */
    size_t      m_tlsPendingLength; /**< Length of the TLS write, which waits for a writable socket and must be repeated with the same length. 0 if none. Protected by m_txMutex. */
    uint32_t    m_acceptTime;       /**< Timestamp in ms of the accept, see TLS_HANDSHAKE_TIMEOUT. */

#endif /* ASYNC_TCP_SSL_ENABLED */

    AsyncClient(const AsyncClient& client);
    AsyncClient& operator=(const AsyncClient& client);

    /**
     * Get the free space of the transmit buffer.
     * The caller must own m_txMutex.
     *
     * @return Free space in byte
     */
    size_t getSpace() const;

    /**
     * Send the data in the transmit buffer.
     * The caller must own m_txMutex.
     *
     * @param[out] isPeerLost   Set to true, if the connection is broken and the
     *                          caller shall disconnect after unlocking.
     *
     * @return If successful send, it will return true otherwise false.
     */
    bool sendLocked(bool& isPeerLost);

    /**
     * Send the data in the transmit buffer via the socket, without TLS.
     * The caller must own m_txMutex.
     *
     * @param[out] isPeerLost   Set to true, if the connection is broken and the
     *                          caller shall disconnect after unlocking.
     *
     * @return If successful send, it will return true otherwise false.
     */
    bool sendPlainLocked(bool& isPeerLost);

    /**
     * Close the connection in the event loop thread or request it from any
     * other thread, see close().
     */
    void requestClose();

    /**
     * Close the socket and notify the disconnect handler.
     * Must be called in the event loop thread only, because the disconnect
     * handler may destroy this client.
     */
    void handleDisconnect();

#if ASYNC_TCP_SSL_ENABLED

    /**
     * Send the data in the transmit buffer via the TLS session. Before the
     * handshake is done, the data is kept and a pending handshake output is
     * sent.
     * The caller must own m_txMutex.
     *
     * @param[out] isPeerLost   Set to true, if the connection is broken and the
     *                          caller shall disconnect after unlocking.
     *
     * @return If successful send, it will return true otherwise false.
     */
    bool sendTlsLocked(bool& isPeerLost);

    /**
     * Process the TLS connection. Called by process() only, if no close is
     * requested.
     *
     * @param[in] isReadable    Is data available?
     * @param[in] isWritable    Can data be written?
     */
    void processTls(bool isReadable, bool isWritable);

    /**
     * Release the TLS session. The close notify alert is sent best effort,
     * therefore the socket must still be open.
     * The caller must own m_txMutex.
     *
     * @param[in] sock  Socket of the connection.
     */
    void releaseTlsLocked(int sock);

    /**
     * Is it a TLS client, whose handshake is not done yet?
     *
     * @return If the handshake is pending, it will return true otherwise false.
     */
    bool isTlsHandshakePending() const;

#endif /* ASYNC_TCP_SSL_ENABLED */
};

/**
 * A server which accepts asynchronous TCP connections.
 */
class AsyncServer
{
public:

    /**
     * Constructs the server.
     *
     * @param[in] port  Port number, the server listens on.
     */
    AsyncServer(uint16_t port);

    /**
     * Constructs the server.
     *
     * @param[in] addr  IP address, the server binds to.
     * @param[in] port  Port number, the server listens on.
     */
    AsyncServer(const IPAddress& addr, uint16_t port);

    /**
     * Destroys the server.
     */
    ~AsyncServer();

    /**
     * Set the handler which is called after a client connected.
     *
     * @param[in] cb    The handler.
     * @param[in] arg   User specific argument.
     */
    void onClient(AcConnectHandler cb, void* arg);

    /**
     * Start listening.
     */
    void begin();

    /**
     * Stop listening.
     */
    void end();

    /**
     * Enable or disable the nagle algorithm for every accepted client.
     *
     * @param[in] noDelay   Disable the nagle algorithm or not.
     */
    void setNoDelay(bool noDelay);

    /**
     * Is the nagle algorithm disabled?
     *
     * @return If the nagle algorithm is disabled, it will return true otherwise false.
     */
    bool getNoDelay() const;

    /**
     * Get the state of the listening socket.
     *
     * @return TCP state
     */
    uint8_t status() const;

    /**
     * Accept a pending connection. Called by the event loop only.
     */
    void acceptClient();

#if ASYNC_TCP_SSL_ENABLED

    /**
     * Set the handler which loads the TLS files.
     *
     * @param[in] cb    The handler.
     * @param[in] arg   User specific argument.
     */
    void onSslFileRequest(AcSSlFileHandler cb, void* arg);

    /**
     * Start listening for TLS connections. The certificate and the private key
     * are loaded via the SSL file handler, see onSslFileRequest().
     * If they can't be loaded, the server doesn't listen, see status().
     *
     * The TLS context is released with the server and set up again by the next
     * beginSecure(), therefore every client must be released before. As long
     * as a client of the server still has a TLS session, beginSecure() refuses
     * to start (error logged, the server doesn't listen) and the destructor
     * doesn't release the context (error logged, intentional leak), instead of
     * releasing a context in use.
     *
     * @param[in] cert              Filename of the certificate in PEM format.
     * @param[in] privateKeyFile    Filename of the private key in PEM format.
     * @param[in] password          Password of the private key or nullptr.
     */
    void beginSecure(const char* cert, const char* privateKeyFile, const char* password);

#endif /* ASYNC_TCP_SSL_ENABLED */

    /**
     * Get the listening socket. Called by the event loop only.
     *
     * @return Socket
     */
    int getSocket() const
    {
        return m_socket;
    }

private:

    uint16_t         m_port;           /**< Port number, the server listens on. */
    IPAddress        m_addr;           /**< IP address, the server binds to. */
    int              m_socket;         /**< Listening socket. */
    bool             m_isNoDelay;      /**< Is the nagle algorithm disabled? */
    AcConnectHandler m_connectHandler; /**< Handler for an accepted client. */
    void*            m_connectArg;     /**< User argument of the connect handler. */

#if ASYNC_TCP_SSL_ENABLED

    /** Min. period in ms of the warning about the TLS session limit. */
    static const uint32_t SESSION_LIMIT_WARNING_PERIOD = 10000U;

    AcSSlFileHandler      m_sslFileHandler;          /**< Handler which loads the TLS files. */
    void*                 m_sslFileArg;              /**< User argument of the SSL file handler. */
    TlsServerContext*     m_tlsContext;              /**< TLS server context, nullptr for a plain server. */
    bool                  m_isSessionLimitWarned;    /**< Was the warning about the session limit logged at least once? */
    uint32_t              m_lastSessionLimitWarning; /**< Timestamp in ms of the last warning about the session limit. */

    /**
     * Load a TLS file via the SSL file handler.
     *
     * @param[in]  filename Filename
     * @param[out] buffer   Buffer allocated by the handler with malloc(). The caller releases it with free().
     *
     * @return Size of the file in byte or 0, if it can't be loaded.
     */
    size_t loadSslFile(const char* filename, uint8_t*& buffer);

    /**
     * Is the TLS session limit reached? A warning is logged at most once per
     * SESSION_LIMIT_WARNING_PERIOD.
     *
     * @return If reached, it will return true otherwise false.
     */
    bool isTlsSessionLimitReached();

#endif /* ASYNC_TCP_SSL_ENABLED */

    AsyncServer(const AsyncServer& server);
    AsyncServer& operator=(const AsyncServer& server);
};

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* ASYNC_TCP_H */

/** @} */
