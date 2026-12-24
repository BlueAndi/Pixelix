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
 * @file   test_TlsSession.cpp
 * @brief  Test the TLS server context and the non-blocking TLS server session.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <Util.h>
#include <SocketCompat.hpp>
#include <TlsCertGenerator.h>
#include <TlsServerContext.h>
#include <TlsSession.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ssl.h>
#include <psa/crypto.h>
#include <atomic>
#include <chrono>
#include <functional>
#include <mutex>
#include <string.h>
#include <thread>
#include <vector>

#ifndef _WIN32
#include <signal.h>
#endif /* _WIN32 */

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/** What the test client does after the connection is established. */
enum ClientMode
{
    CLIENT_MODE_HANDSHAKE_ONLY = 0, /**< Handshake, then wait until the server is done. */
    CLIENT_MODE_ECHO,               /**< Handshake, send data and expect it back. */
    CLIENT_MODE_CLOSE_NOTIFY,       /**< Handshake, then send close_notify. */
    CLIENT_MODE_PLAIN,              /**< No handshake, send plain text. */
    CLIENT_MODE_STALL,              /**< Handshake, don't read until drain is set, then read until done. */
    CLIENT_MODE_CBC_ONLY            /**< Offer only a CBC cipher suite (TLS 1.2), handshake, then wait until the server is done. */
};

/** Result of the test client. */
struct ClientResult
{
    std::atomic<int>           handshakeRet; /**< Result of the client handshake. */
    std::atomic<int>           version;      /**< Negotiated TLS version number. */
    std::atomic<bool>          isEchoOk;     /**< Echoed data equals the sent data. */
    std::atomic<bool>          isDone;       /**< The server side finished, the client may leave. */
    std::atomic<bool>          drain;        /**< The stalled client shall read now. */
    std::mutex                 rxMutex;      /**< Protects the received data. */
    std::vector<unsigned char> rxData;       /**< Data received by the stalled client. */

    /**
     * Constructs the result.
     */
    ClientResult() :
        handshakeRet(-1),
        version(0),
        isEchoOk(false),
        isDone(false),
        drain(false),
        rxMutex(),
        rxData()
    {
    }
};

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void testHandshakeTls13(void);
static void testHandshakeTls12(void);
static void testEchoRoundTrip(void);
static void testPeerCloseNotify(void);
static void testPlainBytesFailHandshake(void);
static void testCbcOnlyClientFailsHandshake(void);
static void testInitFailsOnGarbagePem(void);
static void testInitFailsOnMismatchedPair(void);
static void testWantsWriteSurvivesRead(void);
static void testFlushSendsPendingOutput(void);
static void testWriteAfterPendingOutput(void);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Overall timeout of a test in ms. A hang fails the test instead of blocking the CI. */
static const uint32_t TEST_TIMEOUT = 10000U;

/** Number of bytes of the echo test. */
static const size_t ECHO_SIZE      = 20000U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

/**
 * Main entry point
 *
 * @param[in] argc  Number of command line arguments
 * @param[in] argv  Command line arguments
 */
extern int main(int argc, char** argv)
{
    UTIL_NOT_USED(argc);
    UTIL_NOT_USED(argv);

#ifndef _WIN32
    (void)signal(SIGPIPE, SIG_IGN);
#endif /* _WIN32 */

    UNITY_BEGIN();

    RUN_TEST(testHandshakeTls13);
    RUN_TEST(testHandshakeTls12);
    RUN_TEST(testEchoRoundTrip);
    RUN_TEST(testPeerCloseNotify);
    RUN_TEST(testPlainBytesFailHandshake);
    RUN_TEST(testCbcOnlyClientFailsHandshake);
    RUN_TEST(testInitFailsOnGarbagePem);
    RUN_TEST(testInitFailsOnMismatchedPair);
    RUN_TEST(testWantsWriteSurvivesRead);
    RUN_TEST(testFlushSendsPendingOutput);
    RUN_TEST(testWriteAfterPendingOutput);

    return UNITY_END();
}

/**
 * Setup a test. This function will be called before every test by unity.
 */
extern void setUp(void)
{
    /* Not used. */
}

/**
 * Clean up test. This function will be called after every test by unity.
 */
extern void tearDown(void)
{
    /* Not used. */
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Blocking send callback of the test client.
 *
 * @param[in] ctx   Pointer to the socket.
 * @param[in] buf   Data to send.
 * @param[in] len   Number of bytes.
 *
 * @return Number of sent bytes or a negative value.
 */
static int clientSend(void* ctx, const unsigned char* buf, size_t len)
{
    const int ret = SocketCompat::sendData(*static_cast<SocketCompat::Socket*>(ctx), reinterpret_cast<const char*>(buf), len);

    return (0 <= ret) ? ret : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

/**
 * Blocking receive callback of the test client.
 *
 * @param[in]  ctx  Pointer to the socket.
 * @param[out] buf  Receive buffer.
 * @param[in]  len  Buffer size in byte.
 *
 * @return Number of received bytes, 0 on end of stream or a negative value.
 */
static int clientRecv(void* ctx, unsigned char* buf, size_t len)
{
    const int ret = SocketCompat::receiveData(*static_cast<SocketCompat::Socket*>(ctx), reinterpret_cast<char*>(buf), len);

    return (0 <= ret) ? ret : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

/**
 * Run the TLS client part after the handshake.
 *
 * @param[in,out] ssl       The established TLS client session.
 * @param[in]     mode      The client mode.
 * @param[in,out] result    The client result.
 */
static void clientAfterHandshake(mbedtls_ssl_context& ssl, ClientMode mode, ClientResult& result)
{
    if (CLIENT_MODE_ECHO == mode)
    {
        std::vector<unsigned char> sent(ECHO_SIZE);
        std::vector<unsigned char> received(ECHO_SIZE);
        size_t                     offset = 0U;
        int                        ret    = 0;

        for (size_t idx = 0U; idx < sent.size(); ++idx)
        {
            sent[idx] = static_cast<unsigned char>((idx * 7U) & 0xFFU);
        }

        while ((offset < sent.size()) && (0 <= ret))
        {
            ret = mbedtls_ssl_write(&ssl, &sent[offset], sent.size() - offset);

            if (0 < ret)
            {
                offset += static_cast<size_t>(ret);
            }
        }

        offset = 0U;

        while ((offset < received.size()) && (0 <= ret))
        {
            ret = mbedtls_ssl_read(&ssl, &received[offset], received.size() - offset);

            if (0 < ret)
            {
                offset += static_cast<size_t>(ret);
            }
            else if (MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET == ret)
            {
                ret = 0;
            }
            else
            {
                ;
            }
        }

        result.isEchoOk = ((offset == received.size()) && (sent == received));
    }
    else if (CLIENT_MODE_CLOSE_NOTIFY == mode)
    {
        (void)mbedtls_ssl_close_notify(&ssl);
    }
    else if (CLIENT_MODE_STALL == mode)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(TEST_TIMEOUT);
        int        ret      = 0;

        while ((false == result.drain) && (std::chrono::steady_clock::now() < deadline))
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        while ((0 <= ret) && (false == result.isDone) && (std::chrono::steady_clock::now() < deadline))
        {
            unsigned char buffer[2048U];

            ret = mbedtls_ssl_read(&ssl, buffer, sizeof(buffer));

            if (0 < ret)
            {
                std::lock_guard<std::mutex> guard(result.rxMutex);

                result.rxData.insert(result.rxData.end(), buffer, buffer + ret);
            }
            else if (MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET == ret)
            {
                ret = 0;
            }
            else
            {
                ;
            }
        }
    }
    else
    {
        ;
    }
}

/**
 * Set the socket to blocking mode.
 *
 * @param[in] sock  The socket.
 */
static void setBlocking(SocketCompat::Socket sock)
{
#ifdef _WIN32
    u_long mode = 0UL;

    (void)ioctlsocket(sock, FIONBIO, &mode);
#else  /* _WIN32 */
    (void)fcntl(sock, F_SETFL, fcntl(sock, F_GETFL, 0) & ~O_NONBLOCK);
#endif /* _WIN32 */

    /* Bound every blocking receive and send, so a client can never hang the test. */
#ifdef _WIN32
    const DWORD timeout = static_cast<DWORD>(TEST_TIMEOUT);

    (void)setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
    (void)setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
#else  /* _WIN32 */
    struct timeval timeout;

    timeout.tv_sec  = static_cast<time_t>(TEST_TIMEOUT / 1000U);
    timeout.tv_usec = 0;

    (void)setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    (void)setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
#endif /* _WIN32 */
}

/**
 * Run the TLS client with the connected socket.
 *
 * @param[in]     sock          The connected, blocking socket.
 * @param[in]     mode          The client mode.
 * @param[in]     isTls12Only   Restrict the client to TLS 1.2.
 * @param[in,out] result        The client result.
 */
static void runTlsClient(SocketCompat::Socket& sock, ClientMode mode, bool isTls12Only, ClientResult& result)
{
    mbedtls_ssl_context      ssl;
    mbedtls_ssl_config       conf;
    mbedtls_entropy_context  entropy;
    mbedtls_ctr_drbg_context drbg;
    int                      ret = 0;

    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_init(&conf);
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&drbg);

    ret = (PSA_SUCCESS == psa_crypto_init()) ? 0 : -1;

    if (0 == ret)
    {
        ret = mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, nullptr, 0U);
    }

    if (0 == ret)
    {
        ret = mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    }

    if (0 == ret)
    {
        mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_NONE);
        mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &drbg);

        if (true == isTls12Only)
        {
            mbedtls_ssl_conf_max_tls_version(&conf, MBEDTLS_SSL_VERSION_TLS1_2);
        }

        if (CLIENT_MODE_CBC_ONLY == mode)
        {
            /* Referenced by the configuration, therefore static. */
            static const int CBC_ONLY_SUITES[] = { MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA256, 0 };

            mbedtls_ssl_conf_max_tls_version(&conf, MBEDTLS_SSL_VERSION_TLS1_2);
            mbedtls_ssl_conf_ciphersuites(&conf, CBC_ONLY_SUITES);
        }

        ret = mbedtls_ssl_setup(&ssl, &conf);
    }

    if (0 == ret)
    {
        mbedtls_ssl_set_bio(&ssl, &sock, clientSend, clientRecv, nullptr);

        do
        {
            ret = mbedtls_ssl_handshake(&ssl);
        }
        while ((MBEDTLS_ERR_SSL_WANT_READ == ret) || (MBEDTLS_ERR_SSL_WANT_WRITE == ret));

        result.handshakeRet = ret;
    }

    if (0 == ret)
    {
        result.version = mbedtls_ssl_get_version_number(&ssl);
        clientAfterHandshake(ssl, mode, result);
    }

    /* Keep the connection open until the server is done, but don't hang. */
    for (uint32_t waited = 0U; (false == result.isDone) && (waited < TEST_TIMEOUT); waited += 5U)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    mbedtls_ssl_free(&ssl);
    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);
    mbedtls_ssl_config_free(&conf);
}

/**
 * The test client. It connects to the server and acts as configured. It is a plain
 * blocking mbedTLS client, which doesn't verify the server certificate.
 *
 * @param[in]     port          Port of the server on the loopback interface.
 * @param[in]     mode          The client mode.
 * @param[in]     isTls12Only   Restrict the client to TLS 1.2.
 * @param[in,out] result        The client result.
 */
static void runClient(uint16_t port, ClientMode mode, bool isTls12Only, ClientResult& result)
{
    SocketCompat::Socket sock = SocketCompat::connectTo("127.0.0.1", port, TEST_TIMEOUT);

    if (SocketCompat::INVALID_SOCKET_HANDLE != sock)
    {
        /* connectTo() returns a non-blocking socket, but the client is blocking. */
        setBlocking(sock);

        if (CLIENT_MODE_PLAIN == mode)
        {
            const char* request = "GET / HTTP/1.1\r\n\r\n";

            (void)SocketCompat::sendData(sock, request, strlen(request));

            for (uint32_t waited = 0U; (false == result.isDone) && (waited < TEST_TIMEOUT); waited += 5U)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        }
        else
        {
            runTlsClient(sock, mode, isTls12Only, result);
        }

        SocketCompat::closeSocket(sock);
    }
}

/**
 * Loopback connection between the test client thread and the server side.
 */
class Loopback
{
public:

    /**
     * Create the listening socket, start the client and accept the connection.
     *
     * @param[in] mode          The client mode.
     * @param[in] isTls12Only   Restrict the client to TLS 1.2.
     */
    Loopback(ClientMode mode, bool isTls12Only) :
        m_listenSock(SocketCompat::INVALID_SOCKET_HANDLE),
        m_serverSock(SocketCompat::INVALID_SOCKET_HANDLE),
        m_result(),
        m_client()
    {
        struct sockaddr_in addr;
        socklen_t          addrLen = static_cast<socklen_t>(sizeof(addr));

        TEST_ASSERT_TRUE(SocketCompat::init());

        m_listenSock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        TEST_ASSERT_TRUE(SocketCompat::INVALID_SOCKET_HANDLE != m_listenSock);

        memset(&addr, 0, sizeof(addr));
        addr.sin_family      = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port        = 0U;

        TEST_ASSERT_EQUAL(0, ::bind(m_listenSock, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)));
        TEST_ASSERT_EQUAL(0, ::listen(m_listenSock, 1));
        TEST_ASSERT_EQUAL(0, ::getsockname(m_listenSock, reinterpret_cast<struct sockaddr*>(&addr), &addrLen));

        m_client = std::thread(runClient, ntohs(addr.sin_port), mode, isTls12Only, std::ref(m_result));

        TEST_ASSERT_TRUE(SocketCompat::waitFor(m_listenSock, TEST_TIMEOUT, false));
        m_serverSock = ::accept(m_listenSock, nullptr, nullptr);
        TEST_ASSERT_TRUE(SocketCompat::INVALID_SOCKET_HANDLE != m_serverSock);
        TEST_ASSERT_TRUE(SocketCompat::setNonBlocking(m_serverSock));
    }

    /**
     * Stop the client and close the sockets.
     */
    ~Loopback()
    {
        m_result.isDone = true;

        /* Close the server side first, so a blocked client receive returns. */
        SocketCompat::closeSocket(m_serverSock);
        m_serverSock = SocketCompat::INVALID_SOCKET_HANDLE;

        if (true == m_client.joinable())
        {
            m_client.join();
        }

        SocketCompat::closeSocket(m_serverSock);
        SocketCompat::closeSocket(m_listenSock);
    }

    /**
     * Get the server side socket, which is non-blocking.
     *
     * @return The socket.
     */
    SocketCompat::Socket getSocket() const
    {
        return m_serverSock;
    }

    /**
     * Get the client result.
     *
     * @return The result.
     */
    ClientResult& getResult()
    {
        return m_result;
    }

private:

    SocketCompat::Socket m_listenSock; /**< Listening socket. */
    SocketCompat::Socket m_serverSock; /**< Accepted socket. */
    ClientResult         m_result;     /**< Client result. */
    std::thread          m_client;     /**< Client thread. */

    Loopback(const Loopback&);
    Loopback& operator=(const Loopback&);
};

/**
 * Create the server context with a generated certificate.
 *
 * @param[in,out] context   The server context.
 */
static void initContext(TlsServerContext& context)
{
    String certPem;
    String keyPem;

    TEST_ASSERT_TRUE(TlsCertGenerator::generate("pixelix-test", certPem, keyPem));
    TEST_ASSERT_TRUE(context.init(reinterpret_cast<const uint8_t*>(certPem.c_str()), certPem.length(), reinterpret_cast<const uint8_t*>(keyPem.c_str()), keyPem.length(), nullptr));
    TEST_ASSERT_TRUE(context.isReady());
}

/**
 * Drive the handshake of the server side until it is finished.
 *
 * @param[in,out] session   The server session.
 *
 * @return Last handshake result.
 */
static TlsResult driveHandshake(TlsSession& session)
{
    TlsResult result  = TLS_RESULT_WANT_IO;
    uint32_t  elapsed = 0U;

    while ((TLS_RESULT_WANT_IO == result) && (elapsed < TEST_TIMEOUT))
    {
        result = session.handshake();

        if (TLS_RESULT_WANT_IO == result)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            ++elapsed;
        }
    }

    return result;
}

/**
 * Wait until the client finished its handshake.
 *
 * @param[in] result    The client result.
 */
static void waitForClientHandshake(const ClientResult& result)
{
    for (uint32_t waited = 0U; (-1 == result.handshakeRet) && (waited < TEST_TIMEOUT); ++waited)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

/**
 * Test the handshake with a TLS 1.3 client.
 */
static void testHandshakeTls13(void)
{
    TlsServerContext context;
    TlsSession       session;
    Loopback         loopback(CLIENT_MODE_HANDSHAKE_ONLY, false);

    initContext(context);
    TEST_ASSERT_TRUE(session.init(context, static_cast<int>(loopback.getSocket())));
    TEST_ASSERT_FALSE(session.isHandshakeDone());

    TEST_ASSERT_EQUAL(TLS_RESULT_OK, driveHandshake(session));
    TEST_ASSERT_TRUE(session.isHandshakeDone());

    waitForClientHandshake(loopback.getResult());
    loopback.getResult().isDone = true;
    TEST_ASSERT_EQUAL(MBEDTLS_SSL_VERSION_TLS1_3, loopback.getResult().version);
    TEST_ASSERT_EQUAL(0, loopback.getResult().handshakeRet);
}

/**
 * Test the handshake with a client, which supports TLS 1.2 only.
 */
static void testHandshakeTls12(void)
{
    TlsServerContext context;
    TlsSession       session;
    Loopback         loopback(CLIENT_MODE_HANDSHAKE_ONLY, true);

    initContext(context);
    TEST_ASSERT_TRUE(session.init(context, static_cast<int>(loopback.getSocket())));

    TEST_ASSERT_EQUAL(TLS_RESULT_OK, driveHandshake(session));
    TEST_ASSERT_TRUE(session.isHandshakeDone());

    waitForClientHandshake(loopback.getResult());
    loopback.getResult().isDone = true;
    TEST_ASSERT_EQUAL(MBEDTLS_SSL_VERSION_TLS1_2, loopback.getResult().version);
}

/**
 * Test that more data than one TLS record is transferred in both directions.
 */
static void testEchoRoundTrip(void)
{
    TlsServerContext     context;
    TlsSession           session;
    Loopback             loopback(CLIENT_MODE_ECHO, false);
    std::vector<uint8_t> data;
    uint32_t             elapsed = 0U;

    initContext(context);
    TEST_ASSERT_TRUE(session.init(context, static_cast<int>(loopback.getSocket())));
    TEST_ASSERT_EQUAL(TLS_RESULT_OK, driveHandshake(session));

    /* Read everything the client sends. */
    while ((data.size() < ECHO_SIZE) && (elapsed < TEST_TIMEOUT))
    {
        uint8_t   buffer[1500U];
        size_t    received = 0U;
        TlsResult result   = session.read(buffer, sizeof(buffer), received);

        if (TLS_RESULT_OK == result)
        {
            data.insert(data.end(), buffer, buffer + received);
        }
        else
        {
            TEST_ASSERT_EQUAL(TLS_RESULT_WANT_IO, result);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            ++elapsed;
        }
    }

    TEST_ASSERT_EQUAL_UINT32(ECHO_SIZE, data.size());

    /* Write it back. A partial write or WANT_IO is retried with the same arguments. */
    for (size_t offset = 0U; (offset < data.size()) && (elapsed < TEST_TIMEOUT);)
    {
        size_t    written = 0U;
        TlsResult result  = session.write(&data[offset], data.size() - offset, written);

        if (TLS_RESULT_OK == result)
        {
            offset += written;
        }
        else
        {
            TEST_ASSERT_EQUAL(TLS_RESULT_WANT_IO, result);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            ++elapsed;
        }
    }

    TEST_ASSERT_TRUE(elapsed < TEST_TIMEOUT);

    /* The client reports, when the data came back. */
    while ((false == loopback.getResult().isEchoOk) && (elapsed < TEST_TIMEOUT))
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        ++elapsed;
    }

    TEST_ASSERT_TRUE(loopback.getResult().isEchoOk);
}

/**
 * Test that the close notify of the peer is reported as closed.
 */
static void testPeerCloseNotify(void)
{
    TlsServerContext context;
    TlsSession       session;
    Loopback         loopback(CLIENT_MODE_CLOSE_NOTIFY, false);
    TlsResult        result  = TLS_RESULT_WANT_IO;
    uint32_t         elapsed = 0U;

    initContext(context);
    TEST_ASSERT_TRUE(session.init(context, static_cast<int>(loopback.getSocket())));
    TEST_ASSERT_EQUAL(TLS_RESULT_OK, driveHandshake(session));

    while ((TLS_RESULT_WANT_IO == result) && (elapsed < TEST_TIMEOUT))
    {
        uint8_t buffer[64U];
        size_t  received = 0U;

        result           = session.read(buffer, sizeof(buffer), received);

        if (TLS_RESULT_WANT_IO == result)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            ++elapsed;
        }
    }

    TEST_ASSERT_EQUAL(TLS_RESULT_CLOSED, result);
}

/**
 * Test that a plain text request fails the handshake.
 */
static void testPlainBytesFailHandshake(void)
{
    TlsServerContext context;
    TlsSession       session;
    Loopback         loopback(CLIENT_MODE_PLAIN, false);

    initContext(context);
    TEST_ASSERT_TRUE(session.init(context, static_cast<int>(loopback.getSocket())));

    TEST_ASSERT_EQUAL(TLS_RESULT_ERROR, driveHandshake(session));
    TEST_ASSERT_FALSE(session.isHandshakeDone());
}

/**
 * Test that a TLS 1.2 client, which offers only a CBC cipher suite, fails the
 * handshake, because the server accepts only AEAD cipher suites.
 */
static void testCbcOnlyClientFailsHandshake(void)
{
    TlsServerContext context;
    TlsSession       session;
    Loopback         loopback(CLIENT_MODE_CBC_ONLY, true);

    initContext(context);
    TEST_ASSERT_TRUE(session.init(context, static_cast<int>(loopback.getSocket())));

    TEST_ASSERT_EQUAL(TLS_RESULT_ERROR, driveHandshake(session));
    TEST_ASSERT_FALSE(session.isHandshakeDone());

    waitForClientHandshake(loopback.getResult());
    loopback.getResult().isDone = true;
    TEST_ASSERT_NOT_EQUAL(0, loopback.getResult().handshakeRet);
}

/**
 * Test that the context rejects data which is not a PEM.
 */
static void testInitFailsOnGarbagePem(void)
{
    TlsServerContext context;
    const char*      garbage = "garbage";

    TEST_ASSERT_FALSE(context.isReady());
    TEST_ASSERT_FALSE(context.init(reinterpret_cast<const uint8_t*>(garbage), strlen(garbage), reinterpret_cast<const uint8_t*>(garbage), strlen(garbage), nullptr));
    TEST_ASSERT_FALSE(context.isReady());
}

/**
 * Test that the context rejects a certificate, whose public key doesn't
 * belong to the private key.
 */
static void testInitFailsOnMismatchedPair(void)
{
    TlsServerContext context;
    String           certPemA;
    String           keyPemA;
    String           certPemB;
    String           keyPemB;

    TEST_ASSERT_TRUE(TlsCertGenerator::generate("pixelix-a", certPemA, keyPemA));
    TEST_ASSERT_TRUE(TlsCertGenerator::generate("pixelix-b", certPemB, keyPemB));

    TEST_ASSERT_FALSE(context.init(reinterpret_cast<const uint8_t*>(certPemA.c_str()), certPemA.length(), reinterpret_cast<const uint8_t*>(keyPemB.c_str()), keyPemB.length(), nullptr));
    TEST_ASSERT_FALSE(context.isReady());

    /* The matching pair is still accepted. */
    TEST_ASSERT_TRUE(context.init(reinterpret_cast<const uint8_t*>(certPemB.c_str()), certPemB.length(), reinterpret_cast<const uint8_t*>(keyPemB.c_str()), keyPemB.length(), nullptr));
    TEST_ASSERT_TRUE(context.isReady());
}

/**
 * Test that a read doesn't drop a pending write from wantsWrite().
 */
static void testWantsWriteSurvivesRead(void)
{
    TlsServerContext     context;
    TlsSession           session;
    Loopback             loopback(CLIENT_MODE_STALL, false);
    std::vector<uint8_t> chunk(4096U, 0x5AU);
    size_t               written  = 0U;
    size_t               total    = 0U;
    TlsResult            result   = TLS_RESULT_OK;
    const auto           deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(TEST_TIMEOUT);
    int                  sndBuf   = 4096;

    (void)setsockopt(loopback.getSocket(), SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&sndBuf), sizeof(sndBuf));

    initContext(context);
    TEST_ASSERT_TRUE(session.init(context, static_cast<int>(loopback.getSocket())));
    TEST_ASSERT_EQUAL(TLS_RESULT_OK, driveHandshake(session));

    /* The client doesn't read, therefore the socket becomes full. */
    while ((TLS_RESULT_OK == result) && (total < (512U * 1024U * 1024U)) && (std::chrono::steady_clock::now() < deadline))
    {
        result  = session.write(chunk.data(), chunk.size(), written);
        total  += written;
    }

    TEST_ASSERT_EQUAL(TLS_RESULT_WANT_IO, result);
    TEST_ASSERT_TRUE(session.wantsWrite());

    /* The peer sends nothing, a read must not touch the pending write. */
    {
        uint8_t buffer[16U];
        size_t  received = 0U;

        TEST_ASSERT_EQUAL(TLS_RESULT_WANT_IO, session.read(buffer, sizeof(buffer), received));
        TEST_ASSERT_TRUE(session.wantsWrite());
    }

    /* Let the client drain, the same write completes. */
    loopback.getResult().drain = true;
    result                     = TLS_RESULT_WANT_IO;

    while ((TLS_RESULT_WANT_IO == result) && (std::chrono::steady_clock::now() < deadline))
    {
        result = session.write(chunk.data(), chunk.size(), written);

        if (TLS_RESULT_WANT_IO == result)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    TEST_ASSERT_EQUAL(TLS_RESULT_OK, result);
    TEST_ASSERT_FALSE(session.wantsWrite());
}

/**
 * Test that flush() sends the pending output and clears wantsWrite().
 */
static void testFlushSendsPendingOutput(void)
{
    TlsServerContext     context;
    TlsSession           session;
    Loopback             loopback(CLIENT_MODE_STALL, false);
    std::vector<uint8_t> chunk(4096U, 0xA5U);
    size_t               written  = 0U;
    size_t               total    = 0U;
    TlsResult            result   = TLS_RESULT_OK;
    const auto           deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(TEST_TIMEOUT);
    int                  sndBuf   = 4096;

    (void)setsockopt(loopback.getSocket(), SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&sndBuf), sizeof(sndBuf));

    initContext(context);
    TEST_ASSERT_TRUE(session.init(context, static_cast<int>(loopback.getSocket())));

    /* Not possible before the handshake. */
    TEST_ASSERT_EQUAL(TLS_RESULT_ERROR, session.flush());

    TEST_ASSERT_EQUAL(TLS_RESULT_OK, driveHandshake(session));

    /* Nothing pending. */
    TEST_ASSERT_EQUAL(TLS_RESULT_OK, session.flush());
    TEST_ASSERT_FALSE(session.wantsWrite());

    /* The client doesn't read, therefore the socket becomes full. */
    while ((TLS_RESULT_OK == result) && (total < (512U * 1024U * 1024U)) && (std::chrono::steady_clock::now() < deadline))
    {
        result  = session.write(chunk.data(), chunk.size(), written);
        total  += written;
    }

    TEST_ASSERT_EQUAL(TLS_RESULT_WANT_IO, result);
    TEST_ASSERT_TRUE(session.wantsWrite());

    /* Let the client drain, the pending output is sent by flush(). */
    loopback.getResult().drain = true;
    result                     = TLS_RESULT_WANT_IO;

    while ((TLS_RESULT_WANT_IO == result) && (std::chrono::steady_clock::now() < deadline))
    {
        result = session.flush();

        if (TLS_RESULT_WANT_IO == result)
        {
            TEST_ASSERT_TRUE(session.wantsWrite());
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    TEST_ASSERT_EQUAL(TLS_RESULT_OK, result);
    TEST_ASSERT_FALSE(session.wantsWrite());
}

/**
 * Test that new data, written after pending output was sent by flush(), arrives
 * at the peer byte-exact. This is the sequence the AsyncTCP uses for output,
 * which a read left behind: a write alone would only send the pending output and
 * report the new data as written, although it was never sent.
 * The pending output is created by a write here, because it is the same state
 * of the session and can be created deterministically.
 */
static void testWriteAfterPendingOutput(void)
{
    TlsServerContext           context;
    TlsSession                 session;
    Loopback                   loopback(CLIENT_MODE_STALL, false);
    std::vector<uint8_t>       chunk(1000U);
    std::vector<uint8_t>       newData(1000U);
    std::vector<unsigned char> expected;
    size_t                     written  = 0U;
    TlsResult                  result   = TLS_RESULT_OK;
    uint8_t                    pattern  = 0U;
    const auto                 deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(TEST_TIMEOUT);
    int                        sndBuf   = 4096;
    bool                       isEqual  = false;

    (void)setsockopt(loopback.getSocket(), SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&sndBuf), sizeof(sndBuf));

    initContext(context);
    TEST_ASSERT_TRUE(session.init(context, static_cast<int>(loopback.getSocket())));
    TEST_ASSERT_EQUAL(TLS_RESULT_OK, driveHandshake(session));

    /* The client doesn't read, therefore the socket becomes full. Every chunk
     * has its own pattern, so a lost or repeated chunk is detected.
     */
    while ((TLS_RESULT_OK == result) && (std::chrono::steady_clock::now() < deadline))
    {
        ++pattern;

        for (size_t idx = 0U; idx < chunk.size(); ++idx)
        {
            chunk[idx] = static_cast<uint8_t>(pattern + idx);
        }

        result = session.write(chunk.data(), chunk.size(), written);

        if (TLS_RESULT_OK == result)
        {
            TEST_ASSERT_EQUAL_UINT32(chunk.size(), written);
            expected.insert(expected.end(), chunk.begin(), chunk.end());
        }
    }

    TEST_ASSERT_EQUAL(TLS_RESULT_WANT_IO, result);
    TEST_ASSERT_TRUE(session.wantsWrite());

    /* The record of the last chunk is pending in the session. */
    expected.insert(expected.end(), chunk.begin(), chunk.end());

    /* Let the client drain, the pending output is sent by flush(). */
    loopback.getResult().drain = true;
    result                     = TLS_RESULT_WANT_IO;

    while ((TLS_RESULT_WANT_IO == result) && (std::chrono::steady_clock::now() < deadline))
    {
        result = session.flush();

        if (TLS_RESULT_WANT_IO == result)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    TEST_ASSERT_EQUAL(TLS_RESULT_OK, result);

    /* New data after the pending output. */
    for (size_t idx = 0U; idx < newData.size(); ++idx)
    {
        newData[idx] = static_cast<uint8_t>(0xFFU - (idx & 0xFFU));
    }

    result = TLS_RESULT_WANT_IO;

    while ((TLS_RESULT_WANT_IO == result) && (std::chrono::steady_clock::now() < deadline))
    {
        result = session.write(newData.data(), newData.size(), written);

        if (TLS_RESULT_WANT_IO == result)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    TEST_ASSERT_EQUAL(TLS_RESULT_OK, result);
    TEST_ASSERT_EQUAL_UINT32(newData.size(), written);
    expected.insert(expected.end(), newData.begin(), newData.end());

    /* The client receives every byte exactly once. */
    while ((false == isEqual) && (std::chrono::steady_clock::now() < deadline))
    {
        {
            std::lock_guard<std::mutex> guard(loopback.getResult().rxMutex);

            isEqual = (expected.size() <= loopback.getResult().rxData.size());
        }

        if (false == isEqual)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    {
        std::lock_guard<std::mutex> guard(loopback.getResult().rxMutex);

        TEST_ASSERT_EQUAL_UINT32(expected.size(), loopback.getResult().rxData.size());
        TEST_ASSERT_TRUE(expected == loopback.getResult().rxData);
    }
}
