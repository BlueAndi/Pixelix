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
 * @file   FrameEncoder.cpp
 * @brief  Frame encoder of the Ulanzi TC002 LED matrix
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "FrameEncoder.h"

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

uint8_t FrameEncoder::mapLevel(uint8_t value)
{
    uint8_t result = 0U;

    if (0U != value)
    {
        result = static_cast<uint8_t>(50U + (static_cast<uint32_t>(value - 1U) * 205U) / 254U);
    }

    return result;
}

void FrameEncoder::encode(const YAGfxBitmap& bitmap, uint8_t brightness, uint8_t* frame)
{
    const uint16_t width  = (Tc002Frame::WIDTH < bitmap.getWidth()) ? Tc002Frame::WIDTH : bitmap.getWidth();
    const uint16_t height = (Tc002Frame::HEIGHT < bitmap.getHeight()) ? Tc002Frame::HEIGHT : bitmap.getHeight();

    if (nullptr != frame)
    {
        memset(frame, 0, Tc002Frame::FRAME_SIZE);

        for (uint16_t y = 0U; y < height; ++y)
        {
            for (uint16_t x = 0U; x < width; ++x)
            {
                const Color&   color  = bitmap.getColor(static_cast<int16_t>(x), static_cast<int16_t>(y));
                const size_t   offset = (static_cast<size_t>(y) * Tc002Frame::ROW_SIZE) + (static_cast<size_t>(x) * 3U);
                const uint32_t red    = color.getRed();
                const uint32_t green  = color.getGreen();
                const uint32_t blue   = color.getBlue();

                frame[offset + 0U]    = mapLevel(static_cast<uint8_t>((red * brightness) / 255U));
                frame[offset + 1U]    = mapLevel(static_cast<uint8_t>((green * brightness) / 255U));
                frame[offset + 2U]    = mapLevel(static_cast<uint8_t>((blue * brightness) / 255U));
            }
        }
    }
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/
