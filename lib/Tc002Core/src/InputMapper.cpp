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
 * @file   InputMapper.cpp
 * @brief  Input mapper of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "InputMapper.h"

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

InputMapper::InputMapper() :
    m_ok(false),
    m_left(false),
    m_right(false),
    m_pendingLeft(0U),
    m_pendingRight(0U),
    m_lastPulse(0U),
    m_hasLastPulse(false)
{
}

void InputMapper::update(const RawButtons& buttons, int8_t knobSteps, uint32_t nowMs)
{
    bool pulseLeft  = false; /* A pulse is pressed for one update only. */
    bool pulseRight = false;

    addSteps(knobSteps);

    if (((0U < m_pendingLeft) || (0U < m_pendingRight)) &&
        ((false == m_hasLastPulse) || (KNOB_PULSE_SPACING_MS <= static_cast<uint32_t>(nowMs - m_lastPulse))))
    {
        if (0U < m_pendingLeft)
        {
            --m_pendingLeft;
            pulseLeft = true;
        }
        else
        {
            --m_pendingRight;
            pulseRight = true;
        }

        m_lastPulse    = nowMs;
        m_hasLastPulse = true;
    }

    m_ok    = ((true == buttons.knobPush) || (true == buttons.middle));
    m_left  = ((true == buttons.left) || (true == pulseLeft));
    m_right = ((true == buttons.right) || (true == pulseRight));
}

ButtonState InputMapper::getState(ButtonId id) const
{
    bool        pressed = false;
    ButtonState state   = BUTTON_STATE_RELEASED;

    switch (id)
    {
    case BUTTON_ID_OK:
        pressed = m_ok;
        break;

    case BUTTON_ID_LEFT:
        pressed = m_left;
        break;

    case BUTTON_ID_RIGHT:
        pressed = m_right;
        break;

    default:
        break;
    }

    if (true == pressed)
    {
        state = BUTTON_STATE_PRESSED;
    }

    return state;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

void InputMapper::addSteps(int8_t knobSteps)
{
    if (0 < knobSteps)
    {
        const uint32_t sum = static_cast<uint32_t>(m_pendingRight) + static_cast<uint32_t>(knobSteps);

        m_pendingLeft      = 0U;
        m_pendingRight     = static_cast<uint8_t>((KNOB_MAX_PENDING < sum) ? KNOB_MAX_PENDING : sum);
    }
    else if (0 > knobSteps)
    {
        const uint32_t sum = static_cast<uint32_t>(m_pendingLeft) + static_cast<uint32_t>(-static_cast<int32_t>(knobSteps));

        m_pendingRight     = 0U;
        m_pendingLeft      = static_cast<uint8_t>((KNOB_MAX_PENDING < sum) ? KNOB_MAX_PENDING : sum);
    }
    else
    {
        ;
    }
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
