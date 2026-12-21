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
 * @file   JobPolicy.cpp
 * @brief  Decisions of the device jobs: lock and acknowledge
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "JobPolicy.h"
#include "Tc002UpdatePaths.h"

#include <stddef.h>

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

static std::string jobPolicyNormalize(const std::string& text);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/******************************************************************************
 * Public Methods
 *****************************************************************************/

LockDecision JobPolicy::decideLock(bool lockExists, int32_t pid, bool pidAlive)
{
    LockDecision decision = LockDecision::Take;

    if (true == lockExists)
    {
        if ((0 < pid) && (true == pidAlive))
        {
            decision = LockDecision::Busy;
        }
        else
        {
            decision = LockDecision::TakeOverStale;
        }
    }

    return decision;
}

bool JobPolicy::isAckValid(const std::string& token, const std::string& content, const std::string& expectedSha256)
{
    bool isValid = false;

    if (ACK_BACKUP_PULLED == token)
    {
        const std::string expected = jobPolicyNormalize(expectedSha256);

        isValid                    = ((false == expected.empty()) && (expected == jobPolicyNormalize(content)));
    }
    else if ((ACK_PACKAGE_PUSHED == token) || (ACK_BACKUP_PUSHED == token))
    {
        isValid = true;
    }
    else
    {
        /* Unknown token. */
    }

    return isValid;
}

bool JobPolicy::isAckTimedOut(uint32_t waitStartMs, uint32_t nowMs)
{
    return (ACK_TIMEOUT_MS <= static_cast<uint32_t>(nowMs - waitStartMs));
}

uint64_t JobPolicy::pushNeededBytes(uint64_t programBytes, uint64_t supervisorBytes, uint64_t archiveBytes)
{
    const uint64_t programNeeded    = programBytes + Tc002UpdatePaths::PROGRAM_DATA_RESERVE;
    const uint64_t supervisorNeeded = supervisorBytes + Tc002UpdatePaths::PROGRAM_DATA_RESERVE;
    const uint64_t archiveNeeded    = archiveBytes + Tc002UpdatePaths::ARCHIVE_DATA_RESERVE;
    uint64_t       needed           = programNeeded;

    if (needed < supervisorNeeded)
    {
        needed = supervisorNeeded;
    }

    if (needed < archiveNeeded)
    {
        needed = archiveNeeded;
    }

    return needed;
}

int32_t JobPolicy::attemptsToRestore(int32_t savedAttempts, bool isResetByJob)
{
    int32_t attempts = -1;

    if ((0 <= savedAttempts) && (false == isResetByJob))
    {
        /* One less than before the job, at least 0: the bootstrap adds one when zkswe starts again. */
        attempts = (0 < savedAttempts) ? (savedAttempts - 1) : 0;
    }

    return attempts;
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

/**
 * Trim white space on both sides and convert to lower case.
 *
 * @param[in] text  Text
 *
 * @return Normalized text
 */
static std::string jobPolicyNormalize(const std::string& text)
{
    const char* const WHITE_SPACE = " \t\r\n";
    std::string       result;
    const size_t      first = text.find_first_not_of(WHITE_SPACE);

    if (std::string::npos != first)
    {
        const size_t last = text.find_last_not_of(WHITE_SPACE);

        result            = text.substr(first, (last - first) + 1U);

        for (size_t idx = 0U; idx < result.size(); ++idx)
        {
            if (('A' <= result[idx]) && ('Z' >= result[idx]))
            {
                result[idx] = static_cast<char>(result[idx] - 'A' + 'a');
            }
        }
    }

    return result;
}
