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
 * @file   ButtonHandler.hpp
 * @brief  Button handler
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup BUTTON_HANDLER
 *
 * @{
 */

#ifndef BUTTON_HANDLER_HPP
#define BUTTON_HANDLER_HPP

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "ButtonDrv.h"
#include "ButtonActions.h"

#include <Queue.hpp>
#include <SimpleTimer.hpp>

#if (0 != CONFIG_MELODY_SERVICE_ENABLE)

#include <functional>

#endif /* (0 != CONFIG_MELODY_SERVICE_ENABLE) */

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * The button handler executes functions depended on the button state changes.
 *
 * One short button pulse : Activate next slot
 * Two short button pulses: Activate next fade effect
 * Keep pressed           : Display brightness increases/decreases
 */
template < typename ButtonCtrl >
class ButtonHandler : public IButtonObserver, private ButtonCtrl, private ButtonActions
{
public:

#if (0 != CONFIG_MELODY_SERVICE_ENABLE)

    /**
     * Intercepts a button press, before it is handled. It returns true, if it
     * consumed the press, e.g. because it stopped an alarm.
     */
    typedef std::function<bool()> PressInterceptor;

#endif /* (0 != CONFIG_MELODY_SERVICE_ENABLE) */

    /**
     * Construct the button handler.
     */
    ButtonHandler() :
        IButtonObserver(),
        ButtonCtrl(),
        ButtonActions(),
        m_stateQueue(),
        m_lastButtonInfo(),
        m_triggerCnt{ 0U },
        m_timer()
#if (0 != CONFIG_MELODY_SERVICE_ENABLE)
        ,
        m_pressInterceptor(),
        m_isSwallowing(false)
#endif /* (0 != CONFIG_MELODY_SERVICE_ENABLE) */
    {
        (void)m_stateQueue.create(STATE_QUEUE_LENGTH);
    }

    /**
     * Destroy the button handler.
     *
     */
    ~ButtonHandler()
    {
        m_stateQueue.destroy();
    }

#if (0 != CONFIG_MELODY_SERVICE_ENABLE)

    /**
     * Register a press interceptor. A press, which it consumes, and every
     * button state change after it are discarded until all buttons are
     * released, so neither the release nor a long press triggers an action.
     *
     * @param[in] interceptor   The press interceptor, called in the process context.
     */
    void registerPressInterceptor(PressInterceptor interceptor)
    {
        m_pressInterceptor = interceptor;
    }

#endif /* (0 != CONFIG_MELODY_SERVICE_ENABLE) */

    /**
     * The button handler shall be processed periodically.
     */
    void process()
    {
        ButtonInfo info;
        uint8_t    buttonIdx = 0U;

        /* A new button state change received? */
        if (true == m_stateQueue.receive(&info, 0U))
        {
            bool isSwallowed = false;

#if (0 != CONFIG_MELODY_SERVICE_ENABLE)
            isSwallowed = swallow(info);
#endif /* (0 != CONFIG_MELODY_SERVICE_ENABLE) */

            /* Button id shall be valid. */
            if ((BUTTON_ID_CNT > info.buttonId) && (false == isSwallowed))
            {
                bool skipButtonInfo = false;

                /* Skip not connected button. */
                if (BUTTON_STATE_NC != info.state)
                {
                    /* A button shall be released the very first time. Otherwise
                     * all received states are ignored.
                     */
                    if (BUTTON_STATE_NC == m_lastButtonInfo[info.buttonId].state)
                    {
                        if (BUTTON_STATE_RELEASED != info.state)
                        {
                            skipButtonInfo = true;
                        }
                    }
                    /* Button changed from pressed to release state? */
                    else if ((BUTTON_STATE_PRESSED == m_lastButtonInfo[info.buttonId].state) &&
                             (BUTTON_STATE_RELEASED == info.state))
                    {
                        uint32_t delta = info.timestamp - m_lastButtonInfo[info.buttonId].timestamp;

                        /* Short pulse detected? */
                        if (SHORT_PULSE_THRESHOLD > delta)
                        {
                            /* Count the short pulse */
                            ++m_triggerCnt[info.buttonId];
                        }

                        /* Reset the counted short pulses always after a long released state. */
                        if ((true == m_timer[info.buttonId].isTimerRunning()) &&
                            (true == m_timer[info.buttonId].isTimeout()))
                        {
                            m_triggerCnt[info.buttonId] = 0U;
                        }

                        m_timer[info.buttonId].start(SHORT_PULSE_THRESHOLD);
                    }
                    /* If button is pressed, the short pulse detection timer will be started. */
                    else if (BUTTON_STATE_PRESSED == info.state)
                    {
                        m_timer[info.buttonId].start(SHORT_PULSE_THRESHOLD);
                    }
                    else
                    {
                        ;
                    }
                }

                if (false == skipButtonInfo)
                {
                    m_lastButtonInfo[info.buttonId] = info;
                }
            }
        }

        while (BUTTON_ID_CNT > buttonIdx)
        {
            /* Skip not connected buttons. */
            if (BUTTON_STATE_NC != m_lastButtonInfo[buttonIdx].state)
            {
                /* After short pulse timer timeout, perform the action. */
                if ((true == m_timer[buttonIdx].isTimerRunning()) &&
                    (true == m_timer[buttonIdx].isTimeout()))
                {
                    if (BUTTON_STATE_RELEASED == m_lastButtonInfo[buttonIdx].state)
                    {
                        handleTriggers(static_cast<ButtonId>(buttonIdx), m_triggerCnt[buttonIdx]);
                        m_triggerCnt[buttonIdx] = 0U;
                    }
                    else if (BUTTON_STATE_PRESSED == m_lastButtonInfo[buttonIdx].state)
                    {
                        handlePressed(static_cast<ButtonId>(buttonIdx), m_lastButtonInfo[buttonIdx].firstTime);
                        m_lastButtonInfo[buttonIdx].firstTime = false;
                    }
                    else
                    {
                        ;
                    }
                }
            }

            ++buttonIdx;
        }
    }

private:

    /** Length of the button info queue. */
    static const size_t STATE_QUEUE_LENGTH      = 10U;

    /** Short pulse threshold in ms. */
    static const uint32_t SHORT_PULSE_THRESHOLD = 400U;

    /**
     * The button information combines the new button state with a
     * absolute timestamp about its reception.
     */
    struct ButtonInfo
    {
        ButtonId    buttonId;  /**< The id of the button. */
        ButtonState state;     /**< Button state. */
        bool        firstTime; /**< First time in the state. */
        uint32_t    timestamp; /**< Timestamp about button state reception in ms. */

        ButtonInfo() :
            buttonId(BUTTON_ID_CNT),
            state(BUTTON_STATE_NC),
            firstTime(true),
            timestamp(0U)
        {
        }
    };

    Queue<ButtonInfo> m_stateQueue;                    /**< Button info queue */
    ButtonInfo        m_lastButtonInfo[BUTTON_ID_CNT]; /**< Last handled button info */
    uint8_t           m_triggerCnt[BUTTON_ID_CNT];     /**< Number of counted button triggers (pressed -> released) */
    SimpleTimer       m_timer[BUTTON_ID_CNT];          /**< Timer used to detect different pulse variants. */

#if (0 != CONFIG_MELODY_SERVICE_ENABLE)

    PressInterceptor m_pressInterceptor; /**< Intercepts a button press, may be empty. */
    bool             m_isSwallowing;     /**< Are the button state changes discarded until all buttons are released? */

    /**
     * Discard the button state change, if a press was consumed by the press
     * interceptor, until all buttons are released.
     *
     * @param[in] info  The received button state change.
     *
     * @return If the state change is discarded, it returns true otherwise false.
     */
    bool swallow(const ButtonInfo& info)
    {
        const bool isValid     = (BUTTON_ID_CNT > info.buttonId) && (BUTTON_STATE_NC != info.state);
        bool       isSwallowed = false;

        if ((true == isValid) &&
            (false == m_isSwallowing) &&
            (BUTTON_STATE_PRESSED == info.state) &&
            (nullptr != m_pressInterceptor))
        {
            m_isSwallowing = m_pressInterceptor();
        }

        if ((true == isValid) && (true == m_isSwallowing))
        {
            uint8_t buttonIdx               = 0U;
            bool    isAnyPressed            = false;

            m_lastButtonInfo[info.buttonId] = info;

            /* No pulse may be counted and no action may follow the swallowed changes. */
            while (BUTTON_ID_CNT > buttonIdx)
            {
                m_triggerCnt[buttonIdx] = 0U;
                m_timer[buttonIdx].stop();

                if (BUTTON_STATE_PRESSED == m_lastButtonInfo[buttonIdx].state)
                {
                    isAnyPressed = true;
                }

                ++buttonIdx;
            }

            /* The state change itself is discarded in any case, even the last release. */
            m_isSwallowing = isAnyPressed;
            isSwallowed    = true;
        }

        return isSwallowed;
    }

#endif /* (0 != CONFIG_MELODY_SERVICE_ENABLE) */

    /**
     * The observed button will notify about changes.
     *
     * @param[in] buttonId  The id of the button.
     * @param[in] state     New button state.
     */
    void notify(ButtonId buttonId, ButtonState state) override
    {
        ButtonInfo info;

        info.buttonId  = buttonId;
        info.state     = state;
        info.firstTime = true;
        info.timestamp = millis();

        (void)m_stateQueue.sendToBack(info, portMAX_DELAY);
    }

    /**
     * Handle button triggers and executing the corresponding action.
     *
     * @param[in] buttonId      The button id.
     * @param[in] triggerCnt    Number of button triggers.
     */
    void handleTriggers(ButtonId buttonId, uint32_t triggerCnt)
    {
        ButtonActionId action = ButtonCtrl::handleTriggers(buttonId, triggerCnt);
        executeAction(action, true);
    }

    /**
     * Handle button pressed and executing the corresponding action.
     *
     * @param[in] buttonId  The button id.
     * @param[in] firstTime First time the button is pressed or not.
     */
    void handlePressed(ButtonId buttonId, bool firstTime)
    {
        ButtonActionId action = ButtonCtrl::handlePressed(buttonId);
        executeAction(action, firstTime);
    }
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* BUTTON_HANDLER_HPP */

/** @} */