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
 * @file   ThreadSafeButtonDrv.cpp
 * @brief  Thread-safe button driver of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "ThreadSafeButtonDrv.h"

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

ThreadSafeButtonDrv::ThreadSafeButtonDrv() :
    IButtonDrv(),
    m_mutex(),
    m_observer(nullptr),
    m_state{ BUTTON_STATE_RELEASED, BUTTON_STATE_RELEASED, BUTTON_STATE_RELEASED }
{
    /* The button handler ignores all states of a button until it has seen a
     * released state once. The input poller reports a press only after it
     * saw the press event, therefore "released" is the right initial state.
     */
}

bool ThreadSafeButtonDrv::init(const DInPin& buttonOkIn, const DInPin& buttonLeftIn, const DInPin& buttonRightIn)
{
    (void)buttonOkIn;
    (void)buttonLeftIn;
    (void)buttonRightIn;

    return true;
}

ButtonState ThreadSafeButtonDrv::getState(ButtonId buttonId)
{
    ButtonState state = BUTTON_STATE_UNKNOWN;

    if (BUTTON_ID_CNT > buttonId)
    {
        std::lock_guard<std::mutex> lock(m_mutex);

        state = m_state[buttonId];
    }

    return state;
}

void ThreadSafeButtonDrv::registerObserver(IButtonObserver& observer)
{
    ButtonState states[BUTTON_ID_CNT];
    uint8_t     buttonIdx = 0U;

    {
        std::lock_guard<std::mutex> lock(m_mutex);

        m_observer = &observer;

        for (buttonIdx = 0U; BUTTON_ID_CNT > buttonIdx; ++buttonIdx)
        {
            states[buttonIdx] = m_state[buttonIdx];
        }
    }

    /* Notify outside the lock, the observer may call back into the driver. */
    for (buttonIdx = 0U; BUTTON_ID_CNT > buttonIdx; ++buttonIdx)
    {
        observer.notify(static_cast<ButtonId>(buttonIdx), states[buttonIdx]);
    }
}

void ThreadSafeButtonDrv::unregisterObserver()
{
    std::lock_guard<std::mutex> lock(m_mutex);

    m_observer = nullptr;
}

bool ThreadSafeButtonDrv::enableWakeUpSources()
{
    return false;
}

void ThreadSafeButtonDrv::updateButton(ButtonId buttonId, ButtonState state)
{
    if (BUTTON_ID_CNT > buttonId)
    {
        IButtonObserver* observer = nullptr;

        {
            std::lock_guard<std::mutex> lock(m_mutex);

            if (m_state[buttonId] != state)
            {
                m_state[buttonId] = state;
                observer          = m_observer;
            }
        }

        /* Notify outside the lock, the observer may call back into the driver. */
        if (nullptr != observer)
        {
            observer->notify(buttonId, state);
        }
    }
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
