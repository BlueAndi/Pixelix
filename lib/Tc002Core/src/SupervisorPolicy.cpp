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
 * @file   SupervisorPolicy.cpp
 * @brief  Restart and rollback policy of the supervisor
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "SupervisorPolicy.h"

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

SupervisorPolicy::SupervisorPolicy() :
    m_isUpdatePending(false),
    m_hasPrevious(false),
    m_isRunning(false),
    m_isHealthy(false),
    m_failedStarts(0U),
    m_backoffMs(BACKOFF_INITIAL_MS),
    m_startMs(0U)
{
}

void SupervisorPolicy::begin(bool isUpdatePending, bool hasPrevious)
{
    m_isUpdatePending = isUpdatePending;
    m_hasPrevious     = hasPrevious;
    m_isHealthy       = false;
    m_isRunning       = false;
    m_failedStarts    = 0U;
    m_backoffMs       = BACKOFF_INITIAL_MS;
    m_startMs         = 0U;
}

void SupervisorPolicy::onStarted(uint32_t nowMs)
{
    m_startMs   = nowMs;
    m_isHealthy = false;
    m_isRunning = true;
}

bool SupervisorPolicy::checkHealthy(uint32_t nowMs)
{
    bool isNowHealthy = false;

    if ((true == m_isRunning) && (false == m_isHealthy) && (HEALTHY_MS <= static_cast<uint32_t>(nowMs - m_startMs)))
    {
        m_isHealthy       = true;
        m_isUpdatePending = false;
        m_failedStarts    = 0U;
        m_backoffMs       = BACKOFF_INITIAL_MS;
        isNowHealthy      = true;
    }

    return isNowHealthy;
}

SupervisorPolicy::Decision SupervisorPolicy::onExit(bool isExitCodeZero, uint32_t nowMs, uint32_t& backoffMs)
{
    Decision       decision  = DECISION_RESTART_NOW;
    const uint32_t uptimeMs  = (true == m_isRunning) ? static_cast<uint32_t>(nowMs - m_startMs) : HEALTHY_MS;
    const bool     isPending = m_isUpdatePending;

    m_isRunning              = false;

    if (false == isExitCodeZero)
    {
        if ((true == isPending) && (true == countFailedStart()))
        {
            decision = DECISION_ROLLBACK;
        }
        else
        {
            decision  = DECISION_RESTART_AFTER_BACKOFF;
            backoffMs = m_backoffMs;

            if ((BACKOFF_MAX_MS / 2U) < m_backoffMs)
            {
                m_backoffMs = BACKOFF_MAX_MS;
            }
            else
            {
                m_backoffMs *= 2U;
            }
        }
    }
    else
    {
        /* A pending update, which exits with code 0 at once, is not healthy either. */
        const bool isFailedStart = (true == isPending) && (PENDING_QUICK_EXIT_MS > uptimeMs);

        if ((true == isFailedStart) && (true == countFailedStart()))
        {
            decision = DECISION_ROLLBACK;
        }
        else if (QUICK_EXIT_MS > uptimeMs)
        {
            decision  = DECISION_RESTART_AFTER_BACKOFF;
            backoffMs = QUICK_EXIT_BACKOFF_MS;
        }
        else
        {
            /* Regular restart request. */
        }
    }

    return decision;
}

void SupervisorPolicy::onRolledBack()
{
    m_isUpdatePending = false;
    m_hasPrevious     = false;
    m_failedStarts    = 0U;
    m_backoffMs       = BACKOFF_INITIAL_MS;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool SupervisorPolicy::countFailedStart()
{
    ++m_failedStarts;

    return (true == m_hasPrevious) && (MAX_FAILED_STARTS <= m_failedStarts);
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
