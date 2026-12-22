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
 * @file   TestAlarmCtrl.cpp
 * @brief  Test of the alarm control.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <AlarmCtrl.h>
#include <Util.h>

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

static void testInactive(void);
static void testPauseThenPlay(void);
static void testNoActionWhilePlaying(void);
static void testStopAfterMaxDuration(void);
static void testStop(void);
static void testRestart(void);
static void testWrapAround(void);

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

    RUN_TEST(testInactive);
    RUN_TEST(testPauseThenPlay);
    RUN_TEST(testNoActionWhilePlaying);
    RUN_TEST(testStopAfterMaxDuration);
    RUN_TEST(testStop);
    RUN_TEST(testRestart);
    RUN_TEST(testWrapAround);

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
 * Without a started alarm nothing happens.
 */
static void testInactive(void)
{
    AlarmCtrl ctrl;

    TEST_ASSERT_FALSE(ctrl.isActive());
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_NONE, ctrl.process(0U, false));
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_NONE, ctrl.process(AlarmCtrl::PAUSE_MS, false));
}

/**
 * After the melody ended, the alarm waits the pause and plays again.
 */
static void testPauseThenPlay(void)
{
    AlarmCtrl ctrl;

    ctrl.start(0U);
    TEST_ASSERT_TRUE(ctrl.isActive());

    /* The melody ended at 10 ms, the pause starts. */
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_NONE, ctrl.process(10U, false));
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_NONE, ctrl.process(10U + AlarmCtrl::PAUSE_MS - 1U, false));
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_PLAY, ctrl.process(10U + AlarmCtrl::PAUSE_MS, false));
    TEST_ASSERT_TRUE(ctrl.isActive());
}

/**
 * While the melody plays nothing happens, the pause starts when it ended.
 */
static void testNoActionWhilePlaying(void)
{
    AlarmCtrl ctrl;

    ctrl.start(0U);
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_NONE, ctrl.process(500U, true));
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_NONE, ctrl.process(5000U, true));

    /* Ended at 6000 ms, the time spent playing does not count as pause. */
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_NONE, ctrl.process(6000U, false));
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_NONE, ctrl.process(6000U + AlarmCtrl::PAUSE_MS - 1U, false));
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_PLAY, ctrl.process(6000U + AlarmCtrl::PAUSE_MS, false));

    /* The next pause starts only after the next playback. */
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_NONE, ctrl.process(8000U, true));
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_NONE, ctrl.process(9000U, false));
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_PLAY, ctrl.process(9000U + AlarmCtrl::PAUSE_MS, false));
}

/**
 * The alarm ends after the maximum duration, counted from its start.
 */
static void testStopAfterMaxDuration(void)
{
    AlarmCtrl ctrl;

    ctrl.start(100U);
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_NONE, ctrl.process(100U + AlarmCtrl::MAX_DURATION_MS - 1U, true));
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_STOP, ctrl.process(100U + AlarmCtrl::MAX_DURATION_MS, true));
    TEST_ASSERT_FALSE(ctrl.isActive());
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_NONE, ctrl.process(100U + AlarmCtrl::MAX_DURATION_MS + AlarmCtrl::PAUSE_MS, false));
}

/**
 * A stopped alarm does nothing anymore.
 */
static void testStop(void)
{
    AlarmCtrl ctrl;

    ctrl.start(0U);
    (void)ctrl.process(10U, false);
    ctrl.stop();

    TEST_ASSERT_FALSE(ctrl.isActive());
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_NONE, ctrl.process(10U + AlarmCtrl::PAUSE_MS, false));
}

/**
 * A new start restarts the maximum duration.
 */
static void testRestart(void)
{
    AlarmCtrl ctrl;

    ctrl.start(0U);
    ctrl.start(200000U);

    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_NONE, ctrl.process(AlarmCtrl::MAX_DURATION_MS, true));
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_STOP, ctrl.process(200000U + AlarmCtrl::MAX_DURATION_MS, true));
}

/**
 * The time may wrap around during an alarm.
 */
static void testWrapAround(void)
{
    AlarmCtrl      ctrl;
    const uint32_t START = 0xFFFFF000U;

    ctrl.start(START);
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_NONE, ctrl.process(START + 0x2000U, false));
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_PLAY, ctrl.process(START + 0x2000U + AlarmCtrl::PAUSE_MS, false));
    TEST_ASSERT_EQUAL(AlarmCtrl::ACTION_STOP, ctrl.process(START + AlarmCtrl::MAX_DURATION_MS, true));
}
