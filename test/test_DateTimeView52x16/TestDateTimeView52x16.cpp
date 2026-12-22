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
 * @file   TestDateTimeView52x16.cpp
 * @brief  Test the date and time view for the 52x16 layout.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <chrono>
#include <thread>
#include <DateTimeViewBase.hpp>
#include <ColorDef.hpp>
#include <Fonts.h>
#include <Util.h>

#include "../common/YAGfxTest.hpp"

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

static void testTwoLinesWithDefaultFont();
static void testAlternatingWithLargeFont();
static void testFontSwitchTogglesTwoLines();
static void testDayLamps();
static void testOnlyDigitalViewMode();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Lamp row. */
static const int16_t LAMP_ROW     = 15;

/** Lamp width in pixel. */
static const int16_t LAMP_WIDTH   = 6;

/** Number of lamps. */
static const uint8_t MAX_LAMPS    = 7U;

/** Start x-coordinate of the lamps. */
static const int16_t LAMP_X[7]    = { 2, 9, 16, 23, 30, 37, 44 };

/** Lamp off color used by the tests. */
static const Color LAMP_OFF_COLOR = ColorDef::BLUE;

/** Lamp on color used by the tests. */
static const Color LAMP_ON_COLOR  = ColorDef::RED;

/** Last display column. */
static const int16_t LAST_X       = static_cast<int16_t>(CONFIG_LED_MATRIX_WIDTH) - 1;

/** Timeout in ms to wait for the text. */
static const uint32_t TIMEOUT_MS  = 5000U;

/** The two line text used by the tests. */
static const char* TWO_LINE_TEXT  = "{hc}12:34:56\n20.12.";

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
 *
 * @return Test result
 */
extern int main(int argc, char** argv)
{
    UTIL_NOT_USED(argc);
    UTIL_NOT_USED(argv);

    UNITY_BEGIN();

    RUN_TEST(testTwoLinesWithDefaultFont);
    RUN_TEST(testAlternatingWithLargeFont);
    RUN_TEST(testFontSwitchTogglesTwoLines);
    RUN_TEST(testDayLamps);
    RUN_TEST(testOnlyDigitalViewMode);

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
 * Count the lit pixels in an area.
 *
 * @param[in] gfx       The graphics to inspect.
 * @param[in] yStart    First row of the area.
 * @param[in] yEnd      Last row of the area.
 *
 * @return Number of lit pixels in all columns of the rows.
 */
static uint32_t countLit(YAGfxTest& gfx, int16_t yStart, int16_t yEnd)
{
    uint32_t count = 0U;

    for (int16_t y = yStart; y <= yEnd; ++y)
    {
        for (int16_t x = 0; x <= LAST_X; ++x)
        {
            if (ColorDef::BLACK != gfx.getColor(x, y))
            {
                ++count;
            }
        }
    }

    return count;
}

/**
 * Update the view until the text is shown or the timeout elapsed.
 * The text fades in with real time, therefore poll in wall clock time.
 *
 * @param[in] view  The view to update.
 * @param[in] gfx   The graphics to draw on.
 */
static void updateUntilTextShown(DateTimeView<LAYOUT_52X16>& view, YAGfxTest& gfx)
{
    const auto start     = std::chrono::steady_clock::now();
    bool       isTextLit = false;

    while ((false == isTextLit) && (TIMEOUT_MS > static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count())))
    {
        view.update(gfx);

        isTextLit = (0U < countLit(gfx, 0, 13));

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

/**
 * Check that the two line text is shown above the lamps.
 *
 * @param[in] view  The view which shows the two line text.
 * @param[in] gfx   The graphics to draw on.
 */
static void checkTwoLines(DateTimeView<LAYOUT_52X16>& view, YAGfxTest& gfx)
{
    view.setFormatText(TWO_LINE_TEXT);
    updateUntilTextShown(view, gfx);

    TEST_ASSERT_TRUE(0U < countLit(gfx, 0, 6));
    TEST_ASSERT_TRUE(0U < countLit(gfx, 7, 13));
    TEST_ASSERT_EQUAL_UINT32(0U, countLit(gfx, 14, 14));
}

/**
 * With the default font time and date fit together in two lines.
 */
static void testTwoLinesWithDefaultFont()
{
    YAGfxTest                  gfx;
    DateTimeView<LAYOUT_52X16> view;

    view.init(gfx.getWidth(), gfx.getHeight());

    TEST_ASSERT_TRUE(view.canShowDateAndTimeTogether());

    checkTwoLines(view, gfx);
}

/**
 * With the large font only one line fits, time and date alternate.
 */
static void testAlternatingWithLargeFont()
{
    DateTimeView<LAYOUT_52X16> view;

    view.setFontType(Fonts::FONT_TYPE_LARGE);

    TEST_ASSERT_FALSE(view.canShowDateAndTimeTogether());
}

/**
 * A font change toggles the two line mode in both directions.
 */
static void testFontSwitchTogglesTwoLines()
{
    YAGfxTest                  gfx;
    DateTimeView<LAYOUT_52X16> view;

    view.init(gfx.getWidth(), gfx.getHeight());

    view.setFontType(Fonts::FONT_TYPE_DEFAULT);
    TEST_ASSERT_TRUE(view.canShowDateAndTimeTogether());

    view.setFontType(Fonts::FONT_TYPE_LARGE);
    TEST_ASSERT_FALSE(view.canShowDateAndTimeTogether());

    view.setFontType(Fonts::FONT_TYPE_DEFAULT);
    TEST_ASSERT_TRUE(view.canShowDateAndTimeTogether());

    checkTwoLines(view, gfx);
}

/**
 * The lamps are 6 px wide in the last row, the lamp of the current day is on.
 */
static void testDayLamps()
{
    YAGfxTest                  gfx;
    DateTimeView<LAYOUT_52X16> view;
    tm                         now = { 0 };

    view.init(gfx.getWidth(), gfx.getHeight());
    view.setDayOnColor(LAMP_ON_COLOR);
    view.setDayOffColor(LAMP_OFF_COLOR);
    TEST_ASSERT_TRUE(view.setStartOfWeek(1U));

    now.tm_wday = 3;
    view.setCurrentTime(now);
    view.update(gfx);

    for (uint8_t lampId = 0U; lampId < MAX_LAMPS; ++lampId)
    {
        const Color& expected = (2U == lampId) ? LAMP_ON_COLOR : LAMP_OFF_COLOR;

        for (int16_t x = LAMP_X[lampId]; x < (LAMP_X[lampId] + LAMP_WIDTH); ++x)
        {
            TEST_ASSERT_TRUE(expected == gfx.getColor(x, LAMP_ROW));
        }
    }

    /* Gaps and borders are black. */
    TEST_ASSERT_TRUE(ColorDef::BLACK == gfx.getColor(1, LAMP_ROW));
    TEST_ASSERT_TRUE(ColorDef::BLACK == gfx.getColor(8, LAMP_ROW));
    TEST_ASSERT_TRUE(ColorDef::BLACK == gfx.getColor(50, LAMP_ROW));
}

/**
 * Only the digital view mode is supported.
 */
static void testOnlyDigitalViewMode()
{
    DateTimeView<LAYOUT_52X16> view;

    TEST_ASSERT_TRUE(view.setViewMode(IDateTimeView::DIGITAL_ONLY));
    TEST_ASSERT_FALSE(view.setViewMode(IDateTimeView::ANALOG_ONLY));
    TEST_ASSERT_FALSE(view.setViewMode(IDateTimeView::DIGITAL_AND_ANALOG));
}
