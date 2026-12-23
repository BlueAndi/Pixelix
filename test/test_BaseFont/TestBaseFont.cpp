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
 * @file   TestBaseFont.cpp
 * @brief  Test the glyph lookup of the Unicode base font.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <YAFont.h>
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

static void testLookupFirstAndLastOfRange();
static void testLookupSingleRange();
static void testMissingCodepointUsesFallback();
static void testNewlineHasNoGlyph();
static void testNoFont();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Bitmap of the test font, one byte per glyph. */
static const uint8_t TEST_BITMAP[] = {
    0x80U, /* U+0020 */
    0x80U, /* U+0021 */
    0x80U, /* U+00B0 */
    0x80U  /* U+FFFD */
};

/** Glyphs of the test font, every glyph has a distinct x-advance. */
static const GFXglyph TEST_GLYPHS[] = {
    { 0U, 1U, 1U, 1U, 0, -1 }, /* U+0020 */
    { 1U, 1U, 1U, 2U, 0, -1 }, /* U+0021 */
    { 2U, 1U, 1U, 3U, 0, -1 }, /* U+00B0 */
    { 3U, 1U, 1U, 4U, 0, -1 }  /* U+FFFD */
};

/** Code point ranges of the test font. */
static const FontRange TEST_RANGES[] = {
    { 0x20U, 2U, 0U },
    { 0xB0U, 1U, 2U },
    { 0xFFFDU, 1U, 3U }
};

/** Hand-made Unicode test font. */
static const UnicodeFont TEST_FONT = {
    TEST_BITMAP,
    TEST_GLYPHS,
    TEST_RANGES,
    UTIL_ARRAY_NUM(TEST_RANGES), /* rangeCount */
    3U,                          /* fallbackGlyphIndex */
    6U                           /* yAdvance */
};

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

    RUN_TEST(testLookupFirstAndLastOfRange);
    RUN_TEST(testLookupSingleRange);
    RUN_TEST(testMissingCodepointUsesFallback);
    RUN_TEST(testNewlineHasNoGlyph);
    RUN_TEST(testNoFont);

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
 * The first and the last code point of a range resolve to their glyphs.
 */
static void testLookupFirstAndLastOfRange()
{
    YAFont font(&TEST_FONT);

    TEST_ASSERT_EQUAL_PTR(&TEST_GLYPHS[0], font.getGlyph(0x20U));
    TEST_ASSERT_EQUAL_PTR(&TEST_GLYPHS[1], font.getGlyph(0x21U));
}

/**
 * A range with a single code point resolves to its glyph.
 */
static void testLookupSingleRange()
{
    YAFont font(&TEST_FONT);

    TEST_ASSERT_EQUAL_PTR(&TEST_GLYPHS[2], font.getGlyph(0xB0U));
}

/**
 * A code point in a gap, below the first or above the last range
 * resolves to the fallback glyph.
 */
static void testMissingCodepointUsesFallback()
{
    YAFont font(&TEST_FONT);

    TEST_ASSERT_EQUAL_PTR(&TEST_GLYPHS[3], font.getGlyph(0x22U));
    TEST_ASSERT_EQUAL_PTR(&TEST_GLYPHS[3], font.getGlyph(0x1FU));
    TEST_ASSERT_EQUAL_PTR(&TEST_GLYPHS[3], font.getGlyph(0x10FFFFU));
    TEST_ASSERT_EQUAL_PTR(&TEST_GLYPHS[3], font.getGlyph(0x4F60U));
}

/**
 * Line feed and carriage return have no glyph.
 */
static void testNewlineHasNoGlyph()
{
    YAFont font(&TEST_FONT);

    TEST_ASSERT_NULL(font.getGlyph('\n'));
    TEST_ASSERT_NULL(font.getGlyph('\r'));
}

/**
 * Without font, there is no glyph.
 */
static void testNoFont()
{
    YAFont font(nullptr);

    TEST_ASSERT_NULL(font.getGlyph(0x20U));
}
