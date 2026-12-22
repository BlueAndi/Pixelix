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
 * @file   FrameEncoder.h
 * @brief  Frame encoder of the Ulanzi TC002 LED matrix
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef FRAME_ENCODER_H
#define FRAME_ENCODER_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <stddef.h>
#include <YAGfxBitmap.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/** Geometry of the TC002 frame. Every pixel uses 3 bytes (R, G, B), every row is padded to ROW_SIZE bytes. */
namespace Tc002Frame
{
/** Display width in pixels. */
constexpr uint16_t WIDTH    = 52U;

/** Display height in pixels. */
constexpr uint16_t HEIGHT   = 16U;

/** Size of one frame row in bytes, including padding. */
constexpr size_t ROW_SIZE   = 192U;

/** Size of the whole frame in bytes. */
constexpr size_t FRAME_SIZE = 3072U;
} // namespace Tc002Frame

/**
 * Encodes a bitmap to the frame format of the TC002 LED driver.
 */
class FrameEncoder
{
public:

    /**
     * Map a channel value to the level curve of the LED driver:
     * 0 stays 0, otherwise 50 + (value - 1) * 205 / 254.
     *
     * @param[in] value Channel value
     *
     * @return Mapped channel value
     */
    static uint8_t mapLevel(uint8_t value);

    /**
     * Encode a bitmap to a frame. Pixels outside of the bitmap are black.
     *
     * @param[in]   bitmap      Source bitmap
     * @param[in]   brightness  Brightness [0; 255]
     * @param[out]  frame       Frame buffer of Tc002Frame::FRAME_SIZE bytes
     */
    static void encode(const YAGfxBitmap& bitmap, uint8_t brightness, uint8_t* frame);

private:

    FrameEncoder();
    ~FrameEncoder();
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* FRAME_ENCODER_H */

/** @} */
