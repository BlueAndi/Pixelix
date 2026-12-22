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
 * @file   IconTextView64x64.h
 * @brief  View with icon and text for 64x64 LED matrix
 * @author Andreas Merkle <web@blue-andi.de>
 * @addtogroup PLUGIN
 *
 * @{
 */

#ifndef ICON_TEXT_VIEW_64x64_H
#define ICON_TEXT_VIEW_64x64_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <YAGfx.h>
#include <Fonts.h>
#include <BitmapWidget.h>
#include <TextWidget.h>
#include <ScrollableView.hpp>
#include <Util.h>
#include <FileSystem.h>

#include "../../interface/IIconTextView.h"
#include "ViewConfig.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * View for 64x64 LED matrix with a icon and text.
 * If no icon is displayed, the text uses the full height of the display.
 *
 * +-----------------------------------------------------------------+
 * |                                                                 |
 * |                                                                 |
 * |                                                                 |
 * |                          Icon                                   |
 * |                          64x32                                  |
 * |                                                                 |
 * |                                                                 |
 * |                                                                 |
 * +-----------------------------------------------------------------+
 * |                                                                 |
 * |                                                                 |
 * |                                                                 |
 * |                          Text                                   |
 * |                          64x32                                  |
 * |                                                                 |
 * |                                                                 |
 * |                                                                 |
 * +-----------------------------------------------------------------+
 */
class IconTextView64x64 : public IIconTextView, public ScrollableView
{
public:

    /**
     * Construct the view.
     */
    IconTextView64x64() :
        IIconTextView(),
        ScrollableView(CONFIG_LED_MATRIX_WIDTH, CONFIG_LED_MATRIX_HEIGHT),
        m_fontType(Fonts::FONT_TYPE_DEFAULT),
        m_bitmapWidget(BITMAP_WIDTH, BITMAP_HEIGHT, BITMAP_X, BITMAP_Y),
        m_textWidget(TEXT_WIDTH, TEXT_HEIGHT_FULL, TEXT_X, TEXT_Y_FULL), /* Use full height. */
        m_isIconVisible(false),
        m_isTextVisible(false),
        m_isIconScrolling(false)
    {
        applyScrollLayout();

        m_bitmapWidget.setHorizontalAlignment(Alignment::Horizontal::HORIZONTAL_CENTER);
        m_bitmapWidget.setVerticalAlignment(Alignment::Vertical::VERTICAL_CENTER);
    }

    /**
     * Destroy the view.
     */
    virtual ~IconTextView64x64()
    {
    }

    /**
     * Initialize view, which will prepare the widgets and the default values.
     *
     * @param[in] width     Display width in pixel.
     * @param[in] height    Display height in pixel.
     */
    void init(uint16_t width, uint16_t height) override
    {
        UTIL_NOT_USED(width);
        UTIL_NOT_USED(height);

        m_textWidget.setBrush(ViewConfig::getInstance().getBrush());
    }

    /**
     * Get font type.
     *
     * @return The font type the view uses.
     */
    Fonts::FontType getFontType() const override
    {
        return m_fontType;
    }

    /**
     * Set font type.
     *
     * @param[in] fontType  The font type which the view shall use.
     */
    void setFontType(Fonts::FontType fontType) override
    {
        m_fontType = fontType;
        m_textWidget.setFont(Fonts::getFontByType(m_fontType));
    }

    /**
     * Update the underlying canvas.
     *
     * @param[in] gfx   Graphic functionality to draw on the underlying canvas.
     */
    void update(YAGfx& gfx) override
    {
        gfx.fillScreen(ColorDef::BLACK);

        /* If the icon is not part of the scrolling content, it is drawn by
         * the view itself.
         */
        if (false == isIconInScrollContent())
        {
            m_bitmapWidget.update(gfx);
        }

        ScrollableView::update(gfx, m_textWidget);
    }

    /**
     * Get scrolling informations of the shown text.
     *
     * @param[out] isScrollingEnabled   Is scrolling enabled or not?
     * @param[out] scrollingCnt         How often was the text complete scrolled over the display?
     *
     * @return If scroll information is ready, it will return true otherwise false.
     */
    bool getScrollInfo(bool& isScrollingEnabled, uint32_t& scrollingCnt) const
    {
        bool isAvailable = false;

        /* Without a visible text the text widget is not part of the scrolling
         * content, see applyScrollLayout(). Therefore it is never painted and
         * a pending text transition would never finish. Nothing scrolls in
         * this case, which is reported right away.
         */
        if (false == m_isTextVisible)
        {
            isScrollingEnabled = false;
            scrollingCnt       = 0U;
            isAvailable        = true;
        }
        else
        {
            isAvailable = ScrollableView::getScrollInfo(m_textWidget, isScrollingEnabled, scrollingCnt);
        }

        return isAvailable;
    }

    /**
     * Does the icon scroll together with the text?
     *
     * @return If the icon scrolls together with the text, it will return true otherwise false.
     */
    bool isIconScrolling() const override
    {
        return m_isIconScrolling;
    }

    /**
     * Set whether the icon scrolls together with the text or whether only the
     * text scrolls inside its own area.
     *
     * @param[in] isScrolling   Scroll the icon together with the text (true) or not (false).
     */
    void setIconScrolling(bool isScrolling) override
    {
        if (m_isIconScrolling != isScrolling)
        {
            m_isIconScrolling = isScrolling;

            applyScrollLayout();
        }
    }

    /**
     * Get text (non-formatted).
     *
     * @return Text
     */
    String getText() const override
    {
        return m_textWidget.getStr();
    }

    /**
     * Get text (formatted).
     *
     * @return Text
     */
    String getFormatText() const override
    {
        return m_textWidget.getFormatStr();
    }

    /**
     * Set text (formatted).
     *
     * @param[in] formatText    Formatted text to show.
     */
    void setFormatText(const String& formatText) override
    {
        const bool isTextVisible = (false == formatText.isEmpty());

        /* Without a visible text the text widget is not painted, see
         * applyScrollLayout(). A text change to an empty text would therefore
         * never be processed and the old text would stay the current one. The
         * next text would then fade the old, invisible text out first, which
         * shows it again for a moment. Clear the text widget instead, so the
         * next text fades in directly.
         */
        if (false == isTextVisible)
        {
            m_textWidget.clear();
        }
        else
        {
            m_textWidget.setFormatStr(formatText);
        }

        /* Whether a text is shown decides about the layout, therefore it must
         * be tracked like the icon is.
         */
        if (m_isTextVisible != isTextVisible)
        {
            m_isTextVisible = isTextVisible;

            applyScrollLayout();
        }
    }

    /**
     * Load icon image from filesystem.
     *
     * @param[in] filename  Image filename
     * @param[in] fs        Filesystem instance (optional, default is standard filesystem)
     *
     * @return If successul, it will return true otherwise false.
     */
    bool loadIcon(const String& filename, FS& fs = FILESYSTEM) override;

    /**
     * Clear icon.
     */
    void clearIcon() override
    {
        m_bitmapWidget.clear(ColorDef::BLACK);

        if (true == m_isIconVisible)
        {
            m_isIconVisible = false;

            applyScrollLayout();
        }
    }

protected:

    /**
     * Bitmap size in pixels.
     */
    static const uint16_t BITMAP_SIZE      = CONFIG_LED_MATRIX_HEIGHT / 2U;

    /**
     * Bitmap width in pixels.
     */
    static const uint16_t BITMAP_WIDTH     = BITMAP_SIZE;

    /**
     * Bitmap height in pixels.
     */
    static const uint16_t BITMAP_HEIGHT    = BITMAP_SIZE;

    /**
     * Bitmap widget x-coordinate in pixels.
     * Center aligned.
     */
    static const int16_t BITMAP_X          = (CONFIG_LED_MATRIX_WIDTH - BITMAP_WIDTH) / 2;

    /**
     * Bitmap widget y-coordinate in pixels.
     * Top aligned.
     */
    static const int16_t BITMAP_Y          = 0;

    /**
     * Text width in pixels.
     */
    static const uint16_t TEXT_WIDTH       = CONFIG_LED_MATRIX_WIDTH;

    /**
     * Text height in pixels, applied if bitmap is displayed.
     */
    static const uint16_t TEXT_HEIGHT      = CONFIG_LED_MATRIX_HEIGHT - BITMAP_HEIGHT;

    /**
     * Text height in pixels, applied if no bitmap is displayed.
     */
    static const uint16_t TEXT_HEIGHT_FULL = CONFIG_LED_MATRIX_HEIGHT;

    /**
     * Text widget x-coordinate in pixels.
     * Left aligned.
     */
    static const int16_t TEXT_X            = 0;

    /**
     * Text widget y-coordinate in pixels, applied if bitmap is displayed.
     * Top aligned, below bitmap.
     */
    static const int16_t TEXT_Y            = BITMAP_HEIGHT;

    /**
     * Text widget y-coordinate in pixels, applied if no bitmap is displayed.
     * Top aligned, below bitmap.
     */
    static const int16_t TEXT_Y_FULL       = 0;

    Fonts::FontType      m_fontType;        /**< Font type which shall be used if there is no conflict with the layout. */
    BitmapWidget         m_bitmapWidget;    /**< Bitmap widget used to show a icon. */
    TextWidget           m_textWidget;      /**< Text widget used to show some text. */
    bool                 m_isIconVisible;   /**< Is a icon shown or does the text use the full height? */
    bool                 m_isTextVisible;   /**< Is a text shown or does the icon use the whole display? */
    bool                 m_isIconScrolling; /**< Shall the icon scroll together with the text? */

    /**
     * Is the icon part of the scrolling content?
     *
     * Without a text there is nothing the icon could scroll along with,
     * therefore it is drawn by the view itself in this case.
     *
     * @return If the icon is part of the scrolling content, it will return true otherwise false.
     */
    bool isIconInScrollContent() const
    {
        return (true == m_isIconScrolling) && (true == m_isTextVisible);
    }

    /**
     * Apply the layout of the scrolling content. It depends on whether a icon
     * is shown and whether the icon shall scroll together with the text.
     *
     * Note, in this layout the icon is placed above the text.
     */
    void applyScrollLayout()
    {
        /* Without a text the icon gets the whole display. It is never scaled,
         * only centered in its widget, see BitmapWidget.
         */
        if (false == m_isTextVisible)
        {
            m_bitmapWidget.setWidth(CONFIG_LED_MATRIX_WIDTH);
            m_bitmapWidget.setHeight(CONFIG_LED_MATRIX_HEIGHT);
            m_bitmapWidget.move(0, 0);

            /* Nothing scrolls, but the scroll layout is applied anyway. The
             * user of the view waits for the scroll information.
             */
            ScrollableView::beginScrollLayout(0, 0, CONFIG_LED_MATRIX_WIDTH, CONFIG_LED_MATRIX_HEIGHT);
        }
        else
        {
            const uint16_t textHeight = (true == m_isIconVisible) ? TEXT_HEIGHT : TEXT_HEIGHT_FULL;
            const int16_t  textY      = (true == m_isIconVisible) ? TEXT_Y : TEXT_Y_FULL;

            m_bitmapWidget.setWidth(BITMAP_WIDTH);
            m_bitmapWidget.setHeight(BITMAP_HEIGHT);
            m_bitmapWidget.move(BITMAP_X, BITMAP_Y);
            m_textWidget.setHeight(textHeight);

            if (true == m_isIconScrolling)
            {
                /* Icon and text scroll together, therefore both are part of the
                 * scrolling content, which spans the whole view.
                 */
                ScrollableView::beginScrollLayout(0, 0, CONFIG_LED_MATRIX_WIDTH, CONFIG_LED_MATRIX_HEIGHT);

                m_textWidget.move(TEXT_X, textY);

                addScrollableWidget(m_bitmapWidget);
                addScrollableWidget(m_textWidget);
            }
            else
            {
                /* Only the text scrolls, therefore the scrolling content is limited
                 * to the text area. This keeps the text away from the icon.
                 */
                ScrollableView::beginScrollLayout(TEXT_X, textY, TEXT_WIDTH, textHeight);

                m_textWidget.move(0, 0);

                addScrollableWidget(m_textWidget);
            }
        }
    }

private:

    IconTextView64x64(const IconTextView64x64& other);
    IconTextView64x64& operator=(const IconTextView64x64& other);
};

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* ICON_TEXT_VIEW_64x64_H */

/** @} */
