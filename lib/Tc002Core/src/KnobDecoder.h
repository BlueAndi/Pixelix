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
 * @file   KnobDecoder.h
 * @brief  Knob decoder of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef KNOB_DECODER_H
#define KNOB_DECODER_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Decodes the state codes of the knob driver (evdev ABS_X) to rotation steps.
 */
class KnobDecoder
{
public:

    /** State code which starts a clockwise detent. */
    static constexpr int32_t CW_START  = 8;

    /** State code which completes a clockwise detent. */
    static constexpr int32_t CW_STOP   = 1;

    /** State code which starts a counter clockwise detent. */
    static constexpr int32_t CCW_START = 13;

    /** State code which completes a counter clockwise detent. */
    static constexpr int32_t CCW_STOP  = 11;

    /**
     * Constructs the decoder.
     *
     * @param[in] invert Swap the rotation direction.
     */
    explicit KnobDecoder(bool invert = false);

    /**
     * Destroys the decoder.
     */
    ~KnobDecoder()
    {
    }

    /**
     * Feed the decoder with the next state code.
     *
     * @param[in] absValue State code
     *
     * @return +1 for a clockwise step, -1 for a counter clockwise step, otherwise 0.
     */
    int8_t update(int32_t absValue);

    /**
     * Forget the previous state code, e.g. after input events were lost.
     */
    void reset()
    {
        m_lastValue = 0;
    }

private:

    bool    m_invert;    /**< Swap the rotation direction. */
    int32_t m_lastValue; /**< Previous state code. */

    KnobDecoder(const KnobDecoder& decoder);
    KnobDecoder& operator=(const KnobDecoder& decoder);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* KNOB_DECODER_H */

/** @} */
