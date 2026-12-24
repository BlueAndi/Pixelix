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
 * @file   InitServices.h
 * @brief  Stop and start of the init services of the device
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef INIT_SERVICES_H
#define INIT_SERVICES_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stddef.h>
#include <stdint.h>
#include <string>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Stops and starts the init services of the device with the properties
 * ctl.stop and ctl.start, as the install script of milestone 3 did.
 * wpa_supplicant is never stopped, so Wi-Fi (and wlan0) stays up.
 */
class InitServices
{
public:

    /** Services, which are stopped in addition to free RAM for the image build. */
    static const char* const BUILD_SERVICES[];

    /** Number of BUILD_SERVICES. */
    static const size_t BUILD_SERVICES_COUNT;

    /** Services, which are stopped in addition to free RAM for a restore. */
    static const char* const RESTORE_SERVICES[];

    /** Number of RESTORE_SERVICES. */
    static const size_t RESTORE_SERVICES_COUNT;

    /**
     * Stop the stock app (or the installed Pixelix, service zkswe), the
     * Bluetooth attach (hciattach) and further services, wait until each
     * reports stopped and kill Pixelix instances of the developer run script.
     *
     * @param[in] extra         Further services, may be nullptr if extraCount is 0
     * @param[in] extraCount    Number of further services
     *
     * @return If every service stopped, it returns true otherwise false (the name is logged).
     */
    static bool stop(const char* const* extra, size_t extraCount);

    /**
     * Start logd, zkdaemon, zkdisp, hciattach and zkswe (stock app or
     * installed Pixelix) again. Each start is tried a few times.
     *
     * @return If every start succeeded, it returns true otherwise false.
     */
    static bool startAll();

    /**
     * Read a system property with /bin/getprop.
     *
     * @param[in]  name     Property name
     * @param[out] value    Value without line feed, empty if the property does not exist
     *
     * @return If getprop ran successfully, it returns true otherwise false.
     */
    static bool getProperty(const char* name, std::string& value);

    /**
     * Disable adb over the network for the current boot: the stock firmware
     * lets adbd listen on TCP port 5555 without authentication and with a
     * root shell. Sets service.adb.tcp.port to 0 (like "adb usb") and restarts
     * adbd, which ends all adb sessions. adb over USB stays. After a reboot
     * the default of /etc/default.prop applies again, so the Ulanzi fallback
     * keeps adb over the network for the recovery. Does nothing, if the
     * property is already 0 (e.g. set by a previous supervisor instance).
     *
     * @return If adb over the network is disabled, it returns true otherwise false.
     */
    static bool disableNetworkAdb();

private:

    /** Number of polls (1 s apart) until a service reports stopped. */
    static constexpr uint32_t STOP_POLLS         = 30U;

    /** Time between two polls of a service state in ms. */
    static constexpr uint32_t STOP_POLL_MS       = 1000U;

    /** Attempts of a start. */
    static constexpr uint32_t START_ATTEMPTS     = 3U;

    /** Time between two start attempts in ms. */
    static constexpr uint32_t START_RETRY_MS     = 2000U;

    /** Maximum run time of getprop in ms. */
    static constexpr uint32_t GETPROP_TIMEOUT_MS = 2000U;

    /**
     * Wait until a service reports stopped (or does not exist).
     *
     * @param[in] name  Service name
     *
     * @return If it stopped in time, it returns true otherwise false.
     */
    static bool waitStopped(const char* name);

    /**
     * Start a service. The start is tried a few times.
     *
     * @param[in] name  Service name
     *
     * @return If the start succeeded, it returns true otherwise false (the name is logged).
     */
    static bool startService(const char* name);

    /**
     * Kill the Pixelix instances of the developer run script with SIGKILL.
     */
    static void killPixelixInstances();

    InitServices();
    ~InitServices();
    InitServices(const InitServices& services);
    InitServices& operator=(const InitServices& services);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* INIT_SERVICES_H */

/** @} */
