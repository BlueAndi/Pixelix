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
 * @file   AlarmCtrl.h
 * @brief  Alarm control, which repeats a melody
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * An alarm plays its melody, waits PAUSE_MS after the melody ended and plays
 * it again, until MAX_DURATION_MS since its start elapsed. The control is
 * pure logic: the caller provides the time and whether the melody plays, and
 * executes the returned action.
 *
 * @addtogroup MELODY_SERVICE
 *
 * @{
 */

#ifndef ALARM_CTRL_H
#define ALARM_CTRL_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Alarm control, which decides when the alarm melody is played again and when
 * the alarm ends.
 */
class AlarmCtrl
{
public:

    /** The action, which the caller shall execute. */
    enum Action
    {
        ACTION_NONE = 0, /**< Nothing to do. */
        ACTION_PLAY,     /**< Play the alarm melody again. */
        ACTION_STOP      /**< Stop the melody, the alarm ended. */
    };

    /** Pause between the end of the melody and the next playback in ms. */
    static constexpr uint32_t PAUSE_MS        = 1000U;

    /** Maximum duration of an alarm since its start in ms. */
    static constexpr uint32_t MAX_DURATION_MS = 300000U;

    /**
     * Constructs the alarm control without an alarm.
     */
    AlarmCtrl();

    /**
     * Destroys the alarm control.
     */
    ~AlarmCtrl();

    /**
     * Start the alarm. A running alarm is restarted. The caller plays the
     * melody itself right after the start.
     *
     * @param[in] nowMs Current time in ms, may wrap around
     */
    void start(uint32_t nowMs);

    /**
     * Stop the alarm.
     */
    void stop();

    /**
     * Is an alarm active?
     *
     * @return If active, it returns true otherwise false.
     */
    bool isActive() const
    {
        return m_isActive;
    }

    /**
     * Process the alarm. Call it cyclic.
     *
     * @param[in] nowMs     Current time in ms, may wrap around
     * @param[in] isPlaying Is the melody playing right now?
     *
     * @return The action, which the caller shall execute.
     */
    Action process(uint32_t nowMs, bool isPlaying);

private:

    bool     m_isActive;     /**< Is an alarm active? */
    uint32_t m_startMs;      /**< Start time of the alarm in ms. */
    bool     m_isPausing;    /**< Is the pause after the melody running? */
    uint32_t m_pauseStartMs; /**< Start time of the pause in ms. */
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* ALARM_CTRL_H */

/** @} */
