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
 * @file   AlarmCtrl.cpp
 * @brief  Alarm control, which repeats a melody
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "AlarmCtrl.h"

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

AlarmCtrl::AlarmCtrl() :
    m_isActive(false),
    m_startMs(0U),
    m_isPausing(false),
    m_pauseStartMs(0U)
{
}

AlarmCtrl::~AlarmCtrl()
{
}

void AlarmCtrl::start(uint32_t nowMs)
{
    m_isActive     = true;
    m_startMs      = nowMs;
    m_isPausing    = false;
    m_pauseStartMs = 0U;
}

void AlarmCtrl::stop()
{
    m_isActive  = false;
    m_isPausing = false;
}

AlarmCtrl::Action AlarmCtrl::process(uint32_t nowMs, bool isPlaying)
{
    Action action = ACTION_NONE;

    if (false == m_isActive)
    {
        /* No alarm, nothing to do. */
        ;
    }
    /* The unsigned difference handles a wrap around of the time. */
    else if (MAX_DURATION_MS <= (nowMs - m_startMs))
    {
        stop();
        action = ACTION_STOP;
    }
    else if (true == isPlaying)
    {
        /* The pause starts, when the melody ended. */
        m_isPausing = false;
    }
    else if (false == m_isPausing)
    {
        m_isPausing    = true;
        m_pauseStartMs = nowMs;
    }
    else if (PAUSE_MS <= (nowMs - m_pauseStartMs))
    {
        m_isPausing = false;
        action      = ACTION_PLAY;
    }
    else
    {
        /* The pause is still running. */
        ;
    }

    return action;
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
