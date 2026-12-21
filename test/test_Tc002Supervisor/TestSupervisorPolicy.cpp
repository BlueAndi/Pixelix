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
 * @brief  Test the supervisor policy and the boot policy.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <string.h>
#include <SupervisorPolicy.h>
#include <BootPolicy.h>
#include <MemWatchPolicy.h>
#include <UsbCheckSchedule.h>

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

static void testExitZeroRestartsNow();
static void testCrashBackoffSequence();
static void testHealthyResetsBackoff();
static void testRollbackAfterThreeEarlyFailures();
static void testNoRollbackWithoutPrevious();
static void testNoRollbackAfterHealthy();
static void testLateExitZeroIsNotAFailedStart();
static void test_quickExitZeroDuringPendingCountsAsFailed();
static void test_exitZeroAfterTenSecondsDuringPendingDoesNotCount();
static void test_exitZeroWithinOneSecondIsDelayed();
static void testCheckHealthyBeforeStartIsFalse();
static void testCheckHealthyAfterExitIsFalse();
static void testCheckHealthyWrapAround();
static void testBootPolicy();
static void testMemWatchKeepsChildAboveLimit();
static void testMemWatchKillsBelowLimit();
static void testMemWatchKillsUnreadableSample();
static void testMemWatchExitCodes();
static void testMemWatchSummary();
static void testMemWatchParseLimit();
static void testUsbCheckSchedule();
static void testUsbCheckScheduleWrapAround();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/******************************************************************************
 * External functions
 *****************************************************************************/

/**
 * Set up a test. This function will be called before every test by unity.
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

/**
 * Main entry point
 *
 * @param[in] argc  Number of arguments
 * @param[in] argv  Arguments
 *
 * @return Test result
 */
int main(int argc, char** argv)
{
    UNITY_BEGIN();

    RUN_TEST(testExitZeroRestartsNow);
    RUN_TEST(testCrashBackoffSequence);
    RUN_TEST(testHealthyResetsBackoff);
    RUN_TEST(testRollbackAfterThreeEarlyFailures);
    RUN_TEST(testNoRollbackWithoutPrevious);
    RUN_TEST(testNoRollbackAfterHealthy);
    RUN_TEST(testLateExitZeroIsNotAFailedStart);
    RUN_TEST(test_quickExitZeroDuringPendingCountsAsFailed);
    RUN_TEST(test_exitZeroAfterTenSecondsDuringPendingDoesNotCount);
    RUN_TEST(test_exitZeroWithinOneSecondIsDelayed);
    RUN_TEST(testCheckHealthyBeforeStartIsFalse);
    RUN_TEST(testCheckHealthyAfterExitIsFalse);
    RUN_TEST(testCheckHealthyWrapAround);
    RUN_TEST(testBootPolicy);
    RUN_TEST(testMemWatchKeepsChildAboveLimit);
    RUN_TEST(testMemWatchKillsBelowLimit);
    RUN_TEST(testMemWatchKillsUnreadableSample);
    RUN_TEST(testMemWatchExitCodes);
    RUN_TEST(testMemWatchSummary);
    RUN_TEST(testMemWatchParseLimit);
    RUN_TEST(testUsbCheckSchedule);
    RUN_TEST(testUsbCheckScheduleWrapAround);

    return UNITY_END();
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * A regular exit restarts at once.
 */
static void testExitZeroRestartsNow()
{
    SupervisorPolicy policy;
    uint32_t         backoffMs = 123U;

    policy.begin(false, false);
    policy.onStarted(0U);
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_NOW, policy.onExit(true, 5000U, backoffMs));
}

/**
 * Consecutive crashes double the back-off up to the maximum.
 */
static void testCrashBackoffSequence()
{
    static const uint32_t EXPECTED[] = { 1000U, 2000U, 4000U, 8000U, 16000U, 30000U, 30000U };
    SupervisorPolicy      policy;
    uint32_t              nowMs = 0U;
    size_t                idx   = 0U;

    policy.begin(false, false);

    for (idx = 0U; idx < (sizeof(EXPECTED) / sizeof(EXPECTED[0])); ++idx)
    {
        uint32_t backoffMs = 0U;

        policy.onStarted(nowMs);
        nowMs += 1000U;
        TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_AFTER_BACKOFF, policy.onExit(false, nowMs, backoffMs));
        TEST_ASSERT_EQUAL_UINT32(EXPECTED[idx], backoffMs);
        nowMs += backoffMs;
    }
}

/**
 * A healthy start resets the back-off and is reported once.
 */
static void testHealthyResetsBackoff()
{
    SupervisorPolicy policy;
    uint32_t         backoffMs = 0U;

    policy.begin(false, false);
    policy.onStarted(0U);
    TEST_ASSERT_FALSE(policy.checkHealthy(59999U));
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_AFTER_BACKOFF, policy.onExit(false, 1000U, backoffMs));
    TEST_ASSERT_EQUAL_UINT32(1000U, backoffMs);

    policy.onStarted(2000U);
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_AFTER_BACKOFF, policy.onExit(false, 3000U, backoffMs));
    TEST_ASSERT_EQUAL_UINT32(2000U, backoffMs);

    policy.onStarted(5000U);
    TEST_ASSERT_TRUE(policy.checkHealthy(65000U));
    TEST_ASSERT_FALSE(policy.checkHealthy(70000U));
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_AFTER_BACKOFF, policy.onExit(false, 71000U, backoffMs));
    TEST_ASSERT_EQUAL_UINT32(1000U, backoffMs);
}

/**
 * Three failed starts of a pending update with a previous one trigger the rollback.
 */
static void testRollbackAfterThreeEarlyFailures()
{
    SupervisorPolicy policy;
    uint32_t         backoffMs = 0U;

    policy.begin(true, true);

    policy.onStarted(0U);
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_AFTER_BACKOFF, policy.onExit(false, 2000U, backoffMs));
    policy.onStarted(3000U);
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_AFTER_BACKOFF, policy.onExit(false, 5000U, backoffMs));
    policy.onStarted(7000U);
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_ROLLBACK, policy.onExit(false, 9000U, backoffMs));

    policy.onRolledBack();
    TEST_ASSERT_FALSE(policy.isUpdatePending());
    policy.onStarted(9000U);
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_AFTER_BACKOFF, policy.onExit(false, 11000U, backoffMs));
    TEST_ASSERT_EQUAL_UINT32(1000U, backoffMs);
}

/**
 * Without a previous version there is nothing to roll back to.
 */
static void testNoRollbackWithoutPrevious()
{
    SupervisorPolicy policy;
    uint32_t         nowMs = 0U;
    uint32_t         idx   = 0U;

    policy.begin(true, false);

    for (idx = 0U; idx < 10U; ++idx)
    {
        uint32_t backoffMs = 0U;

        policy.onStarted(nowMs);
        nowMs += 2000U;
        TEST_ASSERT_NOT_EQUAL(SupervisorPolicy::DECISION_ROLLBACK, policy.onExit(false, nowMs, backoffMs));
    }
}

/**
 * Once the update was healthy, it is never rolled back.
 */
static void testNoRollbackAfterHealthy()
{
    SupervisorPolicy policy;
    uint32_t         nowMs = 0U;
    uint32_t         idx   = 0U;

    policy.begin(true, true);
    policy.onStarted(nowMs);
    TEST_ASSERT_TRUE(policy.checkHealthy(60000U));
    TEST_ASSERT_FALSE(policy.isUpdatePending());
    nowMs = 60000U;

    for (idx = 0U; idx < 10U; ++idx)
    {
        uint32_t backoffMs = 0U;

        policy.onStarted(nowMs);
        nowMs += 2000U;
        TEST_ASSERT_NOT_EQUAL(SupervisorPolicy::DECISION_ROLLBACK, policy.onExit(false, nowMs, backoffMs));
    }
}

/**
 * A regular exit later than 10 s after the start is not a failed start, but it
 * does not reset the failed count either.
 */
static void testLateExitZeroIsNotAFailedStart()
{
    SupervisorPolicy policy;
    uint32_t         backoffMs = 0U;

    policy.begin(true, true);

    policy.onStarted(0U);
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_AFTER_BACKOFF, policy.onExit(false, 2000U, backoffMs));
    policy.onStarted(3000U);
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_NOW, policy.onExit(true, 13000U, backoffMs));
    policy.onStarted(13000U);
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_AFTER_BACKOFF, policy.onExit(false, 15000U, backoffMs));
    policy.onStarted(16000U);
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_ROLLBACK, policy.onExit(false, 18000U, backoffMs));
}

/**
 * While an update is pending, an exit with code 0 within 10 s counts as failed
 * start, three of them lead to the rollback if a previous version exists.
 */
static void test_quickExitZeroDuringPendingCountsAsFailed()
{
    SupervisorPolicy policy;
    uint32_t         backoffMs = 0U;
    uint32_t         nowMs     = 0U;
    uint32_t         idx       = 0U;

    policy.begin(true, true);

    policy.onStarted(0U);
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_AFTER_BACKOFF, policy.onExit(true, 500U, backoffMs));
    TEST_ASSERT_EQUAL_UINT32(SupervisorPolicy::QUICK_EXIT_BACKOFF_MS, backoffMs);
    policy.onStarted(1500U);
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_NOW, policy.onExit(true, 6500U, backoffMs));
    policy.onStarted(6500U);
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_ROLLBACK, policy.onExit(true, 16499U, backoffMs));

    /* Without a previous version there is no rollback. */
    policy.begin(true, false);

    for (idx = 0U; idx < 10U; ++idx)
    {
        policy.onStarted(nowMs);
        nowMs += 2000U;
        TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_NOW, policy.onExit(true, nowMs, backoffMs));
    }

    TEST_ASSERT_TRUE(policy.isUpdatePending());
}

/**
 * While an update is pending, an exit with code 0 from 10 s on is a regular
 * restart and never leads to the rollback.
 */
static void test_exitZeroAfterTenSecondsDuringPendingDoesNotCount()
{
    SupervisorPolicy policy;
    uint32_t         nowMs = 0U;
    uint32_t         idx   = 0U;

    policy.begin(true, true);

    for (idx = 0U; idx < 10U; ++idx)
    {
        uint32_t backoffMs = 0U;

        policy.onStarted(nowMs);
        nowMs += SupervisorPolicy::PENDING_QUICK_EXIT_MS;
        TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_NOW, policy.onExit(true, nowMs, backoffMs));
    }

    TEST_ASSERT_TRUE(policy.isUpdatePending());
}

/**
 * An exit with code 0 within 1 s is restarted after 1 s, without changing the
 * crash back-off sequence.
 */
static void test_exitZeroWithinOneSecondIsDelayed()
{
    SupervisorPolicy policy;
    uint32_t         backoffMs = 0U;

    policy.begin(false, false);

    policy.onStarted(0U);
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_AFTER_BACKOFF, policy.onExit(true, 999U, backoffMs));
    TEST_ASSERT_EQUAL_UINT32(1000U, backoffMs);

    backoffMs = 0U;
    policy.onStarted(1999U);
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_NOW, policy.onExit(true, 2999U, backoffMs));
    TEST_ASSERT_EQUAL_UINT32(0U, backoffMs);

    policy.onStarted(3000U);
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_AFTER_BACKOFF, policy.onExit(false, 4000U, backoffMs));
    TEST_ASSERT_EQUAL_UINT32(1000U, backoffMs);

    policy.onStarted(5000U);
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_AFTER_BACKOFF, policy.onExit(true, 5100U, backoffMs));
    TEST_ASSERT_EQUAL_UINT32(1000U, backoffMs);

    policy.onStarted(6100U);
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_AFTER_BACKOFF, policy.onExit(false, 7000U, backoffMs));
    TEST_ASSERT_EQUAL_UINT32(2000U, backoffMs);
}

/**
 * Boot policy: parsing, decision and formatting of the attempt counter.
 */
static void testBootPolicy()
{
    char buf[8];

    TEST_ASSERT_EQUAL_INT(2, bootPolicyParseAttempts("2\n", 2));
    TEST_ASSERT_EQUAL_INT(3, bootPolicyParseAttempts("", 0));
    TEST_ASSERT_EQUAL_INT(3, bootPolicyParseAttempts("x", 1));
    TEST_ASSERT_EQUAL_INT(12, bootPolicyParseAttempts("12", 2));

    TEST_ASSERT_EQUAL_INT(1, bootPolicyStartPixelix(1, 2));
    TEST_ASSERT_EQUAL_INT(0, bootPolicyStartPixelix(1, 3));
    TEST_ASSERT_EQUAL_INT(0, bootPolicyStartPixelix(0, 0));

    TEST_ASSERT_EQUAL_INT(2, bootPolicyFormatAttempts(3, buf, (int)sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("3\n", buf);
    TEST_ASSERT_EQUAL_INT(0, bootPolicyFormatAttempts(3, buf, 1));
}

/**
 * Before the first start the policy is never healthy and keeps the pending update.
 */
static void testCheckHealthyBeforeStartIsFalse()
{
    SupervisorPolicy policy;

    policy.begin(true, true);
    TEST_ASSERT_FALSE(policy.checkHealthy(100000U));
    TEST_ASSERT_TRUE(policy.isUpdatePending());
}

/**
 * While waiting for the restart, the policy is never healthy.
 */
static void testCheckHealthyAfterExitIsFalse()
{
    SupervisorPolicy policy;
    uint32_t         backoffMs = 0U;

    policy.begin(true, true);
    policy.onStarted(0U);
    TEST_ASSERT_EQUAL(SupervisorPolicy::DECISION_RESTART_AFTER_BACKOFF, policy.onExit(false, 45000U, backoffMs));
    TEST_ASSERT_FALSE(policy.checkHealthy(60000U));
    TEST_ASSERT_FALSE(policy.checkHealthy(75000U));
    TEST_ASSERT_TRUE(policy.isUpdatePending());
}

/**
 * The healthy uptime is wrap-safe.
 */
static void testCheckHealthyWrapAround()
{
    SupervisorPolicy policy;
    uint32_t         startMs = 0xFFFFFFF0U;

    policy.begin(true, true);
    policy.onStarted(startMs);
    TEST_ASSERT_FALSE(policy.checkHealthy(static_cast<uint32_t>(startMs + 59999U)));
    TEST_ASSERT_TRUE(policy.checkHealthy(static_cast<uint32_t>(startMs + 60000U)));
}

/**
 * Samples at or above the limit keep the child and track the lowest value.
 */
static void testMemWatchKeepsChildAboveLimit()
{
    MemWatchPolicy policy(4096U);

    TEST_ASSERT_FALSE(policy.hasMinAvailable());
    TEST_ASSERT_FALSE(policy.onSample(true, 16832U));
    TEST_ASSERT_FALSE(policy.onSample(true, 7648U));
    TEST_ASSERT_FALSE(policy.onSample(true, 4096U));
    TEST_ASSERT_FALSE(policy.onSample(true, 9000U));
    TEST_ASSERT_TRUE(policy.hasMinAvailable());
    TEST_ASSERT_EQUAL_UINT64(4096U, policy.getMinAvailableKib());
    TEST_ASSERT_FALSE(policy.isKilled());
    TEST_ASSERT_EQUAL_INT(0, policy.getExitCode(0));
}

/**
 * A sample below the limit kills the child, the lowest value includes it.
 */
static void testMemWatchKillsBelowLimit()
{
    MemWatchPolicy policy(4096U);

    TEST_ASSERT_FALSE(policy.onSample(true, 8000U));
    TEST_ASSERT_TRUE(policy.onSample(true, 4095U));
    TEST_ASSERT_TRUE(policy.isKilled());
    TEST_ASSERT_EQUAL_UINT64(4095U, policy.getMinAvailableKib());
    TEST_ASSERT_EQUAL_INT(MemWatchPolicy::EXIT_CODE_KILLED, policy.getExitCode(-9));
}

/**
 * A sample, which could not be read, kills the child and does not change the lowest value.
 */
static void testMemWatchKillsUnreadableSample()
{
    MemWatchPolicy policy(4096U);

    TEST_ASSERT_TRUE(policy.onSample(false, 0U));
    TEST_ASSERT_TRUE(policy.isKilled());
    TEST_ASSERT_FALSE(policy.hasMinAvailable());
    TEST_ASSERT_EQUAL_INT(125, policy.getExitCode(0));
}

/**
 * Without a kill the exit code is the one of the child, a signal is reported like the shell does it.
 */
static void testMemWatchExitCodes()
{
    MemWatchPolicy policy(4096U);

    TEST_ASSERT_EQUAL_INT(125, MemWatchPolicy::EXIT_CODE_KILLED);
    TEST_ASSERT_EQUAL_INT(126, MemWatchPolicy::EXIT_CODE_FORK_FAILED);
    TEST_ASSERT_EQUAL_INT(127, MemWatchPolicy::EXIT_CODE_EXEC_FAILED);
    TEST_ASSERT_EQUAL_INT(0, policy.getExitCode(0));
    TEST_ASSERT_EQUAL_INT(1, policy.getExitCode(1));
    TEST_ASSERT_EQUAL_INT(125, policy.getExitCode(125));
    TEST_ASSERT_EQUAL_INT(127, policy.getExitCode(MemWatchPolicy::EXIT_CODE_EXEC_FAILED));
    TEST_ASSERT_EQUAL_INT(137, policy.getExitCode(-9));
    TEST_ASSERT_EQUAL_INT(143, policy.getExitCode(-15));
    TEST_ASSERT_EQUAL_INT(255, policy.getExitCode(-255));
    TEST_ASSERT_EQUAL_INT(255, policy.getExitCode(300));
}

/**
 * The summary line has a stable form, -1 stands for no valid sample.
 */
static void testMemWatchSummary()
{
    MemWatchPolicy policy(4096U);
    char           buffer[MemWatchPolicy::SUMMARY_SIZE];
    char           small[8U];

    TEST_ASSERT_EQUAL_UINT32(49U, policy.formatSummary(buffer, sizeof(buffer), 127));
    TEST_ASSERT_EQUAL_STRING("memwatch: min-available-kib=-1 killed=0 exit=127\n", buffer);

    (void)policy.onSample(true, 9112U);
    (void)policy.onSample(true, 3000U);
    TEST_ASSERT_TRUE(0U < policy.formatSummary(buffer, sizeof(buffer), -9));
    TEST_ASSERT_EQUAL_STRING("memwatch: min-available-kib=3000 killed=1 exit=-9\n", buffer);

    TEST_ASSERT_EQUAL_UINT32(0U, policy.formatSummary(small, sizeof(small), 0));
    TEST_ASSERT_EQUAL_STRING("", small);
    TEST_ASSERT_EQUAL_UINT32(0U, policy.formatSummary(nullptr, sizeof(buffer), 0));
}

/**
 * The limit is a positive decimal number up to 1 GiB.
 */
static void testMemWatchParseLimit()
{
    uint64_t limitKib = 7U;

    TEST_ASSERT_TRUE(MemWatchPolicy::parseLimitKib("4096", limitKib));
    TEST_ASSERT_EQUAL_UINT64(4096U, limitKib);
    TEST_ASSERT_TRUE(MemWatchPolicy::parseLimitKib("1048576", limitKib));
    TEST_ASSERT_EQUAL_UINT64(1048576U, limitKib);

    limitKib = 7U;
    TEST_ASSERT_FALSE(MemWatchPolicy::parseLimitKib(nullptr, limitKib));
    TEST_ASSERT_FALSE(MemWatchPolicy::parseLimitKib("", limitKib));
    TEST_ASSERT_FALSE(MemWatchPolicy::parseLimitKib("0", limitKib));
    TEST_ASSERT_FALSE(MemWatchPolicy::parseLimitKib("-1", limitKib));
    TEST_ASSERT_FALSE(MemWatchPolicy::parseLimitKib("4096k", limitKib));
    TEST_ASSERT_FALSE(MemWatchPolicy::parseLimitKib(" 4096", limitKib));
    TEST_ASSERT_FALSE(MemWatchPolicy::parseLimitKib("1048577", limitKib));
    TEST_ASSERT_FALSE(MemWatchPolicy::parseLimitKib("10485760", limitKib));
    TEST_ASSERT_EQUAL_UINT64(7U, limitKib);
}

/**
 * The USB host is checked at 5 s, 15 s and 30 s after the begin, each check once.
 */
static void testUsbCheckSchedule()
{
    UsbCheckSchedule schedule;

    /* Nothing is due before the begin. */
    TEST_ASSERT_FALSE(schedule.isCheckDue(100000U));
    TEST_ASSERT_FALSE(schedule.isFinished());

    schedule.begin(1000U);
    TEST_ASSERT_EQUAL_UINT32(0U, schedule.getChecksDone());
    TEST_ASSERT_FALSE(schedule.isCheckDue(5999U));
    TEST_ASSERT_TRUE(schedule.isCheckDue(6000U));
    TEST_ASSERT_EQUAL_UINT32(1U, schedule.getChecksDone());
    TEST_ASSERT_FALSE(schedule.isCheckDue(6000U));
    TEST_ASSERT_FALSE(schedule.isCheckDue(15999U));
    TEST_ASSERT_FALSE(schedule.isFinished());

    /* A late tick takes one check per call. */
    TEST_ASSERT_TRUE(schedule.isCheckDue(40000U));
    TEST_ASSERT_EQUAL_UINT32(2U, schedule.getChecksDone());
    TEST_ASSERT_FALSE(schedule.isFinished());
    TEST_ASSERT_TRUE(schedule.isCheckDue(40000U));
    TEST_ASSERT_EQUAL_UINT32(3U, schedule.getChecksDone());
    TEST_ASSERT_TRUE(schedule.isFinished());
    TEST_ASSERT_FALSE(schedule.isCheckDue(100000U));
    TEST_ASSERT_EQUAL_UINT32(UsbCheckSchedule::CHECK_COUNT, schedule.getChecksDone());

    /* A new begin restarts the checks. */
    schedule.begin(200000U);
    TEST_ASSERT_FALSE(schedule.isFinished());
    TEST_ASSERT_TRUE(schedule.isCheckDue(205000U));
}

/**
 * The checks are due relative to the begin, also across the uptime wrap around.
 */
static void testUsbCheckScheduleWrapAround()
{
    UsbCheckSchedule schedule;

    schedule.begin(UINT32_MAX - 1000U);
    TEST_ASSERT_FALSE(schedule.isCheckDue(UINT32_MAX));
    TEST_ASSERT_FALSE(schedule.isCheckDue(3998U));
    TEST_ASSERT_TRUE(schedule.isCheckDue(3999U));
}
