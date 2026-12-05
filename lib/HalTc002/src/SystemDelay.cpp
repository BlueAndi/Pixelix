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
 * @file   SystemDelay.cpp
 * @brief  Linux time source and delay
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "SystemDelay.h"

#include <errno.h>
#include <time.h>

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

/** Milliseconds per second. */
static const uint32_t MS_PER_S  = 1000U;

/** Nanoseconds per millisecond. */
static const uint32_t NS_PER_MS = 1000000U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

void SystemDelay::delayMs(uint32_t ms)
{
    struct timespec request;
    struct timespec remaining;
    int             result = 0;

    request.tv_sec         = static_cast<time_t>(ms / MS_PER_S);
    request.tv_nsec        = static_cast<long>((ms % MS_PER_S) * NS_PER_MS);

    /* Continue sleeping, if a signal interrupted it. */
    do
    {
        result = nanosleep(&request, &remaining);

        if ((0 != result) && (EINTR == errno))
        {
            request = remaining;
        }
    }
    while ((0 != result) && (EINTR == errno));
}

uint32_t SystemDelay::nowMs()
{
    struct timespec now;
    uint32_t        timestamp = 0U;

    if (0 == clock_gettime(CLOCK_MONOTONIC, &now))
    {
        /* The conversion to 32 bit wraps around intentionally. */
        timestamp  = static_cast<uint32_t>(now.tv_sec) * MS_PER_S;
        timestamp += static_cast<uint32_t>(now.tv_nsec / static_cast<long>(NS_PER_MS));
    }

    return timestamp;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
