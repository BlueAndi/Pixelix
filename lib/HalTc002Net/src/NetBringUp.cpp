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
 * @file   NetBringUp.cpp
 * @brief  Brings up the WiFi network interface
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "NetBringUp.h"
#include "NetIfConfig.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include <Logging.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/* musl has no finit_module() wrapper, therefore the system call is used. */
#ifndef SYS_finit_module
#error "SYS_finit_module is not available."
#endif

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void sleepMs(uint32_t ms);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/******************************************************************************
 * Public Methods
 *****************************************************************************/

bool NetBringUp::ensureInterface(const char* iface, uint32_t timeoutMs)
{
    bool isExisting = false;

    if (nullptr == iface)
    {
        LOG_ERROR("No interface name.");
    }
    else if (true == NetIfConfig::exists(iface))
    {
        /* Nothing to do. */
        isExisting = true;
    }
    else if ((false == loadModule(MODULE_BSP_PATH)) || (false == loadModule(MODULE_FDRV_PATH)))
    {
        LOG_ERROR("Failed to load the WiFi driver.");
    }
    else
    {
        uint32_t waitedMs = 0U;

        isExisting        = NetIfConfig::exists(iface);

        while ((false == isExisting) && (timeoutMs > waitedMs))
        {
            sleepMs(POLL_PERIOD_MS);
            waitedMs   += POLL_PERIOD_MS;
            isExisting  = NetIfConfig::exists(iface);
        }

        if (false == isExisting)
        {
            LOG_ERROR("Interface %s did not appear within %u ms.", iface, static_cast<unsigned int>(timeoutMs));
        }
        else
        {
            LOG_INFO("Interface %s is available.", iface);
        }
    }

    return isExisting;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool NetBringUp::loadModule(const char* path)
{
    bool      isLoaded = false;
    const int fd       = open(path, O_RDONLY | O_CLOEXEC);

    if (0 > fd)
    {
        LOG_ERROR("Failed to open %s: %s", path, strerror(errno));
    }
    else
    {
        long result = -1;

        do
        {
            result = syscall(SYS_finit_module, fd, "", 0);
        }
        while ((0 > result) && (EINTR == errno));

        if (0 == result)
        {
            LOG_INFO("Loaded %s.", path);
            isLoaded = true;
        }
        else if (EEXIST == errno)
        {
            /* Already loaded, e.g. by the stock application. */
            isLoaded = true;
        }
        else
        {
            LOG_ERROR("Failed to load %s: %s", path, strerror(errno));
        }

        (void)close(fd);
    }

    return isLoaded;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Sleep for the given time. A signal interruption continues the sleep with
 * the remaining time.
 *
 * @param[in] ms    Time in milliseconds
 */
static void sleepMs(uint32_t ms)
{
    struct timespec request;
    struct timespec remaining;

    request.tv_sec  = static_cast<time_t>(ms / 1000U);
    request.tv_nsec = static_cast<long>((ms % 1000U) * 1000000U);

    while ((0 != nanosleep(&request, &remaining)) && (EINTR == errno))
    {
        request = remaining;
    }
}
