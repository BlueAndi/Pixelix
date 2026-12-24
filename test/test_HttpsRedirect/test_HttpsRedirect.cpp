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
 * @file   test_HttpsRedirect.cpp
 * @brief  Test the redirect URL from HTTP to HTTPS.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <Util.h>
#include <HttpsRedirect.h>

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

static void testRedirectUrlDefaultPort(void);
static void testRedirectUrlStripsHttpPort(void);
static void testRedirectUrlIpv6(void);
static void testRedirectUrlEmptyHost(void);
static void testEncodePath(void);
static void testEncodeQueryComponent(void);
static void testRedirectUrlRejectsInvalidHost(void);
static void testRedirectUrlWithoutLeadingSlash(void);
static void testRedirectStatusCode(void);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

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

    UNITY_BEGIN();

    RUN_TEST(testRedirectUrlDefaultPort);
    RUN_TEST(testRedirectUrlStripsHttpPort);
    RUN_TEST(testRedirectUrlIpv6);
    RUN_TEST(testRedirectUrlEmptyHost);
    RUN_TEST(testEncodePath);
    RUN_TEST(testEncodeQueryComponent);
    RUN_TEST(testRedirectUrlRejectsInvalidHost);
    RUN_TEST(testRedirectUrlWithoutLeadingSlash);
    RUN_TEST(testRedirectStatusCode);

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
 * A host without port and the default HTTPS port result in a URL without port.
 * The query is kept.
 */
static void testRedirectUrlDefaultPort(void)
{
    String url = HttpsRedirect::buildUrl("192.168.1.5", 443U, "/display.html?x=1");

    TEST_ASSERT_EQUAL_STRING("https://192.168.1.5/display.html?x=1", url.c_str());
}

/**
 * The HTTP port of the host header is replaced by the HTTPS port.
 */
static void testRedirectUrlStripsHttpPort(void)
{
    String url = HttpsRedirect::buildUrl("localhost:8080", 8443U, "/");

    TEST_ASSERT_EQUAL_STRING("https://localhost:8443/", url.c_str());
}

/**
 * The port of an IPv6 host header is removed, the brackets are kept.
 */
static void testRedirectUrlIpv6(void)
{
    String url = HttpsRedirect::buildUrl("[fe80::1]:80", 443U, "/");

    TEST_ASSERT_EQUAL_STRING("https://[fe80::1]/", url.c_str());
}

/**
 * Without a host header no URL can be built.
 */
static void testRedirectUrlEmptyHost(void)
{
    String url = HttpsRedirect::buildUrl("", 443U, "/");

    TEST_ASSERT_EQUAL_STRING("", url.c_str());
}

/**
 * The decoded path of a request is encoded again, the slashes are kept.
 */
static void testEncodePath(void)
{
    TEST_ASSERT_EQUAL_STRING("/display.html", HttpsRedirect::encodePath("/display.html").c_str());
    TEST_ASSERT_EQUAL_STRING("/a%20b/%3F%23~_-.", HttpsRedirect::encodePath("/a b/?#~_-.").c_str());
}

/**
 * A query parameter name or value is encoded completely, except the unreserved characters.
 */
static void testEncodeQueryComponent(void)
{
    TEST_ASSERT_EQUAL_STRING("x1", HttpsRedirect::encodeQueryComponent("x1").c_str());
    TEST_ASSERT_EQUAL_STRING("a%26b%3Dc%2F%25%C3%A4", HttpsRedirect::encodeQueryComponent("a&b=c/%\xC3\xA4").c_str());
}

/**
 * A host header, which would change the meaning of the URL or the header,
 * results in no URL.
 */
static void testRedirectUrlRejectsInvalidHost(void)
{
    TEST_ASSERT_EQUAL_STRING("", HttpsRedirect::buildUrl("evil\r\nSet-Cookie: x=1", 443U, "/").c_str());
    TEST_ASSERT_EQUAL_STRING("", HttpsRedirect::buildUrl("evil\n", 443U, "/").c_str());
    TEST_ASSERT_EQUAL_STRING("", HttpsRedirect::buildUrl("user@evil.com", 443U, "/").c_str());
    TEST_ASSERT_EQUAL_STRING("", HttpsRedirect::buildUrl("evil.com/path", 443U, "/").c_str());
    TEST_ASSERT_EQUAL_STRING("", HttpsRedirect::buildUrl("evil.com\\path", 443U, "/").c_str());
    TEST_ASSERT_EQUAL_STRING("", HttpsRedirect::buildUrl("[::1", 443U, "/").c_str());
    TEST_ASSERT_EQUAL_STRING("", HttpsRedirect::buildUrl("caf\xC3\xA9.local", 443U, "/").c_str());
    TEST_ASSERT_EQUAL_STRING("", HttpsRedirect::buildUrl("my host", 443U, "/").c_str());
    TEST_ASSERT_EQUAL_STRING("", HttpsRedirect::buildUrl(":8080", 443U, "/").c_str());
    TEST_ASSERT_EQUAL_STRING("https://[::1]:8443/", HttpsRedirect::buildUrl("[::1]:8080", 8443U, "/").c_str());
}

/**
 * A path without leading slash is replaced by the root path.
 */
static void testRedirectUrlWithoutLeadingSlash(void)
{
    TEST_ASSERT_EQUAL_STRING("https://pixelix/", HttpsRedirect::buildUrl("pixelix", 443U, "").c_str());
    TEST_ASSERT_EQUAL_STRING("https://pixelix/", HttpsRedirect::buildUrl("pixelix", 443U, "display.html").c_str());
    /* A path with double slash stays a path on the same host. */
    TEST_ASSERT_EQUAL_STRING("https://pixelix//evil.com/", HttpsRedirect::buildUrl("pixelix", 443U, "//evil.com/").c_str());
}

/**
 * A GET or HEAD request is redirected with 301, every other method with 308,
 * which keeps the method and the body.
 */
static void testRedirectStatusCode(void)
{
    TEST_ASSERT_EQUAL_UINT16(301U, HttpsRedirect::getStatusCode(true));
    TEST_ASSERT_EQUAL_UINT16(308U, HttpsRedirect::getStatusCode(false));
}
