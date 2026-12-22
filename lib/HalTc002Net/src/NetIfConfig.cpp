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
 * @file   NetIfConfig.cpp
 * @brief  Linux network interface configuration
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "NetIfConfig.h"

#include <errno.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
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

static void setIpv4(struct sockaddr& sa, uint32_t ip);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Length of a MAC address in bytes. */
static const size_t MAC_LEN = 6U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

bool NetIfConfig::setUp(const char* iface, bool isUp)
{
    bool         isSuccessful = false;
    struct ifreq ifr;

    (void)memset(&ifr, 0, sizeof(ifr));

    if (true == ifIoctl(iface, SIOCGIFFLAGS, ifr))
    {
        if (true == isUp)
        {
            ifr.ifr_flags = static_cast<short>(ifr.ifr_flags | IFF_UP);
        }
        else
        {
            ifr.ifr_flags = static_cast<short>(ifr.ifr_flags & ~IFF_UP);
        }

        isSuccessful = ifIoctl(iface, SIOCSIFFLAGS, ifr);
    }

    return isSuccessful;
}

bool NetIfConfig::exists(const char* iface)
{
    bool isExisting = false;

    if (nullptr != iface)
    {
        isExisting = (0U != if_nametoindex(iface));
    }

    return isExisting;
}

bool NetIfConfig::getMac(const char* iface, uint8_t mac[6])
{
    bool         isSuccessful = false;
    struct ifreq ifr;

    (void)memset(&ifr, 0, sizeof(ifr));

    if ((nullptr != mac) && (true == ifIoctl(iface, SIOCGIFHWADDR, ifr)))
    {
        (void)memcpy(mac, ifr.ifr_hwaddr.sa_data, MAC_LEN);
        isSuccessful = true;
    }

    return isSuccessful;
}

bool NetIfConfig::setAddress(const char* iface, uint32_t ip, uint32_t netmask)
{
    bool         isSuccessful = false;
    struct ifreq ifr;

    (void)memset(&ifr, 0, sizeof(ifr));
    setIpv4(ifr.ifr_addr, ip);

    if (true == ifIoctl(iface, SIOCSIFADDR, ifr))
    {
        (void)memset(&ifr, 0, sizeof(ifr));
        setIpv4(ifr.ifr_netmask, netmask);

        isSuccessful = ifIoctl(iface, SIOCSIFNETMASK, ifr);
    }

    return isSuccessful;
}

bool NetIfConfig::clearAddress(const char* iface)
{
    struct ifreq ifr;

    (void)memset(&ifr, 0, sizeof(ifr));

    /* The kernel deletes the address, if 0.0.0.0 is set. */
    setIpv4(ifr.ifr_addr, 0U);

    return ifIoctl(iface, SIOCSIFADDR, ifr);
}

bool NetIfConfig::setDefaultRoute(const char* iface, uint32_t gateway)
{
    bool isSuccessful = false;

    if ((nullptr != iface) && (IFNAMSIZ > strlen(iface)))
    {
        struct rtentry route;
        char           devName[IFNAMSIZ];
        int            error = 0;

        /* Replace an existing default route. The kernel adds a default route
         * with another gateway as second route, therefore it is cleared first.
         */
        (void)clearDefaultRoute(iface);

        (void)memset(&route, 0, sizeof(route));
        (void)strncpy(devName, iface, sizeof(devName));
        setIpv4(route.rt_dst, 0U);
        setIpv4(route.rt_genmask, 0U);
        setIpv4(route.rt_gateway, gateway);
        route.rt_flags = RTF_UP | RTF_GATEWAY;
        route.rt_dev   = devName;

        error          = routeIoctl(SIOCADDRT, route);

        if (0 != error)
        {
            LOG_ERROR("Failed to set the default route over %s: %s", iface, strerror(error));
        }
        else
        {
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

bool NetIfConfig::clearDefaultRoute(const char* iface)
{
    bool isSuccessful = false;

    if ((nullptr != iface) && (IFNAMSIZ > strlen(iface)))
    {
        struct rtentry route;
        char           devName[IFNAMSIZ];
        int            error = 0;

        (void)memset(&route, 0, sizeof(route));
        (void)strncpy(devName, iface, sizeof(devName));
        setIpv4(route.rt_dst, 0U);
        setIpv4(route.rt_genmask, 0U);
        setIpv4(route.rt_gateway, 0U);
        route.rt_flags = RTF_UP;
        route.rt_dev   = devName;

        error          = routeIoctl(SIOCDELRT, route);

        /* ESRCH: there is no default route, which is the requested state. */
        if ((0 != error) && (ESRCH != error))
        {
            LOG_ERROR("Failed to clear the default route over %s: %s", iface, strerror(error));
        }
        else
        {
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool NetIfConfig::ifIoctl(const char* iface, int request, struct ifreq& ifr)
{
    bool isSuccessful = false;

    if ((nullptr == iface) || (IFNAMSIZ <= strlen(iface)))
    {
        LOG_ERROR("Invalid interface name.");
    }
    else
    {
        const int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);

        if (0 > fd)
        {
            LOG_ERROR("Failed to create control socket: %s", strerror(errno));
        }
        else
        {
            int result = -1;

            (void)strncpy(ifr.ifr_name, iface, sizeof(ifr.ifr_name));

            do
            {
                result = ioctl(fd, request, &ifr);
            }
            while ((0 > result) && (EINTR == errno));

            if (0 > result)
            {
                LOG_ERROR("ioctl 0x%x on %s failed: %s", static_cast<unsigned int>(request), iface, strerror(errno));
            }
            else
            {
                isSuccessful = true;
            }

            (void)close(fd);
        }
    }

    return isSuccessful;
}

int NetIfConfig::routeIoctl(int request, struct rtentry& route)
{
    int       error = 0;
    const int fd    = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);

    if (0 > fd)
    {
        error = errno;
    }
    else
    {
        int result = -1;

        do
        {
            result = ioctl(fd, request, &route);
        }
        while ((0 > result) && (EINTR == errno));

        if (0 > result)
        {
            error = errno;
        }

        (void)close(fd);
    }

    return error;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Set an IPv4 address into a generic socket address.
 *
 * @param[out] sa   Socket address
 * @param[in]  ip   IPv4 address in host byte order
 */
static void setIpv4(struct sockaddr& sa, uint32_t ip)
{
    struct sockaddr_in addr;

    static_assert(sizeof(struct sockaddr) == sizeof(struct sockaddr_in), "struct sockaddr_in does not fit into struct sockaddr.");

    (void)memset(&addr, 0, sizeof(addr));
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = htonl(ip);

    (void)memcpy(&sa, &addr, sizeof(addr));
}
