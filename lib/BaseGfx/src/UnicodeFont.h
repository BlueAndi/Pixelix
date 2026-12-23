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
 * @file   UnicodeFont.h
 * @brief  Unicode bitmap font
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup GFX
 *
 * @{
 */

#ifndef UNICODE_FONT_H
#define UNICODE_FONT_H

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>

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
 * Glyph of a bitmap font. Corresponds to the glyph structure of
 * Adafruit_GFX (1.1 and later).
 *
 * The layout and the name are the same as in Adafruit_GFX and TFT_eSPI. A
 * translation unit which includes this header and TFT_eSPI with LOAD_GFXFF
 * would define the type twice. Today no environment defines LOAD_GFXFF.
 */
typedef struct
{
    uint16_t bitmapOffset; /**< Offset of the glyph bitmap in the font bitmap. */
    uint8_t  width;        /**< Bitmap width in pixels. */
    uint8_t  height;       /**< Bitmap height in pixels. */
    uint8_t  xAdvance;     /**< Distance to advance the cursor (x axis). */
    int8_t   xOffset;      /**< X distance from cursor position to upper left corner. */
    int8_t   yOffset;      /**< Y distance from cursor position to upper left corner. */
} GFXglyph;

/**
 * Range of consecutive Unicode code points, which have a glyph.
 */
typedef struct
{
    uint32_t firstCodepoint; /**< First Unicode code point of the range. */
    uint16_t count;          /**< Number of consecutive code points. */
    uint16_t glyphIndex;     /**< Index of the first glyph in glyph[]. */
} FontRange;

/**
 * Unicode bitmap font. Only existing code points have a glyph.
 */
typedef struct
{
    const uint8_t*   bitmap;             /**< Glyph bitmaps, concatenated. */
    const GFXglyph*  glyph;              /**< Glyphs, only existing code points. */
    const FontRange* ranges;             /**< Sorted ascending, non-overlapping. */
    uint16_t         rangeCount;         /**< Number of ranges. */
    uint16_t         fallbackGlyphIndex; /**< Glyph for a missing code point. */
    uint8_t          yAdvance;           /**< Newline distance. */
} UnicodeFont;

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* UNICODE_FONT_H */

/** @} */
