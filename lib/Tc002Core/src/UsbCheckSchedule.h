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
 * @file   UsbCheckSchedule.h
 * @brief  Schedule of the USB host checks of the supervisor
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef USB_CHECK_SCHEDULE_H
#define USB_CHECK_SCHEDULE_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stddef.h>
#include <stdint.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Decides, when the supervisor checks whether the USB host lost the gadget.
 * The device controller of the TC002 soft disconnects about 2.5 s after the
 * power-on, therefore the host is checked a few times after the start of the
 * supervisor (or of the USB keeper in the Ulanzi fallback). It contains no
 * I/O: the caller asks isCheckDue() periodically and checks the host, if it
 * returns true.
 */
class UsbCheckSchedule
{
public:

    /** Number of USB host checks after the begin. */
    static constexpr size_t CHECK_COUNT = 3U;

    /**
     * Constructs the schedule. No check is due until begin() is called.
     */
    UsbCheckSchedule() :
        m_startMs(0U),
        m_checksDone(0U),
        m_isStarted(false)
    {
    }

    /**
     * Destroys the schedule.
     */
    ~UsbCheckSchedule()
    {
    }

    /**
     * Start the schedule. The check times are relative to this time.
     *
     * @param[in] nowMs Uptime in ms
     */
    void begin(uint32_t nowMs);

    /**
     * Is the next check due? If yes, it counts as done, so every check is
     * reported once. If several checks are overdue, one is reported per call.
     *
     * @param[in] nowMs Uptime in ms (may wrap around)
     *
     * @return If the next check is due, it returns true otherwise false.
     */
    bool isCheckDue(uint32_t nowMs);

    /**
     * Get the number of checks, which were reported as due since begin().
     *
     * @return Number of checks done (0 to CHECK_COUNT)
     */
    size_t getChecksDone() const
    {
        return m_checksDone;
    }

    /**
     * Are all checks done?
     *
     * @return If the schedule was started and all checks are done, it returns true otherwise false.
     */
    bool isFinished() const
    {
        return (true == m_isStarted) && (CHECK_COUNT <= m_checksDone);
    }

private:

    /** Times of the USB host checks after the begin in ms. */
    static constexpr uint32_t CHECK_MS[CHECK_COUNT] = { 5000U, 15000U, 30000U };

    uint32_t                  m_startMs;    /**< Uptime at the begin in ms */
    size_t                    m_checksDone; /**< Number of checks done, index of the next check */
    bool                      m_isStarted;  /**< Was begin() called? */
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* USB_CHECK_SCHEDULE_H */

/** @} */
