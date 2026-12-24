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
 * @file   test_AsyncTcpTls.cpp
 * @brief  Test the TLS server of the native asynchronous TCP.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
/* The socket headers must come first, see AsyncTCP.cpp. */
#include <SocketCompat.hpp>

#include <unity.h>
#include <Util.h>
#include <AsyncTCP.h>
#include <TlsCertGenerator.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ssl.h>
#include <psa/crypto.h>
#include <atomic>
#include <chrono>
#include <functional>
#include <map>
#include <stdlib.h>
#include <string.h>
#include <string>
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

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void testSecureEcho(void);
static void testSecureEchoLarge(void);
static void testBeginSecureFailsOnMissingFile(void);
static void testPlainRequestOnTlsPort(void);
static void testHandshakeTimeout(void);
static void testSessionLimit(void);
static void testBeginSecureRefusedWhileSessionAlive(void);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Port of the TLS test server. */
static const uint16_t TEST_PORT       = 18443U;

/** Port of the server, which shall fail to start. */
static const uint16_t TEST_PORT_FAIL  = 18444U;

/** Timeout in ms of a blocking client receive. A hang fails the test instead of blocking the CI. */
static const uint32_t TEST_TIMEOUT    = 5000U;

/** Max. time in ms to wait until the server released all clients. */
static const uint32_t RELEASE_TIMEOUT = 15000U;

/** Filename of the certificate, which the SSL file handler serves. */
static const char* CERT_FILE          = "/tls/cert.pem";

/** Filename of the private key, which the SSL file handler serves. */
static const char* KEY_FILE           = "/tls/key.pem";

/** Number of TLS sessions, the server accepts concurrently. */
static const uint32_t MAX_SESSIONS    = CONFIG_TLS_MAX_SESSIONS;

/** Generated certificate in PEM format. */
static String gCertPem;

/** Generated private key in PEM format. */
static String gKeyPem;

/** Number of clients, which the server accepted and not released yet. */
static std::atomic<int> gActiveClients(0);

/** Received data per client, which is not echoed yet. Used by the event loop thread only. */
static std::map<AsyncClient*, std::string> gEchoPending;

/** Size of the short echo message in byte. */
static const size_t ECHO_SIZE_SMALL = 23U;

/** Size of the large echo message in byte. It exceeds the receive buffer, a TLS record and the transmit buffer. */
static const size_t ECHO_SIZE_LARGE = 50000U;

/**
 * The TLS test server. It lives until the end of the process, because the
 * event loop may still refer to it shortly after end().
 */
static AsyncServer gServer(TEST_PORT);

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

    (void)SocketCompat::init();
    (void)TlsCertGenerator::generate("pixelix-test", gCertPem, gKeyPem);

    UNITY_BEGIN();

    RUN_TEST(testSecureEcho);
    RUN_TEST(testSecureEchoLarge);
    RUN_TEST(testBeginSecureFailsOnMissingFile);
    RUN_TEST(testPlainRequestOnTlsPort);
    RUN_TEST(testHandshakeTimeout);
    RUN_TEST(testSessionLimit);
    RUN_TEST(testBeginSecureRefusedWhileSessionAlive);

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
 * It waits until the server released every client, so the next test starts
 * without a registered client.
 */
extern void tearDown(void)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(RELEASE_TIMEOUT);

    while ((0 != gActiveClients) && (std::chrono::steady_clock::now() < deadline))
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    gServer.end();

    TEST_ASSERT_EQUAL(0, gActiveClients.load());
    TEST_ASSERT_EQUAL_UINT32(0U, AsyncClient::getTlsSessionCount());
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Copy a string to a buffer allocated by malloc().
 *
 * @param[in]  str  The string.
 * @param[out] buf  The allocated buffer.
 *
 * @return Size of the buffer in byte or 0, if the allocation failed.
 */
static int copyToHeap(const String& str, uint8_t** buf)
{
    int      size   = 0;
    uint8_t* buffer = static_cast<uint8_t*>(malloc(str.length()));

    if (nullptr != buffer)
    {
        memcpy(buffer, str.c_str(), str.length());
        *buf = buffer;
        size = static_cast<int>(str.length());
    }

    return size;
}

/**
 * SSL file handler, which serves the generated certificate and key.
 *
 * @param[in]  arg      Not used.
 * @param[in]  filename Name of the requested file.
 * @param[out] buf      The allocated buffer with the file content.
 *
 * @return Size of the file in byte or 0, if it doesn't exist.
 */
static int sslFileHandler(void* arg, const char* filename, uint8_t** buf)
{
    int size = 0;

    UTIL_NOT_USED(arg);

    if (0 == strcmp(filename, CERT_FILE))
    {
        size = copyToHeap(gCertPem, buf);
    }
    else if (0 == strcmp(filename, KEY_FILE))
    {
        size = copyToHeap(gKeyPem, buf);
    }
    else
    {
        ;
    }

    return size;
}

/**
 * SSL file handler, which serves the certificate only.
 *
 * @param[in]  arg      Not used.
 * @param[in]  filename Name of the requested file.
 * @param[out] buf      The allocated buffer with the file content.
 *
 * @return Size of the file in byte or 0, if it doesn't exist.
 */
static int sslFileHandlerNoKey(void* arg, const char* filename, uint8_t** buf)
{
    int size = 0;

    UTIL_NOT_USED(arg);

    if (0 == strcmp(filename, CERT_FILE))
    {
        size = copyToHeap(gCertPem, buf);
    }

    return size;
}

/**
 * Echo as much pending data as the transmit buffer of the client takes.
 *
 * @param[in] client    The client.
 */
static void echoPending(AsyncClient* client)
{
    std::string& pending  = gEchoPending[client];
    size_t       accepted = 1U;

    while ((false == pending.empty()) && (0U < accepted))
    {
        accepted = client->add(pending.data(), pending.size());

        if (0U < accepted)
        {
            (void)client->send();
            pending.erase(0U, accepted);
        }
    }
}

/**
 * Handle an accepted client: echo the received data and release the client
 * after the connection is closed, like the webserver does. Data which doesn't
 * fit into the transmit buffer is echoed after the next acknowledge or poll.
 *
 * @param[in] arg       Not used.
 * @param[in] client    The accepted client.
 */
static void onClientConnect(void* arg, AsyncClient* client)
{
    UTIL_NOT_USED(arg);

    ++gActiveClients;

    client->onData(
        [](void* dataArg, AsyncClient* dataClient, void* data, size_t len) {
            UTIL_NOT_USED(dataArg);

            gEchoPending[dataClient].append(static_cast<const char*>(data), len);
            echoPending(dataClient);
        },
        nullptr);

    client->onAck(
        [](void* ackArg, AsyncClient* ackClient, size_t len, uint32_t time) {
            UTIL_NOT_USED(ackArg);
            UTIL_NOT_USED(len);
            UTIL_NOT_USED(time);

            echoPending(ackClient);
        },
        nullptr);

    client->onPoll(
        [](void* pollArg, AsyncClient* pollClient) {
            UTIL_NOT_USED(pollArg);

            echoPending(pollClient);
        },
        nullptr);

    client->onDisconnect(
        [](void* disconnectArg, AsyncClient* disconnectClient) {
            UTIL_NOT_USED(disconnectArg);

            (void)gEchoPending.erase(disconnectClient);
            delete disconnectClient;
            --gActiveClients;
        },
        nullptr);
}

/**
 * Start the TLS test server.
 */
static void startSecureServer()
{
    gServer.onClient(onClientConnect, nullptr);
    gServer.onSslFileRequest(sslFileHandler, nullptr);
    gServer.beginSecure(CERT_FILE, KEY_FILE, nullptr);

    TEST_ASSERT_EQUAL(LISTEN, gServer.status());
}

/**
 * Set the socket to blocking mode and bound every blocking receive and send.
 *
 * @param[in] sock  The socket.
 */
static void setBlocking(SocketCompat::Socket sock)
{
#ifdef _WIN32
    u_long      mode    = 0UL;
    const DWORD timeout = static_cast<DWORD>(TEST_TIMEOUT);

    (void)ioctlsocket(sock, FIONBIO, &mode);
    (void)setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
    (void)setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
#else  /* _WIN32 */
    struct timeval timeout;

    timeout.tv_sec  = static_cast<time_t>(TEST_TIMEOUT / 1000U);
    timeout.tv_usec = 0;

    (void)fcntl(sock, F_SETFL, fcntl(sock, F_GETFL, 0) & ~O_NONBLOCK);
    (void)setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    (void)setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
#endif /* _WIN32 */
}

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
 * Run the TLS echo with the connected, blocking socket.
 *
 * @param[in] sock      The socket.
 * @param[in] message   The data to send.
 *
 * @return If the data came back unchanged, it returns true. Otherwise false.
 */
static bool runTlsEcho(SocketCompat::Socket& sock, const std::vector<char>& message)
{
    const size_t             length = message.size();
    std::vector<char>        received;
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

        ret = mbedtls_ssl_setup(&ssl, &conf);
    }

    if (0 == ret)
    {
        mbedtls_ssl_set_bio(&ssl, &sock, clientSend, clientRecv, nullptr);

        ret = mbedtls_ssl_handshake(&ssl);
    }

    if (0 == ret)
    {
        size_t offset = 0U;

        while ((offset < length) && (0 <= ret))
        {
            ret = mbedtls_ssl_write(&ssl, reinterpret_cast<const unsigned char*>(&message[offset]), length - offset);

            if (0 < ret)
            {
                offset += static_cast<size_t>(ret);
            }
        }
    }

    while ((received.size() < length) && (0 <= ret))
    {
        unsigned char buffer[2048U];

        ret = mbedtls_ssl_read(&ssl, buffer, sizeof(buffer));

        if (0 < ret)
        {
            received.insert(received.end(), buffer, buffer + ret);
        }
        else if (MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET == ret)
        {
            ret = 0;
        }
        else if (0 == ret)
        {
            /* Closed by the server. */
            ret = -1;
        }
        else
        {
            ;
        }
    }

    if (0 <= ret)
    {
        (void)mbedtls_ssl_close_notify(&ssl);
    }

    mbedtls_ssl_free(&ssl);
    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);
    mbedtls_ssl_config_free(&conf);

    return (received == message);
}

/**
 * Connect a TLS client to the test server, send a message and expect it back.
 * The client runs in its own thread, its receives are bounded by TEST_TIMEOUT.
 *
 * @param[in] size  Size of the message in byte.
 *
 * @return If the data came back unchanged, it returns true. Otherwise false.
 */
static bool secureEcho(size_t size)
{
    std::atomic<bool> isEchoOk(false);
    std::vector<char> message(size);

    for (size_t idx = 0U; idx < size; ++idx)
    {
        message[idx] = static_cast<char>('A' + (idx % 26U));
    }

    std::thread client(
        [&isEchoOk, &message]() {
            SocketCompat::Socket sock = SocketCompat::connectTo("127.0.0.1", TEST_PORT, TEST_TIMEOUT);

            if (SocketCompat::INVALID_SOCKET_HANDLE != sock)
            {
                setBlocking(sock);
                isEchoOk = runTlsEcho(sock, message);
                SocketCompat::closeSocket(sock);
            }
        });

    client.join();

    return isEchoOk;
}

/**
 * Wait until the server closed the connection. Received data, e.g. an alert,
 * is discarded.
 *
 * @param[in] sock      The connected, non-blocking socket.
 * @param[in] timeout   Max. time to wait in ms.
 *
 * @return Time in ms until the connection was closed or a value greater than timeout.
 */
static uint32_t waitForClose(SocketCompat::Socket sock, uint32_t timeout)
{
    const auto start    = std::chrono::steady_clock::now();
    const auto deadline = start + std::chrono::milliseconds(timeout);
    bool       isClosed = false;

    while ((false == isClosed) && (std::chrono::steady_clock::now() < deadline))
    {
        if (true == SocketCompat::waitFor(sock, 10U, false))
        {
            char buffer[256U];
            int  received = SocketCompat::receiveData(sock, buffer, sizeof(buffer));

            if ((0 == received) ||
                ((0 > received) && (false == SocketCompat::wouldBlock())))
            {
                isClosed = true;
            }
        }
    }

    return (true == isClosed) ? static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count()) : (timeout + 1U);
}

/**
 * Test a TLS echo via the asynchronous TCP server.
 */
static void testSecureEcho(void)
{
    startSecureServer();

    TEST_ASSERT_TRUE(secureEcho(ECHO_SIZE_SMALL));
}

/**
 * Test a TLS echo, which needs several records, receives and partial writes.
 */
static void testSecureEchoLarge(void)
{
    startSecureServer();

    TEST_ASSERT_TRUE(secureEcho(ECHO_SIZE_LARGE));
}

/**
 * Test that the server doesn't listen, if a TLS file is missing.
 */
static void testBeginSecureFailsOnMissingFile(void)
{
    AsyncServer server(TEST_PORT_FAIL);

    /* No file handler at all. */
    server.beginSecure(CERT_FILE, KEY_FILE, nullptr);
    TEST_ASSERT_EQUAL(CLOSED, server.status());

    /* The private key is missing. */
    server.onSslFileRequest(sslFileHandlerNoKey, nullptr);
    server.beginSecure(CERT_FILE, KEY_FILE, nullptr);
    TEST_ASSERT_EQUAL(CLOSED, server.status());

    /* The certificate is missing. */
    server.onSslFileRequest(sslFileHandler, nullptr);
    server.beginSecure("/tls/unknown.pem", KEY_FILE, nullptr);
    TEST_ASSERT_EQUAL(CLOSED, server.status());
}

/**
 * Test that a plain HTTP request on the TLS port closes the connection and
 * the server keeps serving TLS clients.
 */
static void testPlainRequestOnTlsPort(void)
{
    const char*          request = "GET / HTTP/1.1\r\nHost: pixelix\r\n\r\n";
    SocketCompat::Socket sock    = SocketCompat::INVALID_SOCKET_HANDLE;

    startSecureServer();

    sock = SocketCompat::connectTo("127.0.0.1", TEST_PORT, TEST_TIMEOUT);
    TEST_ASSERT_TRUE(SocketCompat::INVALID_SOCKET_HANDLE != sock);
    TEST_ASSERT_EQUAL(static_cast<int>(strlen(request)), SocketCompat::sendData(sock, request, strlen(request)));

    TEST_ASSERT_LESS_OR_EQUAL_UINT32(1000U, waitForClose(sock, 2000U));
    SocketCompat::closeSocket(sock);

    TEST_ASSERT_TRUE(secureEcho(ECHO_SIZE_SMALL));
}

/**
 * Test that a client, which doesn't handshake, is closed after the handshake timeout.
 */
static void testHandshakeTimeout(void)
{
    SocketCompat::Socket sock    = SocketCompat::INVALID_SOCKET_HANDLE;
    uint32_t             elapsed = 0U;

    startSecureServer();

    sock = SocketCompat::connectTo("127.0.0.1", TEST_PORT, TEST_TIMEOUT);
    TEST_ASSERT_TRUE(SocketCompat::INVALID_SOCKET_HANDLE != sock);

    elapsed = waitForClose(sock, 13000U);
    SocketCompat::closeSocket(sock);

    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(10000U, elapsed);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(12000U, elapsed);
}

/**
 * Test that the server closes a TLS connection at once, if the max. number of
 * TLS sessions is reached.
 */
static void testSessionLimit(void)
{
    std::vector<SocketCompat::Socket> socks;
    SocketCompat::Socket              rejected = SocketCompat::INVALID_SOCKET_HANDLE;
    const auto                        deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(TEST_TIMEOUT);

    startSecureServer();

    for (uint32_t idx = 0U; idx < MAX_SESSIONS; ++idx)
    {
        SocketCompat::Socket sock = SocketCompat::connectTo("127.0.0.1", TEST_PORT, TEST_TIMEOUT);

        TEST_ASSERT_TRUE(SocketCompat::INVALID_SOCKET_HANDLE != sock);
        socks.push_back(sock);
    }

    /* The server accepted every session, before the next one connects. */
    while ((static_cast<int>(MAX_SESSIONS) > gActiveClients) && (std::chrono::steady_clock::now() < deadline))
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    TEST_ASSERT_EQUAL(static_cast<int>(MAX_SESSIONS), gActiveClients.load());

    rejected = SocketCompat::connectTo("127.0.0.1", TEST_PORT, TEST_TIMEOUT);
    TEST_ASSERT_TRUE(SocketCompat::INVALID_SOCKET_HANDLE != rejected);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(1000U, waitForClose(rejected, 2000U));
    SocketCompat::closeSocket(rejected);

    /* The accepted sessions are still open. */
    for (SocketCompat::Socket sock : socks)
    {
        TEST_ASSERT_FALSE(SocketCompat::waitFor(sock, 10U, false));
    }

    TEST_ASSERT_EQUAL(static_cast<int>(MAX_SESSIONS), gActiveClients.load());

    for (SocketCompat::Socket sock : socks)
    {
        SocketCompat::closeSocket(sock);
    }
}

/**
 * Wait until the number of active clients reaches the expected value.
 *
 * @param[in] expected  Expected number of active clients.
 * @param[in] timeout   Max. time to wait in ms.
 */
static void waitForActiveClients(int expected, uint32_t timeout)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout);

    while ((expected != gActiveClients) && (std::chrono::steady_clock::now() < deadline))
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

/**
 * Test that the server refuses to begin again, while a client still uses the
 * TLS context, and begins again after the client is released.
 */
static void testBeginSecureRefusedWhileSessionAlive(void)
{
    SocketCompat::Socket sock = SocketCompat::INVALID_SOCKET_HANDLE;

    startSecureServer();

    sock = SocketCompat::connectTo("127.0.0.1", TEST_PORT, TEST_TIMEOUT);
    TEST_ASSERT_TRUE(SocketCompat::INVALID_SOCKET_HANDLE != sock);

    waitForActiveClients(1, TEST_TIMEOUT);
    TEST_ASSERT_EQUAL(1, gActiveClients.load());

    /* The client keeps its TLS session after the server stopped listening. */
    gServer.end();
    gServer.beginSecure(CERT_FILE, KEY_FILE, nullptr);
    TEST_ASSERT_EQUAL(CLOSED, gServer.status());

    /* After the client is released, the server begins again. */
    SocketCompat::closeSocket(sock);
    waitForActiveClients(0, RELEASE_TIMEOUT);
    TEST_ASSERT_EQUAL(0, gActiveClients.load());

    gServer.beginSecure(CERT_FILE, KEY_FILE, nullptr);
    TEST_ASSERT_EQUAL(LISTEN, gServer.status());
}
