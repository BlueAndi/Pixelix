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
 * @file   InputPoller.h
 * @brief  Input poller for the buttons and the knob of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef INPUT_POLLER_H
#define INPUT_POLLER_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <atomic>
#include <thread>
#include <ThreadSafeButtonDrv.h>
#include <InputMapper.h>
#include <KnobDecoder.h>
#include "EvdevInput.h"
#include "SystemDelay.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Polls the buttons and the knob via the Linux input subsystem in an own
 * thread and forwards the mapped button states to the button driver.
 */
class InputPoller
{
public:

    /** Poll cycle in ms. */
    static const uint32_t CYCLE_MS = 20U;

    /**
     * Constructs the input poller.
     *
     * @param[in] buttonDrv Button driver, which receives the button states.
     * @param[in] isKnobInverted Swap the knob rotation direction.
     */
    InputPoller(ThreadSafeButtonDrv& buttonDrv, bool isKnobInverted);

    /**
     * Destroys the input poller. The thread is stopped.
     */
    ~InputPoller();

    /**
     * Open the input devices and start the poll thread. A device, which can
     * not be opened, is skipped. Calling it again is a no-op.
     */
    void start();

    /**
     * Stop the poll thread and close the input devices.
     */
    void stop();

private:

    ThreadSafeButtonDrv& m_buttonDrv;             /**< Button driver. */
    EvdevInput           m_buttonInput;           /**< Input device of the buttons. */
    EvdevInput           m_knobInput;             /**< Input device of the knob. */
    KnobDecoder          m_knobDecoder;           /**< Knob decoder. */
    InputMapper          m_inputMapper;           /**< Maps the raw input to the button ids. */
    RawButtons           m_rawButtons;            /**< Current raw button states. */
    ButtonState          m_states[BUTTON_ID_CNT]; /**< Button states, forwarded to the button driver. */
    SystemDelay          m_delay;                 /**< Time source. */
    std::atomic<bool>    m_isRunning;             /**< Shall the poll thread run? */
    std::thread          m_thread;                /**< Poll thread. */

    InputPoller();
    InputPoller(const InputPoller& poller);
    InputPoller& operator=(const InputPoller& poller);

    /**
     * Poll thread.
     */
    void run();

    /**
     * Read all pending button events and update the raw button states.
     * If the kernel dropped events (SYN_DROPPED), the key state is read again.
     */
    void processButtonEvents();

    /**
     * Read all pending knob events. If the kernel dropped events
     * (SYN_DROPPED), the knob decoder is reset.
     *
     * @return Sum of the knob steps (positive: clockwise).
     */
    int8_t processKnobEvents();

    /**
     * Update the raw button state by a key event.
     *
     * @param[in] code  Key code
     * @param[in] value Key event value (1: press, 0: release, 2: autorepeat)
     */
    void updateRawButton(uint16_t code, int32_t value);

    /**
     * Read the current key state of the button device into the raw button
     * states. If it can not be read, all raw buttons are released.
     */
    void readRawButtons();

    /**
     * Release all raw buttons.
     */
    void releaseRawButtons();

    /**
     * Forward the button states, which changed, to the button driver.
     */
    void forwardStates();
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* INPUT_POLLER_H */

/** @} */
