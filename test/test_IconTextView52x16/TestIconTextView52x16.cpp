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
 * @file   TestIconTextView52x16.cpp
 * @brief  Test the icon and text view for the 52x16 layout.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <chrono>
#include <thread>
#include <vector>
#include <IconTextViewBase.hpp>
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
class TestView : public IconTextView<LAYOUT_52X16>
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

        if (false == m_isIconVisible)
        {
            m_isIconVisible = true;

            applyScrollLayout();
        }
    }
};

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void testIconAndText();
static void testSmallIconIsCentered();
static void testTextOnly();
static void testIconOnlyFullSize();
static void testTwoLineText();
static void testOversizedIconIsClipped();
static void testScrollingTextStaysRightOfIcon();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Width of the icon area in pixel. */
static const uint16_t ICON_AREA_WIDTH  = 16U;

/** Height of the icon area in pixel. */
static const uint16_t ICON_AREA_HEIGHT = 16U;

/** Color of the icon used by the tests. */
static const Color ICON_COLOR          = ColorDef::RED;

/** Maximum number of updates to wait for a fading text. */
static const uint32_t MAX_UPDATES      = 100U;

/** Last display column. */
static const int16_t LAST_X            = static_cast<int16_t>(CONFIG_LED_MATRIX_WIDTH) - 1;

/** Last display row. */
static const int16_t LAST_Y            = static_cast<int16_t>(CONFIG_LED_MATRIX_HEIGHT) - 1;

/** Last column of the icon area. */
static const int16_t LAST_ICON_X       = static_cast<int16_t>(ICON_AREA_WIDTH) - 1;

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

    RUN_TEST(testIconAndText);
    RUN_TEST(testSmallIconIsCentered);
    RUN_TEST(testTextOnly);
    RUN_TEST(testIconOnlyFullSize);
    RUN_TEST(testTwoLineText);
    RUN_TEST(testOversizedIconIsClipped);
    RUN_TEST(testScrollingTextStaysRightOfIcon);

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
 * Update the view until something is lit in the given area, because texts
 * fade in.
 *
 * @param[in] gfx       The graphics to draw on.
 * @param[in] view      The view to update.
 * @param[in] xStart    First column of the area.
 * @param[in] xEnd      Last column of the area.
 * @param[in] yStart    First row of the area.
 * @param[in] yEnd      Last row of the area.
 *
 * @return If something is lit in the area, it will return true otherwise false.
 */
static bool updateUntilLit(YAGfxTest& gfx, TestView& view, int16_t xStart, int16_t xEnd, int16_t yStart, int16_t yEnd)
{
    bool     isLit     = false;
    uint32_t updateCnt = 0U;

    while ((MAX_UPDATES > updateCnt) && (false == isLit))
    {
        view.update(gfx);

        isLit = (0U < countLit(gfx, xStart, xEnd, yStart, yEnd));

        ++updateCnt;
    }

    return isLit;
}

/**
 * A 16x16 icon fills the icon area, the text is right of it.
 */
static void testIconAndText()
{
    YAGfxTest                                            gfx;
    TestView                                             view;
    YAGfxStaticBitmap<ICON_AREA_WIDTH, ICON_AREA_HEIGHT> icon;

    icon.fillScreen(ICON_COLOR);

    view.init(gfx.getWidth(), gfx.getHeight());
    view.setIcon(icon);
    view.setFormatText("21.5\xC2\xB0"
                       "C");

    TEST_ASSERT_TRUE(updateUntilLit(gfx, view, ICON_AREA_WIDTH, LAST_X, 0, LAST_Y));

    /* The whole icon area has the icon color. */
    TEST_ASSERT_EQUAL_UINT32(static_cast<uint32_t>(ICON_AREA_WIDTH) * ICON_AREA_HEIGHT, countColor(gfx, ICON_COLOR, 0, LAST_ICON_X, 0, LAST_Y));

    /* Text pixels exist right of the icon. */
    TEST_ASSERT_GREATER_THAN_UINT32(0U, countLit(gfx, ICON_AREA_WIDTH, LAST_X, 0, LAST_Y));
}

/**
 * An icon smaller than the icon area is centered in it.
 */
static void testSmallIconIsCentered()
{
    YAGfxTest                 gfx;
    TestView                  view;
    YAGfxStaticBitmap<8U, 8U> icon;

    icon.fillScreen(ICON_COLOR);

    view.init(gfx.getWidth(), gfx.getHeight());
    view.setIcon(icon);
    view.setFormatText("T");
    view.update(gfx);

    TEST_ASSERT_TRUE(ICON_COLOR == gfx.getColor(4, 4));
    TEST_ASSERT_TRUE(ICON_COLOR == gfx.getColor(11, 11));
    TEST_ASSERT_TRUE(ColorDef::BLACK == gfx.getColor(3, 3));
    TEST_ASSERT_TRUE(ColorDef::BLACK == gfx.getColor(12, 12));
}

/**
 * A text without an icon uses the full display width.
 */
static void testTextOnly()
{
    YAGfxTest gfx;
    TestView  view;

    view.init(gfx.getWidth(), gfx.getHeight());
    view.setFormatText("Pixelix v9.0");

    TEST_ASSERT_TRUE(updateUntilLit(gfx, view, 0, LAST_ICON_X, 0, LAST_Y));
}

/**
 * A display filling icon without a text is shown completely and not cropped.
 */
static void testIconOnlyFullSize()
{
    YAGfxTest                                                            gfx;
    TestView                                                             view;
    YAGfxStaticBitmap<CONFIG_LED_MATRIX_WIDTH, CONFIG_LED_MATRIX_HEIGHT> logo;

    logo.fillScreen(ICON_COLOR);

    view.init(gfx.getWidth(), gfx.getHeight());
    view.setIcon(logo);
    view.setFormatText("");
    view.update(gfx);

    TEST_ASSERT_EQUAL_UINT32(static_cast<uint32_t>(CONFIG_LED_MATRIX_WIDTH) * CONFIG_LED_MATRIX_HEIGHT, countColor(gfx, ICON_COLOR, 0, LAST_X, 0, LAST_Y));
}

/**
 * A two line text next to the icon uses both halves of the display height.
 */
static void testTwoLineText()
{
    YAGfxTest                                            gfx;
    TestView                                             view;
    YAGfxStaticBitmap<ICON_AREA_WIDTH, ICON_AREA_HEIGHT> icon;
    uint32_t                                             updateCnt = 0U;

    icon.fillScreen(ICON_COLOR);

    view.init(gfx.getWidth(), gfx.getHeight());
    view.setIcon(icon);
    view.setFormatText("Waschm.\nfertig!");

    for (updateCnt = 0U; updateCnt < MAX_UPDATES; ++updateCnt)
    {
        view.update(gfx);
    }

    TEST_ASSERT_GREATER_THAN_UINT32(0U, countLit(gfx, ICON_AREA_WIDTH, LAST_X, 0, 7));
    TEST_ASSERT_GREATER_THAN_UINT32(0U, countLit(gfx, ICON_AREA_WIDTH, LAST_X, 8, 15));
}

/**
 * An icon wider than the icon area is clipped, it does not reach the text.
 */
static void testOversizedIconIsClipped()
{
    YAGfxTest                   gfx;
    TestView                    view;
    YAGfxStaticBitmap<20U, 16U> icon;

    icon.fillScreen(ICON_COLOR);

    view.init(gfx.getWidth(), gfx.getHeight());
    view.setIcon(icon);
    view.setFormatText("T");
    view.update(gfx);

    TEST_ASSERT_EQUAL_UINT32(static_cast<uint32_t>(ICON_AREA_WIDTH) * ICON_AREA_HEIGHT, countColor(gfx, ICON_COLOR, 0, LAST_ICON_X, 0, LAST_Y));
    TEST_ASSERT_EQUAL_UINT32(0U, countColor(gfx, ICON_COLOR, 16, 19, 0, LAST_Y));
}

/**
 * A scrolling text never scrolls over the icon.
 */
static void testScrollingTextStaysRightOfIcon()
{
    const uint32_t                                       ICON_PIXELS = static_cast<uint32_t>(ICON_AREA_WIDTH) * ICON_AREA_HEIGHT;
    const uint32_t                                       TIMEOUT_MS  = 5000U;
    YAGfxTest                                            gfx;
    TestView                                             view;
    YAGfxStaticBitmap<ICON_AREA_WIDTH, ICON_AREA_HEIGHT> icon;
    const auto                                           start = std::chrono::steady_clock::now();
    std::vector<Color>                                   reference;
    bool                                                 isScrollingActive = false;
    bool                                                 hasScrolled       = false;
    bool                                                 isTextShown       = false;

    icon.fillScreen(ICON_COLOR);

    view.init(gfx.getWidth(), gfx.getHeight());
    view.setIcon(icon);
    view.setFormatText("Queen - Bohemian Rhapsody");

    /* The text fades in first and scrolls after a pause. Real time must pass,
     * therefore update in steps of wall clock time until the text area changed
     * after scrolling became active.
     */
    while ((false == hasScrolled) && (TIMEOUT_MS > static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count())))
    {
        bool     isScrollingEnabled = false;
        uint32_t scrollingCnt       = 0U;

        view.update(gfx);

        /* The icon is never touched by the scrolling text. */
        TEST_ASSERT_EQUAL_UINT32(ICON_PIXELS, countColor(gfx, ICON_COLOR, 0, LAST_ICON_X, 0, LAST_Y));

        if (false == isScrollingActive)
        {
            if ((true == view.getScrollInfo(isScrollingEnabled, scrollingCnt)) && (true == isScrollingEnabled))
            {
                isScrollingActive = true;

                reference.clear();

                for (int16_t y = 0; y <= LAST_Y; ++y)
                {
                    for (int16_t x = ICON_AREA_WIDTH; x <= LAST_X; ++x)
                    {
                        reference.push_back(gfx.getColor(x, y));
                    }
                }
            }
        }
        else
        {
            size_t idx = 0U;

            for (int16_t y = 0; y <= LAST_Y; ++y)
            {
                for (int16_t x = ICON_AREA_WIDTH; x <= LAST_X; ++x)
                {
                    if (reference[idx] != gfx.getColor(x, y))
                    {
                        hasScrolled = true;
                    }

                    ++idx;
                }
            }
        }

        if (0U < countLit(gfx, ICON_AREA_WIDTH, LAST_X, 0, LAST_Y))
        {
            isTextShown = true;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    TEST_ASSERT_TRUE(isTextShown);
    TEST_ASSERT_TRUE(isScrollingActive);
    TEST_ASSERT_TRUE(hasScrolled);
}
