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
 * @file   UsbKeeper.h
 * @brief  Keeps the USB gadget of the Ulanzi TC002 reachable after the boot
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef USB_KEEPER_H
#define USB_KEEPER_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <UsbCheckSchedule.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * The device controller of the TC002 soft disconnects about 2.5 s after the
 * power-on, so the host loses adb. At the times of the UsbCheckSchedule the
 * keeper checks, whether the host lost the gadget, and reconnects it in a
 * detached child only then (a reconnect while the host is connected lost USB
 * for good on the device). The child is polled without blocking and killed,
 * if it does not finish in time.
 *
 * The supervisor processes it in its run loop. In the Ulanzi fallback, where
 * no supervisor runs, the bootstrap library starts "supervisor usb-keeper",
 * which runs only the keeper (see run()).
 */
class UsbKeeper
{
public:

    /**
     * Constructs the USB keeper. No check is done until begin() is called.
     */
    UsbKeeper();

    /**
     * Destroys the USB keeper. A running reconnect child is not waited for.
     */
    ~UsbKeeper();

    /**
     * Start the checks. The check times are relative to this time.
     *
     * @param[in] nowMs Uptime in ms
     */
    void begin(uint32_t nowMs);

    /**
     * Poll the reconnect child or check the host, if a check is due. It never
     * blocks.
     *
     * @param[in] nowMs Uptime in ms
     */
    void process(uint32_t nowMs);

    /**
     * Has the keeper nothing more to do? All checks are done and no reconnect
     * child is running, which was not killed yet.
     *
     * @return If finished, it returns true otherwise false.
     */
    bool isFinished() const;

    /**
     * Run only the USB keeper until it is finished (about 30 s), the command
     * "supervisor usb-keeper" of the Ulanzi fallback. It logs to stderr only
     * and touches neither a system property nor a file in /data.
     */
    static void run();

private:

    /** Period of the run loop of run() in ms. */
    static constexpr uint32_t TICK_MS              = 100U;

    /** Time in ms, after which the reconnect child is killed. */
    static constexpr uint32_t RECONNECT_TIMEOUT_MS = 2000U;

    UsbCheckSchedule          m_schedule;      /**< Times of the host checks */
    int                       m_childPid;      /**< Reconnect child, negative if none */
    uint32_t                  m_childStartMs;  /**< Start time of the reconnect child in ms */
    bool                      m_isChildKilled; /**< Was SIGKILL sent to the reconnect child? */

    /**
     * Poll the reconnect child without blocking and kill it, if it takes too long.
     *
     * @param[in] nowMs Uptime in ms
     */
    void pollChild(uint32_t nowMs);

    /**
     * Check the host and start the reconnect child, if the host lost the gadget.
     *
     * @param[in] nowMs Uptime in ms
     */
    void checkHost(uint32_t nowMs);

    UsbKeeper(const UsbKeeper& keeper);
    UsbKeeper& operator=(const UsbKeeper& keeper);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* USB_KEEPER_H */

/** @} */
