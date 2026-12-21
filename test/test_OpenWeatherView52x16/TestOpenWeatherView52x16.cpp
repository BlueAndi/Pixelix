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
 * @file   TestOpenWeatherView52x16.cpp
 * @brief  Test the OpenWeather view for the 52x16 layout.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <OpenWeatherViewBase.hpp>
#include <FileSystem.h>
#include <ColorDef.hpp>
#include <Util.h>

#include <chrono>
#include <thread>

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
static void showWeather(OpenWeatherView<LAYOUT_52X16>& view, YAGfx& gfx, const char* iconId, float temperature);
static void testIconAndTemperature();
static void testUnknownIconIdFallsBackToStdIcon();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Path to the weather icons. */
static const char* IMAGE_PATH = "/lib/OpenWeatherPlugin/web/icon16x16/";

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

    RUN_TEST(testIconAndTemperature);
    RUN_TEST(testUnknownIconIdFallsBackToStdIcon);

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
 * Configure the view with the temperature weather info only, set the weather
 * and draw it. Updates the view until its icon and text are drawn or a timeout occurs.
 *
 * @param[in] view          The view.
 * @param[in] gfx           The display.
 * @param[in] iconId        The weather icon id.
 * @param[in] temperature   The temperature in degree.
 */
static void showWeather(OpenWeatherView<LAYOUT_52X16>& view, YAGfx& gfx, const char* iconId, float temperature)
{
    OpenWeatherView<LAYOUT_52X16>::WeatherInfoCurrent info;
    const auto                                        start = std::chrono::steady_clock::now();

    info.iconId                                             = iconId;
    info.temperature                                        = temperature;

    view.init(CONFIG_LED_MATRIX_WIDTH, CONFIG_LED_MATRIX_HEIGHT);
    view.setImagePath(IMAGE_PATH);
    view.setTemperatureUnit("\xB0"
                            "C");
    view.setWeatherInfo(OpenWeatherView<LAYOUT_52X16>::WEATHER_INFO_TEMPERATURE);
    view.setWeatherInfoCurrent(info);

    /* Poll with a bounded wall-clock timeout, the icon and text are real-time driven. */
    do
    {
        view.update(gfx);

        if ((false == isAreaBlack(gfx, 0, 0, 16, 16)) && (false == isAreaBlack(gfx, 16, 0, 36, 16)))
        {
            break;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    while (std::chrono::seconds(5) > (std::chrono::steady_clock::now() - start));

    view.update(gfx);
}

/**
 * The 16x16 icon is shown at the left, the temperature beside it.
 */
static void testIconAndTemperature()
{
    YAGfxTest                     gfx;
    OpenWeatherView<LAYOUT_52X16> view;

    showWeather(view, gfx, "01d", 21.5F);

    /* The icon uses the full height, which proves a 16 px icon. */
    TEST_ASSERT_FALSE(isAreaBlack(gfx, 0, 0, 16, 16));
    TEST_ASSERT_FALSE(isAreaBlack(gfx, 0, 8, 16, 8));

    /* The text is shown beside the icon. */
    TEST_ASSERT_FALSE(isAreaBlack(gfx, 16, 0, 36, 16));
}

/**
 * An unknown icon id falls back to the standard icon, the text is still shown.
 */
static void testUnknownIconIdFallsBackToStdIcon()
{
    YAGfxTest                     gfx;
    OpenWeatherView<LAYOUT_52X16> view;

    showWeather(view, gfx, "99d", 21.5F);

    TEST_ASSERT_FALSE(isAreaBlack(gfx, 0, 0, 16, 16));
    TEST_ASSERT_FALSE(isAreaBlack(gfx, 16, 0, 36, 16));
}
