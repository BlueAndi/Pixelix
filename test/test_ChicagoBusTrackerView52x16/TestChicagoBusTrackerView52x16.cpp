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
 * @file   TestChicagoBusTrackerView52x16.cpp
 * @brief  Test the Chicago bus tracker view for the 52x16 layout.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <chrono>
#include <thread>
#include <ChicagoBusTrackerViewBase.hpp>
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

static void testLayout();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Last display column. */
static const int16_t LAST_X = static_cast<int16_t>(CONFIG_LED_MATRIX_WIDTH) - 1;

/** Last display row. */
static const int16_t LAST_Y = static_cast<int16_t>(CONFIG_LED_MATRIX_HEIGHT) - 1;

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
    int16_t  x     = 0;
    int16_t  y     = 0;

    for (y = yStart; y <= yEnd; ++y)
    {
        for (x = xStart; x <= xEnd; ++x)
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
 * Get the rightmost lit column in an area.
 *
 * @param[in] gfx       The graphics to inspect.
 * @param[in] yStart    First row of the area.
 * @param[in] yEnd      Last row of the area.
 *
 * @return Rightmost lit column or -1 if nothing is lit.
 */
static int16_t getRightmostLit(YAGfxTest& gfx, int16_t yStart, int16_t yEnd)
{
    int16_t x = LAST_X;

    while (0 <= x)
    {
        if (0U < countLit(gfx, x, x, yStart, yEnd))
        {
            break;
        }

        --x;
    }

    return x;
}

/**
 * The route number is left top (12x8), the route info right of it (39x8),
 * the arrivals fill the bottom half and are right aligned.
 */
static void testLayout()
{
    YAGfxTest                           gfx;
    ChicagoBusTrackerView<LAYOUT_52X16> view;
    const uint32_t                      TIMEOUT_MS       = 5000U;
    const auto                          start            = std::chrono::steady_clock::now();
    bool                                isRouteNumShown  = false;
    bool                                isRouteInfoShown = false;
    bool                                isArrivalsShown  = false;

    view.init(gfx.getWidth(), gfx.getHeight());
    view.setRouteNumberText("22");
    view.setRouteInfoText("Clark/Lake");
    view.setFirstArrivalText("5");
    view.setSecondArrivalText("12");
    view.setThirdArrivalText("19");
    view.updateWidgets();

    /* The texts may scroll in real time, therefore poll with a bounded wall
     * clock timeout until all areas were shown.
     */
    while ((false == (isRouteNumShown && isRouteInfoShown && isArrivalsShown)) &&
           (TIMEOUT_MS > static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count())))
    {
        view.update(gfx);

        isRouteNumShown  = (0U < countLit(gfx, 0, 11, 0, 7));
        isRouteInfoShown = (0U < countLit(gfx, 13, LAST_X, 0, 7));
        isArrivalsShown  = (0U < countLit(gfx, 0, LAST_X, 8, LAST_Y));

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    TEST_ASSERT_TRUE(isRouteNumShown);
    TEST_ASSERT_TRUE(isRouteInfoShown);
    TEST_ASSERT_TRUE(isArrivalsShown);

    /* The gap between route number and route info stays dark. */
    TEST_ASSERT_EQUAL_UINT32(0U, countLit(gfx, 12, 12, 0, 7));

    /* The arrivals are right aligned. */
    TEST_ASSERT_GREATER_OR_EQUAL_INT16(48, getRightmostLit(gfx, 8, LAST_Y));
}
