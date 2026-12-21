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
 * @brief  Test the job status format and the job policy.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <string>
#include <JobStatus.h>
#include <JobPolicy.h>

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

static void testSerializeParseRoundTrip();
static void testSerializeReplacesNewlines();
static void testParseIgnoresUnknownKeys();
static void testParseDefaultsAndCr();
static void testLockFree();
static void testLockHeldByLivePid();
static void testStaleLockTakenOver();
static void testAckMismatchFails();
static void testAckChecksumCaseAndNewline();
static void testAckTimeoutWraps();
static void testPushNeedsLargestStep();
static void testPushFitsBesideImage();
static void testAttemptsRestoredAfterJob();
static void testAttemptsNotRestoredIfResetOrUnknown();

extern void runJobSequenceTests();
extern void runDeviceTextTests();
extern void runResImagePlanTests();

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

    RUN_TEST(testSerializeParseRoundTrip);
    RUN_TEST(testSerializeReplacesNewlines);
    RUN_TEST(testParseIgnoresUnknownKeys);
    RUN_TEST(testParseDefaultsAndCr);
    RUN_TEST(testLockFree);
    RUN_TEST(testLockHeldByLivePid);
    RUN_TEST(testStaleLockTakenOver);
    RUN_TEST(testAckMismatchFails);
    RUN_TEST(testAckChecksumCaseAndNewline);
    RUN_TEST(testAckTimeoutWraps);
    RUN_TEST(testPushNeedsLargestStep);
    RUN_TEST(testPushFitsBesideImage);
    RUN_TEST(testAttemptsRestoredAfterJob);
    RUN_TEST(testAttemptsNotRestoredIfResetOrUnknown);
    runJobSequenceTests();
    runDeviceTextTests();
    runResImagePlanTests();

    return UNITY_END();
}

/******************************************************************************
 * Local functions
 *****************************************************************************/

/**
 * All fields survive serialize and parse.
 */
static void testSerializeParseRoundTrip()
{
    JobStatus in;
    JobStatus out;

    in.job      = "backup";
    in.state    = "running";
    in.step     = "pull";
    in.wait     = "backup-pulled";
    in.error    = "";
    in.message  = "Copy the backup, please";
    in.flash    = "started";
    in.sha256   = "abcdef0123";
    in.mac      = "aa:bb:cc:dd:ee:ff";
    in.progress = 42;
    in.pristine = true;
    in.size     = 4000000000U;

    TEST_ASSERT_TRUE(JobStatus::parse(in.serialize(), out));
    TEST_ASSERT_EQUAL_STRING("backup", out.job.c_str());
    TEST_ASSERT_EQUAL_STRING("running", out.state.c_str());
    TEST_ASSERT_EQUAL_STRING("pull", out.step.c_str());
    TEST_ASSERT_EQUAL_STRING("backup-pulled", out.wait.c_str());
    TEST_ASSERT_EQUAL_STRING("", out.error.c_str());
    TEST_ASSERT_EQUAL_STRING("Copy the backup, please", out.message.c_str());
    TEST_ASSERT_EQUAL_STRING("started", out.flash.c_str());
    TEST_ASSERT_EQUAL_STRING("abcdef0123", out.sha256.c_str());
    TEST_ASSERT_EQUAL_STRING("aa:bb:cc:dd:ee:ff", out.mac.c_str());
    TEST_ASSERT_EQUAL_INT(42, out.progress);
    TEST_ASSERT_TRUE(out.pristine);
    TEST_ASSERT_EQUAL_UINT32(4000000000U, out.size);
}

/**
 * A newline in a value becomes a space, so one key stays on one line.
 */
static void testSerializeReplacesNewlines()
{
    JobStatus in;
    JobStatus out;

    in.message = "line1\nline2\r\nline3";
    TEST_ASSERT_TRUE(JobStatus::parse(in.serialize(), out));
    TEST_ASSERT_EQUAL_STRING("line1 line2  line3", out.message.c_str());
}

/**
 * Unknown keys and malformed lines are ignored.
 */
static void testParseIgnoresUnknownKeys()
{
    JobStatus out;

    TEST_ASSERT_TRUE(JobStatus::parse("job=install\nfoo=bar\nnoequalsign\n=novalue\nstate=done\nmessage=a=b\n", out));
    TEST_ASSERT_EQUAL_STRING("install", out.job.c_str());
    TEST_ASSERT_EQUAL_STRING("done", out.state.c_str());
    TEST_ASSERT_EQUAL_STRING("a=b", out.message.c_str());
}

/**
 * Missing keys keep their defaults, a trailing CR is tolerated.
 */
static void testParseDefaultsAndCr()
{
    JobStatus out;

    TEST_ASSERT_TRUE(JobStatus::parse("state=failed\r\nprogress=7\r\npristine=1\r\nsize=12\r\n", out));
    TEST_ASSERT_EQUAL_STRING("failed", out.state.c_str());
    TEST_ASSERT_EQUAL_STRING("", out.job.c_str());
    TEST_ASSERT_EQUAL_INT(7, out.progress);
    TEST_ASSERT_TRUE(out.pristine);
    TEST_ASSERT_EQUAL_UINT32(12U, out.size);

    TEST_ASSERT_TRUE(JobStatus::parse("", out));
    TEST_ASSERT_EQUAL_INT(0, out.progress);
    TEST_ASSERT_FALSE(out.pristine);
    TEST_ASSERT_EQUAL_UINT32(0U, out.size);
}

/**
 * No lock file: take the lock.
 */
static void testLockFree()
{
    TEST_ASSERT_TRUE(LockDecision::Take == JobPolicy::decideLock(false, 0, false));
    TEST_ASSERT_TRUE(LockDecision::Take == JobPolicy::decideLock(false, 1234, true));
}

/**
 * A lock of a living process is busy.
 */
static void testLockHeldByLivePid()
{
    TEST_ASSERT_TRUE(LockDecision::Busy == JobPolicy::decideLock(true, 1234, true));
}

/**
 * A lock of a dead or invalid pid is stale.
 */
static void testStaleLockTakenOver()
{
    TEST_ASSERT_TRUE(LockDecision::TakeOverStale == JobPolicy::decideLock(true, 1234, false));
    TEST_ASSERT_TRUE(LockDecision::TakeOverStale == JobPolicy::decideLock(true, 0, true));
    TEST_ASSERT_TRUE(LockDecision::TakeOverStale == JobPolicy::decideLock(true, -1, true));
}

/**
 * Wrong checksum or unknown token is not valid.
 */
static void testAckMismatchFails()
{
    TEST_ASSERT_FALSE(JobPolicy::isAckValid("backup-pulled", "abd", "abc"));
    TEST_ASSERT_FALSE(JobPolicy::isAckValid("backup-pulled", "", "abc"));
    TEST_ASSERT_FALSE(JobPolicy::isAckValid("bogus", "abc", "abc"));
    TEST_ASSERT_FALSE(JobPolicy::isAckValid("", "", ""));

    TEST_ASSERT_TRUE(JobPolicy::isAckValid("package-pushed", "", ""));
    TEST_ASSERT_TRUE(JobPolicy::isAckValid("backup-pushed", "anything", ""));
}

/**
 * The checksum compare ignores case and surrounding whitespace.
 */
static void testAckChecksumCaseAndNewline()
{
    TEST_ASSERT_TRUE(JobPolicy::isAckValid("backup-pulled", "ABC\n", "abc"));
    TEST_ASSERT_TRUE(JobPolicy::isAckValid("backup-pulled", "  abc \r\n", "ABC"));
}

/**
 * The ack timeout is 600 s and survives the wrap of the millisecond counter.
 */
static void testAckTimeoutWraps()
{
    TEST_ASSERT_FALSE(JobPolicy::isAckTimedOut(1000U, 1000U + 599999U));
    TEST_ASSERT_TRUE(JobPolicy::isAckTimedOut(1000U, 1000U + 600000U));
    TEST_ASSERT_FALSE(JobPolicy::isAckTimedOut(0xFFFFFF00U, 0x00000100U));
    TEST_ASSERT_TRUE(JobPolicy::isAckTimedOut(0xFFFFFF00U, 0xFFFFFF00U + 600000U));
}

/**
 * The space needed for the push is the maximum over the three steps, each with its own reserve.
 */
static void testPushNeedsLargestStep()
{
    const uint64_t KIB = 1024U;

    /* Program is the largest step. */
    TEST_ASSERT_EQUAL_UINT64((3000U * KIB) + (64U * KIB), JobPolicy::pushNeededBytes(3000U * KIB, 100U * KIB, 200U * KIB));

    /* Supervisor is the largest step. */
    TEST_ASSERT_EQUAL_UINT64((4000U * KIB) + (64U * KIB), JobPolicy::pushNeededBytes(100U * KIB, 4000U * KIB, 200U * KIB));

    /* Data archive is the largest step, with the larger archive reserve. */
    TEST_ASSERT_EQUAL_UINT64((5000U * KIB) + (512U * KIB), JobPolicy::pushNeededBytes(100U * KIB, 200U * KIB, 5000U * KIB));

    /* The archive reserve decides although the archive is smaller than the program. */
    TEST_ASSERT_EQUAL_UINT64((1000U * KIB) + (512U * KIB), JobPolicy::pushNeededBytes(1000U * KIB - 400U * KIB, 100U * KIB, 1000U * KIB));
}

/**
 * Device finding: 3464 KiB free beside the new res image, the package of the finding fits.
 */
static void testPushFitsBesideImage()
{
    const uint64_t needed    = JobPolicy::pushNeededBytes(1209216U, 250316U, 1085440U);
    const uint64_t neededKib = (needed + 1023U) / 1024U;

    TEST_ASSERT_TRUE(neededKib <= 3464U);
}

/**
 * One less than the counter before the job, at least 0, is written back, if the job did not reset it.
 */
static void testAttemptsRestoredAfterJob()
{
    /* The bootstrap adds 1 when zkswe starts, so one less is written. */
    TEST_ASSERT_EQUAL_INT32(0, JobPolicy::attemptsToRestore(0, false));
    TEST_ASSERT_EQUAL_INT32(0, JobPolicy::attemptsToRestore(1, false));
    TEST_ASSERT_EQUAL_INT32(1, JobPolicy::attemptsToRestore(2, false));
}

/**
 * Nothing is written back, if the job reset the counter or no valid value was saved.
 */
static void testAttemptsNotRestoredIfResetOrUnknown()
{
    TEST_ASSERT_EQUAL_INT32(-1, JobPolicy::attemptsToRestore(2, true));
    TEST_ASSERT_EQUAL_INT32(-1, JobPolicy::attemptsToRestore(-1, false));
    TEST_ASSERT_EQUAL_INT32(-1, JobPolicy::attemptsToRestore(-1, true));
}
