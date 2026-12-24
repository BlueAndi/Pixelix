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
 * @file   test_ProtectedPath.cpp
 * @brief  Test the detection of protected filesystem paths.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <Util.h>
#include <ProtectedPath.h>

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

static void testTlsDirectoryIsProtected(void);
static void testNormalizedVariantsAreProtected(void);
static void testHostVariantsAreProtected(void);
static void testParentDirectoryIsProtected(void);
static void testOtherPathsAreNotProtected(void);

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

    RUN_TEST(testTlsDirectoryIsProtected);
    RUN_TEST(testNormalizedVariantsAreProtected);
    RUN_TEST(testHostVariantsAreProtected);
    RUN_TEST(testParentDirectoryIsProtected);
    RUN_TEST(testOtherPathsAreNotProtected);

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
 * The TLS directory and everything below is protected.
 */
static void testTlsDirectoryIsProtected(void)
{
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("/tls"));
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("/tls/"));
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("/tls/key.pem"));
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("/tls/cert.pem"));
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("/tls/key.pem.tmp"));
    /* Relative, like the keys of the TC002 filesystem archive. */
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("tls"));
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("tls/key.pem"));
}

/**
 * Double separators and the current directory don't hide the TLS directory.
 */
static void testNormalizedVariantsAreProtected(void)
{
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("//tls/key.pem"));
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("/./tls/key.pem"));
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("/tls/./key.pem"));
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("/.//./tls"));
}

/**
 * Variants, which a Windows host resolves to the TLS directory, are protected
 * on every host.
 */
static void testHostVariantsAreProtected(void)
{
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("/TLS/key.pem"));
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("/Tls"));
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("\\tls\\key.pem"));
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("/tls./key.pem"));
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("/tls /key.pem"));
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("/tls. ./key.pem"));
}

/**
 * A path with a parent directory component can't be checked reliable,
 * therefore it is protected too.
 */
static void testParentDirectoryIsProtected(void)
{
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("/configuration/../tls/key.pem"));
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("/.."));
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("../secret"));
    TEST_ASSERT_TRUE(ProtectedPath::isProtected("/js\\..\\tls\\key.pem"));
}

/**
 * Every other path is not protected.
 */
static void testOtherPathsAreNotProtected(void)
{
    TEST_ASSERT_FALSE(ProtectedPath::isProtected(nullptr));
    TEST_ASSERT_FALSE(ProtectedPath::isProtected(""));
    TEST_ASSERT_FALSE(ProtectedPath::isProtected("/"));
    TEST_ASSERT_FALSE(ProtectedPath::isProtected("/configuration/1.json"));
    TEST_ASSERT_FALSE(ProtectedPath::isProtected("/configuration/tls/key.pem"));
    TEST_ASSERT_FALSE(ProtectedPath::isProtected("/tlsx/key.pem"));
    TEST_ASSERT_FALSE(ProtectedPath::isProtected("/xtls"));
    TEST_ASSERT_FALSE(ProtectedPath::isProtected("/js/app.js"));
    TEST_ASSERT_FALSE(ProtectedPath::isProtected("/.hidden"));
    TEST_ASSERT_FALSE(ProtectedPath::isProtected("/a..b"));
}
