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
 * @file   TestPlayerView52x16.cpp
 * @brief  Test the player view for the 52x16 layout.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <chrono>
#include <thread>
#include <PlayerViewBase.hpp>
#include <ColorDef.hpp>
#include <Util.h>
#include <YAGfxBitmap.h>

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

/**
 * The view under test.
 *
 * The bitmap widget is protected, which lets the test provide an icon from
 * memory instead of from the filesystem.
 */
class TestView : public PlayerView<LAYOUT_52X16>
{
public:

    /**
     * Show an icon which is already in memory.
     *
     * It replaces loadIcon(), which would need the icon in the filesystem.
     *
     * @param[in] bitmap    The icon.
     */
    void setIcon(const YAGfxBitmap& bitmap)
    {
        m_bitmapWidget.set(bitmap);
    }
};

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void testLayout();
static void testProgressHalf();
static void testTwoLineText();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Width of the icon area in pixel. */
static const uint16_t ICON_AREA_WIDTH  = 16U;

/** Height of the icon area in pixel. */
static const uint16_t ICON_AREA_HEIGHT = 16U;

/** Color of the icon used by the tests. */
static const Color ICON_COLOR          = ColorDef::BLUE;

/** Color of the progress bar. */
static const Color BAR_COLOR           = ColorDef::RED;

/** Number of updates to let a fading text appear. */
static const uint32_t MAX_UPDATES      = 100U;

/** Last display column. */
static const int16_t LAST_X            = static_cast<int16_t>(CONFIG_LED_MATRIX_WIDTH) - 1;

/** Last display row, which is the progress bar row. */
static const int16_t LAST_Y            = static_cast<int16_t>(CONFIG_LED_MATRIX_HEIGHT) - 1;

/** Last column of the icon area. */
static const int16_t LAST_ICON_X       = static_cast<int16_t>(ICON_AREA_WIDTH) - 1;

/** Last row of the text area. */
static const int16_t LAST_TEXT_Y       = LAST_Y - 1;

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

    RUN_TEST(testLayout);
    RUN_TEST(testProgressHalf);
    RUN_TEST(testTwoLineText);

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
 * Count the pixels in an area which have the given color.
 *
 * @param[in] gfx       The graphics to inspect.
 * @param[in] color     The color to count.
 * @param[in] xStart    First column of the area.
 * @param[in] xEnd      Last column of the area.
 * @param[in] yStart    First row of the area.
 * @param[in] yEnd      Last row of the area.
 *
 * @return Number of pixels with the color.
 */
static uint32_t countColor(YAGfxTest& gfx, const Color& color, int16_t xStart, int16_t xEnd, int16_t yStart, int16_t yEnd)
{
    uint32_t count = 0U;
    int16_t  x     = 0;
    int16_t  y     = 0;

    for (y = yStart; y <= yEnd; ++y)
    {
        for (x = xStart; x <= xEnd; ++x)
        {
            if (color == gfx.getColor(x, y))
            {
                ++count;
            }
        }
    }

    return count;
}

/**
 * Count the lit pixels in an area.
 *
 * @param[in] gfx       The graphics to inspect.
 * @param[in] xStart    First column of the area.
 * @param[in] xEnd      Last column of the area.
 * @param[in] yStart    First row of the area.
 * @param[in] yEnd      Last row of the area.
 *
 * @return Number of lit pixels.
 */
static uint32_t countLit(YAGfxTest& gfx, int16_t xStart, int16_t xEnd, int16_t yStart, int16_t yEnd)
{
    const uint32_t area = static_cast<uint32_t>(xEnd - xStart + 1) * static_cast<uint32_t>(yEnd - yStart + 1);

    return area - countColor(gfx, ColorDef::BLACK, xStart, xEnd, yStart, yEnd);
}

/**
 * Update the view a fixed number of times, because texts fade in.
 *
 * @param[in] gfx   The graphics to draw on.
 * @param[in] view  The view to update.
 */
static void updateMany(YAGfxTest& gfx, TestView& view)
{
    uint32_t updateCnt = 0U;

    for (updateCnt = 0U; updateCnt < MAX_UPDATES; ++updateCnt)
    {
        view.update(gfx);
    }
}

/**
 * The icon fills the icon area, the text stays right of it and above the
 * progress bar, the progress bar is in the last row beside the icon.
 */
static void testLayout()
{
    YAGfxTest                                            gfx;
    TestView                                             view;
    YAGfxStaticBitmap<ICON_AREA_WIDTH, ICON_AREA_HEIGHT> icon;

    icon.fillScreen(ICON_COLOR);

    view.init(gfx.getWidth(), gfx.getHeight());
    view.setIcon(icon);
    view.setFormatText("Queen");
    view.setProgress(100U);

    updateMany(gfx, view);

    /* The whole icon area has the icon color. */
    TEST_ASSERT_EQUAL_UINT32(static_cast<uint32_t>(ICON_AREA_WIDTH) * ICON_AREA_HEIGHT, countColor(gfx, ICON_COLOR, 0, LAST_ICON_X, 0, LAST_Y));

    /* Text pixels only in x 16..51 / y 0..14. */
    TEST_ASSERT_GREATER_THAN_UINT32(0U, countLit(gfx, ICON_AREA_WIDTH, LAST_X, 0, LAST_TEXT_Y));

    /* The progress bar covers row 15 from x 16 to x 51. */
    TEST_ASSERT_EQUAL_UINT32(static_cast<uint32_t>(LAST_X - LAST_ICON_X), countColor(gfx, BAR_COLOR, ICON_AREA_WIDTH, LAST_X, LAST_Y, LAST_Y));
}

/**
 * At 50 % the progress bar covers the first half of its width.
 */
static void testProgressHalf()
{
    YAGfxTest                                            gfx;
    TestView                                             view;
    YAGfxStaticBitmap<ICON_AREA_WIDTH, ICON_AREA_HEIGHT> icon;

    icon.fillScreen(ICON_COLOR);

    view.init(gfx.getWidth(), gfx.getHeight());
    view.setIcon(icon);
    view.setFormatText("Queen");
    view.setProgress(50U);

    updateMany(gfx, view);

    /* x 16..33 have the bar color, x 34..51 not. */
    TEST_ASSERT_EQUAL_UINT32(18U, countColor(gfx, BAR_COLOR, 16, 33, LAST_Y, LAST_Y));
    TEST_ASSERT_EQUAL_UINT32(0U, countLit(gfx, 34, LAST_X, LAST_Y, LAST_Y));
}

/**
 * A two line text uses both halves of the text area.
 */
static void testTwoLineText()
{
    YAGfxTest                                            gfx;
    TestView                                             view;
    YAGfxStaticBitmap<ICON_AREA_WIDTH, ICON_AREA_HEIGHT> icon;
    const uint32_t                                       TIMEOUT_MS       = 5000U;
    const auto                                           start            = std::chrono::steady_clock::now();
    bool                                                 isUpperLineShown = false;
    bool                                                 isLowerLineShown = false;

    icon.fillScreen(ICON_COLOR);

    view.init(gfx.getWidth(), gfx.getHeight());
    view.setIcon(icon);
    view.setFormatText("Queen\nBohemian Rhapsody");

    /* The lines scroll horizontally in real time, therefore poll with a
     * bounded wall clock timeout until both lines were shown.
     */
    while ((false == (isUpperLineShown && isLowerLineShown)) && (TIMEOUT_MS > static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count())))
    {
        view.update(gfx);

        if (0U < countLit(gfx, ICON_AREA_WIDTH, LAST_X, 0, 6))
        {
            isUpperLineShown = true;
        }

        if (0U < countLit(gfx, ICON_AREA_WIDTH, LAST_X, 7, LAST_TEXT_Y))
        {
            isLowerLineShown = true;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    TEST_ASSERT_TRUE(isUpperLineShown);
    TEST_ASSERT_TRUE(isLowerLineShown);
}
