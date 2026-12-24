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
 * @file   test_WiFiClientSecure.cpp
 * @brief  Test the TLS client of the native environment against a local TLS server.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <SocketCompat.hpp>

#include <unity.h>
#include <Util.h>
#include <WiFiClientSecure.h>
#include <WString.h>
#include <TlsCertGenerator.h>
#include <TlsServerContext.h>
#include <TlsSession.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/ecp.h>
#include <mbedtls/entropy.h>
#include <mbedtls/pk.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>
#include <atomic>
#include <chrono>
#include <string.h>
#include <thread>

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

/** What the test server does after the accept. */
enum ServerMode
{
    SERVER_MODE_ECHO = 0, /**< TLS handshake, then echo everything. */
    SERVER_MODE_SILENT    /**< Accept and never answer. */
};

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Overall timeout of a test in ms. A hang fails the test instead of blocking the CI. */
static const uint32_t TEST_TIMEOUT = 10000U;

/** Host name of the server certificate, which is also the connect target. */
static const char* SERVER_NAME     = "localhost";

/******************************************************************************
 * Local Classes
 *****************************************************************************/

/**
 * Local server on the loopback interface, which runs in its own thread.
 * No Unity assertion is used in the thread.
 */
class TestServer
{
public:

    /**
     * Create the listening socket and start the server thread.
     *
     * @param[in] mode      The server mode.
     * @param[in] certPem   Certificate of the server, only used for the echo mode.
     * @param[in] keyPem    Private key of the server, only used for the echo mode.
     */
    TestServer(ServerMode mode, const String& certPem, const String& keyPem) :
        m_listenSock(SocketCompat::INVALID_SOCKET_HANDLE),
        m_port(0U),
        m_mode(mode),
        m_context(),
        m_isStopped(false),
        m_isHandshakeOk(false),
        m_thread()
    {
        struct sockaddr_in addr;
        socklen_t          addrLen = static_cast<socklen_t>(sizeof(addr));

        TEST_ASSERT_TRUE(SocketCompat::init());

        if (SERVER_MODE_ECHO == mode)
        {
            TEST_ASSERT_TRUE(m_context.init(reinterpret_cast<const uint8_t*>(certPem.c_str()), certPem.length(), reinterpret_cast<const uint8_t*>(keyPem.c_str()), keyPem.length(), nullptr));
        }

        m_listenSock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        TEST_ASSERT_TRUE(SocketCompat::INVALID_SOCKET_HANDLE != m_listenSock);

        memset(&addr, 0, sizeof(addr));
        addr.sin_family      = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port        = 0U;

        TEST_ASSERT_EQUAL(0, ::bind(m_listenSock, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)));
        TEST_ASSERT_EQUAL(0, ::listen(m_listenSock, 1));
        TEST_ASSERT_EQUAL(0, ::getsockname(m_listenSock, reinterpret_cast<struct sockaddr*>(&addr), &addrLen));

        m_port   = ntohs(addr.sin_port);
        m_thread = std::thread(&TestServer::run, this);
    }

    /**
     * Stop the server thread and close the listening socket.
     */
    ~TestServer()
    {
        m_isStopped = true;

        if (true == m_thread.joinable())
        {
            m_thread.join();
        }

        SocketCompat::closeSocket(m_listenSock);
    }

    /**
     * Get the port of the server.
     *
     * @return Port
     */
    uint16_t getPort() const
    {
        return m_port;
    }

    /**
     * Did the TLS handshake of the server side succeed?
     *
     * @return If successful, it returns true. Otherwise false.
     */
    bool isHandshakeOk() const
    {
        return m_isHandshakeOk;
    }

private:

    SocketCompat::Socket m_listenSock;    /**< Listening socket. */
    uint16_t             m_port;          /**< Port of the listening socket. */
    ServerMode           m_mode;          /**< Server mode. */
    TlsServerContext     m_context;       /**< TLS server context. */
    std::atomic<bool>    m_isStopped;     /**< The thread shall finish. */
    std::atomic<bool>    m_isHandshakeOk; /**< The handshake of the server side succeeded. */
    std::thread          m_thread;        /**< Server thread. */

    TestServer(const TestServer&);
    TestServer& operator=(const TestServer&);

    /**
     * Server thread.
     */
    void run()
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(TEST_TIMEOUT);

        while ((false == m_isStopped) &&
               (std::chrono::steady_clock::now() < deadline) &&
               (false == SocketCompat::waitFor(m_listenSock, 10U, false)))
        {
            ;
        }

        if ((false == m_isStopped) &&
            (std::chrono::steady_clock::now() < deadline))
        {
            SocketCompat::Socket sock = ::accept(m_listenSock, nullptr, nullptr);

            if (SocketCompat::INVALID_SOCKET_HANDLE != sock)
            {
                if (SERVER_MODE_ECHO == m_mode)
                {
                    serve(sock, deadline);
                }
                else
                {
                    while ((false == m_isStopped) &&
                           (std::chrono::steady_clock::now() < deadline))
                    {
                        std::this_thread::sleep_for(std::chrono::milliseconds(5));
                    }
                }

                SocketCompat::closeSocket(sock);
            }
        }
    }

    /**
     * Handshake and echo until the client closes or the server is stopped.
     *
     * @param[in] sock      The accepted socket.
     * @param[in] deadline  Latest end of the session.
     */
    void serve(SocketCompat::Socket sock, const std::chrono::steady_clock::time_point& deadline)
    {
        TlsSession session;
        TlsResult  result = TLS_RESULT_ERROR;

        if (true == session.init(m_context, static_cast<int>(sock)))
        {
            do
            {
                result = session.handshake();

                if (TLS_RESULT_WANT_IO == result)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            }
            while ((TLS_RESULT_WANT_IO == result) && (false == m_isStopped) && (std::chrono::steady_clock::now() < deadline));
        }

        if (TLS_RESULT_OK == result)
        {
            m_isHandshakeOk = true;

            echo(session, deadline);
        }
    }

    /**
     * Echo everything until the client closes or the server is stopped.
     *
     * @param[in,out] session   The established session.
     * @param[in]     deadline  Latest end of the session.
     */
    void echo(TlsSession& session, const std::chrono::steady_clock::time_point& deadline)
    {
        uint8_t   buffer[512U];
        TlsResult result = TLS_RESULT_OK;

        while ((TLS_RESULT_OK == result) || (TLS_RESULT_WANT_IO == result))
        {
            size_t received = 0U;

            if ((true == m_isStopped) || (std::chrono::steady_clock::now() >= deadline))
            {
                result = TLS_RESULT_CLOSED;
            }
            else
            {
                result = session.read(buffer, sizeof(buffer), received);
            }

            if (TLS_RESULT_OK == result)
            {
                size_t offset = 0U;

                while ((offset < received) && ((TLS_RESULT_OK == result) || (TLS_RESULT_WANT_IO == result)) && (false == m_isStopped))
                {
                    size_t written = 0U;

                    result         = session.write(&buffer[offset], received - offset, written);

                    if (TLS_RESULT_OK == result)
                    {
                        offset += written;
                    }
                    else if (TLS_RESULT_WANT_IO == result)
                    {
                        std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    }
                    else
                    {
                        ;
                    }
                }
            }
            else if (TLS_RESULT_WANT_IO == result)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            else
            {
                ;
            }
        }
    }
};

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void testConnectInsecure(void);
static void testRequestResponse(void);
static void testVerifyWithCaSucceeds(void);
static void testVerifyWithoutCaFails(void);
static void testHandshakeTimeout(void);
static void testInsecureIgnoresTime(void);
static void testNotHandshakenClient(void);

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

    RUN_TEST(testConnectInsecure);
    RUN_TEST(testRequestResponse);
    RUN_TEST(testVerifyWithCaSucceeds);
    RUN_TEST(testVerifyWithoutCaFails);
    RUN_TEST(testHandshakeTimeout);
    RUN_TEST(testInsecureIgnoresTime);
    RUN_TEST(testNotHandshakenClient);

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
 * Create a self-signed certificate for "localhost", which is not valid before 2030.
 *
 * @param[out] certPem  The certificate in PEM format.
 * @param[out] keyPem   The private key in PEM format.
 */
static void createFutureCert(String& certPem, String& keyPem)
{
    mbedtls_entropy_context  entropy;
    mbedtls_ctr_drbg_context drbg;
    mbedtls_pk_context       key;
    mbedtls_x509write_cert   crt;
    unsigned char            serial[8U] = { 0x40U, 1U, 2U, 3U, 4U, 5U, 6U, 7U };
    unsigned char            pemBuffer[2048U];
    int                      ret = 0;

    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_pk_init(&key);
    mbedtls_x509write_crt_init(&crt);

    TEST_ASSERT_EQUAL(PSA_SUCCESS, psa_crypto_init());
    TEST_ASSERT_EQUAL(0, mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, nullptr, 0U));
    TEST_ASSERT_EQUAL(0, mbedtls_pk_setup(&key, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY)));
    TEST_ASSERT_EQUAL(0, mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(key), mbedtls_ctr_drbg_random, &drbg));

    mbedtls_x509write_crt_set_version(&crt, MBEDTLS_X509_CRT_VERSION_3);
    mbedtls_x509write_crt_set_md_alg(&crt, MBEDTLS_MD_SHA256);
    mbedtls_x509write_crt_set_subject_key(&crt, &key);
    mbedtls_x509write_crt_set_issuer_key(&crt, &key);

    TEST_ASSERT_EQUAL(0, mbedtls_x509write_crt_set_serial_raw(&crt, serial, sizeof(serial)));
    TEST_ASSERT_EQUAL(0, mbedtls_x509write_crt_set_subject_name(&crt, "CN=localhost"));
    TEST_ASSERT_EQUAL(0, mbedtls_x509write_crt_set_issuer_name(&crt, "CN=localhost"));
    TEST_ASSERT_EQUAL(0, mbedtls_x509write_crt_set_validity(&crt, "20300101000000", "20491231235959"));

    memset(pemBuffer, 0, sizeof(pemBuffer));
    ret = mbedtls_x509write_crt_pem(&crt, pemBuffer, sizeof(pemBuffer), mbedtls_ctr_drbg_random, &drbg);

    if (0 == ret)
    {
        certPem = reinterpret_cast<const char*>(pemBuffer);
        memset(pemBuffer, 0, sizeof(pemBuffer));
        ret = mbedtls_pk_write_key_pem(&key, pemBuffer, sizeof(pemBuffer));
    }

    if (0 == ret)
    {
        keyPem = reinterpret_cast<const char*>(pemBuffer);
    }

    mbedtls_platform_zeroize(pemBuffer, sizeof(pemBuffer));
    mbedtls_x509write_crt_free(&crt);
    mbedtls_pk_free(&key);
    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);

    TEST_ASSERT_EQUAL(0, ret);
}

/**
 * Wait until data is available.
 *
 * @param[in] client    The client.
 * @param[in] count     Number of bytes to wait for.
 *
 * @return If the bytes are available, it returns true. Otherwise false.
 */
static bool waitForData(WiFiClientSecure& client, int count)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(TEST_TIMEOUT);

    while ((client.available() < count) &&
           (std::chrono::steady_clock::now() < deadline))
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    return (client.available() >= count);
}

/**
 * Connecting without verification succeeds, even for a self-signed certificate.
 */
static void testConnectInsecure(void)
{
    String certPem;
    String keyPem;

    TEST_ASSERT_TRUE(TlsCertGenerator::generate(SERVER_NAME, certPem, keyPem));

    {
        TestServer       server(SERVER_MODE_ECHO, certPem, keyPem);
        WiFiClientSecure client;

        client.setTimeout(5U);
        client.setHandshakeTimeout(5U);
        client.setInsecure();

        TEST_ASSERT_EQUAL(1, client.connect("127.0.0.1", server.getPort()));
        TEST_ASSERT_EQUAL_UINT8(1U, client.connected());

        /* The client may finish the handshake before the server does. */
        for (uint32_t waited = 0U; (false == server.isHandshakeOk()) && (waited < TEST_TIMEOUT); ++waited)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        TEST_ASSERT_TRUE(server.isHandshakeOk());

        client.stop();
        TEST_ASSERT_EQUAL_UINT8(0U, client.connected());
    }
}

/**
 * Data is encrypted in both directions.
 */
static void testRequestResponse(void)
{
    String certPem;
    String keyPem;

    TEST_ASSERT_TRUE(TlsCertGenerator::generate(SERVER_NAME, certPem, keyPem));

    {
        TestServer       server(SERVER_MODE_ECHO, certPem, keyPem);
        WiFiClientSecure client;
        char             buffer[5U] = { 0 };

        client.setTimeout(5U);
        client.setHandshakeTimeout(5U);
        client.setInsecure();

        TEST_ASSERT_EQUAL(1, client.connect("127.0.0.1", server.getPort()));
        TEST_ASSERT_EQUAL(4U, client.write(reinterpret_cast<const uint8_t*>("ping"), 4U));
        TEST_ASSERT_TRUE(waitForData(client, 4));
        TEST_ASSERT_EQUAL(4U, client.readBytes(buffer, 4U));
        TEST_ASSERT_EQUAL_STRING("ping", buffer);
        TEST_ASSERT_EQUAL(0, client.available());

        /* Peek keeps the byte. */
        TEST_ASSERT_EQUAL(4U, client.write(reinterpret_cast<const uint8_t*>("pong"), 4U));
        TEST_ASSERT_TRUE(waitForData(client, 4));
        TEST_ASSERT_EQUAL('p', client.peek());
        TEST_ASSERT_EQUAL('p', client.read());
        TEST_ASSERT_EQUAL('o', client.read());
    }
}

/**
 * The server certificate is accepted, if it is trusted and the name matches.
 */
static void testVerifyWithCaSucceeds(void)
{
    String certPem;
    String keyPem;

    TEST_ASSERT_TRUE(TlsCertGenerator::generate(SERVER_NAME, certPem, keyPem));

    {
        TestServer       server(SERVER_MODE_ECHO, certPem, keyPem);
        WiFiClientSecure client;

        client.setTimeout(5U);
        client.setHandshakeTimeout(5U);

        /* The client copies the certificate. */
        {
            String caPem = certPem;

            client.setCACert(caPem.c_str());
        }

        TEST_ASSERT_EQUAL(1, client.connect(SERVER_NAME, server.getPort()));
        TEST_ASSERT_EQUAL_UINT8(1U, client.connected());
    }
}

/**
 * Without a certificate authority the verification fails, like on the ESP32.
 */
static void testVerifyWithoutCaFails(void)
{
    String certPem;
    String keyPem;

    TEST_ASSERT_TRUE(TlsCertGenerator::generate(SERVER_NAME, certPem, keyPem));

    {
        TestServer       server(SERVER_MODE_ECHO, certPem, keyPem);
        WiFiClientSecure client;

        client.setTimeout(5U);
        client.setHandshakeTimeout(5U);

        TEST_ASSERT_EQUAL(0, client.connect(SERVER_NAME, server.getPort()));
        TEST_ASSERT_EQUAL_UINT8(0U, client.connected());
    }
}

/**
 * A server which never answers doesn't block the client longer than the handshake timeout.
 */
static void testHandshakeTimeout(void)
{
    const String     noCert;
    TestServer       server(SERVER_MODE_SILENT, noCert, noCert);
    WiFiClientSecure client;

    client.setTimeout(5U);
    client.setHandshakeTimeout(1U);
    client.setInsecure();

    const auto start   = std::chrono::steady_clock::now();
    const int  result  = client.connect("127.0.0.1", server.getPort());
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();

    TEST_ASSERT_EQUAL(0, result);
    TEST_ASSERT_TRUE(elapsed < 2000);
    TEST_ASSERT_EQUAL_UINT8(0U, client.connected());
}

/**
 * A client which is not connected or whose handshake failed behaves like a closed connection.
 */
static void testNotHandshakenClient(void)
{
    const String     noCert;
    TestServer       server(SERVER_MODE_SILENT, noCert, noCert);
    WiFiClientSecure client;
    uint8_t          buffer[4U] = { 0U };

    /* Never connected. */
    TEST_ASSERT_EQUAL_UINT8(0U, client.connected());
    TEST_ASSERT_EQUAL(0, client.available());
    TEST_ASSERT_EQUAL(-1, client.read(buffer, sizeof(buffer)));
    TEST_ASSERT_EQUAL_UINT(0U, client.write(buffer, sizeof(buffer)));

    /* The handshake fails, because the server never answers. */
    client.setHandshakeTimeout(1U);
    client.setInsecure();
    TEST_ASSERT_EQUAL(0, client.connect("127.0.0.1", server.getPort()));
    TEST_ASSERT_EQUAL_UINT8(0U, client.connected());
    TEST_ASSERT_EQUAL(0, client.available());
    TEST_ASSERT_EQUAL(-1, client.read(buffer, sizeof(buffer)));
    TEST_ASSERT_EQUAL_UINT(0U, client.write(buffer, sizeof(buffer)));
}

/**
 * Without verification the validity of the server certificate doesn't matter,
 * the clock of the device may not be set yet.
 */
static void testInsecureIgnoresTime(void)
{
    String certPem;
    String keyPem;

    createFutureCert(certPem, keyPem);

    {
        TestServer       server(SERVER_MODE_ECHO, certPem, keyPem);
        WiFiClientSecure client;

        client.setTimeout(5U);
        client.setHandshakeTimeout(5U);
        client.setInsecure();

        TEST_ASSERT_EQUAL(1, client.connect(SERVER_NAME, server.getPort()));
    }
}
