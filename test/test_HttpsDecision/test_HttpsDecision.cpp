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
 * @file   test_HttpsDecision.cpp
 * @brief  Test the decision whether the web pages are served over HTTPS.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <Util.h>
#include <HttpsDecision.hpp>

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

static void testInitiallyOpen(void);
static void testDecideHttps(void);
static void testDecideHttp(void);
static void testFirstDecisionCounts(void);
static void testUseBeforeDecisionMeansHttp(void);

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

    RUN_TEST(testInitiallyOpen);
    RUN_TEST(testDecideHttps);
    RUN_TEST(testDecideHttp);
    RUN_TEST(testFirstDecisionCounts);
    RUN_TEST(testUseBeforeDecisionMeansHttp);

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
 * A new decision is open and results in HTTP.
 */
static void testInitiallyOpen(void)
{
    HttpsDecision decision;

    TEST_ASSERT_FALSE(decision.isDecided());
    TEST_ASSERT_FALSE(decision.isImplicit());
    TEST_ASSERT_FALSE(decision.isHttps());
}

/**
 * If HTTPS is possible, the server is the HTTPS one for every later use.
 */
static void testDecideHttps(void)
{
    HttpsDecision decision;

    TEST_ASSERT_TRUE(decision.decide(true));
    TEST_ASSERT_TRUE(decision.isDecided());
    TEST_ASSERT_FALSE(decision.isImplicit());
    TEST_ASSERT_TRUE(decision.use());
    TEST_ASSERT_TRUE(decision.use());
    TEST_ASSERT_TRUE(decision.isHttps());
}

/**
 * If HTTPS is not possible, the server is the HTTP one for every later use.
 */
static void testDecideHttp(void)
{
    HttpsDecision decision;

    TEST_ASSERT_FALSE(decision.decide(false));
    TEST_ASSERT_TRUE(decision.isDecided());
    TEST_ASSERT_FALSE(decision.use());
    TEST_ASSERT_FALSE(decision.isHttps());
}

/**
 * The server never changes after the first decision, e.g. if the web server
 * initialization decides again.
 */
static void testFirstDecisionCounts(void)
{
    HttpsDecision decision;

    TEST_ASSERT_TRUE(decision.decide(true));
    TEST_ASSERT_TRUE(decision.use());
    TEST_ASSERT_TRUE(decision.decide(false));
    TEST_ASSERT_TRUE(decision.use());

    HttpsDecision other;

    TEST_ASSERT_FALSE(other.decide(false));
    TEST_ASSERT_FALSE(other.decide(true));
    TEST_ASSERT_FALSE(other.use());
}

/**
 * A handler registered before the decision is on the HTTP server, therefore
 * the decision is HTTP and a later decision can't switch to HTTPS anymore.
 */
static void testUseBeforeDecisionMeansHttp(void)
{
    HttpsDecision decision;

    TEST_ASSERT_FALSE(decision.use());
    TEST_ASSERT_TRUE(decision.isDecided());
    TEST_ASSERT_TRUE(decision.isImplicit());
    TEST_ASSERT_FALSE(decision.decide(true));
    TEST_ASSERT_FALSE(decision.use());
    TEST_ASSERT_FALSE(decision.isHttps());
}
