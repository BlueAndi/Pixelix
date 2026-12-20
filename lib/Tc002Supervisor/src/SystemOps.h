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
 * @file   SystemOps.h
 * @brief  System operations of the supervisor on the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef SYSTEM_OPS_H
#define SYSTEM_OPS_H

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
 * System operations: clock, USB gadget reconnect, Android like system
 * properties and the start of the stock Ulanzi application.
 */
class SystemOps
{
public:

    /**
     * Get the monotonic uptime.
     *
     * @return Uptime in milliseconds (wraps around).
     */
    static uint32_t getUptimeMs();

    /**
     * Sleep. A signal interruption continues the sleep with the remaining time.
     *
     * @param[in] ms    Time in milliseconds
     */
    static void sleepMs(uint32_t ms);

    /**
     * Has the USB host lost the gadget? The device controller reports the
     * speed "UNKNOWN" then (its state stays "configured").
     *
     * @return If the current speed reads UNKNOWN, it returns true otherwise false.
     */
    static bool isUsbHostLost();

    /**
     * Start the USB gadget reconnect (soft disconnect, about 100 ms pause,
     * connect) in a detached child process (own session, no inherited file
     * descriptors). The sysfs writes may block, therefore the caller never
     * waits for them: it polls the child with waitpid(WNOHANG) and kills it
     * with SIGKILL, if it takes too long. The child exits with 0 on success,
     * otherwise with 1.
     *
     * Only use it if the host lost the gadget: a reconnect while the host is
     * connected lost USB for good on the device.
     *
     * @return Process id of the child, or a negative value on failure.
     */
    static int startUsbReconnect();

    /**
     * Set a system property with /bin/setprop. It blocks until setprop exits,
     * at most for 2 s.
     *
     * @param[in] name  Property name
     * @param[in] value Property value
     *
     * @return If setprop exited with 0, it returns true otherwise false.
     */
    static bool setProperty(const char* name, const char* value);

    /**
     * Start the stock Ulanzi application in this process: copy the stock
     * configuration to /tmp/EasyUI.cfg and execute /bin/zkgui. The caller must
     * restore the default signal handling before. It returns only on failure.
     */
    static void execUlanziFallback();

private:

    SystemOps();
    ~SystemOps();
    SystemOps(const SystemOps& ops);
    SystemOps& operator=(const SystemOps& ops);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* SYSTEM_OPS_H */

/** @} */
