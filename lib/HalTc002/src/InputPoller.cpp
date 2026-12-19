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
 * @file   InputPoller.cpp
 * @brief  Input poller for the buttons and the knob of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "InputPoller.h"

#include <linux/input-event-codes.h>
#include <Logging.h>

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

static bool isKeyBitSet(const uint8_t* bits, size_t size, uint16_t code);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/**
 * Name of the button input device, as measured on the device in /proc/bus/input/devices.
 * The driver is gpio-keys-polled, which is only the physical path of the device.
 */
static const char* BUTTON_DEVICE_NAME     = "soc:gpio_keys_1";

/** Button input device node, used if the name is not found. */
static const char* BUTTON_DEVICE_FALLBACK = "/dev/input/event67";

/** Name of the knob input device. */
static const char* KNOB_DEVICE_NAME       = "knob_key";

/** Knob input device node, used if the name is not found. */
static const char* KNOB_DEVICE_FALLBACK   = "/dev/input/event68";

/**
 * Key codes of the physical buttons. The key names of the device tree
 * (KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_UP) don't match the positions.
 */
static const uint16_t KEY_CODE_LEFT       = 108U; /**< Left button. */
static const uint16_t KEY_CODE_MIDDLE     = 105U; /**< Middle button. */
static const uint16_t KEY_CODE_RIGHT      = 106U; /**< Right button. */
static const uint16_t KEY_CODE_KNOB_PUSH  = 103U; /**< Knob push button. */

/** Key event value of a key press. */
static const int32_t KEY_VALUE_PRESS      = 1;

/** Key event value of a key release. */
static const int32_t KEY_VALUE_RELEASE    = 0;

/** Max. number of events, which are read per device and poll cycle. */
static const uint8_t MAX_EVENTS_PER_CYCLE = 64U;

/** Size of the key state bit array in bytes, one bit per key code up to KEY_MAX. */
static const size_t KEY_STATE_SIZE        = (static_cast<size_t>(KEY_MAX) / 8U) + 1U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

InputPoller::InputPoller(ThreadSafeButtonDrv& buttonDrv, bool isKnobInverted) :
    m_buttonDrv(buttonDrv),
    m_buttonInput(),
    m_knobInput(),
    m_knobDecoder(isKnobInverted),
    m_inputMapper(),
    m_rawButtons{ false, false, false, false },
    m_states{ BUTTON_STATE_RELEASED, BUTTON_STATE_RELEASED, BUTTON_STATE_RELEASED },
    m_delay(),
    m_isRunning(false),
    m_thread()
{
}

InputPoller::~InputPoller()
{
    stop();
}

void InputPoller::start()
{
    if (false == m_thread.joinable())
    {
        /* A missing device is logged by the input reader, the other one is used anyway. */
        (void)m_buttonInput.open(BUTTON_DEVICE_NAME, BUTTON_DEVICE_FALLBACK);
        (void)m_knobInput.open(KNOB_DEVICE_NAME, KNOB_DEVICE_FALLBACK);

        /* The events report only changes, a button held already at start
         * would be missed. The poll thread does not run yet, so the state is
         * forwarded before the application asks for it.
         */
        if (true == m_buttonInput.isOpen())
        {
            readRawButtons();
            m_inputMapper.update(m_rawButtons, 0, m_delay.nowMs());
            forwardStates();
        }

        m_isRunning = true;
        m_thread    = std::thread(&InputPoller::run, this);
    }
}

void InputPoller::stop()
{
    if (true == m_thread.joinable())
    {
        m_isRunning = false;
        m_thread.join();
    }

    m_buttonInput.close();
    m_knobInput.close();
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

void InputPoller::run()
{
    while (true == m_isRunning)
    {
        const uint32_t cycleStart = m_delay.nowMs();
        int8_t         knobSteps  = 0;
        uint32_t       elapsed    = 0U;

        processButtonEvents();
        knobSteps = processKnobEvents();

        /* A knob pulse is pressed for exactly one update, therefore the
         * states are forwarded after every update.
         */
        m_inputMapper.update(m_rawButtons, knobSteps, m_delay.nowMs());
        forwardStates();

        elapsed = m_delay.nowMs() - cycleStart;

        if (CYCLE_MS > elapsed)
        {
            m_delay.delayMs(CYCLE_MS - elapsed);
        }
    }
}

void InputPoller::processButtonEvents()
{
    uint8_t  count = 0U;
    uint16_t type  = 0U;
    uint16_t code  = 0U;
    int32_t  value = 0;

    while ((MAX_EVENTS_PER_CYCLE > count) && (true == m_buttonInput.readEvent(type, code, value, 0U)))
    {
        if (EV_KEY == type)
        {
            updateRawButton(code, value);
        }
        else if ((EV_SYN == type) && (SYN_DROPPED == code))
        {
            /* Events were lost, a press or release may be among them. Not
             * logged, because the logging is not thread-safe.
             */
            readRawButtons();
        }
        else
        {
            /* Other events are not used. */
        }

        ++count;
    }
}

int8_t InputPoller::processKnobEvents()
{
    uint8_t  count = 0U;
    int32_t  steps = 0;
    uint16_t type  = 0U;
    uint16_t code  = 0U;
    int32_t  value = 0;

    while ((MAX_EVENTS_PER_CYCLE > count) && (true == m_knobInput.readEvent(type, code, value, 0U)))
    {
        if ((EV_ABS == type) && (ABS_X == code))
        {
            steps += m_knobDecoder.update(value);
        }
        else if ((EV_SYN == type) && (SYN_DROPPED == code))
        {
            /* State codes were lost, the last one is no valid detent start anymore. */
            m_knobDecoder.reset();
        }
        else
        {
            /* Other events are not used. */
        }

        ++count;
    }

    /* At most one step per event, therefore it fits into the result. */
    return static_cast<int8_t>(steps);
}

void InputPoller::updateRawButton(uint16_t code, int32_t value)
{
    /* The autorepeat value is ignored, the key stays pressed. */
    if ((KEY_VALUE_PRESS == value) || (KEY_VALUE_RELEASE == value))
    {
        const bool isPressed = (KEY_VALUE_PRESS == value);

        switch (code)
        {
        case KEY_CODE_LEFT:
            m_rawButtons.left = isPressed;
            break;

        case KEY_CODE_MIDDLE:
            m_rawButtons.middle = isPressed;
            break;

        case KEY_CODE_RIGHT:
            m_rawButtons.right = isPressed;
            break;

        case KEY_CODE_KNOB_PUSH:
            m_rawButtons.knobPush = isPressed;
            break;

        default:
            /* Unknown key, ignored. */
            break;
        }
    }
}

void InputPoller::readRawButtons()
{
    uint8_t bits[KEY_STATE_SIZE];

    if (false == m_buttonInput.readKeyState(bits, sizeof(bits)))
    {
        /* A held button is better lost than stuck. */
        releaseRawButtons();
    }
    else
    {
        m_rawButtons.left     = isKeyBitSet(bits, sizeof(bits), KEY_CODE_LEFT);
        m_rawButtons.middle   = isKeyBitSet(bits, sizeof(bits), KEY_CODE_MIDDLE);
        m_rawButtons.right    = isKeyBitSet(bits, sizeof(bits), KEY_CODE_RIGHT);
        m_rawButtons.knobPush = isKeyBitSet(bits, sizeof(bits), KEY_CODE_KNOB_PUSH);
    }
}

void InputPoller::releaseRawButtons()
{
    m_rawButtons.left     = false;
    m_rawButtons.middle   = false;
    m_rawButtons.right    = false;
    m_rawButtons.knobPush = false;
}

void InputPoller::forwardStates()
{
    uint8_t buttonIdx = 0U;

    while (BUTTON_ID_CNT > buttonIdx)
    {
        const ButtonId    buttonId = static_cast<ButtonId>(buttonIdx);
        const ButtonState state    = m_inputMapper.getState(buttonId);

        if (m_states[buttonIdx] != state)
        {
            m_states[buttonIdx] = state;
            m_buttonDrv.updateButton(buttonId, state);
        }

        ++buttonIdx;
    }
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Is the bit of a key code set in a key state bit array?
 *
 * @param[in] bits  Key state bit array
 * @param[in] size  Size of the bit array in bytes
 * @param[in] code  Key code
 *
 * @return If the key is pressed, it will return true otherwise false.
 */
static bool isKeyBitSet(const uint8_t* bits, size_t size, uint16_t code)
{
    bool         isSet = false;
    const size_t index = static_cast<size_t>(code) / 8U;

    if ((nullptr != bits) && (size > index))
    {
        const uint8_t mask = static_cast<uint8_t>(1U << (code % 8U));

        isSet              = (0U != (bits[index] & mask));
    }

    return isSet;
}
