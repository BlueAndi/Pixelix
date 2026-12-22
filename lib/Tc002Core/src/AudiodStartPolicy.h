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
 * @file   AudiodStartPolicy.h
 * @brief  Start policy of the Ulanzi TC002 audio helper
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * Decides when Pixelix may start the audio helper (again). A helper, which
 * exits before it reported ready, is a failed start: the next attempt waits
 * RETRY_DELAY_MS after that failure, and after MAX_FAILED_STARTS failed starts
 * in a row the policy gives up until Pixelix restarts. A helper, which exits
 * after it reported ready, may be restarted at once.
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef AUDIOD_START_POLICY_H
#define AUDIOD_START_POLICY_H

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
 * Start policy of the audio helper. Pure logic, the caller provides the time.
 */
class AudiodStartPolicy
{
public:

    /** Delay after a failed start until the next attempt in ms. */
    static constexpr uint32_t RETRY_DELAY_MS   = 10000U;

    /** Number of failed starts in a row, after which the policy gives up. */
    static constexpr uint8_t MAX_FAILED_STARTS = 3U;

    /**
     * Constructs the policy, which allows the first start at once.
     */
    AudiodStartPolicy();

    /**
     * Destroys the policy.
     */
    ~AudiodStartPolicy();

    /**
     * May the helper be started now?
     *
     * @param[in] nowMs Current time in ms, may wrap around
     *
     * @return If a start is allowed, it returns true otherwise false.
     */
    bool mayStart(uint32_t nowMs) const;

    /**
     * The helper was started.
     *
     * @param[in] nowMs Current time in ms
     */
    void onStarted(uint32_t nowMs);

    /**
     * The helper reported ready. Resets the count of failed starts.
     */
    void onReady();

    /**
     * The helper exited. It is a failed start, if it did not report ready since it was started.
     *
     * @param[in] nowMs Current time in ms
     */
    void onExit(uint32_t nowMs);

    /**
     * Did the policy give up?
     *
     * @return If it gave up, it returns true otherwise false.
     */
    bool isGivenUp() const;

private:

    uint8_t  m_failedStarts; /**< Number of failed starts in a row. */
    bool     m_isReady;      /**< Did the helper report ready since its last start? */
    bool     m_hasFailed;    /**< Was the last exit a failed start? */
    uint32_t m_failedAtMs;   /**< Time of the last failed start in ms. */
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* AUDIOD_START_POLICY_H */

/** @} */
