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
 * @file   ManifestKeys.cpp
 * @brief  Parser of the keys of the filesystem manifest
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "ManifestKeys.h"
#include <stdint.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/** Cursor over the manifest text. */
struct Cursor
{
    const char* text; /**< Text */
    size_t      size; /**< Number of bytes */
    size_t      pos;  /**< Current position */
};

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void skipWhitespace(Cursor& cur);
static bool expect(Cursor& cur, char ch);
static bool parseHex4(Cursor& cur, uint32_t& value);
static void appendUtf8(std::string& out, uint32_t codePoint);
static bool parseString(Cursor& cur, std::string& out);
static bool parseInteger(Cursor& cur);
static bool parseEntryValue(Cursor& cur);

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

bool ManifestKeys::parse(const char* text, size_t size, std::vector<std::string>& keys)
{
    bool   isOk = true;
    Cursor cur  = { text, size, 0U };

    keys.clear();

    if ((nullptr == text) || (false == expect(cur, '{')))
    {
        isOk = false;
    }
    else
    {
        skipWhitespace(cur);

        if ((cur.pos < cur.size) && ('}' == cur.text[cur.pos]))
        {
            ++cur.pos;
        }
        else
        {
            bool isMore = true;

            while ((true == isOk) && (true == isMore))
            {
                std::string key;

                isOk = parseString(cur, key) && expect(cur, ':') && parseEntryValue(cur);

                if (true == isOk)
                {
                    keys.push_back(key);
                    skipWhitespace(cur);

                    if ((cur.pos < cur.size) && (',' == cur.text[cur.pos]))
                    {
                        ++cur.pos;
                    }
                    else
                    {
                        isMore = false;
                        isOk   = expect(cur, '}');
                    }
                }
            }
        }

        if (true == isOk)
        {
            skipWhitespace(cur);
            isOk = (cur.pos == cur.size);
        }
    }

    if (false == isOk)
    {
        keys.clear();
    }

    return isOk;
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Skip JSON whitespace.
 *
 * @param[in,out] cur   Cursor
 */
static void skipWhitespace(Cursor& cur)
{
    while ((cur.pos < cur.size) && ((' ' == cur.text[cur.pos]) || ('\t' == cur.text[cur.pos]) || ('\r' == cur.text[cur.pos]) || ('\n' == cur.text[cur.pos])))
    {
        ++cur.pos;
    }
}

/**
 * Skip whitespace and consume the expected character.
 *
 * @param[in,out] cur   Cursor
 * @param[in]     ch    Expected character
 *
 * @return If it was found, it returns true otherwise false.
 */
static bool expect(Cursor& cur, char ch)
{
    bool isFound = false;

    skipWhitespace(cur);

    if ((cur.pos < cur.size) && (ch == cur.text[cur.pos]))
    {
        ++cur.pos;
        isFound = true;
    }

    return isFound;
}

/**
 * Parse four hex digits.
 *
 * @param[in,out] cur   Cursor
 * @param[out]    value Value
 *
 * @return If valid, it returns true otherwise false.
 */
static bool parseHex4(Cursor& cur, uint32_t& value)
{
    bool     isOk   = ((cur.pos + 4U) <= cur.size);
    uint32_t result = 0U;

    for (size_t i = 0U; (true == isOk) && (i < 4U); ++i)
    {
        const char ch   = cur.text[cur.pos + i];

        result        <<= 4U;
        if (('0' <= ch) && ('9' >= ch))
        {
            result |= static_cast<uint32_t>(ch - '0');
        }
        else if (('a' <= ch) && ('f' >= ch))
        {
            result |= static_cast<uint32_t>(ch - 'a') + 10U;
        }
        else if (('A' <= ch) && ('F' >= ch))
        {
            result |= static_cast<uint32_t>(ch - 'A') + 10U;
        }
        else
        {
            isOk = false;
        }
    }

    if (true == isOk)
    {
        cur.pos += 4U;
        value    = result;
    }

    return isOk;
}

/**
 * Append a code point as UTF-8.
 *
 * @param[in,out] out       String
 * @param[in]     codePoint Code point
 */
static void appendUtf8(std::string& out, uint32_t codePoint)
{
    if (0x80U > codePoint)
    {
        out += static_cast<char>(codePoint);
    }
    else if (0x800U > codePoint)
    {
        out += static_cast<char>(0xC0U | (codePoint >> 6U));
        out += static_cast<char>(0x80U | (codePoint & 0x3FU));
    }
    else if (0x10000U > codePoint)
    {
        out += static_cast<char>(0xE0U | (codePoint >> 12U));
        out += static_cast<char>(0x80U | ((codePoint >> 6U) & 0x3FU));
        out += static_cast<char>(0x80U | (codePoint & 0x3FU));
    }
    else
    {
        out += static_cast<char>(0xF0U | (codePoint >> 18U));
        out += static_cast<char>(0x80U | ((codePoint >> 12U) & 0x3FU));
        out += static_cast<char>(0x80U | ((codePoint >> 6U) & 0x3FU));
        out += static_cast<char>(0x80U | (codePoint & 0x3FU));
    }
}

/**
 * Parse a JSON string (leading whitespace allowed).
 *
 * @param[in,out] cur   Cursor
 * @param[out]    out   Decoded string as UTF-8
 *
 * @return If valid, it returns true otherwise false.
 */
static bool parseString(Cursor& cur, std::string& out)
{
    bool isOk   = expect(cur, '"');
    bool isDone = false;

    out.clear();

    while ((true == isOk) && (false == isDone))
    {
        if (cur.pos >= cur.size)
        {
            isOk = false;
        }
        else
        {
            const char ch = cur.text[cur.pos];
            ++cur.pos;

            if ('"' == ch)
            {
                isDone = true;
            }
            else if (0x20 > static_cast<unsigned char>(ch))
            {
                isOk = false;
            }
            else if ('\\' != ch)
            {
                out += ch;
            }
            else if (cur.pos >= cur.size)
            {
                isOk = false;
            }
            else
            {
                const char esc = cur.text[cur.pos];
                ++cur.pos;

                switch (esc)
                {
                case '"':
                case '\\':
                case '/':
                    out += esc;
                    break;

                case 'b':
                    out += '\b';
                    break;

                case 'f':
                    out += '\f';
                    break;

                case 'n':
                    out += '\n';
                    break;

                case 'r':
                    out += '\r';
                    break;

                case 't':
                    out += '\t';
                    break;

                case 'u': {
                    uint32_t cp = 0U;

                    isOk        = parseHex4(cur, cp);

                    if ((true == isOk) && (0xD800U <= cp) && (0xDBFFU >= cp))
                    {
                        uint32_t low = 0U;

                        if ((cur.pos + 2U <= cur.size) && ('\\' == cur.text[cur.pos]) && ('u' == cur.text[cur.pos + 1U]))
                        {
                            cur.pos += 2U;
                            isOk     = parseHex4(cur, low) && (0xDC00U <= low) && (0xDFFFU >= low);
                            cp       = 0x10000U + ((cp - 0xD800U) << 10U) + (low - 0xDC00U);
                        }
                        else
                        {
                            isOk = false;
                        }
                    }
                    else if ((true == isOk) && (0xDC00U <= cp) && (0xDFFFU >= cp))
                    {
                        isOk = false; /* lone low surrogate */
                    }
                    else
                    {
                        /* Plain BMP code point. */
                    }

                    if (true == isOk)
                    {
                        appendUtf8(out, cp);
                    }
                    break;
                }

                default:
                    isOk = false;
                    break;
                }
            }
        }
    }

    return isOk;
}

/**
 * Parse a non-negative JSON integer (leading whitespace allowed).
 *
 * @param[in,out] cur   Cursor
 *
 * @return If valid, it returns true otherwise false.
 */
static bool parseInteger(Cursor& cur)
{
    bool isOk = false;

    skipWhitespace(cur);

    if ((cur.pos < cur.size) && ('0' == cur.text[cur.pos]))
    {
        ++cur.pos;
        isOk = true;
    }
    else if ((cur.pos < cur.size) && ('1' <= cur.text[cur.pos]) && ('9' >= cur.text[cur.pos]))
    {
        while ((cur.pos < cur.size) && ('0' <= cur.text[cur.pos]) && ('9' >= cur.text[cur.pos]))
        {
            ++cur.pos;
        }
        isOk = true;
    }
    else
    {
        /* Not a number. */
    }

    /* Fractions, exponents and a leading zero followed by digits are not allowed. */
    if ((true == isOk) && (cur.pos < cur.size))
    {
        const char next = cur.text[cur.pos];

        if ((('0' <= next) && ('9' >= next)) || ('.' == next) || ('e' == next) || ('E' == next))
        {
            isOk = false;
        }
    }

    return isOk;
}

/**
 * Parse the value of a manifest entry: [ integer, "string" ].
 *
 * @param[in,out] cur   Cursor
 *
 * @return If valid, it returns true otherwise false.
 */
static bool parseEntryValue(Cursor& cur)
{
    std::string sha1;

    return expect(cur, '[') && parseInteger(cur) && expect(cur, ',') && parseString(cur, sha1) && expect(cur, ']');
}
