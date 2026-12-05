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
 * @file   InputMapper.h
 * @brief  Input mapper of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef INPUT_MAPPER_H
#define INPUT_MAPPER_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <IButtonDrv.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Raw button states, already converted to pressed = true.
 */
struct RawButtons
{
    bool knobPush; /**< Knob push button. */
    bool left;     /**< Left button. */
    bool middle;   /**< Middle button. */
    bool right;    /**< Right button. */
};

/**
 * Maps the raw buttons and the knob steps to the three Pixelix buttons.
 * A knob step is a single pulse, which is spaced to the previous one, so that
 * the button handler does not merge them to a multi-trigger.
 */
class InputMapper
{
public:

    /**
     * Minimum time between the start of two knob pulses in ms.
     * The button handler consumes one queue item per main loop pass (about 20 ms),
     * starts its 400 ms short pulse timer when the item is consumed and checks the
     * expiry once per pass. The spacing is the 400 ms window, the 20 ms pulse, two
     * loop periods (40 ms) and a margin for stalls, so that the timer is always
     * evaluated before the next pulse is dequeued.
     */
    static constexpr uint32_t KNOB_PULSE_SPACING_MS = 600U;

    /** Max. number of pending knob steps. */
    static constexpr uint8_t KNOB_MAX_PENDING       = 3U;

    /**
     * Constructs the mapper. All buttons are released.
     */
    InputMapper();

    /**
     * Destroys the mapper.
     */
    ~InputMapper()
    {
    }

    /**
     * Update the mapper.
     *
     * @param[in] buttons   Raw button states
     * @param[in] knobSteps Knob steps since the last call (positive: right, negative: left)
     * @param[in] nowMs     Current time in ms
     */
    void update(const RawButtons& buttons, int8_t knobSteps, uint32_t nowMs);

    /**
     * Get the state of a button.
     *
     * @param[in] id Button id
     *
     * @return Button state
     */
    ButtonState getState(ButtonId id) const;

private:

    bool     m_ok;           /**< State of button ok. */
    bool     m_left;         /**< State of button left, physical and knob. */
    bool     m_right;        /**< State of button right, physical and knob. */
    uint8_t  m_pendingLeft;  /**< Pending knob steps to the left. */
    uint8_t  m_pendingRight; /**< Pending knob steps to the right. */
    uint32_t m_lastPulse;    /**< Start time of the previous knob pulse in ms. */
    bool     m_hasLastPulse; /**< Was there a previous knob pulse? */

    InputMapper(const InputMapper& mapper);
    InputMapper& operator=(const InputMapper& mapper);

    /**
     * Add knob steps to the pending ones. Steps of the opposite direction
     * clear the pending ones of the other direction.
     *
     * @param[in] knobSteps Knob steps
     */
    void addSteps(int8_t knobSteps);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* INPUT_MAPPER_H */

/** @} */
