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
 * @file   BaseFont.hpp
 * @brief  Base font
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup GFX
 *
 * @{
 */

#ifndef BASE_FONT_HPP
#define BASE_FONT_HPP

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include "BaseGfx.hpp"
#include "BaseGfxBrush.hpp"
#include "UnicodeFont.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * A graphical font, providing simple single character drawing functionality.
 *
 * @tparam TColor Color type, which is used to draw the characters.
 */
template < typename TColor >
class BaseFont
{
public:

    /**
     * Constructs a font, without graphical representation.
     * Note, until no Unicode font is assigned, it can not draw any character.
     */
    BaseFont() :
        m_unicodeFont(nullptr)
    {
    }

    /**
     * Constructs a font by copy.
     *
     * @param[in] font  Font, which to copy.
     */
    BaseFont(const BaseFont& font) :
        m_unicodeFont(font.m_unicodeFont)
    {
    }

    /**
     * Constructs a font with the given Unicode font.
     *
     * @param[in] font  Unicode font
     */
    BaseFont(const UnicodeFont* font) :
        m_unicodeFont(font)
    {
    }

    /**
     * Destroys the font.
     */
    ~BaseFont()
    {
    }

    /**
     * Assign a font.
     *
     * @param[in] font  Font which to assign
     *
     * @return The font itself.
     */
    BaseFont& operator=(const BaseFont& font)
    {
        if (&font != this)
        {
            m_unicodeFont = font.m_unicodeFont;
        }

        return *this;
    }

    /**
     * Get Unicode font.
     *
     * @return Unicode font
     */
    const UnicodeFont* getUnicodeFont() const
    {
        return m_unicodeFont;
    }

    /**
     * Set Unicode font.
     *
     * @param[in] font  Unicode font
     */
    void setUnicodeFont(const UnicodeFont* font)
    {
        m_unicodeFont = font;
    }

    /**
     * Get font character height.
     * If no Unicode font is set, it will return 0.
     *
     * @return Height in pixels
     */
    uint16_t getHeight() const
    {
        uint16_t height = 0U;

        if (nullptr != m_unicodeFont)
        {
            height = m_unicodeFont->yAdvance;
        }

        return height;
    }

    /**
     * Get a glyph object from the font for the choosen Unicode code point.
     * The code point ranges of the font are searched binary. A code point,
     * which the font doesn't contain, results in the fallback glyph.
     *
     * Line feed and carriage return have no glyph.
     *
     * @param[in] codepoint Unicode code point for what the glyph is requested.
     *
     * @return If a font is set, the glyph will be returned otherwise nullptr.
     */
    const GFXglyph* getGlyph(uint32_t codepoint) const
    {
        const GFXglyph* glyph = nullptr;

        if ((nullptr != m_unicodeFont) &&
            (static_cast<uint32_t>('\n') != codepoint) &&
            (static_cast<uint32_t>('\r') != codepoint))
        {
            uint16_t glyphIndex = m_unicodeFont->fallbackGlyphIndex;
            uint16_t low        = 0U;
            uint16_t high       = m_unicodeFont->rangeCount;
            bool     isFound    = false;

            /* Binary search in the half-open interval [low; high). */
            while ((low < high) && (false == isFound))
            {
                uint16_t         mid   = low + ((high - low) / 2U);
                const FontRange& range = m_unicodeFont->ranges[mid];

                if (range.firstCodepoint > codepoint)
                {
                    high = mid;
                }
                else if ((range.firstCodepoint + range.count) <= codepoint)
                {
                    low = mid + 1U;
                }
                else
                {
                    glyphIndex = range.glyphIndex + static_cast<uint16_t>(codepoint - range.firstCodepoint);
                    isFound    = true;
                }
            }

            glyph = &(m_unicodeFont->glyph[glyphIndex]);
        }

        return glyph;
    }

    /**
     * Get bounding box of single character.
     *
     * @param[in]   codepoint   Unicode code point of the character
     * @param[out]  width       Width in pixel
     * @param[out]  height      Height in pixel
     *
     * @return If character has a glyph, it will return true otherwise false.
     */
    bool getCharBoundingBox(uint32_t codepoint, uint16_t& width, uint16_t& height) const
    {
        bool            status = false;
        const GFXglyph* glyph  = getGlyph(codepoint);

        if (nullptr != glyph)
        {
            width  = glyph->xAdvance;
            height = m_unicodeFont->yAdvance;
            status = true;
        }

        return status;
    }

    /**
     * Draw single character at current cursor position. The cursor is
     * automatically moved to the new position.
     *
     * A newline will place the cursor on the begin of the next line.
     *
     * If text wrap around handling is necessary, this must be done in a
     * higher layer.
     *
     * @param[in]       gfx         Graphics interface
     * @param[in,out]   cursorX     The cursor position x-coordinate.
     * @param[in,out]   cursorY     The cursor position y-coordinate.
     * @param[in]       codepoint   Unicode code point of the character which to draw.
     * @param[in]       brush       Brush to draw the character.
     */
    void drawChar(BaseGfx<TColor>& gfx, int16_t& cursorX, int16_t& cursorY, uint32_t codepoint, const BaseGfxBrush<TColor>& brush)
    {
        if (nullptr == m_unicodeFont)
        {
            return;
        }

        /* Set cursor to next line? */
        if (static_cast<uint32_t>('\n') == codepoint)
        {
            /* Move cursor to begin and one row down. */
            cursorX  = 0;
            cursorY += m_unicodeFont->yAdvance;
        }
        else
        {
            const GFXglyph* glyph = getGlyph(codepoint);

            /* Is character available in the font? Note, carriage return is skipped. */
            if (nullptr != glyph)
            {
                /* Handle character only, if it is really drawn on the screen. */
                if (0 <= (cursorX + glyph->xAdvance))
                {
                    int16_t  x             = 0;
                    int16_t  y             = 0;
                    uint16_t bitmapOffset  = glyph->bitmapOffset;
                    uint8_t  bitmapRowBits = 0U;
                    uint8_t  bitCnt        = 0U;

                    for (y = 0U; y < glyph->height; ++y)
                    {
                        for (x = 0U; x < glyph->width; ++x)
                        {
                            /* Every 8 bit, the bitmap offset must be increased. */
                            if (0U == (bitCnt & 0x07))
                            {
                                bitmapRowBits = m_unicodeFont->bitmap[bitmapOffset];
                                ++bitmapOffset;
                            }
                            ++bitCnt;

                            /* A 1b in the bitmap row bits must be drawn as single pixel. */
                            if (0U != (bitmapRowBits & 0x80U))
                            {
                                int16_t xPos = cursorX + x + glyph->xOffset;
                                int16_t yPos = cursorY + y + glyph->yOffset;

                                gfx.drawPixel(xPos, yPos, brush.getColor(xPos, yPos));
                            }

                            bitmapRowBits <<= 1U;
                        }
                    }
                }

                cursorX += glyph->xAdvance;
            }
            else
            /* Skip character */
            {
                ;
            }
        }
    }

private:

    const UnicodeFont* m_unicodeFont; /**< Current selected Unicode font, glyphs based on Adafruit GFXglyph format. */
};

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* BASE_FONT_HPP */

/** @} */