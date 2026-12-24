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
 * @file   AsyncTCP.cpp
 * @brief  Asynchronous TCP for the native environment
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
/* The socket headers must come first. On Windows they pull in the Windows SDK,
 * which collides with the F() macro and the boolean type of Arduino.h.
 */
#include <SocketCompat.hpp>

#include "AsyncTCP.h"
#include "AsyncTcpLoop.h"

#include <Arduino.h>
#include <Logging.h>
#include <string.h>
#include <stdlib.h>
#include <new>

#if ASYNC_TCP_SSL_ENABLED
#include "TlsServerContext.h"
#include "TlsSession.h"
#include <mbedtls/platform_util.h>
#endif /* ASYNC_TCP_SSL_ENABLED */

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

static IPAddress toIPAddress(uint32_t netOrderAddr);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

#if ASYNC_TCP_SSL_ENABLED

/* Initialize the static members. */
std::atomic<uint32_t> AsyncClient::s_tlsSessionCount(0U);

#endif /* ASYNC_TCP_SSL_ENABLED */

/******************************************************************************
 * Public Methods
 *****************************************************************************/

AsyncClient::AsyncClient(int sock) :
    m_socket(sock),
    m_isCloseRequested(false),
    m_closeRequestTime(0U),
    m_isNoDelay(false),
    m_isAckPending(false),
    m_rxTimeout(0U),
    m_lastRxTime(millis()),
    m_txBuffer{ 0 },
    m_txBufferLength(0U),
    m_pendingAck(0U),
    m_connectHandler(nullptr),
    m_connectArg(nullptr),
    m_disconnectHandler(nullptr),
    m_disconnectArg(nullptr),
    m_ackHandler(nullptr),
    m_ackArg(nullptr),
    m_errorHandler(nullptr),
    m_errorArg(nullptr),
    m_dataHandler(nullptr),
    m_dataArg(nullptr),
    m_timeoutHandler(nullptr),
    m_timeoutArg(nullptr),
    m_pollHandler(nullptr),
    m_pollArg(nullptr)
#if ASYNC_TCP_SSL_ENABLED
    ,
    m_tls(nullptr),
    m_tlsPendingLength(0U),
    m_acceptTime(millis())
#endif /* ASYNC_TCP_SSL_ENABLED */
{
}

#if ASYNC_TCP_SSL_ENABLED

AsyncClient::AsyncClient(int sock, const TlsServerContext* tlsContext) :
    AsyncClient(sock)
{
    if ((nullptr != tlsContext) &&
        (-1 != m_socket))
    {
        m_tls = new (std::nothrow) TlsSession();

        if ((nullptr != m_tls) &&
            (true == m_tls->init(*tlsContext, m_socket)))
        {
            ++s_tlsSessionCount;
        }
        else
        {
            /* Never continue as plain client, the peer expects TLS. */
            delete m_tls;
            m_tls = nullptr;

            SocketCompat::closeSocket(static_cast<SocketCompat::Socket>(m_socket));
            m_socket = -1;
        }
    }
}

#endif /* ASYNC_TCP_SSL_ENABLED */

AsyncClient::~AsyncClient()
{
    AsyncTcpLoop::getInstance().unregisterClient(this);

#if ASYNC_TCP_SSL_ENABLED
    {
        std::lock_guard<std::mutex> guard(m_txMutex);

        releaseTlsLocked(m_socket);
    }
#endif /* ASYNC_TCP_SSL_ENABLED */

    if (-1 != m_socket)
    {
        SocketCompat::closeSocket(static_cast<SocketCompat::Socket>(m_socket));
        m_socket = -1;
    }
}

size_t AsyncClient::add(const char* data, size_t size, uint8_t apiFlags)
{
    size_t accepted = 0U;

    /* The data is always copied, the transmit buffer is owned by the client. */
    (void)apiFlags;

    if ((nullptr != data) &&
        (-1 != m_socket))
    {
        std::lock_guard<std::mutex> guard(m_txMutex);

        accepted = getSpace();

        if (size < accepted)
        {
            accepted = size;
        }

        if (0U < accepted)
        {
            memcpy(&m_txBuffer[m_txBufferLength], data, accepted);
            m_txBufferLength += accepted;
        }
    }

    return accepted;
}

bool AsyncClient::sendLocked(bool& isPeerLost)
{
    bool isSuccessful = false;

#if ASYNC_TCP_SSL_ENABLED
    if ((-1 != m_socket) &&
        (nullptr != m_tls))
    {
        isSuccessful = sendTlsLocked(isPeerLost);
    }
    else
    {
        isSuccessful = sendPlainLocked(isPeerLost);
    }
#else  /* ASYNC_TCP_SSL_ENABLED */
    isSuccessful = sendPlainLocked(isPeerLost);
#endif /* ASYNC_TCP_SSL_ENABLED */

    return isSuccessful;
}

bool AsyncClient::sendPlainLocked(bool& isPeerLost)
{
    bool isSuccessful = false;

    isPeerLost        = false;

    if ((-1 != m_socket) &&
        (0U < m_txBufferLength))
    {
        int written = SocketCompat::sendData(static_cast<SocketCompat::Socket>(m_socket), m_txBuffer, m_txBufferLength);

        if (0 < written)
        {
            size_t sent = static_cast<size_t>(written);

            /* Never consume more than the transmit buffer contains. A partial
             * send is the normal case, see the non-blocking socket.
             */
            if (m_txBufferLength < sent)
            {
                sent = m_txBufferLength;
            }

            /* Keep the rest, the event loop sends it as soon as the socket is
             * writable again.
             */
            if (sent < m_txBufferLength)
            {
                memmove(m_txBuffer, &m_txBuffer[sent], m_txBufferLength - sent);
            }

            m_txBufferLength -= sent;
            isSuccessful      = true;

            /* On the target the ack is notified by the TCP/IP task, never from
             * inside a write. The webserver relies on that, because its
             * response state machine writes first and updates its state
             * afterwards. Therefore the notification is deferred to the event
             * loop, see notifyAck().
             */
            m_pendingAck     += sent;
        }
        else if (true == SocketCompat::wouldBlock())
        {
            /* Try again in the next cycle. */
            isSuccessful = true;
        }
        else
        {
            isPeerLost = true;
        }
    }
    else if (-1 != m_socket)
    {
        /* Nothing to send is not an error. */
        isSuccessful = true;
    }
    else
    {
        /* Guard: no connection. */
    }

    return isSuccessful;
}

bool AsyncClient::send()
{
    bool isSuccessful = false;
    bool isPeerLost   = false;

    {
        std::lock_guard<std::mutex> guard(m_txMutex);

        isSuccessful = sendLocked(isPeerLost);
    }

    /* The disconnect handler must never run with the transmit buffer locked,
     * because it may destroy this client.
     */
    if (true == isPeerLost)
    {
        requestClose();
    }

    return isSuccessful;
}

size_t AsyncClient::write(const char* data, size_t size, uint8_t apiFlags)
{
    size_t written = add(data, size, apiFlags);

    if (0U < written)
    {
        (void)send();
    }

    return written;
}

size_t AsyncClient::write(const char* data)
{
    size_t written = 0U;

    if (nullptr != data)
    {
        written = write(data, strlen(data));
    }

    return written;
}

size_t AsyncClient::getSpace() const
{
    return TX_BUFFER_SIZE - m_txBufferLength;
}

size_t AsyncClient::space() const
{
    std::lock_guard<std::mutex> guard(m_txMutex);

    return getSpace();
}

bool AsyncClient::canSend() const
{
    return (0U < space());
}

void AsyncClient::close()
{
    if (false == hasPendingTxData())
    {
        requestClose();
    }
    else
    {
        /* The event loop sends the pending data first, see process(). The
         * timestamp is written before the flag, which publishes it.
         */
        m_closeRequestTime = millis();
        m_isCloseRequested = true;
    }
}

int8_t AsyncClient::abort()
{
    requestClose();

    return -1;
}

bool AsyncClient::free() const
{
    return (-1 == m_socket);
}

bool AsyncClient::connected() const
{
    return (-1 != m_socket);
}

bool AsyncClient::disconnected() const
{
    return (-1 == m_socket);
}

uint8_t AsyncClient::state() const
{
    return (-1 == m_socket) ? static_cast<uint8_t>(CLOSED) : static_cast<uint8_t>(ESTABLISHED);
}

const char* AsyncClient::stateToString() const
{
    return (-1 == m_socket) ? "CLOSED" : "ESTABLISHED";
}

void AsyncClient::setNoDelay(bool noDelay)
{
    m_isNoDelay = noDelay;

    if (-1 != m_socket)
    {
        SocketCompat::setNoDelay(static_cast<SocketCompat::Socket>(m_socket), noDelay);
    }
}

bool AsyncClient::getNoDelay() const
{
    return m_isNoDelay;
}

void AsyncClient::setRxTimeout(uint32_t timeout)
{
    m_rxTimeout = timeout;
}

uint32_t AsyncClient::getRxTimeout() const
{
    return m_rxTimeout;
}

IPAddress AsyncClient::remoteIP() const
{
    struct sockaddr_in addr;
    socklen_t          addrLen = sizeof(addr);
    IPAddress          result;

    if ((-1 != m_socket) &&
        (0 == getpeername(static_cast<SocketCompat::Socket>(m_socket), reinterpret_cast<struct sockaddr*>(&addr), &addrLen)))
    {
        result = toIPAddress(addr.sin_addr.s_addr);
    }

    return result;
}

uint16_t AsyncClient::remotePort() const
{
    struct sockaddr_in addr;
    socklen_t          addrLen = sizeof(addr);
    uint16_t           port    = 0U;

    if ((-1 != m_socket) &&
        (0 == getpeername(static_cast<SocketCompat::Socket>(m_socket), reinterpret_cast<struct sockaddr*>(&addr), &addrLen)))
    {
        port = ntohs(addr.sin_port);
    }

    return port;
}

IPAddress AsyncClient::localIP() const
{
    struct sockaddr_in addr;
    socklen_t          addrLen = sizeof(addr);
    IPAddress          result;

    if ((-1 != m_socket) &&
        (0 == getsockname(static_cast<SocketCompat::Socket>(m_socket), reinterpret_cast<struct sockaddr*>(&addr), &addrLen)))
    {
        result = toIPAddress(addr.sin_addr.s_addr);
    }

    return result;
}

uint16_t AsyncClient::localPort() const
{
    struct sockaddr_in addr;
    socklen_t          addrLen = sizeof(addr);
    uint16_t           port    = 0U;

    if ((-1 != m_socket) &&
        (0 == getsockname(static_cast<SocketCompat::Socket>(m_socket), reinterpret_cast<struct sockaddr*>(&addr), &addrLen)))
    {
        port = ntohs(addr.sin_port);
    }

    return port;
}

void AsyncClient::onConnect(AcConnectHandler cb, void* arg)
{
    m_connectHandler = cb;
    m_connectArg     = arg;
}

void AsyncClient::onDisconnect(AcConnectHandler cb, void* arg)
{
    m_disconnectHandler = cb;
    m_disconnectArg     = arg;
}

void AsyncClient::onAck(AcAckHandler cb, void* arg)
{
    m_ackHandler = cb;
    m_ackArg     = arg;
}

void AsyncClient::onError(AcErrorHandler cb, void* arg)
{
    m_errorHandler = cb;
    m_errorArg     = arg;
}

void AsyncClient::onData(AcDataHandler cb, void* arg)
{
    m_dataHandler = cb;
    m_dataArg     = arg;
}

void AsyncClient::onTimeout(AcTimeoutHandler cb, void* arg)
{
    m_timeoutHandler = cb;
    m_timeoutArg     = arg;
}

void AsyncClient::onPoll(AcConnectHandler cb, void* arg)
{
    m_pollHandler = cb;
    m_pollArg     = arg;
}

void AsyncClient::process(bool isReadable, bool isWritable)
{
    /* Every handler may close the connection and destroy this client,
     * therefore a handler is always the very last action of its path and
     * no member is touched afterwards.
     */
    if (-1 == m_socket)
    {
        /* Guard: no connection. */
    }
    /* A close is requested, see close() and requestClose(). Pending data is
     * sent first, unless the peer is lost or the flush takes too long.
     * Received data is ignored meanwhile.
     */
    else if (true == m_isCloseRequested)
    {
        bool isFlushPending = (true == hasPendingTxData()) &&
                              (TX_FLUSH_TIMEOUT > (millis() - m_closeRequestTime));

        if (false == isFlushPending)
        {
            handleDisconnect();
        }
        else if (true == isWritable)
        {
            bool isPeerLost = false;

            {
                std::lock_guard<std::mutex> guard(m_txMutex);

                (void)sendLocked(isPeerLost);
            }

            if ((true == isPeerLost) ||
                (false == hasPendingTxData()))
            {
                handleDisconnect();
            }
        }
        else
        {
            /* Wait until the socket is writable again. */
            ;
        }
    }
#if ASYNC_TCP_SSL_ENABLED
    else if (nullptr != m_tls)
    {
        processTls(isReadable, isWritable);
    }
#endif /* ASYNC_TCP_SSL_ENABLED */
    else if (true == isReadable)
    {
        char rxBuffer[RX_BUFFER_SIZE];
        int  received = SocketCompat::receiveData(static_cast<SocketCompat::Socket>(m_socket), rxBuffer, sizeof(rxBuffer));

        if (0 < received)
        {
            m_lastRxTime = millis();

            /* Pending transmit data is sent in the next cycle, because the
             * data handler may have destroyed this client.
             */
            if (nullptr != m_dataHandler)
            {
                m_dataHandler(m_dataArg, this, rxBuffer, static_cast<size_t>(received));
            }
        }
        /* The peer closed the connection. */
        else if (0 == received)
        {
            handleDisconnect();
        }
        else if (false == SocketCompat::wouldBlock())
        {
            handleDisconnect();
        }
        /* Nothing available, try again later. */
        else if (true == isWritable)
        {
            (void)send();
        }
        else
        {
            ;
        }
    }
    else if (true == isWritable)
    {
        (void)send();
    }
    else
    {
        /* Nothing to do. */
        ;
    }
}

void AsyncClient::notifyPoll()
{
    /* Every handler may close the connection and destroy this client,
     * therefore a handler is always the very last action of its path and
     * no member is touched afterwards.
     */
    if (-1 == m_socket)
    {
        /* Guard: no connection. */
    }
#if ASYNC_TCP_SSL_ENABLED
    /* A peer which doesn't complete the TLS handshake in time would block a
     * TLS session forever, see CONFIG_TLS_MAX_SESSIONS.
     */
    else if ((true == isTlsHandshakePending()) &&
             (TLS_HANDSHAKE_TIMEOUT <= (millis() - m_acceptTime)))
    {
        requestClose();
    }
#endif /* ASYNC_TCP_SSL_ENABLED */
    /* The webserver closes a connection which is idle for too long. Like
     * the AsyncTCP counterpart, the poll handler is skipped in this case.
     */
    else if ((0U < m_rxTimeout) &&
             ((m_rxTimeout * 1000U) < (millis() - m_lastRxTime)))
    {
        if (nullptr != m_timeoutHandler)
        {
            m_timeoutHandler(m_timeoutArg, this, millis() - m_lastRxTime);
        }
    }
    else if (nullptr != m_pollHandler)
    {
        m_pollHandler(m_pollArg, this);
    }
    else
    {
        /* Nothing to do. */
        ;
    }
}

void AsyncClient::notifyAck()
{
    size_t acked = 0U;

    {
        std::lock_guard<std::mutex> guard(m_txMutex);

        /* Cleared before the notification, because the handler may write again
         * and therefore cause the next pending acknowledge.
         */
        acked        = m_pendingAck;
        m_pendingAck = 0U;
    }

    /* The ack handler writes to this client, therefore it must never run with
     * the transmit buffer locked.
     */
    if (0U < acked)
    {
        if ((-1 != m_socket) &&
            (nullptr != m_ackHandler))
        {
            m_ackHandler(m_ackArg, this, acked, millis());
        }
    }
}

bool AsyncClient::hasPendingAck() const
{
    std::lock_guard<std::mutex> guard(m_txMutex);

    return (0U < m_pendingAck);
}

bool AsyncClient::hasPendingTxData() const
{
    std::lock_guard<std::mutex> guard(m_txMutex);
    bool                        isPending = (0U < m_txBufferLength);

#if ASYNC_TCP_SSL_ENABLED
    if (nullptr != m_tls)
    {
        /* Before the handshake is done, the transmit buffer can't be sent.
         * Watching the socket for writability would just spin the event loop.
         */
        if (false == m_tls->isHandshakeDone())
        {
            isPending = m_tls->wantsWrite();
        }
        else if (true == m_tls->wantsWrite())
        {
            isPending = true;
        }
        else
        {
            ;
        }
    }
#endif /* ASYNC_TCP_SSL_ENABLED */

    return isPending;
}

#if ASYNC_TCP_SSL_ENABLED

bool AsyncClient::hasBufferedRxData() const
{
    std::lock_guard<std::mutex> guard(m_txMutex);
    bool                        isBuffered = false;

    if ((-1 != m_socket) &&
        (nullptr != m_tls))
    {
        isBuffered = m_tls->hasBufferedRxData();
    }

    return isBuffered;
}

#endif /* ASYNC_TCP_SSL_ENABLED */

AsyncServer::AsyncServer(uint16_t port) :
    m_port(port),
    m_addr(),
    m_socket(-1),
    m_isNoDelay(false),
    m_connectHandler(nullptr),
    m_connectArg(nullptr)
#if ASYNC_TCP_SSL_ENABLED
    ,
    m_sslFileHandler(nullptr),
    m_sslFileArg(nullptr),
    m_tlsContext(nullptr),
    m_isSessionLimitWarned(false),
    m_lastSessionLimitWarning(0U)
#endif /* ASYNC_TCP_SSL_ENABLED */
{
}

AsyncServer::AsyncServer(const IPAddress& addr, uint16_t port) :
    m_port(port),
    m_addr(addr),
    m_socket(-1),
    m_isNoDelay(false),
    m_connectHandler(nullptr),
    m_connectArg(nullptr)
#if ASYNC_TCP_SSL_ENABLED
    ,
    m_sslFileHandler(nullptr),
    m_sslFileArg(nullptr),
    m_tlsContext(nullptr),
    m_isSessionLimitWarned(false),
    m_lastSessionLimitWarning(0U)
#endif /* ASYNC_TCP_SSL_ENABLED */
{
}

AsyncServer::~AsyncServer()
{
    end();

#if ASYNC_TCP_SSL_ENABLED
    /* A context, which is still used by a client, is intentionally leaked,
     * because releasing it would let the client access freed memory.
     */
    if ((nullptr != m_tlsContext) &&
        (0U < m_tlsContext->getSessionCount()))
    {
        LOG_ERROR("TLS context still used by %u session(s), not released.", static_cast<unsigned int>(m_tlsContext->getSessionCount()));
    }
    else
    {
        delete m_tlsContext;
    }

    m_tlsContext = nullptr;
#endif /* ASYNC_TCP_SSL_ENABLED */
}

void AsyncServer::onClient(AcConnectHandler cb, void* arg)
{
    m_connectHandler = cb;
    m_connectArg     = arg;
}

void AsyncServer::begin()
{
    if (-1 != m_socket)
    {
        /* Guard: already listening. */
    }
    else if (false == SocketCompat::init())
    {
        LOG_ERROR("Socket API not available.");
    }
    else
    {
        SocketCompat::Socket sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

        if (SocketCompat::INVALID_SOCKET_HANDLE == sock)
        {
            LOG_ERROR("Failed to create the server socket.");
        }
        else
        {
            struct sockaddr_in addr;

            SocketCompat::setReuseAddr(sock);

            memset(&addr, 0, sizeof(addr));
            addr.sin_family      = AF_INET;
            addr.sin_port        = htons(m_port);
            addr.sin_addr.s_addr = htonl(INADDR_ANY);

            if (0 != bind(sock, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)))
            {
                LOG_ERROR("Failed to bind the server socket to port %u.", m_port);
                SocketCompat::closeSocket(sock);
            }
            else if (0 != listen(sock, SOMAXCONN))
            {
                LOG_ERROR("Failed to listen on port %u.", m_port);
                SocketCompat::closeSocket(sock);
            }
            else if (false == SocketCompat::setNonBlocking(sock))
            {
                LOG_ERROR("Failed to set the server socket non-blocking.");
                SocketCompat::closeSocket(sock);
            }
            else
            {
                m_socket = static_cast<int>(sock);

                AsyncTcpLoop::getInstance().registerServer(this);

                LOG_INFO("Webserver is listening on port %u.", m_port);
            }
        }
    }
}

void AsyncServer::end()
{
    if (-1 != m_socket)
    {
        AsyncTcpLoop::getInstance().unregisterServer(this);

        /* Without the shutdown the port stays in use on Linux while the event
         * loop is in select(), so a begin() right after end() fails to bind.
         */
        SocketCompat::shutdownSocket(static_cast<SocketCompat::Socket>(m_socket));
        SocketCompat::closeSocket(static_cast<SocketCompat::Socket>(m_socket));
        m_socket = -1;
    }
}

void AsyncServer::setNoDelay(bool noDelay)
{
    m_isNoDelay = noDelay;
}

bool AsyncServer::getNoDelay() const
{
    return m_isNoDelay;
}

uint8_t AsyncServer::status() const
{
    return (-1 == m_socket) ? static_cast<uint8_t>(CLOSED) : static_cast<uint8_t>(LISTEN);
}

void AsyncServer::acceptClient()
{
    if (-1 != m_socket)
    {
        SocketCompat::Socket sock = accept(static_cast<SocketCompat::Socket>(m_socket), nullptr, nullptr);

#if ASYNC_TCP_SSL_ENABLED
        /* Every TLS session costs a lot of memory, therefore their number
         * is limited.
         */
        if ((SocketCompat::INVALID_SOCKET_HANDLE != sock) &&
            (true == isTlsSessionLimitReached()))
        {
            SocketCompat::closeSocket(sock);
            sock = SocketCompat::INVALID_SOCKET_HANDLE;
        }
#endif /* ASYNC_TCP_SSL_ENABLED */

        if (SocketCompat::INVALID_SOCKET_HANDLE != sock)
        {
            if (false == SocketCompat::setNonBlocking(sock))
            {
                SocketCompat::closeSocket(sock);
            }
            else
            {
                /* The webserver takes the ownership of the client and deletes
                 * it as soon as the connection is closed.
                 */
#if ASYNC_TCP_SSL_ENABLED
                AsyncClient* client = new (std::nothrow) AsyncClient(static_cast<int>(sock), m_tlsContext);
#else  /* ASYNC_TCP_SSL_ENABLED */
                AsyncClient* client = new (std::nothrow) AsyncClient(static_cast<int>(sock));
#endif /* ASYNC_TCP_SSL_ENABLED */

                if (nullptr == client)
                {
                    SocketCompat::closeSocket(sock);
                }
#if ASYNC_TCP_SSL_ENABLED
                /* The TLS session couldn't be set up, the client closed the
                 * socket already.
                 */
                else if (false == client->connected())
                {
                    delete client;
                }
#endif /* ASYNC_TCP_SSL_ENABLED */
                else
                {
                    client->setNoDelay(m_isNoDelay);

                    AsyncTcpLoop::getInstance().registerClient(client);

                    if (nullptr != m_connectHandler)
                    {
                        m_connectHandler(m_connectArg, client);
                    }
                }
            }
        }
    }
}

#if ASYNC_TCP_SSL_ENABLED

void AsyncServer::onSslFileRequest(AcSSlFileHandler cb, void* arg)
{
    m_sslFileHandler = cb;
    m_sslFileArg     = arg;
}

void AsyncServer::beginSecure(const char* cert, const char* privateKeyFile, const char* password)
{
    uint8_t* certBuffer = nullptr;
    uint8_t* keyBuffer  = nullptr;
    size_t   certSize   = 0U;
    size_t   keySize    = 0U;

    if (-1 != m_socket)
    {
        /* Guard: already listening. */
    }
    else if (nullptr == m_sslFileHandler)
    {
        LOG_ERROR("No TLS file handler.");
    }
    /* Initializing the context again would release the configuration, which
     * the sessions of the still alive clients use.
     */
    else if ((nullptr != m_tlsContext) &&
             (0U < m_tlsContext->getSessionCount()))
    {
        LOG_ERROR("TLS context still used by %u session(s), server not started.", static_cast<unsigned int>(m_tlsContext->getSessionCount()));
    }
    else
    {
        certSize = loadSslFile(cert, certBuffer);
        keySize  = loadSslFile(privateKeyFile, keyBuffer);

        if (nullptr == m_tlsContext)
        {
            m_tlsContext = new (std::nothrow) TlsServerContext();
        }

        if (nullptr == m_tlsContext)
        {
            LOG_ERROR("Failed to allocate the TLS context.");
        }
        else if ((0U == certSize) ||
                 (0U == keySize))
        {
            LOG_ERROR("Failed to load the TLS certificate or key.");
        }
        else if (false == m_tlsContext->init(certBuffer, certSize, keyBuffer, keySize, password))
        {
            LOG_ERROR("Failed to set up the TLS context.");
        }
        else
        {
            begin();
        }

        /* Without a listening socket the context is not used, which makes the
         * server a plain one again.
         */
        if (-1 == m_socket)
        {
            delete m_tlsContext;
            m_tlsContext = nullptr;
        }
    }

    /* Do not leave the private key in the heap. */
    if (nullptr != keyBuffer)
    {
        mbedtls_platform_zeroize(keyBuffer, keySize);
    }

    ::free(certBuffer);
    ::free(keyBuffer);
}

#endif /* ASYNC_TCP_SSL_ENABLED */

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

void AsyncClient::requestClose()
{
    if (true == AsyncTcpLoop::getInstance().isInLoopThread())
    {
        handleDisconnect();
    }
    else
    {
        /* The disconnect handler may destroy this client, which must not
         * happen while the event loop works with it. Therefore the close is
         * performed by the event loop thread, see process(). The timestamp
         * marks the flush time as elapsed, so pending data is discarded.
         */
        m_closeRequestTime = millis() - TX_FLUSH_TIMEOUT;
        m_isCloseRequested = true;
    }
}

void AsyncClient::handleDisconnect()
{
    int sock = -1;

    {
        std::lock_guard<std::mutex> guard(m_txMutex);

        /* Claim the socket, so a concurrent disconnect notifies the handler
         * only once. Otherwise the client would be destroyed twice.
         */
        sock               = m_socket;
        m_socket           = -1;
        m_isCloseRequested = false;
        m_txBufferLength   = 0U;
        m_pendingAck       = 0U;

#if ASYNC_TCP_SSL_ENABLED
        /* Released before the socket is closed, because the close notify
         * alert is sent via it.
         */
        releaseTlsLocked(sock);
#endif /* ASYNC_TCP_SSL_ENABLED */
    }

    if (-1 != sock)
    {
        AsyncTcpLoop::getInstance().unregisterClient(this);

        SocketCompat::closeSocket(static_cast<SocketCompat::Socket>(sock));

        /* The disconnect handler may destroy this client, therefore it is the
         * very last action and never called with the transmit buffer locked.
         */
        if (nullptr != m_disconnectHandler)
        {
            m_disconnectHandler(m_disconnectArg, this);
        }
    }
}

#if ASYNC_TCP_SSL_ENABLED

bool AsyncClient::sendTlsLocked(bool& isPeerLost)
{
    bool      isSuccessful = true;
    TlsResult result       = TLS_RESULT_OK;

    isPeerLost             = false;

    /* The transmit buffer is kept until the handshake is done. Only a pending
     * output of the handshake itself is sent.
     */
    if (false == m_tls->isHandshakeDone())
    {
        if (true == m_tls->wantsWrite())
        {
            result = m_tls->handshake();
        }
    }
    /* A read may leave output behind, e.g. an alert, which couldn't be sent
     * because of a full socket. Without this, the event loop would watch the
     * socket for writability forever, see hasPendingTxData().
     */
    else if (0U == m_txBufferLength)
    {
        if (true == m_tls->wantsWrite())
        {
            result = m_tls->flush();
        }
    }
    else
    {
        /* Output, which a read left behind, must be sent first. Otherwise a
         * write would just send it and report the new data as written,
         * although it was never encrypted (see mbedtls_ssl_write()).
         * A pending write of this client is repeated below instead.
         */
        if ((0U == m_tlsPendingLength) &&
            (true == m_tls->wantsWrite()))
        {
            result = m_tls->flush();
        }

        while ((TLS_RESULT_OK == result) &&
               (0U < m_txBufferLength))
        {
            /* A write which waits for the socket must be repeated with the
             * same length, even if data was added to the buffer meanwhile.
             */
            size_t length  = (0U < m_tlsPendingLength) ? m_tlsPendingLength : m_txBufferLength;
            size_t written = 0U;

            result         = m_tls->write(reinterpret_cast<const uint8_t*>(m_txBuffer), length, written);

            if (TLS_RESULT_OK == result)
            {
                /* Never consume more than the transmit buffer contains. */
                if (m_txBufferLength < written)
                {
                    written = m_txBufferLength;
                }

                if (written < m_txBufferLength)
                {
                    memmove(m_txBuffer, &m_txBuffer[written], m_txBufferLength - written);
                }

                m_txBufferLength   -= written;
                m_tlsPendingLength  = 0U;

                /* Notified by the event loop, see sendLocked(). */
                m_pendingAck       += written;
            }
            else if (TLS_RESULT_WANT_IO == result)
            {
                /* Try again, when the socket is writable again. */
                m_tlsPendingLength = length;
            }
            else
            {
                ;
            }
        }
    }

    if ((TLS_RESULT_CLOSED == result) ||
        (TLS_RESULT_ERROR == result))
    {
        isPeerLost   = true;
        isSuccessful = false;
    }

    return isSuccessful;
}

void AsyncClient::processTls(bool isReadable, bool isWritable)
{
    bool isHandshakeDone = false;

    {
        std::lock_guard<std::mutex> guard(m_txMutex);

        isHandshakeDone = m_tls->isHandshakeDone();
    }

    /* Every handler may close the connection and destroy this client,
     * therefore a handler is always the very last action of its path and
     * no member is touched afterwards.
     */
    if (false == isHandshakeDone)
    {
        if ((true == isReadable) ||
            (true == isWritable))
        {
            TlsResult result = TLS_RESULT_OK;

            {
                std::lock_guard<std::mutex> guard(m_txMutex);

                result = m_tls->handshake();
            }

            /* A finished handshake needs nothing more in this cycle. */
            if ((TLS_RESULT_CLOSED == result) ||
                (TLS_RESULT_ERROR == result))
            {
                handleDisconnect();
            }
        }
    }
    else if (true == isReadable)
    {
        uint8_t   rxBuffer[RX_BUFFER_SIZE];
        size_t    received = 0U;
        TlsResult result   = TLS_RESULT_OK;

        {
            std::lock_guard<std::mutex> guard(m_txMutex);

            result = m_tls->read(rxBuffer, sizeof(rxBuffer), received);
        }

        if (TLS_RESULT_OK == result)
        {
            m_lastRxTime = millis();

            /* Pending transmit data is sent in the next cycle, because the
             * data handler may have destroyed this client.
             */
            if ((0U < received) &&
                (nullptr != m_dataHandler))
            {
                m_dataHandler(m_dataArg, this, rxBuffer, received);
            }
        }
        /* The peer closed the connection or it is broken. */
        else if (TLS_RESULT_WANT_IO != result)
        {
            handleDisconnect();
        }
        /* Nothing available, try again later. */
        else if (true == isWritable)
        {
            (void)send();
        }
        else
        {
            ;
        }
    }
    else if (true == isWritable)
    {
        (void)send();
    }
    else
    {
        /* Nothing to do. */
        ;
    }
}

void AsyncClient::releaseTlsLocked(int sock)
{
    if (nullptr != m_tls)
    {
        if (-1 != sock)
        {
            m_tls->closeNotify();
        }

        delete m_tls;
        m_tls              = nullptr;
        m_tlsPendingLength = 0U;

        --s_tlsSessionCount;
    }
}

bool AsyncClient::isTlsHandshakePending() const
{
    std::lock_guard<std::mutex> guard(m_txMutex);

    return (nullptr != m_tls) && (false == m_tls->isHandshakeDone());
}

size_t AsyncServer::loadSslFile(const char* filename, uint8_t*& buffer)
{
    size_t size = 0U;

    buffer      = nullptr;

    if (nullptr != filename)
    {
        int result = m_sslFileHandler(m_sslFileArg, filename, &buffer);

        if ((0 < result) &&
            (nullptr != buffer))
        {
            size = static_cast<size_t>(result);
        }
        else
        {
            LOG_ERROR("Failed to load %s.", filename);
        }
    }

    return size;
}

bool AsyncServer::isTlsSessionLimitReached()
{
    bool isReached = false;

    if ((nullptr != m_tlsContext) &&
        (CONFIG_TLS_MAX_SESSIONS <= AsyncClient::getTlsSessionCount()))
    {
        const uint32_t now = millis();

        if ((false == m_isSessionLimitWarned) ||
            (SESSION_LIMIT_WARNING_PERIOD <= (now - m_lastSessionLimitWarning)))
        {
            LOG_WARNING("TLS session limit of %u reached, connection closed.", static_cast<unsigned int>(CONFIG_TLS_MAX_SESSIONS));

            m_isSessionLimitWarned    = true;
            m_lastSessionLimitWarning = now;
        }

        isReached = true;
    }

    return isReached;
}

#endif /* ASYNC_TCP_SSL_ENABLED */

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Convert a IPv4 address in network byte order to a IPAddress.
 *
 * @param[in] netOrderAddr  IPv4 address in network byte order.
 *
 * @return IP address
 */
static IPAddress toIPAddress(uint32_t netOrderAddr)
{
    uint32_t hostOrderAddr = ntohl(netOrderAddr);

    return IPAddress(hostOrderAddr);
}
