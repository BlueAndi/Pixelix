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
 * @file   TcClockDrv.cpp
 * @brief  Clock driver of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * Implements the ClockDrv of HalNative/src/ClockDrv.h, which is compiled out
 * there with CONFIG_HAL_NATIVE_NET_STUB = 0. The TC002 has no RTC, the system
 * time is set by the SNTP client of the network worker. Until the first
 * synchronization no time is provided.
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <ClockDrv.h>

#include <stdlib.h>
#include <Logging.h>

#include "NetWorker.h"

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

#if (0 != CONFIG_HAL_NATIVE_NET_STUB)
#error "HalTc002Net requires CONFIG_HAL_NATIVE_NET_STUB = 0."
#endif /* (0 != CONFIG_HAL_NATIVE_NET_STUB) */

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/******************************************************************************
 * Prototypes
 *****************************************************************************/

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/******************************************************************************
 * Public Methods
 *****************************************************************************/

void ClockDrv::init(const String& timeZone, const String& ntpServerAddress)
{
    /* The C library works in UTC, the local time follows the POSIX TZ variable. */
    if (0 != setenv("TZ", timeZone.c_str(), 1))
    {
        LOG_ERROR("Failed to set the time zone.");
    }

    tzset();

    NetWorker::getInstance().setTime(timeZone, ntpServerAddress);

    m_isInitialized = true;
}

bool ClockDrv::getTime(struct tm& timeInfo)
{
    bool status = false;

    if (true == NetWorker::getInstance().isTimeValid())
    {
        const time_t now = time(nullptr);

        status           = (nullptr != localtime_r(&now, &timeInfo));
    }

    return status;
}

bool ClockDrv::getTimeUtc(struct tm& timeInfo)
{
    bool status = false;

    if (true == NetWorker::getInstance().isTimeValid())
    {
        const time_t now = time(nullptr);

        status           = (nullptr != gmtime_r(&now, &timeInfo));
    }

    return status;
}

bool ClockDrv::getTzTime(const char* tz, struct tm& timeInfo)
{
    /* Like on the host: only the configured time zone is supported. */
    (void)tz;

    return getTime(timeInfo);
}

long ClockDrv::getCurrentTimeZoneOffset() const
{
    const time_t now         = time(nullptr);
    long         offsetInSec = 0;
    struct tm    localTimeInfo;
    struct tm    gmTimeInfo;

    if ((nullptr != localtime_r(&now, &localTimeInfo)) && (nullptr != gmtime_r(&now, &gmTimeInfo)))
    {
        /* mktime() shall interpret both with the same daylight saving flag,
         * otherwise the daylight saving time offset would be lost.
         */
        gmTimeInfo.tm_isdst = localTimeInfo.tm_isdst;
        offsetInSec         = static_cast<long>(mktime(&localTimeInfo)) - static_cast<long>(mktime(&gmTimeInfo));
    }

    return offsetInSec;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
