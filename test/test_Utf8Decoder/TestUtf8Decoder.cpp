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
 * @file   TestUtf8Decoder.cpp
 * @brief  Test the UTF-8 decoder.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <Utf8Decoder.h>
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

static void testAscii();
static void testTwoByte();
static void testThreeByte();
static void testFourByte();
static void testTruncatedSequenceAtEnd();
static void testTruncatedInside();
static void testStrayContinuation();
static void testOverlong();
static void testSurrogate();
static void testAboveMax();
static void testOverlongLongForms();
static void testRangeBoundaries();
static void testTruncatedMultiByteAtEnd();
static void testControlCharactersAreSkipped();
static void testNewlineIsKept();
static void testNullString();
static void testInvisibleCharactersAreSkipped();
static void testLeadingByteOrderMarkIsSkipped();
static void testNeighboursOfInvisibleRangesAreKept();

static void expectNext(const char* str, size_t expectedIdx, uint32_t expectedCodepoint, size_t& idx);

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

    RUN_TEST(testAscii);
    RUN_TEST(testTwoByte);
    RUN_TEST(testThreeByte);
    RUN_TEST(testFourByte);
    RUN_TEST(testTruncatedSequenceAtEnd);
    RUN_TEST(testTruncatedInside);
    RUN_TEST(testStrayContinuation);
    RUN_TEST(testOverlong);
    RUN_TEST(testSurrogate);
    RUN_TEST(testAboveMax);
    RUN_TEST(testOverlongLongForms);
    RUN_TEST(testRangeBoundaries);
    RUN_TEST(testTruncatedMultiByteAtEnd);
    RUN_TEST(testControlCharactersAreSkipped);
    RUN_TEST(testNewlineIsKept);
    RUN_TEST(testNullString);
    RUN_TEST(testInvisibleCharactersAreSkipped);
    RUN_TEST(testLeadingByteOrderMarkIsSkipped);
    RUN_TEST(testNeighboursOfInvisibleRangesAreKept);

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
 * Decode the next code point and verify result and index.
 *
 * @param[in]     str               String to decode.
 * @param[in]     expectedIdx       Expected index after decoding.
 * @param[in]     expectedCodepoint Expected code point.
 * @param[in,out] idx               Current index.
 */
static void expectNext(const char* str, size_t expectedIdx, uint32_t expectedCodepoint, size_t& idx)
{
    uint32_t codepoint = 0U;

    TEST_ASSERT_TRUE(Utf8Decoder::next(str, idx, codepoint));
    TEST_ASSERT_EQUAL_UINT32(expectedCodepoint, codepoint);
    TEST_ASSERT_EQUAL_UINT32(expectedIdx, idx);
}

/**
 * Plain ASCII.
 */
static void testAscii()
{
    const char* str       = "Ab";
    size_t      idx       = 0U;
    uint32_t    codepoint = 0U;

    expectNext(str, 1U, 'A', idx);
    expectNext(str, 2U, 'b', idx);
    TEST_ASSERT_FALSE(Utf8Decoder::next(str, idx, codepoint));
}

/**
 * Two byte sequence.
 */
static void testTwoByte()
{
    size_t idx = 0U;

    expectNext("\xC2\xB0", 2U, 0xB0U, idx);
}

/**
 * Three byte sequence.
 */
static void testThreeByte()
{
    size_t idx = 0U;

    expectNext("\xE2\x82\xAC", 3U, 0x20ACU, idx);
}

/**
 * Four byte sequence, full 21 bit.
 */
static void testFourByte()
{
    size_t idx = 0U;

    expectNext("\xF0\x9F\x8E\x89", 4U, 0x1F389U, idx);
}

/**
 * Sequence truncated by the string end.
 */
static void testTruncatedSequenceAtEnd()
{
    const char* str       = "a\xC2";
    size_t      idx       = 0U;
    uint32_t    codepoint = 0U;

    expectNext(str, 1U, 'a', idx);
    expectNext(str, 2U, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
    TEST_ASSERT_FALSE(Utf8Decoder::next(str, idx, codepoint));
}

/**
 * Sequence truncated by a following non continuation byte.
 */
static void testTruncatedInside()
{
    const char* str = "\xE2\x82"
                      "A";
    size_t      idx = 0U;

    expectNext(str, 1U, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
    expectNext(str, 2U, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
    expectNext(str, 3U, 'A', idx);
}

/**
 * Stray continuation byte.
 */
static void testStrayContinuation()
{
    size_t idx = 0U;

    expectNext("\x80", 1U, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
}

/**
 * Overlong encoding of '/'.
 */
static void testOverlong()
{
    const char* str = "\xC0\xAF";
    size_t      idx = 0U;

    expectNext(str, 1U, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
    expectNext(str, 2U, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
}

/**
 * Surrogate U+D800 is invalid.
 */
static void testSurrogate()
{
    const char* str = "\xED\xA0\x80";
    size_t      idx = 0U;

    expectNext(str, 1U, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
    expectNext(str, 2U, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
    expectNext(str, 3U, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
}

/**
 * U+110000 is above the Unicode range.
 */
static void testAboveMax()
{
    const char* str       = "\xF4\x90\x80\x80";
    size_t      idx       = 0U;
    uint32_t    codepoint = 0U;

    expectNext(str, 1U, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
    expectNext(str, 2U, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
    expectNext(str, 3U, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
    expectNext(str, 4U, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
    TEST_ASSERT_FALSE(Utf8Decoder::next(str, idx, codepoint));
}

/**
 * Overlong three and four byte forms are invalid.
 */
static void testOverlongLongForms()
{
    const char* str3      = "\xE0\x80\xAF";
    const char* str4      = "\xF0\x80\x80\xAF";
    const char* str5      = "\xE0\x9F\xBF";
    size_t      idx       = 0U;
    uint32_t    codepoint = 0U;

    for (size_t i = 1U; i <= 3U; ++i)
    {
        expectNext(str3, i, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
    }
    TEST_ASSERT_FALSE(Utf8Decoder::next(str3, idx, codepoint));

    idx = 0U;
    for (size_t i = 1U; i <= 4U; ++i)
    {
        expectNext(str4, i, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
    }
    TEST_ASSERT_FALSE(Utf8Decoder::next(str4, idx, codepoint));

    /* U+07FF encoded with three bytes is overlong. */
    idx = 0U;
    for (size_t i = 1U; i <= 3U; ++i)
    {
        expectNext(str5, i, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
    }
    TEST_ASSERT_FALSE(Utf8Decoder::next(str5, idx, codepoint));
}

/**
 * Valid and invalid range boundaries.
 */
static void testRangeBoundaries()
{
    size_t idx = 0U;

    expectNext("\xE0\xA0\x80", 3U, 0x0800U, idx);

    idx = 0U;
    expectNext("\xF0\x90\x80\x80", 4U, 0x10000U, idx);

    idx = 0U;
    expectNext("\xF4\x8F\xBF\xBF", 4U, 0x10FFFFU, idx);

    /* Lead byte F5 is never valid. */
    idx = 0U;
    expectNext("\xF5\x80\x80\x80", 1U, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
}

/**
 * Multi byte sequences cut off by the NUL must not read beyond it.
 * A sentinel behind the NUL would be decoded if it was read.
 */
static void testTruncatedMultiByteAtEnd()
{
    const char buf3[]    = { '\xE2', '\x82', '\0', 'A', '\0' };
    const char buf4[]    = { '\xF0', '\x9F', '\x8E', '\0', 'A', '\0' };
    size_t     idx       = 0U;
    uint32_t   codepoint = 0U;

    expectNext(buf3, 1U, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
    expectNext(buf3, 2U, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
    TEST_ASSERT_FALSE(Utf8Decoder::next(buf3, idx, codepoint));
    TEST_ASSERT_EQUAL_UINT32(2U, idx);

    idx = 0U;
    expectNext(buf4, 1U, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
    expectNext(buf4, 2U, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
    expectNext(buf4, 3U, Utf8Decoder::REPLACEMENT_CHARACTER, idx);
    TEST_ASSERT_FALSE(Utf8Decoder::next(buf4, idx, codepoint));
    TEST_ASSERT_EQUAL_UINT32(3U, idx);
}

/**
 * Control characters are skipped.
 */
static void testControlCharactersAreSkipped()
{
    const char* str       = "a\tb\rc";
    size_t      idx       = 0U;
    uint32_t    codepoint = 0U;

    expectNext(str, 1U, 'a', idx);
    expectNext(str, 3U, 'b', idx);
    expectNext(str, 5U, 'c', idx);
    TEST_ASSERT_FALSE(Utf8Decoder::next(str, idx, codepoint));

    idx = 0U;
    TEST_ASSERT_FALSE(Utf8Decoder::next("\t", idx, codepoint));
}

/**
 * Line feed is kept.
 */
static void testNewlineIsKept()
{
    const char* str = "a\nb";
    size_t      idx = 0U;

    expectNext(str, 1U, 'a', idx);
    expectNext(str, 2U, '\n', idx);
    expectNext(str, 3U, 'b', idx);
}

/**
 * Null pointer string.
 */
static void testNullString()
{
    size_t   idx       = 0U;
    uint32_t codepoint = 0U;

    TEST_ASSERT_FALSE(Utf8Decoder::next(nullptr, idx, codepoint));
}

/**
 * Invisible characters (DEL, C1 controls, zero width characters, word joiner,
 * variation selectors, BOM) are skipped like control characters.
 */
static void testInvisibleCharactersAreSkipped()
{
    /* U+007F, U+0080, U+009F, U+200B, U+200F, U+2060, U+FE00, U+FE0F, U+FEFF */
    const char* str       = "a\x7F"
                            "\xC2\x80"
                            "\xC2\x9F"
                            "\xE2\x80\x8B"
                            "\xE2\x80\x8F"
                            "\xE2\x81\xA0"
                            "\xEF\xB8\x80"
                            "\xEF\xB8\x8F"
                            "\xEF\xBB\xBF"
                            "b";
    size_t      idx       = 0U;
    uint32_t    codepoint = 0U;

    expectNext(str, 1U, 'a', idx);
    expectNext(str, 25U, 'b', idx);
    TEST_ASSERT_FALSE(Utf8Decoder::next(str, idx, codepoint));

    /* Middle of the zero width group: U+200C, U+200D, U+200E. */
    idx = 0U;
    TEST_ASSERT_FALSE(Utf8Decoder::next("\xE2\x80\x8C"
                                        "\xE2\x80\x8D"
                                        "\xE2\x80\x8E",
        idx,
        codepoint));
}

/**
 * A leading byte order mark is skipped.
 */
static void testLeadingByteOrderMarkIsSkipped()
{
    const char* str = "\xEF\xBB\xBF"
                      "ab";
    size_t      idx = 0U;

    expectNext(str, 4U, 'a', idx);
    expectNext(str, 5U, 'b', idx);
}

/**
 * The characters next to the skipped groups are decoded.
 */
static void testNeighboursOfInvisibleRangesAreKept()
{
    size_t idx = 0U;

    expectNext("\x7E", 1U, 0x7EU, idx);

    idx = 0U;
    expectNext("\xC2\xA0", 2U, 0xA0U, idx);

    idx = 0U;
    expectNext("\xE2\x80\x8A", 3U, 0x200AU, idx);

    idx = 0U;
    expectNext("\xE2\x80\x90", 3U, 0x2010U, idx);

    idx = 0U;
    expectNext("\xE2\x81\x9F", 3U, 0x205FU, idx);

    idx = 0U;
    expectNext("\xE2\x81\xA1", 3U, 0x2061U, idx);

    idx = 0U;
    expectNext("\xEF\xB7\xBF", 3U, 0xFDFFU, idx);

    idx = 0U;
    expectNext("\xEF\xB8\x90", 3U, 0xFE10U, idx);

    idx = 0U;
    expectNext("\xEF\xBB\xBE", 3U, 0xFEFEU, idx);
}
