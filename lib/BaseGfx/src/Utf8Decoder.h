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
 * @file   Utf8Decoder.h
 * @brief  Validating UTF-8 decoder
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup GFX
 *
 * @{
 */

#ifndef UTF8_DECODER_H
#define UTF8_DECODER_H

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <stddef.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Validating UTF-8 decoder. It never reads beyond the terminating NUL.
 */
namespace Utf8Decoder
{

/** Unicode replacement character, returned for every invalid sequence. */
static const uint32_t REPLACEMENT_CHARACTER = 0xFFFDU;

/**
 * Decode the next code point of a NUL terminated UTF-8 string.
 *
 * Control characters below U+0020 are skipped, except the line feed.
 * Invisible characters without width are skipped as well: U+007F-U+009F,
 * U+200B-U+200F, U+2060, U+FE00-U+FE0F and U+FEFF (byte order mark).
 * An invalid sequence (bad lead byte, truncated, bad continuation byte,
 * overlong form, surrogate, value above U+10FFFF) yields the replacement
 * character and advances by exactly one byte.
 *
 * @param[in]     str       NUL terminated string. May be nullptr.
 * @param[in,out] idx       Byte index where to start. Advanced past the decoded character.
 * @param[out]    codepoint Decoded code point. Only valid if true is returned.
 *
 * @return True if a code point was decoded, false if the end of the string was reached.
 */
extern bool next(const char* str, size_t& idx, uint32_t& codepoint);

} /* namespace Utf8Decoder */

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* UTF8_DECODER_H */

/** @} */
