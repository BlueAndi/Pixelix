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
 * @file   SystemOps.cpp
 * @brief  System operations of the supervisor on the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "SystemOps.h"
#include "ChildProcess.h"
#include "LinuxFileOps.h"
#include "SupervisorLog.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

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

static bool writeSysfs(const char* path, const char* value);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Soft connect control of the USB device controller. */
static const char* USB_SOFT_CONNECT_PATH  = "/sys/class/udc/soc:Sstar-udc/soft_connect";

/** Current speed of the USB device controller ("UNKNOWN" if the host lost the gadget). */
static const char* USB_CURRENT_SPEED_PATH = "/sys/class/udc/soc:Sstar-udc/current_speed";

/** Speed value of the USB device controller, if no host is connected. */
static const char* USB_SPEED_UNKNOWN      = "UNKNOWN";

/** Upper bound (exclusive) of the file descriptors, which the USB reconnect child closes. */
static const int USB_CHILD_MAX_FD         = 1024;

/** Pause between the USB disconnect and connect in ms. */
static const uint32_t USB_PAUSE_MS        = 100U;

/** Program, which sets a system property. */
static const char* SETPROP_PATH           = "/bin/setprop";

/** Maximum run time of setprop in ms. */
static const uint32_t SETPROP_TIMEOUT_MS  = 2000U;

/** Configuration of the stock Ulanzi application, saved by the installation. */
static const char* ULANZI_CFG_PATH        = "/res/etc/EasyUI-ulanzi.cfg";

/** Configuration, which zkgui loads. */
static const char* EASYUI_CFG_PATH        = "/tmp/EasyUI.cfg";

/** GUI host program of the stock application. */
static const char* ZKGUI_PATH             = "/bin/zkgui";

/******************************************************************************
 * Public Methods
 *****************************************************************************/

uint32_t SystemOps::getUptimeMs()
{
    struct timespec now;
    uint64_t        ms = 0U;

    if (0 == clock_gettime(CLOCK_MONOTONIC, &now))
    {
        ms = (static_cast<uint64_t>(now.tv_sec) * 1000U) + (static_cast<uint64_t>(now.tv_nsec) / 1000000U);
    }

    /* Wraps around, the users calculate with unsigned differences. */
    return static_cast<uint32_t>(ms);
}

void SystemOps::sleepMs(uint32_t ms)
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

bool SystemOps::isUsbHostLost()
{
    bool      isLost = false;
    char      speed[16U];
    const int fd = open(USB_CURRENT_SPEED_PATH, O_RDONLY | O_CLOEXEC);

    if (0 <= fd)
    {
        const size_t  expectedLen = strlen(USB_SPEED_UNKNOWN);
        const ssize_t count       = read(fd, speed, sizeof(speed));

        if ((static_cast<ssize_t>(expectedLen) <= count) && (0 == strncmp(speed, USB_SPEED_UNKNOWN, expectedLen)))
        {
            isLost = true;
        }

        (void)close(fd);
    }

    return isLost;
}

int SystemOps::startUsbReconnect()
{
    const pid_t pid = fork();

    if (0 == pid)
    {
        int fd;
        int exitCode = 1;

        /* Detached: own session and no file descriptor of the supervisor (e.g. of an adb session). */
        (void)setsid();

        for (fd = 0; fd < USB_CHILD_MAX_FD; ++fd)
        {
            (void)close(fd);
        }

        if (true == writeSysfs(USB_SOFT_CONNECT_PATH, "disconnect"))
        {
            sleepMs(USB_PAUSE_MS);

            if (true == writeSysfs(USB_SOFT_CONNECT_PATH, "connect"))
            {
                exitCode = 0;
            }
        }

        _exit(exitCode);
    }

    return static_cast<int>(pid);
}

bool SystemOps::setProperty(const char* name, const char* value)
{
    bool         isSuccessful = false;
    ChildProcess helper;
    const char*  argv[] = { SETPROP_PATH, name, value, nullptr };

    if ((nullptr == name) || (nullptr == value))
    {
        SupervisorLog::write("Invalid property.");
    }
    else if (ChildProcess::START_OK != helper.start(argv, "/", -1))
    {
        SupervisorLog::write("Failed to run %s.", SETPROP_PATH);
    }
    else
    {
        isSuccessful = helper.waitExit(SETPROP_TIMEOUT_MS);

        if (true == isSuccessful)
        {
            SupervisorLog::write("Property %s set to %s.", name, value);
        }
        else
        {
            SupervisorLog::write("Failed to set property %s.", name);
        }
    }

    return isSuccessful;
}

void SystemOps::execUlanziFallback()
{
    const char* argv[] = { ZKGUI_PATH, nullptr };

    /* Without the saved configuration (no installation in res), zkgui uses the
     * configuration which zkdaemon copied, so the start is still tried.
     */
    if (false == LinuxFileOps::copyFile(ULANZI_CFG_PATH, EASYUI_CFG_PATH, 0644))
    {
        SupervisorLog::write("No Ulanzi configuration copied, start %s anyway.", ZKGUI_PATH);
    }

    SupervisorLog::write("Start the Ulanzi application %s.", ZKGUI_PATH);

    /* execve() does not modify the arguments, the cast is required by its POSIX signature. */
    (void)execve(ZKGUI_PATH, const_cast<char* const*>(argv), environ);

    SupervisorLog::write("Failed to start %s: %s", ZKGUI_PATH, strerror(errno));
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

/**
 * Write a value to a sysfs attribute.
 *
 * @param[in] path  Attribute path
 * @param[in] value Value
 *
 * @return If successful, it returns true otherwise false.
 */
static bool writeSysfs(const char* path, const char* value)
{
    bool      isSuccessful = false;
    const int fd           = open(path, O_WRONLY | O_CLOEXEC);

    if (0 <= fd)
    {
        isSuccessful = LinuxFileOps::writeAll(fd, reinterpret_cast<const uint8_t*>(value), strlen(value));
        (void)close(fd);
    }

    return isSuccessful;
}
