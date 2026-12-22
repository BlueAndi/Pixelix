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
 * @file   TestAudiodStartPolicy.cpp
 * @brief  Tests of the start policy of the audio helper
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <AudiodStartPolicy.h>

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

static void testMayStartInitially();
static void testFailedStartDelaysRetry();
static void testExitAfterReadyRestartsAtOnce();
static void testGivesUpAfterThreeFailures();
static void testReadyResetsFailures();
static void testDelayIsWrapSafe();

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
 * Run the start policy tests. Called by the main entry point of the suite.
 */
extern void runAudiodStartPolicyTests()
{
    RUN_TEST(testMayStartInitially);
    RUN_TEST(testFailedStartDelaysRetry);
    RUN_TEST(testExitAfterReadyRestartsAtOnce);
    RUN_TEST(testGivesUpAfterThreeFailures);
    RUN_TEST(testReadyResetsFailures);
    RUN_TEST(testDelayIsWrapSafe);
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * A fresh policy allows the first start at once.
 */
static void testMayStartInitially()
{
    AudiodStartPolicy policy;

    TEST_ASSERT_TRUE(policy.mayStart(0U));
    TEST_ASSERT_FALSE(policy.isGivenUp());
}

/**
 * An exit before ready is a failed start, the next start waits the retry delay after the failure.
 */
static void testFailedStartDelaysRetry()
{
    AudiodStartPolicy policy;

    policy.onStarted(0U);
    policy.onExit(500U);

    TEST_ASSERT_FALSE(policy.mayStart(10499U));
    TEST_ASSERT_TRUE(policy.mayStart(10500U));
}

/**
 * An exit after ready is no failed start, the helper may be restarted at once.
 */
static void testExitAfterReadyRestartsAtOnce()
{
    AudiodStartPolicy policy;

    policy.onStarted(0U);
    policy.onReady();
    policy.onExit(500U);

    TEST_ASSERT_TRUE(policy.mayStart(501U));
}

/**
 * Three failed starts in a row give up for good.
 */
static void testGivesUpAfterThreeFailures()
{
    AudiodStartPolicy policy;
    uint32_t          nowMs = 0U;
    uint8_t           idx   = 0U;

    for (idx = 0U; idx < AudiodStartPolicy::MAX_FAILED_STARTS; ++idx)
    {
        TEST_ASSERT_TRUE(policy.mayStart(nowMs));
        policy.onStarted(nowMs);
        policy.onExit(nowMs + 100U);
        nowMs += 100U + AudiodStartPolicy::RETRY_DELAY_MS;
    }

    TEST_ASSERT_TRUE(policy.isGivenUp());
    TEST_ASSERT_FALSE(policy.mayStart(nowMs));
    TEST_ASSERT_FALSE(policy.mayStart(nowMs + 1000000U));
}

/**
 * A helper, which became ready, resets the count of failed starts.
 */
static void testReadyResetsFailures()
{
    AudiodStartPolicy policy;
    uint32_t          nowMs = 0U;
    uint8_t           idx   = 0U;

    for (idx = 0U; idx < 2U; ++idx)
    {
        policy.onStarted(nowMs);
        policy.onExit(nowMs + 100U);
        nowMs += 100U + AudiodStartPolicy::RETRY_DELAY_MS;
    }

    policy.onStarted(nowMs);
    policy.onReady();
    policy.onExit(nowMs + 100U);
    nowMs += 100U;

    for (idx = 0U; idx < 2U; ++idx)
    {
        policy.onStarted(nowMs);
        policy.onExit(nowMs + 100U);
        nowMs += 100U + AudiodStartPolicy::RETRY_DELAY_MS;
    }

    TEST_ASSERT_FALSE(policy.isGivenUp());
    TEST_ASSERT_TRUE(policy.mayStart(nowMs));
}

/**
 * The retry delay is measured with unsigned arithmetic, so it survives the wrap around of the millisecond counter.
 */
static void testDelayIsWrapSafe()
{
    AudiodStartPolicy policy;
    const uint32_t    failedAtMs = 0xFFFFF000U;

    policy.onStarted(failedAtMs - 100U);
    policy.onExit(failedAtMs);

    TEST_ASSERT_FALSE(policy.mayStart(failedAtMs + 9999U));
    TEST_ASSERT_TRUE(policy.mayStart(failedAtMs + AudiodStartPolicy::RETRY_DELAY_MS));
}
