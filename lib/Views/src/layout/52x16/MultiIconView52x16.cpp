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
 * @file   MultiIconView52x16.cpp
 * @brief  View with multiple icons for 52x16 LED matrix
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "MultiIconView52x16.h"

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

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/******************************************************************************
 * Public Methods
 *****************************************************************************/

MultiIconView52x16::MultiIconView52x16() :
    IMultiIconView(),
    m_bitmapWidgets{
        { 0U, 0U, 0, 0 },
        { 0U, 0U, 0, 0 },
        { 0U, 0U, 0, 0 },
        { 0U, 0U, 0, 0 }
    }
{
    uint8_t slot = 0U;

    while (MAX_ICON_SLOTS > slot)
    {
        m_bitmapWidgets[slot].setHorizontalAlignment(Alignment::Horizontal::HORIZONTAL_CENTER);
        m_bitmapWidgets[slot].setVerticalAlignment(Alignment::Vertical::VERTICAL_CENTER);

        ++slot;
    }
}

void MultiIconView52x16::update(YAGfx& gfx)
{
    uint8_t idx = 0U;

    gfx.fillScreen(ColorDef::BLACK);

    while (MAX_ICON_SLOTS > idx)
    {
        m_bitmapWidgets[idx].update(gfx);
        ++idx;
    }
}

bool MultiIconView52x16::loadIcon(uint8_t slotId, const String& filename, FS& fs)
{
    bool isSuccessful = false;

    if (MAX_ICON_SLOTS <= slotId)
    {
        slotId = 0U;
    }

    isSuccessful = m_bitmapWidgets[slotId].load(filename, fs);

    if (true == isSuccessful)
    {
        reorder();
    }

    return isSuccessful;
}

void MultiIconView52x16::clearIcon(uint8_t slotId)
{
    if (MAX_ICON_SLOTS <= slotId)
    {
        slotId = 0U;
    }

    m_bitmapWidgets[slotId].clear(ColorDef::BLACK);
    reorder();
}

bool MultiIconView52x16::isIconSlotEmpty(uint8_t slotId) const
{
    if (MAX_ICON_SLOTS <= slotId)
    {
        slotId = 0U;
    }

    return m_bitmapWidgets[slotId].isEmpty();
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

uint8_t MultiIconView52x16::getActiveIconSlots()
{
    uint8_t cnt = 0U;
    uint8_t idx = 0U;

    while (MAX_ICON_SLOTS > idx)
    {
        BitmapWidget& bitmapWidget = m_bitmapWidgets[idx];

        if (false == bitmapWidget.isEmpty())
        {
            ++cnt;
        }

        ++idx;
    }

    return cnt;
}

void MultiIconView52x16::reorder()
{
    uint8_t cnt = getActiveIconSlots();

    switch (cnt)
    {
    case 0U:
        /* Nothing to do. */
        break;

    case 1U:
        /*      +-------------------------------+
         *      |               0               |
         *      +-------------------------------+
         */
        applyLayout(cnt);
        break;

    case 2U:
        /*      +---------------+---------------+
         *      |       0       |       1       |
         *      +---------------+---------------+
         */
        applyLayout(cnt);
        break;

    case 3U:
        /*      +-------+-------+-------+
         *      |   0   |   1   |   2   |
         *      +-------+-------+-------+
         */
        applyLayout(cnt);
        break;

    case 4U:
        /*      +-----+-----+-----+-----+
         *      |  0  |  1  |  2  |  3  |
         *      +-----+-----+-----+-----+
         */
        applyLayout(cnt);
        break;

    default:
        break;
    }
}

void MultiIconView52x16::applyLayout(uint8_t count)
{
    uint8_t cnt = 0U;
    uint8_t idx = 0U;

    while ((MAX_ICON_SLOTS > idx) && (count > cnt))
    {
        BitmapWidget& bitmapWidget = m_bitmapWidgets[idx];

        if (false == bitmapWidget.isEmpty())
        {
            const uint16_t xStart = (static_cast<uint16_t>(cnt) * CONFIG_LED_MATRIX_WIDTH) / count;
            const uint16_t xEnd   = (static_cast<uint16_t>(cnt + 1U) * CONFIG_LED_MATRIX_WIDTH) / count;

            bitmapWidget.move(static_cast<int16_t>(xStart), 0);
            bitmapWidget.setWidth(xEnd - xStart);
            bitmapWidget.setHeight(CONFIG_LED_MATRIX_HEIGHT);

            ++cnt;
        }

        ++idx;
    }
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
