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
 * @file   DeviceText.cpp
 * @brief  Parsers of the device texts, which the jobs read
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "DeviceText.h"
#include "ResRules.h"

#include <stddef.h>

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

static bool deviceTextParseNumber(const std::string& text, uint64_t& number);
static bool deviceTextIsHexDigit(char ch);
static bool deviceTextIsVersionChar(char ch);
static bool deviceTextNextLine(const std::string& text, size_t& pos, std::string& line);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** White space characters. */
static const char* const WHITE_SPACE       = " \t\r\n";

/** Command line parts of the Pixelix instances (run script and supervisor). */
static const char* const PROCESS_MARKERS[] = { "/tmp/pixelix/program", "./program --work-dir /tmp/pixelix", "--work-dir /data/pixelix" };

/** Length of a MAC address text, e.g. cc:c4:b2:44:26:41. */
static const size_t MAC_TEXT_LENGTH        = 17U;

/** Largest number, which deviceTextParseNumber() accepts. */
static const uint64_t MAX_PARSED_NUMBER    = 0xFFFFFFFFFFFFULL;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

bool DeviceText::parseMemAvailableKib(const std::string& meminfo, uint64_t& kib)
{
    const std::string KEY     = "MemAvailable:";
    bool              isFound = false;
    size_t            pos     = 0U;
    std::string       line;

    while ((false == isFound) && (true == deviceTextNextLine(meminfo, pos, line)))
    {
        if (0U == line.compare(0U, KEY.size(), KEY))
        {
            const std::string rest  = trim(line.substr(KEY.size()));
            const size_t      end   = rest.find_first_of(WHITE_SPACE);
            uint64_t          value = 0U;

            if (true == deviceTextParseNumber(rest.substr(0U, end), value))
            {
                kib     = value;
                isFound = true;
            }
        }
    }

    return isFound;
}

bool DeviceText::parseMtdIndex(const std::string& procMtd, const std::string& name, uint32_t& index)
{
    const std::string PREFIX  = "mtd";
    const std::string quoted  = "\"" + name + "\"";
    bool              isFound = false;
    size_t            pos     = 0U;
    std::string       line;

    while ((false == isFound) && (true == deviceTextNextLine(procMtd, pos, line)))
    {
        const std::string trimmed = trim(line);
        const size_t      colon   = trimmed.find(':');
        uint64_t          value   = 0U;

        if ((0U != trimmed.compare(0U, PREFIX.size(), PREFIX)) || (std::string::npos == colon))
        {
            /* Header or anything else. */
        }
        else if ((quoted.size() > trimmed.size()) || (0U != trimmed.compare(trimmed.size() - quoted.size(), quoted.size(), quoted)))
        {
            /* Another partition. */
        }
        else if ((true == deviceTextParseNumber(trimmed.substr(PREFIX.size(), colon - PREFIX.size()), value)) && (UINT32_MAX >= value))
        {
            index   = static_cast<uint32_t>(value);
            isFound = true;
        }
        else
        {
            /* Malformed index. */
        }
    }

    return isFound;
}

bool DeviceText::normalizeMac(const std::string& text, std::string& mac)
{
    const size_t GROUP_LENGTH = 3U;
    std::string  result       = trim(text);
    bool         isValid      = (MAC_TEXT_LENGTH == result.size());

    for (size_t idx = 0U; (idx < result.size()) && (true == isValid); ++idx)
    {
        const char ch = result[idx];

        if ((GROUP_LENGTH - 1U) == (idx % GROUP_LENGTH))
        {
            isValid = (':' == ch);
        }
        else
        {
            isValid = deviceTextIsHexDigit(ch);

            if (('A' <= ch) && ('F' >= ch))
            {
                result[idx] = static_cast<char>(ch - 'A' + 'a');
            }
        }
    }

    if (true == isValid)
    {
        mac = result;
    }

    return isValid;
}

bool DeviceText::isPixelixCommandLine(const std::string& cmdline)
{
    std::string text  = cmdline;
    bool        isHit = false;

    for (size_t idx = 0U; idx < text.size(); ++idx)
    {
        if ('\0' == text[idx])
        {
            text[idx] = ' ';
        }
    }

    for (size_t idx = 0U; (idx < (sizeof(PROCESS_MARKERS) / sizeof(PROCESS_MARKERS[0U]))) && (false == isHit); ++idx)
    {
        isHit = (std::string::npos != text.find(PROCESS_MARKERS[idx]));
    }

    return isHit;
}

const char* DeviceText::resState(const std::string& cfgText, bool hasBootLib, bool hasFallbackCfg)
{
    const char* state = RES_UNKNOWN;

    if ((true == hasBootLib) && (true == hasFallbackCfg))
    {
        state = RES_PIXELIX;
    }
    else if ((false == hasBootLib) && (true == ResRules::isPristineCfg(cfgText)))
    {
        state = RES_STOCK;
    }
    else
    {
        /* Neither stock nor a complete Pixelix installation. */
    }

    return state;
}

std::string DeviceText::trim(const std::string& text)
{
    std::string  result;
    const size_t first = text.find_first_not_of(WHITE_SPACE);

    if (std::string::npos != first)
    {
        const size_t last = text.find_last_not_of(WHITE_SPACE);

        result            = text.substr(first, (last - first) + 1U);
    }

    return result;
}

bool DeviceText::normalizeVersion(const std::string& text, std::string& version)
{
    const std::string result  = trim(text);
    bool              isValid = (false == result.empty()) && (MAX_VERSION_LENGTH >= result.size());

    for (size_t idx = 0U; (idx < result.size()) && (true == isValid); ++idx)
    {
        isValid = deviceTextIsVersionChar(result[idx]);
    }

    if (true == isValid)
    {
        version = result;
    }

    return isValid;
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
 * Parse an unsigned decimal number. Only digits are accepted, at most MAX_PARSED_NUMBER.
 *
 * @param[in]  text     Text
 * @param[out] number   Number, only written on success
 *
 * @return If the text is a number, it returns true otherwise false.
 */
static bool deviceTextParseNumber(const std::string& text, uint64_t& number)
{
    uint64_t value   = 0U;
    bool     isValid = (false == text.empty());

    for (size_t idx = 0U; (idx < text.size()) && (true == isValid); ++idx)
    {
        const char ch = text[idx];

        if (('0' <= ch) && ('9' >= ch))
        {
            value   = (value * 10U) + static_cast<uint64_t>(ch - '0');
            isValid = (MAX_PARSED_NUMBER >= value);
        }
        else
        {
            isValid = false;
        }
    }

    if (true == isValid)
    {
        number = value;
    }

    return isValid;
}

/**
 * Is a character a hex digit?
 *
 * @param[in] ch    Character
 *
 * @return If it is a hex digit, it returns true otherwise false.
 */
static bool deviceTextIsHexDigit(char ch)
{
    const bool isDigit = (('0' <= ch) && ('9' >= ch));
    const bool isLower = (('a' <= ch) && ('f' >= ch));
    const bool isUpper = (('A' <= ch) && ('F' >= ch));

    return ((true == isDigit) || (true == isLower) || (true == isUpper));
}

/**
 * Is a character allowed in a version text?
 *
 * @param[in] ch    Character
 *
 * @return If it is a letter, a digit or one of . _ : + -, it returns true otherwise false.
 */
static bool deviceTextIsVersionChar(char ch)
{
    const bool isDigit  = (('0' <= ch) && ('9' >= ch));
    const bool isLetter = ((('a' <= ch) && ('z' >= ch)) || (('A' <= ch) && ('Z' >= ch)));
    const bool isMark   = (('.' == ch) || ('_' == ch) || (':' == ch) || ('+' == ch) || ('-' == ch));

    return ((true == isDigit) || (true == isLetter) || (true == isMark));
}

/**
 * Get the next line of a text.
 *
 * @param[in]      text Text
 * @param[in, out] pos  Start of the line, set to the start of the following line
 * @param[out]     line Line without line feed
 *
 * @return If there was a line, it returns true otherwise false.
 */
static bool deviceTextNextLine(const std::string& text, size_t& pos, std::string& line)
{
    bool isLine = (text.size() > pos);

    if (true == isLine)
    {
        const size_t end = text.find('\n', pos);

        if (std::string::npos == end)
        {
            line = text.substr(pos);
            pos  = text.size();
        }
        else
        {
            line = text.substr(pos, end - pos);
            pos  = end + 1U;
        }
    }

    return isLine;
}
