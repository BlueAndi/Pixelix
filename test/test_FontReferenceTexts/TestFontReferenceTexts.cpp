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
 * @file   TestFontReferenceTexts.cpp
 * @brief  Verify that the reference texts of the views fit into their text area.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <stdio.h>
#include <stdint.h>
#include <YAGfxText.h>
#include <Fonts.h>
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

/**
 * A text which shall fit into the text area of a view.
 */
struct ReferenceText
{
    const char*     layout;   /**< Display layout. */
    const char*     view;     /**< View which shows the text. */
    Fonts::FontType fontType; /**< Font type which the view uses in this layout. */
    const char*     text;     /**< Text in UTF-8. */
    uint16_t        maxWidth; /**< Width of the text area in pixel. */
};

/**
 * A text which does not fit into the text area and therefore scrolls. It shall
 * not become wider than it was with the previous font.
 */
struct ScrollingReferenceText
{
    const char*     layout;        /**< Display layout. */
    const char*     view;          /**< View which shows the text. */
    Fonts::FontType fontType;      /**< Font type which the view uses in this layout. */
    const char*     text;          /**< Text in UTF-8. */
    uint16_t        previousWidth; /**< Width in pixel with the previous font (TomThumb). */
};

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void testReferenceTexts();
static void testScrollingReferenceTexts();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/*
 * Text area widths are taken from lib/Views/src/layout/<WxH>/:
 *
 * Layout | DateTimeView | OpenWeatherView (text next to icon) | IconTextView (text next to icon)
 * -------+--------------+-------------------------------------+---------------------------------
 * 32x8   | 32           | 32 - 8  = 24                        | 32 - 8  = 24
 * 32x16  | 32           | 32 - 8  = 24                        | 32 - 8  = 24
 * 52x16  | 52           | 52 - 16 = 36                        | 52 - 16 = 36
 * 64x64  | analog clock | 64 (large font)                     | 64 (icon above the text)
 *
 * The 64x64 DateTimeView shows an analog clock, which has no text.
 * The DateTimeViews show the day of the week with lamps, not with text.
 */
/* clang-format off */
static const ReferenceText REFERENCE_TEXTS[] = {
    /* 32x8 */
    { "32x8", "DateTimeView",    Fonts::FONT_TYPE_DEFAULT, "23:59",                32U },
    { "32x8", "DateTimeView",    Fonts::FONT_TYPE_DEFAULT, "23:59:59",             32U },
    { "32x8", "DateTimeView",    Fonts::FONT_TYPE_DEFAULT, "28.12.26",             32U },
    { "32x8", "OpenWeatherView", Fonts::FONT_TYPE_DEFAULT, "-12\xC2\xB0" "F",      24U },
    { "32x8", "OpenWeatherView", Fonts::FONT_TYPE_DEFAULT, "100%",                 24U },
    { "32x8", "IconTextView",    Fonts::FONT_TYPE_DEFAULT, "-12\xC2\xB0" "F",      24U },
    { "32x8", "IconTextView",    Fonts::FONT_TYPE_DEFAULT, "100%",                 24U },

    /* 32x16 */
    { "32x16", "DateTimeView",    Fonts::FONT_TYPE_DEFAULT, "23:59",               32U },
    { "32x16", "DateTimeView",    Fonts::FONT_TYPE_DEFAULT, "23:59:59",            32U },
    { "32x16", "DateTimeView",    Fonts::FONT_TYPE_DEFAULT, "28.12.26",            32U },
    { "32x16", "OpenWeatherView", Fonts::FONT_TYPE_DEFAULT, "-12\xC2\xB0" "F",     24U },
    { "32x16", "OpenWeatherView", Fonts::FONT_TYPE_DEFAULT, "100%",                24U },
    { "32x16", "IconTextView",    Fonts::FONT_TYPE_DEFAULT, "-12\xC2\xB0" "F",     24U },
    { "32x16", "IconTextView",    Fonts::FONT_TYPE_DEFAULT, "100%",                24U },

    /* 52x16 */
    { "52x16", "DateTimeView",    Fonts::FONT_TYPE_DEFAULT, "23:59",               52U },
    { "52x16", "DateTimeView",    Fonts::FONT_TYPE_DEFAULT, "23:59:59",            52U },
    { "52x16", "DateTimeView",    Fonts::FONT_TYPE_DEFAULT, "28.12.26",            52U },
    { "52x16", "DateTimeView",    Fonts::FONT_TYPE_DEFAULT, "28.12.2026",          52U },
    { "52x16", "OpenWeatherView", Fonts::FONT_TYPE_DEFAULT, "-12.5\xC2\xB0" "C",   36U },
    { "52x16", "OpenWeatherView", Fonts::FONT_TYPE_DEFAULT, "-12\xC2\xB0" "F",     36U },
    { "52x16", "OpenWeatherView", Fonts::FONT_TYPE_DEFAULT, "100%",                36U },
    { "52x16", "OpenWeatherView", Fonts::FONT_TYPE_DEFAULT, "12.3km/h",            36U },
    { "52x16", "IconTextView",    Fonts::FONT_TYPE_DEFAULT, "-12.5\xC2\xB0" "C",   36U },
    { "52x16", "IconTextView",    Fonts::FONT_TYPE_DEFAULT, "-12\xC2\xB0" "F",     36U },
    { "52x16", "IconTextView",    Fonts::FONT_TYPE_DEFAULT, "100%",                36U },
    { "52x16", "IconTextView",    Fonts::FONT_TYPE_DEFAULT, "12.3km/h",            36U },

    /* 64x64 */
    { "64x64", "OpenWeatherView", Fonts::FONT_TYPE_LARGE,   "-12.5\xC2\xB0" "C",   64U },
    { "64x64", "OpenWeatherView", Fonts::FONT_TYPE_LARGE,   "-12\xC2\xB0" "F",     64U },
    { "64x64", "OpenWeatherView", Fonts::FONT_TYPE_LARGE,   "100%",                64U },
    { "64x64", "OpenWeatherView", Fonts::FONT_TYPE_LARGE,   "12.3km/h",            64U },
    { "64x64", "IconTextView",    Fonts::FONT_TYPE_DEFAULT, "-12.5\xC2\xB0" "C",   64U },
    { "64x64", "IconTextView",    Fonts::FONT_TYPE_DEFAULT, "-12\xC2\xB0" "F",     64U },
    { "64x64", "IconTextView",    Fonts::FONT_TYPE_DEFAULT, "100%",                64U },
    { "64x64", "IconTextView",    Fonts::FONT_TYPE_DEFAULT, "12.3km/h",            64U },
};
/* clang-format on */

/*
 * These texts did not fit into the text area with the previous font either, the
 * views scroll them by design. The table guards against them becoming wider.
 * The previous width of "-12.5°C" was measured without a degree glyph, because
 * the previous font addressed it differently.
 */
/* clang-format off */
static const ScrollingReferenceText SCROLLING_REFERENCE_TEXTS[] = {
    { "32x8",  "DateTimeView",    Fonts::FONT_TYPE_DEFAULT, "28.12.2026",         36U },
    { "32x8",  "OpenWeatherView", Fonts::FONT_TYPE_DEFAULT, "-12.5\xC2\xB0" "C", 30U },
    { "32x8",  "OpenWeatherView", Fonts::FONT_TYPE_DEFAULT, "12.3km/h",           30U },
    { "32x8",  "IconTextView",    Fonts::FONT_TYPE_DEFAULT, "-12.5\xC2\xB0" "C", 30U },
    { "32x8",  "IconTextView",    Fonts::FONT_TYPE_DEFAULT, "12.3km/h",           30U },
    { "32x16", "DateTimeView",    Fonts::FONT_TYPE_DEFAULT, "28.12.2026",         36U },
    { "32x16", "OpenWeatherView", Fonts::FONT_TYPE_DEFAULT, "-12.5\xC2\xB0" "C", 30U },
    { "32x16", "OpenWeatherView", Fonts::FONT_TYPE_DEFAULT, "12.3km/h",           30U },
    { "32x16", "IconTextView",    Fonts::FONT_TYPE_DEFAULT, "-12.5\xC2\xB0" "C", 30U },
    { "32x16", "IconTextView",    Fonts::FONT_TYPE_DEFAULT, "12.3km/h",           30U },
};
/* clang-format on */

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

    RUN_TEST(testReferenceTexts);
    RUN_TEST(testScrollingReferenceTexts);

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
 * Every reference text shall fit into the text area of its view.
 */
static void testReferenceTexts()
{
    for (const ReferenceText& ref : REFERENCE_TEXTS)
    {
        YAGfxText gfxText;
        uint16_t  width  = 0U;
        uint16_t  height = 0U;
        char      message[96];

        gfxText.setFont(Fonts::getFontByType(ref.fontType));
        gfxText.setTextWrap(false);

        TEST_ASSERT_TRUE(gfxText.getTextBoundingBox(UINT16_MAX, ref.text, width, height));

        (void)snprintf(message, sizeof(message), "%s %s \"%s\" width %u > area %u", ref.layout, ref.view, ref.text, static_cast<unsigned int>(width), static_cast<unsigned int>(ref.maxWidth));
        TEST_ASSERT_LESS_OR_EQUAL_UINT16_MESSAGE(ref.maxWidth, width, message);
    }
}

/**
 * Texts which scroll shall not become wider than with the previous font.
 */
static void testScrollingReferenceTexts()
{
    for (const ScrollingReferenceText& ref : SCROLLING_REFERENCE_TEXTS)
    {
        YAGfxText gfxText;
        uint16_t  width  = 0U;
        uint16_t  height = 0U;
        char      message[96];

        gfxText.setFont(Fonts::getFontByType(ref.fontType));
        gfxText.setTextWrap(false);

        TEST_ASSERT_TRUE(gfxText.getTextBoundingBox(UINT16_MAX, ref.text, width, height));

        (void)snprintf(message, sizeof(message), "%s %s \"%s\" width %u > previous %u + 1", ref.layout, ref.view, ref.text, static_cast<unsigned int>(width), static_cast<unsigned int>(ref.previousWidth));
        TEST_ASSERT_LESS_OR_EQUAL_UINT16_MESSAGE(static_cast<uint16_t>(ref.previousWidth + 1U), width, message);
    }
}
