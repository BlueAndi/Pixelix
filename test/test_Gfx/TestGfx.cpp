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
 * @file   TestGfx.cpp
 * @brief  Graphics interface for testing purposes.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <Util.h>
#include <chrono>
#include <YAGfxBrush.h>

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

static void testGfx();
static void testGfxSpeed();
static void testLinearGradientBrush();
static void assertColor(const Color& color, uint8_t red, uint8_t green, uint8_t blue);
static void measureGfxSpeed(uint16_t width, uint16_t height, uint32_t count);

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

    RUN_TEST(testGfx);
    RUN_TEST(testGfxSpeed);
    RUN_TEST(testLinearGradientBrush);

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
 * Test the graphic functions.
 */
static void testGfx()
{
    YAGfxTest                                              testGfx;
    const Color                                            COLOR = 0x1234;
    int16_t                                                x     = 0;
    int16_t                                                y     = 0;
    Color                                                  color = 0U;
    YAGfxStaticBitmap<YAGfxTest::WIDTH, YAGfxTest::HEIGHT> bitmap;

    /* Verify screen size */
    TEST_ASSERT_EQUAL_UINT16(YAGfxTest::WIDTH, testGfx.getWidth());
    TEST_ASSERT_EQUAL_UINT16(YAGfxTest::HEIGHT, testGfx.getHeight());

    /* Test drawing a single pixel and read color back. */
    testGfx.drawPixel(0, 0, COLOR);
    TEST_ASSERT_EQUAL_UINT16(COLOR, testGfx.getColor(0, 0));

    /* Clear screen */
    testGfx.fillScreen(0U);
    TEST_ASSERT_TRUE(testGfx.verify(0, 0, YAGfxTest::WIDTH, YAGfxTest::HEIGHT, 0U));

    /* Test drawing a vertical line. */
    testGfx.drawVLine(0, 0, YAGfxTest::HEIGHT, COLOR);
    TEST_ASSERT_TRUE(testGfx.verify(0, 0, 1U, YAGfxTest::HEIGHT, COLOR));
    TEST_ASSERT_TRUE(testGfx.verify(1, 0, YAGfxTest::WIDTH - 1U, YAGfxTest::HEIGHT, 0U));

    /* Clear screen */
    testGfx.fillScreen(0U);
    TEST_ASSERT_TRUE(testGfx.verify(0, 0, YAGfxTest::WIDTH, YAGfxTest::HEIGHT, 0U));

    /* Test drawing a horizontal line. */
    testGfx.drawHLine(0, 0, YAGfxTest::WIDTH, COLOR);
    TEST_ASSERT_TRUE(testGfx.verify(0, 0, YAGfxTest::WIDTH, 1U, COLOR));
    TEST_ASSERT_TRUE(testGfx.verify(0, 1, YAGfxTest::WIDTH, YAGfxTest::HEIGHT - 1U, 0U));

    /* Clear screen */
    testGfx.fillScreen(0U);
    TEST_ASSERT_TRUE(testGfx.verify(0, 0, YAGfxTest::WIDTH, YAGfxTest::HEIGHT, 0U));

    /* Test drawing lines. */
    testGfx.drawLine(0, 0, YAGfxTest::WIDTH - 1, 0, COLOR);
    TEST_ASSERT_TRUE(testGfx.verify(0, 0, YAGfxTest::WIDTH - 1U, 0U, COLOR));

    testGfx.drawLine(0, YAGfxTest::HEIGHT - 1, YAGfxTest::WIDTH - 1, YAGfxTest::HEIGHT - 1, COLOR);
    TEST_ASSERT_TRUE(testGfx.verify(0, YAGfxTest::HEIGHT - 1, YAGfxTest::WIDTH, 1U, COLOR));

    testGfx.drawLine(0, 1, 0, YAGfxTest::HEIGHT - 2, COLOR);
    TEST_ASSERT_TRUE(testGfx.verify(0, 1, 1U, YAGfxTest::HEIGHT - 2U, COLOR));

    testGfx.drawLine(YAGfxTest::WIDTH - 1, 1, YAGfxTest::WIDTH - 1U, YAGfxTest::HEIGHT - 2U, COLOR);
    TEST_ASSERT_TRUE(testGfx.verify(YAGfxTest::WIDTH - 1, 1, 1U, YAGfxTest::HEIGHT - 2U, COLOR));

    TEST_ASSERT_TRUE(testGfx.verify(1, 1, YAGfxTest::WIDTH - 2U, YAGfxTest::HEIGHT - 2U, 0U));

    /* Clear screen */
    testGfx.fillScreen(0U);
    TEST_ASSERT_TRUE(testGfx.verify(0, 0, YAGfxTest::WIDTH, YAGfxTest::HEIGHT, 0U));

    /* Test drawing a rectangle */
    testGfx.drawRectangle(0, 0, YAGfxTest::WIDTH, YAGfxTest::HEIGHT, COLOR);
    TEST_ASSERT_TRUE(testGfx.verify(0, 0, YAGfxTest::WIDTH, 1U, COLOR));
    TEST_ASSERT_TRUE(testGfx.verify(0, YAGfxTest::HEIGHT - 1, YAGfxTest::WIDTH, 1U, COLOR));
    TEST_ASSERT_TRUE(testGfx.verify(0, 1, 1U, YAGfxTest::HEIGHT - 2, COLOR));
    TEST_ASSERT_TRUE(testGfx.verify(YAGfxTest::WIDTH - 1, 1, 1U, YAGfxTest::HEIGHT - 2U, COLOR));
    TEST_ASSERT_TRUE(testGfx.verify(1, 1, YAGfxTest::WIDTH - 2U, YAGfxTest::HEIGHT - 2U, 0U));

    /* Clear screen */
    testGfx.fillScreen(0U);
    TEST_ASSERT_TRUE(testGfx.verify(0, 0, YAGfxTest::WIDTH, YAGfxTest::HEIGHT, 0U));

    /* Test drawing a circle */
    testGfx.drawCircle(YAGfxTest::WIDTH / 2, YAGfxTest::HEIGHT / 2, 0U, COLOR);
    TEST_ASSERT_TRUE(testGfx.getColor(YAGfxTest::WIDTH / 2, YAGfxTest::HEIGHT / 2) == COLOR);

    testGfx.fillScreen(0U);
    testGfx.drawCircle(YAGfxTest::WIDTH / 2, YAGfxTest::HEIGHT / 2, 1U, COLOR);
    TEST_ASSERT_TRUE(testGfx.getColor(YAGfxTest::WIDTH / 2, YAGfxTest::HEIGHT / 2 + 1) == COLOR);
    TEST_ASSERT_TRUE(testGfx.getColor(YAGfxTest::WIDTH / 2, YAGfxTest::HEIGHT / 2 - 1) == COLOR);
    TEST_ASSERT_TRUE(testGfx.getColor(YAGfxTest::WIDTH / 2 + 1, YAGfxTest::HEIGHT / 2) == COLOR);
    TEST_ASSERT_TRUE(testGfx.getColor(YAGfxTest::WIDTH / 2 - 1, YAGfxTest::HEIGHT / 2) == COLOR);

    /* Clear screen */
    testGfx.fillScreen(0U);
    TEST_ASSERT_TRUE(testGfx.verify(0, 0, YAGfxTest::WIDTH, YAGfxTest::HEIGHT, 0U));

    /* Fill rectangle */
    testGfx.fillRect(0, 0, YAGfxTest::WIDTH / 2U, YAGfxTest::HEIGHT / 2U, COLOR);
    TEST_ASSERT_TRUE(testGfx.verify(0, 0, YAGfxTest::WIDTH / 2, YAGfxTest::HEIGHT / 2, COLOR));
    TEST_ASSERT_TRUE(testGfx.verify(YAGfxTest::WIDTH / 2, 0, YAGfxTest::WIDTH / 2, YAGfxTest::HEIGHT / 2, 0U));
    TEST_ASSERT_TRUE(testGfx.verify(0, YAGfxTest::HEIGHT / 2, YAGfxTest::WIDTH / 2, YAGfxTest::HEIGHT / 2, 0U));

    /* Clear screen */
    testGfx.fillScreen(0U);
    TEST_ASSERT_TRUE(testGfx.verify(0, 0, YAGfxTest::WIDTH, YAGfxTest::HEIGHT, 0U));

    /* Test drawing a bitmap. */
    for (y = 0; y < YAGfxTest::HEIGHT; ++y)
    {
        for (x = 0U; x < YAGfxTest::WIDTH; ++x)
        {
            bitmap.drawPixel(x, y, rand() % 0xFFFFU);
        }
    }

    testGfx.drawBitmap(0, 0, bitmap);

    for (y = 0U; y < YAGfxTest::HEIGHT; ++y)
    {
        for (x = 0U; x < YAGfxTest::WIDTH; ++x)
        {
            TEST_ASSERT_EQUAL_UINT16(bitmap.getColor(x, y), testGfx.getColor(x, y));
        }
    }

    /* Clear screen */
    testGfx.fillScreen(0U);
    TEST_ASSERT_TRUE(testGfx.verify(0, 0, YAGfxTest::WIDTH, YAGfxTest::HEIGHT, 0U));
}

/**
 * Measure performance of some graphic functions.
 */
static void testGfxSpeed()
{
    const uint32_t MAX_LOOPS = 20000U;

    printf("--------------------------------------------------------------------------------\n");
    printf("Measurement with 32x8\n");
    printf("--------------------------------------------------------------------------------\n");
    measureGfxSpeed(32U, 8U, MAX_LOOPS);
    printf("--------------------------------------------------------------------------------\n");

    printf("--------------------------------------------------------------------------------\n");
    printf("Measurement with 64x32\n");
    printf("--------------------------------------------------------------------------------\n");
    measureGfxSpeed(64U, 32U, MAX_LOOPS);
    printf("--------------------------------------------------------------------------------\n");

    printf("--------------------------------------------------------------------------------\n");
    printf("Measurement with 64x64\n");
    printf("--------------------------------------------------------------------------------\n");
    measureGfxSpeed(64U, 64U, MAX_LOOPS);
    printf("--------------------------------------------------------------------------------\n");
}

/**
 * Test the linear gradient brush.
 */
static void testLinearGradientBrush()
{
    const Color              RED(255U, 0U, 0U);
    const Color              BLUE(0U, 0U, 255U);
    YAGfxLinearGradientBrush brush(RED, BLUE, 10, 33U, false);

    /* Before and at the offset the start color is used. */
    assertColor(brush.getColor(5, 0), 255U, 0U, 0U);
    assertColor(brush.getColor(10, 0), 255U, 0U, 0U);

    /* The gradient continues without jump after the offset. */
    assertColor(brush.getColor(11, 0), 247U, 0U, 8U);
    assertColor(brush.getColor(26, 0), 127U, 0U, 128U);

    /* The last gradient pixel has exactly the end color, which continues afterwards. */
    assertColor(brush.getColor(42, 0), 0U, 0U, 255U);
    assertColor(brush.getColor(50, 0), 0U, 0U, 255U);

    /* Vertical gradient depends only on the y-coordinate. */
    brush.setDirection(true);
    assertColor(brush.getColor(26, 10), 255U, 0U, 0U);
    assertColor(brush.getColor(0, 26), 127U, 0U, 128U);
    assertColor(brush.getColor(0, 42), 0U, 0U, 255U);

    /* A gradient length of 1 switches hard to the end color after the offset. */
    brush.setDirection(false);
    brush.setLength(1U);
    assertColor(brush.getColor(10, 0), 255U, 0U, 0U);
    assertColor(brush.getColor(11, 0), 0U, 0U, 255U);

    /* Without gradient length only the start color is used. */
    brush.setLength(0U);
    assertColor(brush.getColor(50, 0), 255U, 0U, 0U);

    /* The color channels are rounded while blending. */
    brush.setStartColor(Color(0U, 0U, 0U));
    brush.setEndColor(Color(0U, 0U, 3U));
    brush.setOffset(0);
    brush.setLength(3U);
    assertColor(brush.getColor(1, 0), 0U, 0U, 2U);

    /* The brush intensity dims the gradient color. */
    brush.setStartColor(RED);
    brush.setEndColor(BLUE);
    brush.setIntensity(0U);
    assertColor(brush.getColor(1, 0), 0U, 0U, 0U);
}

/**
 * Assert the color channels of a color.
 *
 * @param[in] color Color to check.
 * @param[in] red   Expected red channel.
 * @param[in] green Expected green channel.
 * @param[in] blue  Expected blue channel.
 */
static void assertColor(const Color& color, uint8_t red, uint8_t green, uint8_t blue)
{
    TEST_ASSERT_EQUAL_UINT8(red, color.getRed());
    TEST_ASSERT_EQUAL_UINT8(green, color.getGreen());
    TEST_ASSERT_EQUAL_UINT8(blue, color.getBlue());
}

static void measureGfxSpeed(uint16_t width, uint16_t height, uint32_t count)
{
    YAGfxDynamicBitmap                    srcBitmap;
    YAGfxDynamicBitmap                    dstBitmap;
    uint32_t                              run;
    std::chrono::steady_clock::time_point timestampBegin;
    std::chrono::steady_clock::time_point timestampEnd;

    TEST_ASSERT_TRUE(srcBitmap.create(width, height));
    TEST_ASSERT_TRUE(dstBitmap.create(width, height));

    timestampBegin = std::chrono::steady_clock::now();

    for (run = 0U; run < count; ++run)
    {
        dstBitmap.copy(srcBitmap);
    }

    timestampEnd = std::chrono::steady_clock::now();

    printf("BaseGfx::copy() -> Runtime: %lu ms (%u loops with %u x %u)\n",
        std::chrono::duration_cast<std::chrono::milliseconds>(timestampEnd - timestampBegin).count(),
        count,
        width,
        height); 

    timestampBegin = std::chrono::steady_clock::now();

    for (run = 0U; run < count; ++run)
    {
        dstBitmap.drawLine(0, 0, 0, height - 1, ColorDef::ROYALBLUE);
    }

    timestampEnd = std::chrono::steady_clock::now();

    printf("BaseGfx::drawLine() -> Runtime: %lu ms (%u loops, height %u)\n",
        std::chrono::duration_cast<std::chrono::milliseconds>(timestampEnd - timestampBegin).count(),
        count,
        height);

    timestampBegin = std::chrono::steady_clock::now();

    for (run = 0U; run < count; ++run)
    {
        dstBitmap.drawVLine(0, 0, height, ColorDef::ROYALBLUE);
    }

    timestampEnd = std::chrono::steady_clock::now();

    printf("BaseGfx::drawVLine() -> Runtime: %lu ms (%u loops, height %u)\n",
        std::chrono::duration_cast<std::chrono::milliseconds>(timestampEnd - timestampBegin).count(),
        count,
        height);

    timestampBegin = std::chrono::steady_clock::now();

    for (run = 0U; run < count; ++run)
    {
        dstBitmap.drawLine(0, 0, width - 1, 0, ColorDef::ROYALBLUE);
    }

    timestampEnd = std::chrono::steady_clock::now();

    printf("BaseGfx::drawLine() -> Runtime: %lu ms (%u loops, width %u)\n",
        std::chrono::duration_cast<std::chrono::milliseconds>(timestampEnd - timestampBegin).count(),
        count,
        height);

    timestampBegin = std::chrono::steady_clock::now();

    for (run = 0U; run < count; ++run)
    {
        dstBitmap.drawHLine(0, 0, width, ColorDef::ROYALBLUE);
    }

    timestampEnd = std::chrono::steady_clock::now();

    printf("BaseGfx::drawHLine() -> Runtime: %lu ms (%u loops, width %u)\n",
        std::chrono::duration_cast<std::chrono::milliseconds>(timestampEnd - timestampBegin).count(),
        count,
        width);

    timestampBegin = std::chrono::steady_clock::now();

    for (run = 0U; run < count; ++run)
    {
        dstBitmap.fillRect(0, 0, width, height, ColorDef::ROYALBLUE);
    }

    timestampEnd = std::chrono::steady_clock::now();

    printf("BaseGfx::fillRect() -> Runtime: %lu ms (%u loops with %u x %u)\n",
        std::chrono::duration_cast<std::chrono::milliseconds>(timestampEnd - timestampBegin).count(),
        count,
        width,
        height);

    timestampBegin = std::chrono::steady_clock::now();

    for (run = 0U; run < count; ++run)
    {
        dstBitmap.drawBitmap(0, 0, srcBitmap);
    }

    timestampEnd = std::chrono::steady_clock::now();

    printf("BaseGfx::drawBitmap() -> Runtime: %lu ms (%u loops with %u x %u)\n",
        std::chrono::duration_cast<std::chrono::milliseconds>(timestampEnd - timestampBegin).count(),
        count,
        width,
        height);

    srcBitmap.release();
    dstBitmap.release();
}
