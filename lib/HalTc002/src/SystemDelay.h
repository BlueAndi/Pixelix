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
 * @file   SystemDelay.h
 * @brief  Linux time source and delay
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef SYSTEM_DELAY_H
#define SYSTEM_DELAY_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <Tc002Io.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Time source and delay, based on the monotonic clock of Linux.
 * It is stateless and therefore usable from any thread.
 */
class SystemDelay : public IDelay
{
public:

    /**
     * Constructs the time source.
     */
    SystemDelay() :
        IDelay()
    {
    }

    /**
     * Destroys the time source.
     */
    ~SystemDelay()
    {
    }

    /**
     * Wait for the given time. The calling thread sleeps.
     *
     * @param[in] ms    Time in milliseconds
     */
    void delayMs(uint32_t ms) final;

    /**
     * Get the current time of the monotonic clock.
     *
     * @return Time in milliseconds, which wraps around.
     */
    uint32_t nowMs() final;

private:

    SystemDelay(const SystemDelay& delay);
    SystemDelay& operator=(const SystemDelay& delay);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* SYSTEM_DELAY_H */

/** @} */
