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
 * @file   MemWatchPolicy.cpp
 * @brief  Decisions of the memory watch of the supervisor
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "MemWatchPolicy.h"

#include <inttypes.h>
#include <stdio.h>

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

/** Maximum number of digits of the limit argument (MAX_LIMIT_KIB has 7). */
static const size_t LIMIT_MAX_DIGITS = 7U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

MemWatchPolicy::MemWatchPolicy(uint64_t limitKib) :
    m_limitKib(limitKib),
    m_minKib(0U),
    m_hasMin(false),
    m_isKilled(false)
{
}

bool MemWatchPolicy::onSample(bool isValid, uint64_t availableKib)
{
    bool isKillRequired = false;

    if (false == isValid)
    {
        isKillRequired = true;
    }
    else
    {
        if ((false == m_hasMin) || (availableKib < m_minKib))
        {
            m_minKib = availableKib;
            m_hasMin = true;
        }

        if (availableKib < m_limitKib)
        {
            isKillRequired = true;
        }
    }

    if (true == isKillRequired)
    {
        m_isKilled = true;
    }

    return isKillRequired;
}

int MemWatchPolicy::getExitCode(int childResult) const
{
    int exitCode = EXIT_CODE_MAX;

    if (true == m_isKilled)
    {
        exitCode = EXIT_CODE_KILLED;
    }
    else if (0 <= childResult)
    {
        exitCode = (EXIT_CODE_MAX < childResult) ? EXIT_CODE_MAX : childResult;
    }
    else if ((EXIT_CODE_SIGNAL_BASE - EXIT_CODE_MAX) <= childResult)
    {
        /* Ended by a signal, reported like the shell does it. */
        exitCode = EXIT_CODE_SIGNAL_BASE - childResult;
    }
    else
    {
        /* Unknown result, the highest exit code. */
    }

    return exitCode;
}

size_t MemWatchPolicy::formatSummary(char* buffer, size_t size, int childResult) const
{
    size_t length = 0U;

    if ((nullptr != buffer) && (0U < size))
    {
        /* A value above INT64_MAX is impossible for a real MemAvailable, it is clamped anyway. */
        const int64_t minKib  = (true == m_hasMin) ? static_cast<int64_t>((static_cast<uint64_t>(INT64_MAX) < m_minKib) ? static_cast<uint64_t>(INT64_MAX) : m_minKib) : -1;
        const int     printed = snprintf(buffer, size, "memwatch: min-available-kib=%" PRId64 " killed=%d exit=%d\n", minKib, (true == m_isKilled) ? 1 : 0, childResult);

        if ((0 < printed) && (size > static_cast<size_t>(printed)))
        {
            length = static_cast<size_t>(printed);
        }
        else
        {
            buffer[0U] = '\0';
        }
    }

    return length;
}

bool MemWatchPolicy::parseLimitKib(const char* text, uint64_t& limitKib)
{
    bool     isValid = false;
    uint64_t value   = 0U;
    size_t   digits  = 0U;

    if (nullptr != text)
    {
        while ((LIMIT_MAX_DIGITS > digits) && ('0' <= text[digits]) && ('9' >= text[digits]))
        {
            value = (value * 10U) + static_cast<uint64_t>(text[digits] - '0');
            ++digits;
        }

        /* All characters must be digits, a longer number is rejected, not cut. */
        if ((0U < digits) && ('\0' == text[digits]) && (0U < value) && (MAX_LIMIT_KIB >= value))
        {
            limitKib = value;
            isValid  = true;
        }
    }

    return isValid;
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
