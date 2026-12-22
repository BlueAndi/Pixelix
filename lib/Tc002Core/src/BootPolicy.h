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
 * @file   BootPolicy.h
 * @brief  Boot policy of the bootstrap (valid C99 and C++17)
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef BOOT_POLICY_H
#define BOOT_POLICY_H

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

/** Number of boot attempts after which the bootstrap falls back to the stock application. */
#define BOOT_POLICY_MAX_ATTEMPTS 3

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

/**
 * Parse the boot attempt counter: decimal digits with an optional trailing line feed.
 * Everything else counts as exhausted.
 *
 * @param[in] text  Text of the counter file
 * @param[in] len   Length of the text in bytes
 *
 * @return Attempts, or BOOT_POLICY_MAX_ATTEMPTS if the text is empty or invalid.
 */
static inline int bootPolicyParseAttempts(const char* text, int len)
{
    int attempts  = 0;
    int digits    = 0;
    int idx       = 0;
    int isInvalid = 0;

    if ((0 == text) || (0 >= len))
    {
        isInvalid = 1;
    }

    while ((0 == isInvalid) && (idx < len))
    {
        char ch = text[idx];

        if (('0' <= ch) && ('9' >= ch))
        {
            if (1000000 > attempts)
            {
                attempts = (attempts * 10) + (int)(ch - '0');
            }
            ++digits;
        }
        else if (('\n' == ch) && ((len - 1) == idx) && (0 < digits))
        {
            /* The trailing line feed is accepted. */
        }
        else
        {
            isInvalid = 1;
        }

        ++idx;
    }

    if ((0 != isInvalid) || (0 == digits))
    {
        attempts = BOOT_POLICY_MAX_ATTEMPTS;
    }

    return attempts;
}

/**
 * Shall the bootstrap start Pixelix?
 *
 * @param[in] isSupervisorPresent   Is the supervisor installed (non-zero)?
 * @param[in] attempts              Boot attempts so far
 *
 * @return 1 if Pixelix shall be started, otherwise 0.
 */
static inline int bootPolicyStartPixelix(int isSupervisorPresent, int attempts)
{
    return ((0 != isSupervisorPresent) && (BOOT_POLICY_MAX_ATTEMPTS > attempts)) ? 1 : 0;
}

/**
 * Format the boot attempt counter as decimal text with a trailing line feed. A terminating
 * zero is written additionally if there is room, but it is not counted.
 *
 * @param[in]  attempts Boot attempts (negative values are written as 0)
 * @param[out] buf      Buffer
 * @param[in]  size     Buffer size in bytes
 *
 * @return Length of the text in bytes, or 0 if the buffer is too small.
 */
static inline int bootPolicyFormatAttempts(int attempts, char* buf, int size)
{
    char tmp[12];
    int  count  = 0;
    int  length = 0;
    int  idx    = 0;
    int  value  = attempts;

    if (0 > value)
    {
        value = 0;
    }

    do
    {
        tmp[count] = (char)('0' + (value % 10));
        ++count;
        value /= 10;
    }
    while ((0 < value) && (count < (int)sizeof(tmp)));

    if ((0 != buf) && ((count + 1) <= size))
    {
        for (idx = 0; idx < count; ++idx)
        {
            buf[idx] = tmp[count - 1 - idx];
        }

        buf[count] = '\n';
        length     = count + 1;

        if (length < size)
        {
            buf[length] = '\0';
        }
    }

    return length;
}

#endif /* BOOT_POLICY_H */

/** @} */
