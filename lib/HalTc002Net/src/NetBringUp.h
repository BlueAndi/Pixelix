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
 * @file   NetBringUp.h
 * @brief  Brings up the WiFi network interface
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef NET_BRING_UP_H
#define NET_BRING_UP_H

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
 * Ensures that the WiFi network interface exists. If it is missing, the
 * AIC8800 driver modules are loaded from the root filesystem.
 */
class NetBringUp
{
public:

    /**
     * AIC8800 platform (BSP) kernel module, loaded first.
     * Unverified on a device, taken from a known working network script.
     */
    static constexpr const char* MODULE_BSP_PATH  = "/lib/modules/4.9.84/aic8800_bsp.ko";

    /**
     * AIC8800 WiFi (FullMAC) kernel module, loaded second.
     * Unverified on a device, taken from a known working network script.
     */
    static constexpr const char* MODULE_FDRV_PATH = "/lib/modules/4.9.84/aic8800_fdrv.ko";

    /**
     * Ensure that the network interface exists. If it does not exist, the
     * driver modules are loaded and it waits until the interface appears.
     * It blocks up to the timeout.
     *
     * @param[in] iface     Interface name, e.g. "wlan0"
     * @param[in] timeoutMs Maximum wait time in ms for the interface to appear
     *
     * @return If the interface exists, it returns true otherwise false.
     */
    static bool ensureInterface(const char* iface, uint32_t timeoutMs);

private:

    /** Poll period in ms, while waiting for the interface to appear. */
    static constexpr uint32_t POLL_PERIOD_MS = 100U;

    NetBringUp();
    ~NetBringUp();
    NetBringUp(const NetBringUp& bringUp);
    NetBringUp& operator=(const NetBringUp& bringUp);

    /**
     * Load a kernel module. An already loaded module is no error.
     *
     * @param[in] path  Path of the kernel module file
     *
     * @return If the module is loaded, it returns true otherwise false.
     */
    static bool loadModule(const char* path);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* NET_BRING_UP_H */

/** @} */
