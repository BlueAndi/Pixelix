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
 * @brief  Test the TC002 frame encoder.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <string.h>
#include <FrameEncoder.h>
#include <YAGfxBitmap.h>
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

static void testMapLevel();
static void testPixelOffsets();
static void testRowPaddingIsZero();
static void testBlackStaysBlack();
static void testBrightnessZeroIsBlack();
static void testBrightnessScalesChannels();
static void testSmallerBitmapPadsWithBlack();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Frame buffer used by the tests. */
static uint8_t gFrame[Tc002Frame::FRAME_SIZE];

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

    RUN_TEST(testMapLevel);
    RUN_TEST(testPixelOffsets);
    RUN_TEST(testRowPaddingIsZero);
    RUN_TEST(testBlackStaysBlack);
    RUN_TEST(testBrightnessZeroIsBlack);
    RUN_TEST(testBrightnessScalesChannels);
    RUN_TEST(testSmallerBitmapPadsWithBlack);

    return UNITY_END();
}

/**
 * Setup a test. This function will be called before every test by unity.
 */
extern void setUp(void)
{
    memset(gFrame, 0xAA, sizeof(gFrame));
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
 * The level curve maps 0 to 0 and everything else to [50; 255].
 */
static void testMapLevel()
{
    TEST_ASSERT_EQUAL_UINT8(0U, FrameEncoder::mapLevel(0U));
    TEST_ASSERT_EQUAL_UINT8(50U, FrameEncoder::mapLevel(1U));
    TEST_ASSERT_EQUAL_UINT8(152U, FrameEncoder::mapLevel(128U));
    TEST_ASSERT_EQUAL_UINT8(255U, FrameEncoder::mapLevel(255U));
}

/**
 * Pixels are stored as RGB at row * ROW_SIZE + column * 3.
 */
static void testPixelOffsets()
{
    YAGfxStaticBitmap<Tc002Frame::WIDTH, Tc002Frame::HEIGHT> bitmap;

    bitmap.fillScreen(ColorDef::BLACK);
    bitmap.drawPixel(0, 0, Color(255U, 0U, 0U));
    bitmap.drawPixel(1, 0, Color(0U, 255U, 0U));
    bitmap.drawPixel(51, 15, Color(0U, 0U, 255U));

    FrameEncoder::encode(bitmap, 255U, gFrame);

    TEST_ASSERT_EQUAL_UINT8(255U, gFrame[0U]);
    TEST_ASSERT_EQUAL_UINT8(0U, gFrame[1U]);
    TEST_ASSERT_EQUAL_UINT8(0U, gFrame[2U]);

    TEST_ASSERT_EQUAL_UINT8(0U, gFrame[3U]);
    TEST_ASSERT_EQUAL_UINT8(255U, gFrame[4U]);
    TEST_ASSERT_EQUAL_UINT8(0U, gFrame[5U]);

    TEST_ASSERT_EQUAL_UINT8(0U, gFrame[3033U]);
    TEST_ASSERT_EQUAL_UINT8(0U, gFrame[3034U]);
    TEST_ASSERT_EQUAL_UINT8(255U, gFrame[3035U]);
}

/**
 * Bytes 156..191 of every row are padding and must be 0.
 */
static void testRowPaddingIsZero()
{
    YAGfxStaticBitmap<Tc002Frame::WIDTH, Tc002Frame::HEIGHT> bitmap;

    bitmap.fillScreen(ColorDef::WHITE);

    FrameEncoder::encode(bitmap, 255U, gFrame);

    for (uint16_t row = 0U; row < Tc002Frame::HEIGHT; ++row)
    {
        for (size_t idx = 156U; idx < Tc002Frame::ROW_SIZE; ++idx)
        {
            TEST_ASSERT_EQUAL_UINT8(0U, gFrame[(row * Tc002Frame::ROW_SIZE) + idx]);
        }

        TEST_ASSERT_EQUAL_UINT8(255U, gFrame[(row * Tc002Frame::ROW_SIZE) + 155U]);
    }
}

/**
 * A black pixel stays black, the level curve floor does not apply.
 */
static void testBlackStaysBlack()
{
    YAGfxStaticBitmap<Tc002Frame::WIDTH, Tc002Frame::HEIGHT> bitmap;

    bitmap.fillScreen(ColorDef::BLACK);

    FrameEncoder::encode(bitmap, 255U, gFrame);

    TEST_ASSERT_EQUAL_UINT8(0U, gFrame[0U]);
    TEST_ASSERT_EQUAL_UINT8(0U, gFrame[1U]);
    TEST_ASSERT_EQUAL_UINT8(0U, gFrame[2U]);
}

/**
 * Brightness 0 turns the whole frame black.
 */
static void testBrightnessZeroIsBlack()
{
    YAGfxStaticBitmap<Tc002Frame::WIDTH, Tc002Frame::HEIGHT> bitmap;

    bitmap.fillScreen(ColorDef::WHITE);

    FrameEncoder::encode(bitmap, 0U, gFrame);

    for (size_t idx = 0U; idx < Tc002Frame::FRAME_SIZE; ++idx)
    {
        TEST_ASSERT_EQUAL_UINT8(0U, gFrame[idx]);
    }
}

/**
 * Brightness is applied before the level curve.
 */
static void testBrightnessScalesChannels()
{
    YAGfxStaticBitmap<Tc002Frame::WIDTH, Tc002Frame::HEIGHT> bitmap;

    bitmap.fillScreen(ColorDef::BLACK);
    bitmap.drawPixel(0, 0, Color(255U, 255U, 255U));

    FrameEncoder::encode(bitmap, 128U, gFrame);

    /* 255 * 128 / 255 = 128 -> 152 */
    TEST_ASSERT_EQUAL_UINT8(152U, gFrame[0U]);
    TEST_ASSERT_EQUAL_UINT8(152U, gFrame[1U]);
    TEST_ASSERT_EQUAL_UINT8(152U, gFrame[2U]);
}

/**
 * A bitmap smaller than the display leaves the rest black.
 */
static void testSmallerBitmapPadsWithBlack()
{
    YAGfxStaticBitmap<32U, 8U> bitmap;

    bitmap.fillScreen(ColorDef::WHITE);

    FrameEncoder::encode(bitmap, 255U, gFrame);

    TEST_ASSERT_EQUAL_UINT8(255U, gFrame[(7U * Tc002Frame::ROW_SIZE) + (31U * 3U)]);
    TEST_ASSERT_EQUAL_UINT8(0U, gFrame[(10U * Tc002Frame::ROW_SIZE) + (40U * 3U)]);
    TEST_ASSERT_EQUAL_UINT8(0U, gFrame[(0U * Tc002Frame::ROW_SIZE) + (32U * 3U)]);
}
