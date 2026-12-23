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
 * @file   BaseGfxText.hpp
 * @brief  Base GFX text
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup GFX
 *
 * @{
 */

#ifndef BASE_GFX_TEXT_HPP
#define BASE_GFX_TEXT_HPP

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include "BaseGfx.hpp"
#include "BaseFont.hpp"
#include "BaseGfxBrush.hpp"
#include "Utf8Decoder.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * The BaseGfxText class provides generic text handling, based on the configured
 * font.
 *
 * Features:
 * - Provides a text cursor
 * - Text wrap around
 */
template < typename TColor >
class BaseGfxText
{
public:

    /**
     * Constructs a base text object, without graphical font representation.
     * Note, until no Unicode font is assigned, it can not draw any character.
     */
    BaseGfxText() :
        m_cursorX(0),
        m_cursorY(0),
        m_solidBrush(),
        m_brush(&m_solidBrush),
        m_isTextWrapEnabled(false),
        m_font()
    {
    }

    /**
     * Constructs a text object by copy.
     *
     * @param[in] text  Base text, which to copy.
     */
    BaseGfxText(const BaseGfxText& text) :
        m_cursorX(text.m_cursorX),
        m_cursorY(text.m_cursorY),
        m_solidBrush(text.m_solidBrush),
        m_brush(&m_solidBrush),
        m_isTextWrapEnabled(text.m_isTextWrapEnabled),
        m_font(text.m_font)
    {
    }

    /**
     * Constructs a base text with the given font.
     *
     * @param[in] font  Font
     * @param[in] brush Text color brush
     */
    BaseGfxText(const BaseFont<TColor>& font, BaseGfxBrush<TColor>& brush) :
        m_cursorX(0),
        m_cursorY(0),
        m_solidBrush(),
        m_brush(&brush),
        m_isTextWrapEnabled(false),
        m_font(font)
    {
    }

    /**
     * Destroys the base text.
     */
    ~BaseGfxText()
    {
    }

    /**
     * Assigns a base text.
     *
     * @param[in] text  Source base text which to assign.
     *
     * @return The base gfx text object.
     */
    BaseGfxText& operator=(const BaseGfxText<TColor>& text)
    {
        if (&text != this)
        {
            m_cursorX           = text.m_cursorX;
            m_cursorY           = text.m_cursorY;
            m_solidBrush        = text.m_solidBrush;
            m_brush             = text.m_brush;
            m_isTextWrapEnabled = text.m_isTextWrapEnabled;
            m_font              = text.m_font;
        }

        return *this;
    }

    /**
     * Get cursor position.
     *
     * @param[out] x x-coordinate
     * @param[out] y y-coordinate
     */
    void getTextCursorPos(int16_t& x, int16_t& y) const
    {
        x = m_cursorX;
        y = m_cursorY;
    }

    /**
     * Get cursor x-position.
     *
     * @return Cursor x-position
     */
    int16_t getTextCursorPosX() const
    {
        return m_cursorX;
    }

    /**
     * Get cursor y-position.
     *
     * @return Cursor y-position
     */
    int16_t getTextCursorPosY() const
    {
        return m_cursorY;
    }

    /**
     * Move text cursor to position.
     * It is allowed to set it outside the display border.
     *
     * @param[in] x x-coordinate
     * @param[in] y y-coordinate
     */
    void setTextCursorPos(int16_t x, int16_t y)
    {
        m_cursorX = x;
        m_cursorY = y;
    }

    /**
     * Set cursor x-position.
     *
     * @param[in] x Cursor x-position
     */
    void setTextCursorPosX(int16_t x)
    {
        m_cursorX = x;
    }

    /**
     * Set cursor y-position.
     *
     * @param[in] y Cursor y-position
     */
    void setTextCursorPosY(int16_t y)
    {
        m_cursorY = y;
    }

    /**
     * Get brush used to draw text.
     *
     * @return Brush used to draw text.
     */
    BaseGfxBrush<TColor>& getBrush()
    {
        return *m_brush;
    }

    /**
     * Set brush used to draw text.
     *
     * @param[in] brush Brush used to draw text.
     */
    void setBrush(BaseGfxBrush<TColor>& brush)
    {
        m_brush = &brush;
    }

    /**
     * Is text wrap around enabled?
     *
     * @return If text wrap around is enabled, it will return true otherwise false.
     */
    bool isTextWrapEnabled() const
    {
        return m_isTextWrapEnabled;
    }

    /**
     * Set text wrap around behaviour.
     * If enabled and a character will not fit into the current line, it will
     * continue in the next line. Otherwise the text will be cut at the
     * end of the current line.
     *
     * If the text is larger than the whole display can show, there will be no
     * automatic scrolling. The application shall consider this by itself.
     *
     * @param[in] isEnabled Enable (true) wrap around or disable (false) it
     */
    void setTextWrap(bool isEnabled)
    {
        m_isTextWrapEnabled = isEnabled;
    }

    /**
     * Get font.
     *
     * @return Font which is used.
     */
    BaseFont<TColor>& getFont()
    {
        return m_font;
    }

    /**
     * Get font.
     *
     * @return Font which is used.
     */
    const BaseFont<TColor>& getFont() const
    {
        return m_font;
    }

    /**
     * Set font.
     *
     * @param[in] font  New font to set.
     */
    void setFont(const BaseFont<TColor>& font)
    {
        m_font = font;
    }

    /**
     * Get bounding box of text.
     *
     * It considers text wrap around, based on the given max. line width.
     * It doesn't consider the current text cursor position.
     *
     * If the wrap around is enabled and the text is long, it may happen that
     * the bounding box is larger than the display height. Its in the
     * responsibility of the caller to consider this.
     *
     * @param[in]   maxLineWidth    Max. line width in pixel, necessary to consider text wrap around.
     * @param[in]   text            Text in UTF-8
     * @param[out]  boxWidth        Bounding box width in pixel
     * @param[out]  boxHeight       Bounding box height in pixel
     *
     * @return If successful, it will return true otherwise false.
     */
    bool getTextBoundingBox(uint16_t maxLineWidth, const char* text, uint16_t& boxWidth, uint16_t& boxHeight) const
    {
        bool status = false;

        if ((nullptr != text) &&
            (nullptr != m_font.getUnicodeFont()))
        {
            size_t   idx              = 0U;
            uint16_t lineWidth        = 0U;
            uint32_t codepoint        = 0U;
            bool     isFirstCharDrawn = false;

            boxWidth                  = 0U;
            boxHeight                 = 0U;

            while (true == Utf8Decoder::next(text, idx, codepoint))
            {
                uint16_t charWidth  = 0U;
                uint16_t charHeight = 0U;

                if (static_cast<uint32_t>('\n') == codepoint)
                {
                    if (boxWidth < lineWidth)
                    {
                        boxWidth = lineWidth;
                    }

                    lineWidth  = 0U;
                    boxHeight += m_font.getHeight();
                }
                else if (true == m_font.getCharBoundingBox(codepoint, charWidth, charHeight))
                {
                    /* The height of the first line is considered with its first character. */
                    if (false == isFirstCharDrawn)
                    {
                        boxHeight        += charHeight;
                        isFirstCharDrawn  = true;
                    }

                    /* If text wrap around is enabled and the character is clipping,
                     * jump to the next line.
                     */
                    if (true == m_isTextWrapEnabled)
                    {
                        if (maxLineWidth < (lineWidth + charWidth))
                        {
                            if (boxWidth < lineWidth)
                            {
                                boxWidth = lineWidth;
                            }

                            lineWidth  = 0U;
                            boxHeight += charHeight;
                        }
                    }

                    lineWidth += charWidth;
                }
                else
                {
                    ;
                }
            }

            if (boxWidth < lineWidth)
            {
                boxWidth = lineWidth;
            }

            status = true;
        }

        return status;
    }

    /**
     * Draw single character at current cursor position. The cursor is
     * automatically moved to the new position. Wrap around handling is
     * performed if configured.
     *
     * A newline will place the cursor on the begin of the next line.
     *
     * @param[in] gfx       Graphics interface
     * @param[in] codepoint Unicode code point of the character which to draw
     */
    void drawChar(BaseGfx<TColor>& gfx, uint32_t codepoint)
    {
        if (nullptr != m_font.getUnicodeFont())
        {
            /* If text wrap around is enabled and the character is clipping,
             * jump to the next line.
             */
            if (true == m_isTextWrapEnabled)
            {
                uint16_t charBoxWidth  = 0U;
                uint16_t charBoxHeight = 0U;

                if (true == m_font.getCharBoundingBox(codepoint, charBoxWidth, charBoxHeight))
                {
                    if (gfx.getWidth() < (m_cursorX + charBoxWidth))
                    {
                        m_cursorX  = 0;
                        m_cursorY += charBoxHeight;
                    }
                }
            }

            m_font.drawChar(gfx, m_cursorX, m_cursorY, codepoint, *m_brush);
        }
    }

    /**
     * Draw a text at given cursor position.
     *
     * @param[in] gfx   Graphics interface
     * @param[in] text  Text in UTF-8 which to draw
     */
    void drawText(BaseGfx<TColor>& gfx, const char* text)
    {
        size_t   idx       = 0U;
        uint32_t codepoint = 0U;

        if (nullptr == m_font.getUnicodeFont())
        {
            return;
        }

        while (true == Utf8Decoder::next(text, idx, codepoint))
        {
            drawChar(gfx, codepoint);
        }
    }

private:

    int16_t                   m_cursorX;           /**< Cursor x-coordinate */
    int16_t                   m_cursorY;           /**< Cursor y-coordinate */
    BaseGfxSolidBrush<TColor> m_solidBrush;        /**< Solid text color brush. */
    BaseGfxBrush<TColor>*     m_brush;             /**< Current text color brush. */
    bool                      m_isTextWrapEnabled; /**< Is text wrap around enabled or not? */
    BaseFont<TColor>          m_font;              /**< The graphical font, which to use. */
};

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* BASE_GFX_TEXT_HPP */

/** @} */