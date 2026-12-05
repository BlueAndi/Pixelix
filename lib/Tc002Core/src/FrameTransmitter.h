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
 * @file   FrameTransmitter.h
 * @brief  Frame transmitter of the Ulanzi TC002 LED matrix
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef FRAME_TRANSMITTER_H
#define FRAME_TRANSMITTER_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include "Tc002Io.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Transmits encoded frames to the LED driver via SPI with latch handshake.
 */
class FrameTransmitter
{
public:

    /** Minimum time between the start of two transmissions in ms. */
    static constexpr uint32_t MIN_FRAME_INTERVAL_MS = 15U;

    /**
     * Constructs the transmitter.
     *
     * @param[in] latch Latch output
     * @param[in] spi   SPI output
     * @param[in] delay Time source
     */
    FrameTransmitter(IGpioOut& latch, ISpiOut& spi, IDelay& delay);

    /**
     * Destroys the transmitter.
     */
    ~FrameTransmitter()
    {
    }

    /**
     * Transmit a frame of Tc002Frame::FRAME_SIZE bytes. It waits until the
     * minimum frame interval has passed since the previous transmission started.
     *
     * @param[in] frame Frame to transmit
     *
     * @return If the SPI transfer succeeded, it returns true otherwise false.
     */
    bool transmit(const uint8_t* frame);

    /**
     * Stop the transmission and leave the latch high.
     */
    void stop();

private:

    IGpioOut& m_latch;     /**< Latch output. */
    ISpiOut&  m_spi;       /**< SPI output. */
    IDelay&   m_delay;     /**< Time source. */
    uint32_t  m_lastStart; /**< Start time of the previous transmission in ms. */
    bool      m_hasLast;   /**< Is there a previous transmission? */

    FrameTransmitter();
    FrameTransmitter(const FrameTransmitter& transmitter);
    FrameTransmitter& operator=(const FrameTransmitter& transmitter);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* FRAME_TRANSMITTER_H */

/** @} */
