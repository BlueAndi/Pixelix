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
 * @file   NetIfConfig.h
 * @brief  Linux network interface configuration
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef NET_IF_CONFIG_H
#define NET_IF_CONFIG_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <net/if.h>
#include <net/route.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Configures an IPv4 network interface with ioctl() calls, like ifconfig and
 * route do. All IP addresses are in host byte order. It requires root.
 */
class NetIfConfig
{
public:

    /**
     * Set the interface administratively up or down.
     *
     * @param[in] iface Interface name
     * @param[in] isUp  If true, the interface is set up otherwise down.
     *
     * @return If successful, it will return true otherwise false.
     */
    static bool setUp(const char* iface, bool isUp);

    /**
     * Does the interface exist?
     *
     * @param[in] iface Interface name
     *
     * @return If the interface exists, it returns true otherwise false.
     */
    static bool exists(const char* iface);

    /**
     * Get the hardware (MAC) address of the interface.
     *
     * @param[in]  iface    Interface name
     * @param[out] mac      MAC address
     *
     * @return If successful, it will return true otherwise false.
     */
    static bool getMac(const char* iface, uint8_t mac[6]);

    /**
     * Set the IPv4 address and netmask of the interface.
     *
     * @param[in] iface     Interface name
     * @param[in] ip        IPv4 address
     * @param[in] netmask   Netmask
     *
     * @return If successful, it will return true otherwise false.
     */
    static bool setAddress(const char* iface, uint32_t ip, uint32_t netmask);

    /**
     * Remove the IPv4 address of the interface. The routes over it are
     * removed by the kernel too.
     *
     * @param[in] iface Interface name
     *
     * @return If successful, it will return true otherwise false.
     */
    static bool clearAddress(const char* iface);

    /**
     * Set the default route over the interface. An existing default route
     * over the interface is replaced.
     *
     * @param[in] iface     Interface name
     * @param[in] gateway   Gateway IPv4 address
     *
     * @return If successful, it will return true otherwise false.
     */
    static bool setDefaultRoute(const char* iface, uint32_t gateway);

    /**
     * Remove the default route over the interface. A missing default route
     * is no error.
     *
     * @param[in] iface Interface name
     *
     * @return If successful, it will return true otherwise false.
     */
    static bool clearDefaultRoute(const char* iface);

private:

    NetIfConfig();
    ~NetIfConfig();
    NetIfConfig(const NetIfConfig& config);
    NetIfConfig& operator=(const NetIfConfig& config);

    /**
     * Run an interface ioctl() on a temporary control socket. The interface
     * name is copied into the request.
     *
     * @param[in]     iface     Interface name
     * @param[in]     request   ioctl() request
     * @param[in,out] ifr       Interface request, the name is set by this method.
     *
     * @return If successful, it will return true otherwise false.
     */
    static bool ifIoctl(const char* iface, int request, struct ifreq& ifr);

    /**
     * Run a routing ioctl() on a temporary control socket.
     *
     * @param[in] request   ioctl() request (SIOCADDRT or SIOCDELRT)
     * @param[in] route     Route entry
     *
     * @return 0 if successful, otherwise the errno value.
     */
    static int routeIoctl(int request, struct rtentry& route);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* NET_IF_CONFIG_H */

/** @} */
