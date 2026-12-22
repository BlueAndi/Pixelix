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
 * @file   TestMultiIconView52x16.cpp
 * @brief  Test the multi icon view for the 52x16 layout.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <MultiIconViewBase.hpp>
#include <FileSystem.h>
#include <ColorDef.hpp>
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

static bool isAreaBlack(const YAGfx& gfx, int16_t x, int16_t y, int16_t w, int16_t h);
static void checkLitOnlyIn(const YAGfx& gfx, const int16_t (*ranges)[2], uint8_t count, int16_t y, int16_t h);
static void testOneIcon();
static void testTwoIcons();
static void testThreeIcons();
static void testFourIcons();
static void testGapInSlotsUsesTwoIconLayout();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Icon with 16x16 pixel. */
static const char* ICON_16X16 = "/lib/CountdownPlugin/web/icon16x16/countdown.gif";

/** Icon with 8x8 pixel. */
static const char* ICON_8X8   = "/lib/CountdownPlugin/web/icon8x8/countdown.gif";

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

    RUN_TEST(testOneIcon);
    RUN_TEST(testTwoIcons);
    RUN_TEST(testThreeIcons);
    RUN_TEST(testFourIcons);
    RUN_TEST(testGapInSlotsUsesTwoIconLayout);

    return UNITY_END();
}

/**
 * Setup a test. This function will be called before every test by unity.
 */
extern void setUp(void)
{
    /* The icons are read from the repository. */
    (void)FILESYSTEM.begin(".");
}

/**
 * Tear down a test. This function will be called after every test by unity.
 */
extern void tearDown(void)
{
    /* Not used. */
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Check whether an area of the display is completely black.
 *
 * @param[in] gfx   The display.
 * @param[in] x     Left column of the area.
 * @param[in] y     Top row of the area.
 * @param[in] w     Width of the area.
 * @param[in] h     Height of the area.
 *
 * @return True if all pixels are black, otherwise false.
 */
static bool isAreaBlack(const YAGfx& gfx, int16_t x, int16_t y, int16_t w, int16_t h)
{
    bool isBlack = true;

    for (int16_t yPos = y; yPos < (y + h); ++yPos)
    {
        for (int16_t xPos = x; xPos < (x + w); ++xPos)
        {
            if (ColorDef::BLACK != gfx.getColor(xPos, yPos))
            {
                isBlack = false;
            }
        }
    }

    return isBlack;
}

/**
 * Check that lit pixels exist only in the given column ranges and rows.
 * Every range must contain at least one lit pixel.
 *
 * @param[in] gfx       The display.
 * @param[in] ranges    Pairs of first and last lit column.
 * @param[in] count     Number of ranges.
 * @param[in] y         First row which may be lit.
 * @param[in] h         Number of rows which may be lit.
 */
static void checkLitOnlyIn(const YAGfx& gfx, const int16_t (*ranges)[2], uint8_t count, int16_t y, int16_t h)
{
    int16_t x      = 0;
    int16_t width  = static_cast<int16_t>(CONFIG_LED_MATRIX_WIDTH);
    int16_t height = static_cast<int16_t>(CONFIG_LED_MATRIX_HEIGHT);
    uint8_t idx    = 0U;

    /* Rows outside the icon rows are black. */
    TEST_ASSERT_TRUE(isAreaBlack(gfx, 0, 0, width, y));
    TEST_ASSERT_TRUE(isAreaBlack(gfx, 0, y + h, width, height - (y + h)));

    for (idx = 0U; idx < count; ++idx)
    {
        /* Gap before the range. */
        TEST_ASSERT_TRUE(isAreaBlack(gfx, x, 0, ranges[idx][0] - x, height));

        /* Something is lit in the range. */
        TEST_ASSERT_FALSE(isAreaBlack(gfx, ranges[idx][0], y, ranges[idx][1] - ranges[idx][0] + 1, h));

        x = ranges[idx][1] + 1;
    }

    TEST_ASSERT_TRUE(isAreaBlack(gfx, x, 0, width - x, height));
}

/**
 * A single icon is centered on the display.
 */
static void testOneIcon()
{
    YAGfxTest                   gfx;
    MultiIconView<LAYOUT_52X16> view;
    const int16_t               ranges[][2] = { { 18, 33 } };

    TEST_ASSERT_TRUE(view.loadIcon(0U, ICON_16X16));
    view.update(gfx);

    checkLitOnlyIn(gfx, ranges, 1U, 0, 16);
}

/**
 * Two icons share the display, each in half of it.
 */
static void testTwoIcons()
{
    YAGfxTest                   gfx;
    MultiIconView<LAYOUT_52X16> view;
    const int16_t               ranges[][2] = { { 5, 20 }, { 31, 46 } };

    TEST_ASSERT_TRUE(view.loadIcon(0U, ICON_16X16));
    TEST_ASSERT_TRUE(view.loadIcon(1U, ICON_16X16));
    view.update(gfx);

    checkLitOnlyIn(gfx, ranges, 2U, 0, 16);
}

/**
 * Three icons share the display, each in a third of it.
 */
static void testThreeIcons()
{
    YAGfxTest                   gfx;
    MultiIconView<LAYOUT_52X16> view;
    const int16_t               ranges[][2] = { { 0, 15 }, { 17, 32 }, { 35, 50 } };

    TEST_ASSERT_TRUE(view.loadIcon(0U, ICON_16X16));
    TEST_ASSERT_TRUE(view.loadIcon(1U, ICON_16X16));
    TEST_ASSERT_TRUE(view.loadIcon(2U, ICON_16X16));
    view.update(gfx);

    checkLitOnlyIn(gfx, ranges, 3U, 0, 16);
}

/**
 * Four icons share the display, each in a quarter of it.
 */
static void testFourIcons()
{
    YAGfxTest                   gfx;
    MultiIconView<LAYOUT_52X16> view;
    const int16_t               ranges[][2] = { { 2, 9 }, { 15, 22 }, { 28, 35 }, { 41, 48 } };

    TEST_ASSERT_TRUE(view.loadIcon(0U, ICON_8X8));
    TEST_ASSERT_TRUE(view.loadIcon(1U, ICON_8X8));
    TEST_ASSERT_TRUE(view.loadIcon(2U, ICON_8X8));
    TEST_ASSERT_TRUE(view.loadIcon(3U, ICON_8X8));
    view.update(gfx);

    checkLitOnlyIn(gfx, ranges, 4U, 4, 8);
}

/**
 * An empty slot between two icons does not leave a gap.
 */
static void testGapInSlotsUsesTwoIconLayout()
{
    YAGfxTest                   gfx;
    MultiIconView<LAYOUT_52X16> view;
    const int16_t               ranges[][2] = { { 5, 20 }, { 31, 46 } };

    TEST_ASSERT_TRUE(view.loadIcon(0U, ICON_16X16));
    TEST_ASSERT_TRUE(view.loadIcon(2U, ICON_16X16));
    TEST_ASSERT_TRUE(view.isIconSlotEmpty(1U));
    view.update(gfx);

    checkLitOnlyIn(gfx, ranges, 2U, 0, 16);
}
