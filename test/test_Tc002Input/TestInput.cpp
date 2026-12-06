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
 * @brief  Test the TC002 knob decoder and input mapper.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <KnobDecoder.h>
#include <InputMapper.h>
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

static void testClockwiseDetent();
static void testCounterClockwiseDetent();
static void testLoneStopIgnored();
static void testStopWithWrongStartIgnored();
static void testTwoDetentsInARow();
static void testUnknownValueResets();
static void testInvert();
static void testResetForgetsStart();
static void testInitialStateReleased();
static void testOkIsOrOfKnobPushAndMiddle();
static void testLeftRightButtons();
static void testKnobStepIsOnePulse();
static void testFastKnobStepsAreSpaced();
static void testPendingStepsCapped();
static void testDirectionChangeClearsPending();
static void testPulseSpacingIsWrapSafe();
static void testPhysicalAndKnobAreOred();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** No buttons pressed. */
static const RawButtons NO_BUTTONS = { false, false, false, false };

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

    RUN_TEST(testClockwiseDetent);
    RUN_TEST(testCounterClockwiseDetent);
    RUN_TEST(testLoneStopIgnored);
    RUN_TEST(testStopWithWrongStartIgnored);
    RUN_TEST(testTwoDetentsInARow);
    RUN_TEST(testUnknownValueResets);
    RUN_TEST(testInvert);
    RUN_TEST(testResetForgetsStart);
    RUN_TEST(testInitialStateReleased);
    RUN_TEST(testOkIsOrOfKnobPushAndMiddle);
    RUN_TEST(testLeftRightButtons);
    RUN_TEST(testKnobStepIsOnePulse);
    RUN_TEST(testFastKnobStepsAreSpaced);
    RUN_TEST(testPendingStepsCapped);
    RUN_TEST(testDirectionChangeClearsPending);
    RUN_TEST(testPulseSpacingIsWrapSafe);
    RUN_TEST(testPhysicalAndKnobAreOred);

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
 * Clockwise detent: start followed by stop gives +1.
 */
static void testClockwiseDetent()
{
    KnobDecoder knob;

    TEST_ASSERT_EQUAL_INT8(0, knob.update(KnobDecoder::CW_START));
    TEST_ASSERT_EQUAL_INT8(1, knob.update(KnobDecoder::CW_STOP));
}

/**
 * Counter clockwise detent: start followed by stop gives -1.
 */
static void testCounterClockwiseDetent()
{
    KnobDecoder knob;

    TEST_ASSERT_EQUAL_INT8(0, knob.update(KnobDecoder::CCW_START));
    TEST_ASSERT_EQUAL_INT8(-1, knob.update(KnobDecoder::CCW_STOP));
}

/**
 * The lone settle value after a clockwise detent is ignored.
 */
static void testLoneStopIgnored()
{
    KnobDecoder knob;

    TEST_ASSERT_EQUAL_INT8(0, knob.update(KnobDecoder::CW_START));
    TEST_ASSERT_EQUAL_INT8(1, knob.update(KnobDecoder::CW_STOP));
    TEST_ASSERT_EQUAL_INT8(0, knob.update(KnobDecoder::CCW_STOP));
}

/**
 * After a reset, a stop value doesn't complete a detent started before.
 */
static void testResetForgetsStart()
{
    KnobDecoder knob;

    TEST_ASSERT_EQUAL_INT8(0, knob.update(KnobDecoder::CW_START));
    knob.reset();
    TEST_ASSERT_EQUAL_INT8(0, knob.update(KnobDecoder::CW_STOP));
}

/**
 * A stop value after the start value of the other direction is ignored.
 */
static void testStopWithWrongStartIgnored()
{
    KnobDecoder knob;

    TEST_ASSERT_EQUAL_INT8(0, knob.update(KnobDecoder::CCW_START));
    TEST_ASSERT_EQUAL_INT8(0, knob.update(KnobDecoder::CW_STOP));
    TEST_ASSERT_EQUAL_INT8(0, knob.update(KnobDecoder::CW_START));
    TEST_ASSERT_EQUAL_INT8(0, knob.update(KnobDecoder::CCW_STOP));
}

/**
 * Two detents in a row give two steps.
 */
static void testTwoDetentsInARow()
{
    KnobDecoder knob;

    TEST_ASSERT_EQUAL_INT8(0, knob.update(KnobDecoder::CW_START));
    TEST_ASSERT_EQUAL_INT8(1, knob.update(KnobDecoder::CW_STOP));
    TEST_ASSERT_EQUAL_INT8(0, knob.update(KnobDecoder::CW_START));
    TEST_ASSERT_EQUAL_INT8(1, knob.update(KnobDecoder::CW_STOP));
}

/**
 * An unknown value between start and stop resets the sequence.
 */
static void testUnknownValueResets()
{
    KnobDecoder knob;

    TEST_ASSERT_EQUAL_INT8(0, knob.update(KnobDecoder::CW_START));
    TEST_ASSERT_EQUAL_INT8(0, knob.update(5));
    TEST_ASSERT_EQUAL_INT8(0, knob.update(KnobDecoder::CW_STOP));
}

/**
 * Inverted decoder swaps the direction.
 */
static void testInvert()
{
    KnobDecoder knob(true);

    TEST_ASSERT_EQUAL_INT8(0, knob.update(KnobDecoder::CW_START));
    TEST_ASSERT_EQUAL_INT8(-1, knob.update(KnobDecoder::CW_STOP));
    TEST_ASSERT_EQUAL_INT8(0, knob.update(KnobDecoder::CCW_START));
    TEST_ASSERT_EQUAL_INT8(1, knob.update(KnobDecoder::CCW_STOP));
}

/**
 * All buttons are released initially.
 */
static void testInitialStateReleased()
{
    InputMapper mapper;

    TEST_ASSERT_EQUAL(BUTTON_STATE_RELEASED, mapper.getState(BUTTON_ID_OK));
    TEST_ASSERT_EQUAL(BUTTON_STATE_RELEASED, mapper.getState(BUTTON_ID_LEFT));
    TEST_ASSERT_EQUAL(BUTTON_STATE_RELEASED, mapper.getState(BUTTON_ID_RIGHT));
}

/**
 * OK is the OR of knob push and middle button.
 */
static void testOkIsOrOfKnobPushAndMiddle()
{
    InputMapper mapper;
    RawButtons  buttons = NO_BUTTONS;

    buttons.middle      = true;
    mapper.update(buttons, 0, 0U);
    TEST_ASSERT_EQUAL(BUTTON_STATE_PRESSED, mapper.getState(BUTTON_ID_OK));

    buttons.knobPush = true;
    mapper.update(buttons, 0, 20U);
    TEST_ASSERT_EQUAL(BUTTON_STATE_PRESSED, mapper.getState(BUTTON_ID_OK));

    buttons.middle = false;
    mapper.update(buttons, 0, 40U);
    TEST_ASSERT_EQUAL(BUTTON_STATE_PRESSED, mapper.getState(BUTTON_ID_OK));

    buttons.knobPush = false;
    mapper.update(buttons, 0, 60U);
    TEST_ASSERT_EQUAL(BUTTON_STATE_RELEASED, mapper.getState(BUTTON_ID_OK));
}

/**
 * Physical left and right buttons map directly.
 */
static void testLeftRightButtons()
{
    InputMapper mapper;
    RawButtons  buttons = NO_BUTTONS;

    buttons.left        = true;
    mapper.update(buttons, 0, 0U);
    TEST_ASSERT_EQUAL(BUTTON_STATE_PRESSED, mapper.getState(BUTTON_ID_LEFT));
    TEST_ASSERT_EQUAL(BUTTON_STATE_RELEASED, mapper.getState(BUTTON_ID_RIGHT));

    buttons.left  = false;
    buttons.right = true;
    mapper.update(buttons, 0, 20U);
    TEST_ASSERT_EQUAL(BUTTON_STATE_RELEASED, mapper.getState(BUTTON_ID_LEFT));
    TEST_ASSERT_EQUAL(BUTTON_STATE_PRESSED, mapper.getState(BUTTON_ID_RIGHT));
    TEST_ASSERT_EQUAL(BUTTON_STATE_RELEASED, mapper.getState(BUTTON_ID_OK));
}

/**
 * A knob step is pressed for exactly one update.
 */
static void testKnobStepIsOnePulse()
{
    InputMapper mapper;

    mapper.update(NO_BUTTONS, -1, 0U);
    TEST_ASSERT_EQUAL(BUTTON_STATE_PRESSED, mapper.getState(BUTTON_ID_LEFT));
    TEST_ASSERT_EQUAL(BUTTON_STATE_RELEASED, mapper.getState(BUTTON_ID_RIGHT));

    mapper.update(NO_BUTTONS, 0, 20U);
    TEST_ASSERT_EQUAL(BUTTON_STATE_RELEASED, mapper.getState(BUTTON_ID_LEFT));
}

/**
 * Fast knob steps are spaced by the pulse spacing.
 */
static void testFastKnobStepsAreSpaced()
{
    InputMapper mapper;
    uint32_t    now = 0U;

    mapper.update(NO_BUTTONS, 2, now);
    TEST_ASSERT_EQUAL(BUTTON_STATE_PRESSED, mapper.getState(BUTTON_ID_RIGHT));

    for (now = 20U; now <= 580U; now += 20U)
    {
        mapper.update(NO_BUTTONS, 0, now);
        TEST_ASSERT_EQUAL(BUTTON_STATE_RELEASED, mapper.getState(BUTTON_ID_RIGHT));
    }

    mapper.update(NO_BUTTONS, 0, 600U);
    TEST_ASSERT_EQUAL(BUTTON_STATE_PRESSED, mapper.getState(BUTTON_ID_RIGHT));

    mapper.update(NO_BUTTONS, 0, 620U);
    TEST_ASSERT_EQUAL(BUTTON_STATE_RELEASED, mapper.getState(BUTTON_ID_RIGHT));
}

/**
 * Pending steps are capped.
 */
static void testPendingStepsCapped()
{
    InputMapper mapper;
    uint8_t     pulses = 0U;
    uint32_t    now    = 0U;

    mapper.update(NO_BUTTONS, 10, now);
    if (BUTTON_STATE_PRESSED == mapper.getState(BUTTON_ID_RIGHT))
    {
        ++pulses;
    }

    for (now = 20U; now <= 3000U; now += 20U)
    {
        mapper.update(NO_BUTTONS, 0, now);
        if (BUTTON_STATE_PRESSED == mapper.getState(BUTTON_ID_RIGHT))
        {
            ++pulses;
        }
    }

    TEST_ASSERT_EQUAL_UINT8(InputMapper::KNOB_MAX_PENDING, pulses);
}

/**
 * A step in the other direction clears the pending steps.
 */
static void testDirectionChangeClearsPending()
{
    InputMapper mapper;
    uint8_t     rightPulses = 0U;
    uint8_t     leftPulses  = 0U;
    uint32_t    now         = 0U;

    mapper.update(NO_BUTTONS, 3, now);
    TEST_ASSERT_EQUAL(BUTTON_STATE_PRESSED, mapper.getState(BUTTON_ID_RIGHT));
    ++rightPulses;

    mapper.update(NO_BUTTONS, -1, 20U);
    TEST_ASSERT_EQUAL(BUTTON_STATE_RELEASED, mapper.getState(BUTTON_ID_RIGHT));

    for (now = 40U; now <= 3000U; now += 20U)
    {
        mapper.update(NO_BUTTONS, 0, now);
        if (BUTTON_STATE_PRESSED == mapper.getState(BUTTON_ID_RIGHT))
        {
            ++rightPulses;
        }
        if (BUTTON_STATE_PRESSED == mapper.getState(BUTTON_ID_LEFT))
        {
            ++leftPulses;
            TEST_ASSERT_EQUAL_UINT32(600U, now);
        }
    }

    TEST_ASSERT_EQUAL_UINT8(1U, rightPulses);
    TEST_ASSERT_EQUAL_UINT8(1U, leftPulses);
}

/**
 * The pulse spacing works across the 32 bit time wrap.
 */
static void testPulseSpacingIsWrapSafe()
{
    InputMapper    mapper;
    const uint32_t start = 0xFFFFFF00U;

    mapper.update(NO_BUTTONS, 2, start);
    TEST_ASSERT_EQUAL(BUTTON_STATE_PRESSED, mapper.getState(BUTTON_ID_RIGHT));

    mapper.update(NO_BUTTONS, 0, start + 20U);
    TEST_ASSERT_EQUAL(BUTTON_STATE_RELEASED, mapper.getState(BUTTON_ID_RIGHT));

    mapper.update(NO_BUTTONS, 0, start + 580U); /* Wrapped to 0x00000144. */
    TEST_ASSERT_EQUAL(BUTTON_STATE_RELEASED, mapper.getState(BUTTON_ID_RIGHT));

    mapper.update(NO_BUTTONS, 0, start + 600U);
    TEST_ASSERT_EQUAL(BUTTON_STATE_PRESSED, mapper.getState(BUTTON_ID_RIGHT));
}

/**
 * A held physical button and a knob pulse are ORed.
 */
static void testPhysicalAndKnobAreOred()
{
    InputMapper mapper;
    RawButtons  buttons = NO_BUTTONS;

    buttons.left        = true;
    mapper.update(buttons, -1, 0U);
    TEST_ASSERT_EQUAL(BUTTON_STATE_PRESSED, mapper.getState(BUTTON_ID_LEFT));

    mapper.update(buttons, 0, 20U);
    TEST_ASSERT_EQUAL(BUTTON_STATE_PRESSED, mapper.getState(BUTTON_ID_LEFT));

    buttons.left = false;
    mapper.update(buttons, 0, 40U);
    TEST_ASSERT_EQUAL(BUTTON_STATE_RELEASED, mapper.getState(BUTTON_ID_LEFT));
}
