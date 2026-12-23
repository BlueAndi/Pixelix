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
 * @file   Utf8Decoder.cpp
 * @brief  Validating UTF-8 decoder
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "Utf8Decoder.h"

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

static bool decodeSequence(const char* str, size_t idx, uint32_t& codepoint, size_t& length);
static bool isInvisible(uint32_t codepoint);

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

extern bool Utf8Decoder::next(const char* str, size_t& idx, uint32_t& codepoint)
{
    bool isFound = false;

    if (nullptr != str)
    {
        bool isDone = false;

        while (false == isDone)
        {
            const uint8_t lead = static_cast<uint8_t>(str[idx]);

            if (0U == lead)
            {
                isDone = true;
            }
            else if ((lead < 0x20U) && ('\n' != static_cast<char>(lead)))
            {
                /* Skip control characters. */
                ++idx;
            }
            else
            {
                size_t length = 1U;

                if (false == decodeSequence(str, idx, codepoint, length))
                {
                    codepoint = Utf8Decoder::REPLACEMENT_CHARACTER;
                    length    = 1U;
                }

                idx += length;

                if (false == isInvisible(codepoint))
                {
                    isFound = true;
                    isDone  = true;
                }
            }
        }
    }

    return isFound;
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Is the code point invisible and without width, which means it shall be skipped?
 *
 * These are DEL and the C1 controls, the zero width characters and direction
 * marks, the word joiner, the variation selectors and the byte order mark.
 *
 * @param[in] codepoint Unicode code point.
 *
 * @return True if the code point shall be skipped, otherwise false.
 */
static bool isInvisible(uint32_t codepoint)
{
    return (((codepoint >= 0x007FU) && (codepoint <= 0x009FU)) || ((codepoint >= 0x200BU) && (codepoint <= 0x200FU)) ||
            (0x2060U == codepoint) || ((codepoint >= 0xFE00U) && (codepoint <= 0xFE0FU)) || (0xFEFFU == codepoint));
}

/**
 * Decode and validate one single-byte or multi-byte sequence.
 *
 * @param[in]  str       NUL terminated string.
 * @param[in]  idx       Index of the lead byte, which is not NUL.
 * @param[out] codepoint Decoded code point.
 * @param[out] length    Length of the sequence in bytes.
 *
 * @return True if the sequence is valid, otherwise false.
 */
static bool decodeSequence(const char* str, size_t idx, uint32_t& codepoint, size_t& length)
{
    bool          isValid  = true;
    const uint8_t lead     = static_cast<uint8_t>(str[idx]);
    size_t        numCont  = 0U;
    uint32_t      minValue = 0U;
    uint32_t      value    = 0U;

    if (lead < 0x80U)
    {
        value = lead;
    }
    else if ((lead >= 0xC2U) && (lead <= 0xDFU))
    {
        numCont  = 1U;
        minValue = 0x80U;
        value    = lead & 0x1FU;
    }
    else if ((lead >= 0xE0U) && (lead <= 0xEFU))
    {
        numCont  = 2U;
        minValue = 0x800U;
        value    = lead & 0x0FU;
    }
    else if ((lead >= 0xF0U) && (lead <= 0xF4U))
    {
        numCont  = 3U;
        minValue = 0x10000U;
        value    = lead & 0x07U;
    }
    else
    {
        /* Stray continuation byte, overlong lead (C0, C1) or invalid lead. */
        isValid = false;
    }

    for (size_t i = 1U; (true == isValid) && (i <= numCont); ++i)
    {
        /* A NUL byte is never a continuation byte, therefore never read beyond it. */
        const uint8_t cont = static_cast<uint8_t>(str[idx + i]);

        if (0x80U != (cont & 0xC0U))
        {
            isValid = false;
        }
        else
        {
            value = (value << 6U) | (cont & 0x3FU);
        }
    }

    if (true == isValid)
    {
        if ((value < minValue) || (value > 0x10FFFFU) || ((value >= 0xD800U) && (value <= 0xDFFFU)))
        {
            isValid = false;
        }
        else
        {
            codepoint = value;
            length    = numCont + 1U;
        }
    }

    return isValid;
}
