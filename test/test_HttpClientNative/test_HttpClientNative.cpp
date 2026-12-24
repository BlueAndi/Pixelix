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
 * @file   test_HttpClientNative.cpp
 * @brief  Test the redirect handling of the HTTP client of the native environment.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <SocketCompat.hpp>

#include <unity.h>
#include <Util.h>
#include <HTTPClient.h>
#include <WiFiClient.h>
#include <WString.h>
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

/******************************************************************************
 * Local Classes
 *****************************************************************************/

/**
 * Local plain HTTP server on the loopback interface, which answers the first
 * request with a given response and runs in its own thread.
 * No Unity assertion is used in the thread.
 */
class TestServer
{
public:

    /**
     * Create the listening socket and start the server thread.
     *
     * @param[in] response  The complete HTTP response, which is sent to the first client.
     */
    explicit TestServer(const String& response) :
        m_listenSock(SocketCompat::INVALID_SOCKET_HANDLE),
        m_port(0U),
        m_response(response),
        m_isStopped(false),
        m_thread()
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

private:

    SocketCompat::Socket m_listenSock; /**< Listening socket. */
    uint16_t             m_port;       /**< Port of the listening socket. */
    String               m_response;   /**< Response for the first client. */
    std::atomic<bool>    m_isStopped;  /**< Stop request for the thread. */
    std::thread          m_thread;     /**< Server thread. */

    /**
     * Accept one client, read its request head, answer it and close.
     */
    void run()
    {
        fd_set         readSet;
        struct timeval timeout;

        FD_ZERO(&readSet);
        FD_SET(m_listenSock, &readSet);
        timeout.tv_sec  = 5;
        timeout.tv_usec = 0;

        if (0 < ::select(static_cast<int>(m_listenSock) + 1, &readSet, nullptr, nullptr, &timeout))
        {
            SocketCompat::Socket client = ::accept(m_listenSock, nullptr, nullptr);

            if (SocketCompat::INVALID_SOCKET_HANDLE != client)
            {
                char buffer[512];

                (void)::recv(client, buffer, sizeof(buffer), 0);
                (void)::send(client, m_response.c_str(), static_cast<int>(m_response.length()), 0);
                SocketCompat::closeSocket(client);
            }
        }

        while (false == m_isStopped)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
};

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * A redirect from http to https must fail, because the client is a plain one.
 */
static void testRedirectSchemeChangeFails()
{
    TestServer server(String("HTTP/1.1 301 Moved Permanently\r\nLocation: https://127.0.0.1:1/\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"));
    WiFiClient client;
    HTTPClient http;
    String     url = String("http://127.0.0.1:") + server.getPort() + "/";

    TEST_ASSERT_TRUE(http.begin(client, url));
    http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
    TEST_ASSERT_EQUAL(HTTPC_ERROR_REDIRECT_SCHEME, http.GET());
    http.end();
}

/**
 * A redirect within the same scheme (relative location) is still followed.
 */
static void testRedirectSameSchemeIsFollowed()
{
    TestServer server(String("HTTP/1.1 301 Moved Permanently\r\nLocation: /next\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"));
    WiFiClient client;
    HTTPClient http;
    String     url = String("http://127.0.0.1:") + server.getPort() + "/";

    TEST_ASSERT_TRUE(http.begin(client, url));
    http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);

    /* The server answers only once, therefore the followed request fails
     * to connect, but not with the scheme error.
     */
    TEST_ASSERT_NOT_EQUAL(HTTPC_ERROR_REDIRECT_SCHEME, http.GET());
    http.end();
}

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

    RUN_TEST(testRedirectSchemeChangeFails);
    RUN_TEST(testRedirectSameSchemeIsFollowed);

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
