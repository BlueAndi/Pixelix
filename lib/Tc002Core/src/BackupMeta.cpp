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
 * @file   BackupMeta.cpp
 * @brief  JSON side file of a res backup and the restore decision
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "BackupMeta.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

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

static std::string backupMetaToLower(const std::string& text);
static void        backupMetaAppendHex4(std::string& out, uint32_t value);
static bool        backupMetaDecodeUtf8(const std::string& text, size_t idx, uint32_t& codePoint, size_t& length);
static std::string backupMetaQuote(const std::string& text);
static void        backupMetaAppendUtf8(std::string& out, uint32_t codePoint);
static void        backupMetaSkipSpace(const std::string& json, size_t& idx);
static bool        backupMetaTakeChar(const std::string& json, size_t& idx, char expected);
static bool        backupMetaTakeWord(const std::string& json, size_t& idx, const char* word);
static bool        backupMetaParseHex4(const std::string& json, size_t& idx, uint32_t& value);
static bool        backupMetaParseEscape(const std::string& json, size_t& idx, std::string& out);
static bool        backupMetaParseString(const std::string& json, size_t& idx, std::string& out);
static bool        backupMetaParseValue(const std::string& json, size_t& idx, const std::string& key, BackupMeta& meta);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Key of the MAC address. */
static const char* const KEY_MAC      = "mac";

/** Key of the SHA-256. */
static const char* const KEY_SHA256   = "sha256";

/** Key of the pristine flag. */
static const char* const KEY_PRISTINE = "pristine";

/******************************************************************************
 * Public Methods
 *****************************************************************************/

std::string BackupMeta::serialize(const std::string& mac, const std::string& sha256, bool pristine)
{
    std::string text  = "{\n";

    text             += "    \"mac\": " + backupMetaQuote(backupMetaToLower(mac)) + ",\n";
    text             += "    \"sha256\": " + backupMetaQuote(sha256) + ",\n";
    text             += "    \"pristine\": ";
    text             += (true == pristine) ? "true" : "false";
    text             += "\n}\n";

    return text;
}

bool BackupMeta::parse(const std::string& json, BackupMeta& out)
{
    BackupMeta meta;
    size_t     idx     = 0U;
    bool       isValid = false;
    bool       isDone  = false;

    backupMetaSkipSpace(json, idx);
    isValid = backupMetaTakeChar(json, idx, '{');
    backupMetaSkipSpace(json, idx);

    if (true == isValid)
    {
        /* Empty object? */
        isDone = backupMetaTakeChar(json, idx, '}');
    }

    /* Every round takes at least one character, so the loop is bounded by the text length. */
    while ((true == isValid) && (false == isDone))
    {
        std::string key;

        isValid = backupMetaParseString(json, idx, key);

        if (true == isValid)
        {
            backupMetaSkipSpace(json, idx);
            isValid = backupMetaTakeChar(json, idx, ':');
        }

        if (true == isValid)
        {
            backupMetaSkipSpace(json, idx);
            isValid = backupMetaParseValue(json, idx, key, meta);
        }

        if (true == isValid)
        {
            bool isNext = false;

            backupMetaSkipSpace(json, idx);
            isNext = backupMetaTakeChar(json, idx, ',');

            if (true == isNext)
            {
                backupMetaSkipSpace(json, idx);
            }
            else
            {
                isValid = backupMetaTakeChar(json, idx, '}');
                isDone  = true;
            }
        }
    }

    if (true == isValid)
    {
        backupMetaSkipSpace(json, idx);
        isValid = (json.size() == idx);
    }

    if (true == isValid)
    {
        out = meta;
    }

    return isValid;
}

const char* BackupMeta::checkRestore(const BackupMeta& meta, const std::string& deviceMac, const std::string& sha256OfFile, bool force)
{
    const char* error = nullptr;

    if ((true == meta.sha256.empty()) || (meta.sha256 != sha256OfFile))
    {
        error = RESTORE_CHECKSUM;
    }
    else if (true == force)
    {
        /* A foreign or non-pristine backup is accepted. */
    }
    else if (false == meta.pristine)
    {
        error = RESTORE_NOT_PRISTINE;
    }
    else if (backupMetaToLower(meta.mac) != backupMetaToLower(deviceMac))
    {
        error = RESTORE_MAC;
    }
    else
    {
        /* The backup may be restored. */
    }

    return error;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Convert ASCII letters to lower case.
 *
 * @param[in] text  Text
 *
 * @return Text in lower case
 */
static std::string backupMetaToLower(const std::string& text)
{
    std::string result = text;

    for (size_t idx = 0U; idx < result.size(); ++idx)
    {
        if (('A' <= result[idx]) && ('Z' >= result[idx]))
        {
            result[idx] = static_cast<char>(result[idx] - 'A' + 'a');
        }
    }

    return result;
}

/**
 * Append a JSON unicode escape (\\u and 4 lower case hex digits).
 *
 * @param[in,out] out   Text to append to
 * @param[in]     value Value (16 bit)
 */
static void backupMetaAppendHex4(std::string& out, uint32_t value)
{
    const char* const HEX  = "0123456789abcdef";

    out                   += "\\u";

    for (uint32_t shift = 16U; 0U < shift; shift -= 4U)
    {
        out += HEX[(value >> (shift - 4U)) & 0x0FU];
    }
}

/**
 * Decode one UTF-8 sequence.
 *
 * @param[in]  text         Text
 * @param[in]  idx          Position of the lead byte
 * @param[out] codePoint    Decoded code point
 * @param[out] length       Length of the sequence in byte
 *
 * @return If it is a valid sequence, it returns true otherwise false.
 */
static bool backupMetaDecodeUtf8(const std::string& text, size_t idx, uint32_t& codePoint, size_t& length)
{
    const uint8_t lead    = static_cast<uint8_t>(text[idx]);
    uint8_t       minNext = 0x80U; /* Range of the second byte, which excludes overlong forms and surrogates. */
    uint8_t       maxNext = 0xBFU;
    bool          isValid = true;

    if ((0xC2U <= lead) && (0xDFU >= lead))
    {
        length    = 2U;
        codePoint = lead & 0x1FU;
    }
    else if ((0xE0U <= lead) && (0xEFU >= lead))
    {
        length    = 3U;
        codePoint = lead & 0x0FU;
        minNext   = (0xE0U == lead) ? 0xA0U : 0x80U;
        maxNext   = (0xEDU == lead) ? 0x9FU : 0xBFU;
    }
    else if ((0xF0U <= lead) && (0xF4U >= lead))
    {
        length    = 4U;
        codePoint = lead & 0x07U;
        minNext   = (0xF0U == lead) ? 0x90U : 0x80U;
        maxNext   = (0xF4U == lead) ? 0x8FU : 0xBFU;
    }
    else
    {
        isValid = false;
    }

    if ((true == isValid) && ((idx + length) > text.size()))
    {
        isValid = false;
    }

    for (size_t pos = 1U; (true == isValid) && (pos < length); ++pos)
    {
        const uint8_t next = static_cast<uint8_t>(text[idx + pos]);
        const uint8_t low  = (1U == pos) ? minNext : 0x80U;
        const uint8_t high = (1U == pos) ? maxNext : 0xBFU;

        if ((low > next) || (high < next))
        {
            isValid = false;
        }
        else
        {
            codePoint = (codePoint << 6U) | (next & 0x3FU);
        }
    }

    return isValid;
}

/**
 * Quote a text as JSON string like Python json.dumps with ensure_ascii: only
 * printable ASCII stays as it is, everything else is escaped. A byte, which is
 * no valid UTF-8, is escaped as \\u00XX.
 *
 * @param[in] text  Text (UTF-8)
 *
 * @return Quoted text
 */
static std::string backupMetaQuote(const std::string& text)
{
    std::string out = "\"";
    size_t      idx = 0U;

    while (text.size() > idx)
    {
        const char    value  = text[idx];
        const uint8_t code   = static_cast<uint8_t>(value);
        size_t        length = 1U;

        if ('"' == value)
        {
            out += "\\\"";
        }
        else if ('\\' == value)
        {
            out += "\\\\";
        }
        else if ('\n' == value)
        {
            out += "\\n";
        }
        else if ('\r' == value)
        {
            out += "\\r";
        }
        else if ('\t' == value)
        {
            out += "\\t";
        }
        else if ('\b' == value)
        {
            out += "\\b";
        }
        else if ('\f' == value)
        {
            out += "\\f";
        }
        else if ((0x20U <= code) && (0x7EU >= code))
        {
            out += value;
        }
        else if (0x80U > code)
        {
            backupMetaAppendHex4(out, code);
        }
        else
        {
            uint32_t codePoint = 0U;

            if (false == backupMetaDecodeUtf8(text, idx, codePoint, length))
            {
                length = 1U;
                backupMetaAppendHex4(out, code);
            }
            else if (0x10000U > codePoint)
            {
                backupMetaAppendHex4(out, codePoint);
            }
            else
            {
                const uint32_t offset = codePoint - 0x10000U;

                backupMetaAppendHex4(out, 0xD800U + (offset >> 10U));
                backupMetaAppendHex4(out, 0xDC00U + (offset & 0x3FFU));
            }
        }

        idx += length;
    }

    out += "\"";

    return out;
}

/**
 * Append a code point as UTF-8.
 *
 * @param[in,out] out       Text to append to
 * @param[in]     codePoint Code point (no surrogate, at most 0x10FFFF)
 */
static void backupMetaAppendUtf8(std::string& out, uint32_t codePoint)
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
 * Skip JSON white space.
 *
 * @param[in]     json  Text
 * @param[in,out] idx   Position, advanced over the white space
 */
static void backupMetaSkipSpace(const std::string& json, size_t& idx)
{
    while ((json.size() > idx) && ('\0' != json[idx]) && (nullptr != strchr(" \t\r\n", json[idx])))
    {
        ++idx;
    }
}

/**
 * Take one expected character.
 *
 * @param[in]     json      Text
 * @param[in,out] idx       Position, advanced on success
 * @param[in]     expected  Expected character
 *
 * @return If the character is at the position, it returns true otherwise false.
 */
static bool backupMetaTakeChar(const std::string& json, size_t& idx, char expected)
{
    bool isTaken = false;

    if ((json.size() > idx) && (expected == json[idx]))
    {
        ++idx;
        isTaken = true;
    }

    return isTaken;
}

/**
 * Take an expected word.
 *
 * @param[in]     json  Text
 * @param[in,out] idx   Position, advanced on success
 * @param[in]     word  Expected word
 *
 * @return If the word is at the position, it returns true otherwise false.
 */
static bool backupMetaTakeWord(const std::string& json, size_t& idx, const char* word)
{
    const size_t length  = strlen(word);
    bool         isTaken = false;

    if (0 == json.compare(idx, length, word))
    {
        idx     += length;
        isTaken  = true;
    }

    return isTaken;
}

/**
 * Parse 4 hex digits.
 *
 * @param[in]     json  Text
 * @param[in,out] idx   Position, advanced on success
 * @param[out]    value Value
 *
 * @return If 4 hex digits are at the position, it returns true otherwise false.
 */
static bool backupMetaParseHex4(const std::string& json, size_t& idx, uint32_t& value)
{
    const size_t DIGITS  = 4U;
    bool         isValid = ((idx + DIGITS) <= json.size());
    uint32_t     result  = 0U;

    for (size_t pos = 0U; (true == isValid) && (pos < DIGITS); ++pos)
    {
        const char digit = json[idx + pos];

        if (('0' <= digit) && ('9' >= digit))
        {
            result = (result << 4U) | static_cast<uint32_t>(digit - '0');
        }
        else if (('a' <= digit) && ('f' >= digit))
        {
            result = (result << 4U) | static_cast<uint32_t>(digit - 'a' + 10);
        }
        else if (('A' <= digit) && ('F' >= digit))
        {
            result = (result << 4U) | static_cast<uint32_t>(digit - 'A' + 10);
        }
        else
        {
            isValid = false;
        }
    }

    if (true == isValid)
    {
        idx   += DIGITS;
        value  = result;
    }

    return isValid;
}

/**
 * Parse an escape sequence of a JSON string. A high surrogate must be
 * followed by an escaped low surrogate.
 *
 * @param[in]     json  Text
 * @param[in,out] idx   Position after the backslash, advanced on success
 * @param[in,out] out   Unescaped text to append to
 *
 * @return If the escape sequence is valid, it returns true otherwise false.
 */
static bool backupMetaParseEscape(const std::string& json, size_t& idx, std::string& out)
{
    static const char* const ESCAPED   = "\"\\/bfnrt";
    static const char* const UNESCAPED = "\"\\/\b\f\n\r\t";
    bool                     isValid   = (json.size() > idx);

    if (false == isValid)
    {
        /* Text ends after the backslash. */
    }
    else if ('u' != json[idx])
    {
        const char* const found = strchr(ESCAPED, json[idx]);

        isValid                 = (('\0' != json[idx]) && (nullptr != found));

        if (true == isValid)
        {
            out += UNESCAPED[found - ESCAPED];
            ++idx;
        }
    }
    else
    {
        uint32_t codePoint = 0U;

        ++idx;
        isValid = backupMetaParseHex4(json, idx, codePoint);

        if ((true == isValid) && (0xD800U <= codePoint) && (0xDBFFU >= codePoint))
        {
            uint32_t low = 0U;

            isValid      = backupMetaTakeChar(json, idx, '\\') && backupMetaTakeChar(json, idx, 'u') && backupMetaParseHex4(json, idx, low) &&
                      (0xDC00U <= low) && (0xDFFFU >= low);
            codePoint = 0x10000U + ((codePoint - 0xD800U) << 10U) + (low - 0xDC00U);
        }
        else if ((true == isValid) && (0xDC00U <= codePoint) && (0xDFFFU >= codePoint))
        {
            /* Lone low surrogate. */
            isValid = false;
        }
        else
        {
            /* Basic multilingual plane or invalid hex digits. */
        }

        if (true == isValid)
        {
            backupMetaAppendUtf8(out, codePoint);
        }
    }

    return isValid;
}

/**
 * Parse a JSON string. Control characters must be escaped.
 *
 * @param[in]     json  Text
 * @param[in,out] idx   Position of the opening quote, advanced on success
 * @param[out]    out   Unescaped string
 *
 * @return If the string is valid, it returns true otherwise false.
 */
static bool backupMetaParseString(const std::string& json, size_t& idx, std::string& out)
{
    size_t      pos     = idx;
    bool        isValid = backupMetaTakeChar(json, pos, '"');
    bool        isDone  = false;
    std::string result;

    while ((true == isValid) && (false == isDone))
    {
        if (json.size() <= pos)
        {
            isValid = false;
        }
        else if ('"' == json[pos])
        {
            ++pos;
            isDone = true;
        }
        else if ('\\' == json[pos])
        {
            ++pos;
            isValid = backupMetaParseEscape(json, pos, result);
        }
        else if (0x20U > static_cast<uint8_t>(json[pos]))
        {
            isValid = false;
        }
        else
        {
            result += json[pos];
            ++pos;
        }
    }

    if (true == isValid)
    {
        idx = pos;
        out = result;
    }

    return isValid;
}

/**
 * Parse a value (string, true or false) and store it, if the key is known.
 * Like the Python original, a pristine flag, which is not the boolean true,
 * counts as not pristine, and a boolean MAC is taken as text.
 *
 * @param[in]     json  Text
 * @param[in,out] idx   Position of the value, advanced on success
 * @param[in]     key   Key of the value
 * @param[in,out] meta  Side file
 *
 * @return If the value is valid, it returns true otherwise false.
 */
static bool backupMetaParseValue(const std::string& json, size_t& idx, const std::string& key, BackupMeta& meta)
{
    std::string text;
    bool        isString = false;
    bool        isTrue   = false;
    bool        isValid  = false;

    if ((json.size() > idx) && ('"' == json[idx]))
    {
        isString = true;
        isValid  = backupMetaParseString(json, idx, text);
    }
    else
    {
        /* Only true and false are supported besides strings. */
        isTrue = backupMetaTakeWord(json, idx, "true");

        if (true == isTrue)
        {
            text    = "True";
            isValid = true;
        }
        else
        {
            isValid = backupMetaTakeWord(json, idx, "false");
            text    = "False";
        }
    }

    if (false == isValid)
    {
        /* Nothing to store. */
    }
    else if (KEY_MAC == key)
    {
        meta.mac = text;
    }
    else if (KEY_SHA256 == key)
    {
        /* A boolean never equals a checksum. */
        meta.sha256 = (true == isString) ? text : std::string();
    }
    else if (KEY_PRISTINE == key)
    {
        meta.pristine = isTrue;
    }
    else
    {
        /* Unknown key. */
    }

    return isValid;
}
