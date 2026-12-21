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
 * @file   TestIconTextLampView52x16.cpp
 * @brief  Test the icon, text and lamp view for the 52x16 layout.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <chrono>
#include <thread>
#include <IconTextLampViewBase.hpp>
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
class TestView : public IconTextLampView<LAYOUT_52X16>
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

    /**
     * Set the off color of all lamps, to make it distinguishable from the
     * background.
     *
     * @param[in] color     The off color.
     */
    void setLampsOffColor(const Color& color)
    {
        for (uint8_t idx = 0U; idx < MAX_LAMPS; ++idx)
        {
            m_lampWidgets[idx].setColorOff(color);
        }
    }
};

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void testLampGeometry();
static void testIconAndTextAboveLamps();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Width of the icon area in pixel. */
static const uint16_t ICON_AREA_WIDTH  = 16U;

/** Height of the icon area in pixel. */
static const uint16_t ICON_AREA_HEIGHT = 16U;

/** Color of the icon used by the tests. */
static const Color ICON_COLOR          = ColorDef::RED;

/** Lamp off color used by the tests. */
static const Color LAMP_OFF_COLOR      = ColorDef::BLUE;

/** Lamp on color used by the tests. */
static const Color LAMP_ON_COLOR       = ColorDef::RED;

/** Lamp width in pixel. */
static const int16_t LAMP_WIDTH        = 7;

/** Last display column. */
static const int16_t LAST_X            = static_cast<int16_t>(CONFIG_LED_MATRIX_WIDTH) - 1;

/** Last display row. */
static const int16_t LAST_Y            = static_cast<int16_t>(CONFIG_LED_MATRIX_HEIGHT) - 1;

/** Lamp row. */
static const int16_t LAMP_ROW          = 15;

/** Timeout in ms to wait for a fading text. */
static const uint32_t TIMEOUT_MS       = 5000U;

/** Start x-coordinate of the lamps. */
static const int16_t LAMP_X[4]         = { 18, 26, 34, 42 };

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

    RUN_TEST(testLampGeometry);
    RUN_TEST(testIconAndTextAboveLamps);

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
 * @param[in] xStart    First column of the area.
 * @param[in] xEnd      Last column of the area.
 * @param[in] yStart    First row of the area.
 * @param[in] yEnd      Last row of the area.
 *
 * @return Number of lit pixels.
 */
static uint32_t countLit(YAGfxTest& gfx, int16_t xStart, int16_t xEnd, int16_t yStart, int16_t yEnd)
{
    uint32_t count = 0U;

    for (int16_t y = yStart; y <= yEnd; ++y)
    {
        for (int16_t x = xStart; x <= xEnd; ++x)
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
 * The lamps are 7 px wide, in the last row, at x 18, 26, 34 and 42.
 */
static void testLampGeometry()
{
    YAGfxTest gfx;
    TestView  view;

    view.init(gfx.getWidth(), gfx.getHeight());
    view.setLampsOffColor(LAMP_OFF_COLOR);
    view.setLamp(1U, true);
    view.update(gfx);

    for (uint8_t lampId = 0U; lampId < 4U; ++lampId)
    {
        const Color& expected = (1U == lampId) ? LAMP_ON_COLOR : LAMP_OFF_COLOR;

        for (int16_t x = LAMP_X[lampId]; x < (LAMP_X[lampId] + LAMP_WIDTH); ++x)
        {
            TEST_ASSERT_TRUE(expected == gfx.getColor(x, LAMP_ROW));
        }
    }

    /* Gaps and borders are black. */
    TEST_ASSERT_TRUE(ColorDef::BLACK == gfx.getColor(25, LAMP_ROW));
    TEST_ASSERT_TRUE(ColorDef::BLACK == gfx.getColor(33, LAMP_ROW));
    TEST_ASSERT_TRUE(ColorDef::BLACK == gfx.getColor(17, LAMP_ROW));
    TEST_ASSERT_TRUE(ColorDef::BLACK == gfx.getColor(49, LAMP_ROW));

    TEST_ASSERT_TRUE(view.getLamp(1U));
    TEST_ASSERT_FALSE(view.getLamp(0U));
}

/**
 * The 16x16 icon is at the left, the text is right of it and never reaches
 * the lamp row.
 */
static void testIconAndTextAboveLamps()
{
    YAGfxTest                                            gfx;
    TestView                                             view;
    YAGfxStaticBitmap<ICON_AREA_WIDTH, ICON_AREA_HEIGHT> icon;
    const auto                                           start     = std::chrono::steady_clock::now();
    bool                                                 isTextLit = false;

    icon.fillScreen(ICON_COLOR);

    view.init(gfx.getWidth(), gfx.getHeight());
    view.setIcon(icon);
    view.setFormatText("Tg\nTg");

    /* The text fades in with real time, therefore poll in wall clock time. */
    while ((false == isTextLit) && (TIMEOUT_MS > static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count())))
    {
        view.update(gfx);

        isTextLit = (0U < countLit(gfx, ICON_AREA_WIDTH, LAST_X, 0, LAMP_ROW - 1));

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    TEST_ASSERT_TRUE(isTextLit);

    /* The icon fills the whole icon area. */
    for (int16_t y = 0; y <= LAST_Y; ++y)
    {
        for (int16_t x = 0; x < static_cast<int16_t>(ICON_AREA_WIDTH); ++x)
        {
            TEST_ASSERT_TRUE(ICON_COLOR == gfx.getColor(x, y));
        }
    }

    /* The lamp row right of the icon stays black: all lamps are off (black) and the text does not reach it. */
    TEST_ASSERT_EQUAL_UINT32(0U, countLit(gfx, ICON_AREA_WIDTH, LAST_X, LAMP_ROW, LAMP_ROW));
}
