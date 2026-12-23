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
 * @file   TestGfxText.cpp
 * @brief  Test the text graphic functions.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <YAGfxText.h>
#include <YAGfxBrush.h>
#include <Fonts.h>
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

static void     testGfxText();
static void     testDrawTextWithMissingGlyph();
static void     testBoundingBoxSkipsControlCharacters();
static void     testBoundingBoxMultiLineMultiByte();
static void     testBoundingBoxInvisibleAndSpaceLikeCharacters();
static void     testDegreeSignIsDrawn();

static uint16_t getTextWidth(const YAGfxText& gfxText, const char* text);
static uint16_t getTextHeight(const YAGfxText& gfxText, const char* text);
static void     verifyTextIsDrawn(Fonts::FontType fontType, const char* text);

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

    RUN_TEST(testGfxText);
    RUN_TEST(testDrawTextWithMissingGlyph);
    RUN_TEST(testBoundingBoxSkipsControlCharacters);
    RUN_TEST(testBoundingBoxMultiLineMultiByte);
    RUN_TEST(testBoundingBoxInvisibleAndSpaceLikeCharacters);
    RUN_TEST(testDegreeSignIsDrawn);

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
 * Test the text graphic functions.
 */
static void testGfxText()
{
    YAGfxTest       testGfx;
    YAGfxText       testGfxText;
    const Color     COLOR = 0x1234;
    YAGfxSolidBrush brush(COLOR);
    uint16_t        boundingBoxWidth  = 0U;
    uint16_t        boundingBoxHeight = 0U;
    int16_t         cursorPosX        = 0;
    int16_t         cursorPosY        = 0;
    const GFXglyph* glyph             = nullptr;
    uint8_t         index             = 0U;

    /* Verify cursor position */
    testGfxText.getTextCursorPos(cursorPosX, cursorPosY);
    TEST_ASSERT_EQUAL_INT16(0, cursorPosX);
    TEST_ASSERT_EQUAL_INT16(0, cursorPosY);
    TEST_ASSERT_EQUAL_INT16(0, testGfxText.getTextCursorPosX());
    TEST_ASSERT_EQUAL_INT16(0, testGfxText.getTextCursorPosY());

    testGfxText.setTextCursorPos(1, 2);
    testGfxText.getTextCursorPos(cursorPosX, cursorPosY);
    TEST_ASSERT_EQUAL_INT16(1, cursorPosX);
    TEST_ASSERT_EQUAL_INT16(2, cursorPosY);
    TEST_ASSERT_EQUAL_INT16(1, testGfxText.getTextCursorPosX());
    TEST_ASSERT_EQUAL_INT16(2, testGfxText.getTextCursorPosY());

    /* Draw character, but without font. Nothing shall be shown. */
    testGfxText.setTextCursorPos(0, 6);
    testGfxText.setTextWrap(false);
    testGfxText.setBrush(brush);
    testGfxText.drawChar(testGfx, 'T');
    TEST_ASSERT_TRUE(testGfx.verify(0, 0, YAGfxTest::WIDTH, YAGfxTest::HEIGHT, 0U));

    /* Select font and draw again. The character shall be shown. */
    testGfxText.setFont(Fonts::getFontByType(Fonts::FONT_TYPE_DEFAULT));
    testGfxText.setTextWrap(false);
    TEST_ASSERT_TRUE(testGfxText.getTextBoundingBox(testGfx.getWidth(), "Test", boundingBoxWidth, boundingBoxHeight));
    TEST_ASSERT_LESS_OR_EQUAL_UINT16(testGfxText.getFont().getHeight(), boundingBoxHeight);

    /* Check text wrap around. */
    testGfx.fillScreen(ColorDef::BLACK);
    glyph = testGfxText.getFont().getGlyph('A');
    TEST_ASSERT_NOT_NULL(glyph);

    testGfxText.setTextWrap(false);
    TEST_ASSERT_TRUE(testGfxText.getTextBoundingBox(glyph->xAdvance, "AA", boundingBoxWidth, boundingBoxHeight));
    TEST_ASSERT_EQUAL_UINT16(1U * testGfxText.getFont().getHeight(), boundingBoxHeight);

    testGfxText.setTextWrap(true);
    TEST_ASSERT_TRUE(testGfxText.getTextBoundingBox(glyph->xAdvance, "AA", boundingBoxWidth, boundingBoxHeight));
    TEST_ASSERT_EQUAL_UINT16(2U * testGfxText.getFont().getHeight(), boundingBoxHeight);
}

/**
 * A character which is missing in the font is drawn with the width of the
 * replacement character and the rest of the text continues.
 */
static void testDrawTextWithMissingGlyph()
{
    YAGfxText gfxText;

    gfxText.setFont(Fonts::getFontByType(Fonts::FONT_TYPE_DEFAULT));

    TEST_ASSERT_NOT_EQUAL_UINT16(0U, getTextWidth(gfxText, "\xEF\xBF\xBD"));
    TEST_ASSERT_EQUAL_UINT16(getTextWidth(gfxText, "a") + getTextWidth(gfxText, "\xEF\xBF\xBD") + getTextWidth(gfxText, "b"),
        getTextWidth(gfxText, "a\xE4\xBD\xA0"
                              "b"));
}

/**
 * Control characters are skipped and have no width.
 */
static void testBoundingBoxSkipsControlCharacters()
{
    YAGfxText gfxText;

    gfxText.setFont(Fonts::getFontByType(Fonts::FONT_TYPE_DEFAULT));

    TEST_ASSERT_EQUAL_UINT16(getTextWidth(gfxText, "ab"), getTextWidth(gfxText, "a\tb"));
    TEST_ASSERT_EQUAL_UINT16(getTextWidth(gfxText, "ab"), getTextWidth(gfxText, "a\rb"));
}

/**
 * A multi-line text which starts with a multi-byte character has the height
 * of all its lines.
 */
static void testBoundingBoxMultiLineMultiByte()
{
    YAGfxText gfxText;

    gfxText.setFont(Fonts::getFontByType(Fonts::FONT_TYPE_DEFAULT));

    TEST_ASSERT_EQUAL_UINT16(1U * gfxText.getFont().getHeight(), getTextHeight(gfxText, "\xC3\x84"));
    TEST_ASSERT_EQUAL_UINT16(2U * gfxText.getFont().getHeight(), getTextHeight(gfxText, "\xC3\x84\nB"));
}

/**
 * A no-break space has the width of a space, a byte order mark has no width.
 */
static void testBoundingBoxInvisibleAndSpaceLikeCharacters()
{
    const Fonts::FontType fontTypes[] = { Fonts::FONT_TYPE_DEFAULT, Fonts::FONT_TYPE_LARGE };

    for (const Fonts::FontType fontType : fontTypes)
    {
        YAGfxText gfxText;

        gfxText.setFont(Fonts::getFontByType(fontType));

        TEST_ASSERT_EQUAL_UINT16(getTextWidth(gfxText, "a b"), getTextWidth(gfxText, "a\xC2\xA0"
                                                                                     "b"));
        TEST_ASSERT_EQUAL_UINT16(getTextWidth(gfxText, "ab"), getTextWidth(gfxText, "\xEF\xBB\xBF"
                                                                                    "ab"));
        TEST_ASSERT_EQUAL_UINT16(getTextWidth(gfxText, "ab"), getTextWidth(gfxText, "a\xE2\x80\x8B"
                                                                                    "b"));
        TEST_ASSERT_NOT_EQUAL_UINT16(getTextWidth(gfxText, "ab"), getTextWidth(gfxText, "a\xC2\xA0"
                                                                                        "b"));
    }
}

/**
 * The degree sign is drawn with the default and the large font.
 */
static void testDegreeSignIsDrawn()
{
    const Fonts::FontType fontTypes[] = { Fonts::FONT_TYPE_DEFAULT, Fonts::FONT_TYPE_LARGE };

    for (const Fonts::FontType fontType : fontTypes)
    {
        const YAFont&   font     = Fonts::getFontByType(fontType);
        const GFXglyph* degree   = font.getGlyph(0xB0U);
        const GFXglyph* fallback = font.getGlyph(0xFFFDU);

        /* The font shall have its own degree sign and not draw the replacement character. */
        TEST_ASSERT_NOT_NULL(degree);
        TEST_ASSERT_NOT_NULL(fallback);
        TEST_ASSERT_NOT_EQUAL(fallback, degree);

        verifyTextIsDrawn(fontType, "\xC2\xB0");
    }
}

/**
 * Get the width of a text in pixels.
 *
 * @param[in] gfxText   Text object with the font.
 * @param[in] text      Text in UTF-8.
 *
 * @return Text width in pixels.
 */
static uint16_t getTextWidth(const YAGfxText& gfxText, const char* text)
{
    uint16_t width  = 0U;
    uint16_t height = 0U;

    TEST_ASSERT_TRUE(gfxText.getTextBoundingBox(YAGfxTest::WIDTH, text, width, height));

    return width;
}

/**
 * Get the height of a text in pixels.
 *
 * @param[in] gfxText   Text object with the font.
 * @param[in] text      Text in UTF-8.
 *
 * @return Text height in pixels.
 */
static uint16_t getTextHeight(const YAGfxText& gfxText, const char* text)
{
    uint16_t width  = 0U;
    uint16_t height = 0U;

    TEST_ASSERT_TRUE(gfxText.getTextBoundingBox(YAGfxTest::WIDTH, text, width, height));

    return height;
}

/**
 * Draw a text with the given font and verify that at least one pixel is set.
 *
 * @param[in] fontType  Font type.
 * @param[in] text      Text in UTF-8.
 */
static void verifyTextIsDrawn(Fonts::FontType fontType, const char* text)
{
    YAGfxTest       testGfx;
    YAGfxText       gfxText;
    YAGfxSolidBrush brush(ColorDef::WHITE);

    gfxText.setFont(Fonts::getFontByType(fontType));
    gfxText.setBrush(brush);
    gfxText.setTextCursorPos(0, static_cast<int16_t>(gfxText.getFont().getHeight() - 1U));
    gfxText.drawText(testGfx, text);

    TEST_ASSERT_GREATER_THAN_UINT32(0U, testGfx.getCallCounterDrawPixel());
}
