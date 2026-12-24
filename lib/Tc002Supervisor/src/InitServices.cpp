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
 * @file   InitServices.cpp
 * @brief  Stop and start of the init services of the device
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "InitServices.h"
#include "ChildProcess.h"
#include "DeviceInfo.h"
#include "SupervisorLog.h"
#include "SystemOps.h"

#include <DeviceText.h>
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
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

static bool servicesIsPid(const char* name);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Services, which are always stopped: the stock app (or an installed Pixelix) and the Bluetooth attach. */
static const char* const APP_SERVICES[]                = { "zkswe", "hciattach" };

/** Services, which are started again, the stock app last (it uses the others). */
static const char* const START_SERVICES[]              = { "logd", "zkdaemon", "zkdisp", "hciattach", "zkswe" };

/** Program, which reads a system property. */
static const char* GETPROP_PATH                        = "/bin/getprop";

/** Upper bound of the entries of /proc, which are checked for Pixelix instances. */
static const size_t MAX_PROC_ENTRIES                   = 4096U;

/** Upper bound of the output of getprop in byte, the rest is discarded. */
static const size_t MAX_PROPERTY_SIZE                  = 256U;

/** Poll period while reading the output of getprop in ms. */
static const int GETPROP_POLL_MS                       = 100;

/** Init service of the adb daemon. */
static const char* ADB_SERVICE                         = "adbd";

/** Property with the TCP port of adbd (5555 in /etc/default.prop). */
static const char* ADB_TCP_PORT_PROPERTY               = "service.adb.tcp.port";

/** TCP port value, which disables adb over the network (as set by "adb usb"). */
static const char* ADB_TCP_PORT_OFF                    = "0";

/******************************************************************************
 * Public Methods
 *****************************************************************************/

const char* const InitServices::BUILD_SERVICES[]       = { "zkdisp", "zkdaemon", "logd" };
const size_t      InitServices::BUILD_SERVICES_COUNT   = sizeof(InitServices::BUILD_SERVICES) / sizeof(InitServices::BUILD_SERVICES[0U]);

const char* const InitServices::RESTORE_SERVICES[]     = { "zkdisp" };
const size_t      InitServices::RESTORE_SERVICES_COUNT = sizeof(InitServices::RESTORE_SERVICES) / sizeof(InitServices::RESTORE_SERVICES[0U]);

bool              InitServices::stop(const char* const* extra, size_t extraCount)
{
    const size_t appCount  = sizeof(APP_SERVICES) / sizeof(APP_SERVICES[0U]);
    const size_t realExtra = (nullptr != extra) ? extraCount : 0U;
    bool         isStopped = true;

    for (size_t idx = 0U; idx < (appCount + realExtra); ++idx)
    {
        const char* name = (idx < appCount) ? APP_SERVICES[idx] : extra[idx - appCount];

        (void)SystemOps::setProperty("ctl.stop", name);
    }

    for (size_t idx = 0U; (idx < (appCount + realExtra)) && (true == isStopped); ++idx)
    {
        const char* name = (idx < appCount) ? APP_SERVICES[idx] : extra[idx - appCount];

        isStopped        = waitStopped(name);
    }

    if (true == isStopped)
    {
        killPixelixInstances();
    }

    return isStopped;
}

bool InitServices::startAll()
{
    bool isSuccessful = true;

    for (size_t idx = 0U; idx < (sizeof(START_SERVICES) / sizeof(START_SERVICES[0U])); ++idx)
    {
        if (false == startService(START_SERVICES[idx]))
        {
            isSuccessful = false;
        }
    }

    return isSuccessful;
}

bool InitServices::disableNetworkAdb()
{
    bool        isDisabled = false;
    std::string port;

    if (false == getProperty(ADB_TCP_PORT_PROPERTY, port))
    {
        SupervisorLog::write("Failed to read %s, adb over the network is not disabled.", ADB_TCP_PORT_PROPERTY);
    }
    else if (ADB_TCP_PORT_OFF == port)
    {
        /* Already disabled in this boot, a restart of adbd would only end the adb sessions. */
        isDisabled = true;
    }
    else if (false == SystemOps::setProperty(ADB_TCP_PORT_PROPERTY, ADB_TCP_PORT_OFF))
    {
        SupervisorLog::write("adb over the network is not disabled.");
    }
    else
    {
        /* adbd reads the port only at its start. ctl.restart is ignored by this init,
         * and a ctl.start before the stop completed is ignored too.
         */
        const bool isStopped = (true == SystemOps::setProperty("ctl.stop", ADB_SERVICE)) && (true == waitStopped(ADB_SERVICE));

        /* Start in any case: without adbd the device is not reachable over USB either. */
        if ((true == startService(ADB_SERVICE)) && (true == isStopped))
        {
            SupervisorLog::write("adb over the network disabled, adb over USB stays.");
            isDisabled = true;
        }
    }

    return isDisabled;
}

bool InitServices::getProperty(const char* name, std::string& value)
{
    bool         isSuccessful = false;
    int          fds[2U]      = { -1, -1 };
    ChildProcess helper;
    const char*  argv[] = { GETPROP_PATH, name, nullptr };

    value.clear();

    if (nullptr == name)
    {
        SupervisorLog::write("Invalid property.");
    }
    else if (0 != pipe2(fds, O_CLOEXEC))
    {
        SupervisorLog::write("Failed to create a pipe for %s.", GETPROP_PATH);
    }
    else
    {
        const ChildProcess::StartResult result  = helper.start(argv, "/", fds[1U]);
        const uint32_t                  startMs = SystemOps::getUptimeMs();
        bool                            isEnd   = false;

        (void)close(fds[1U]);

        /* Read until the end of the output, at most until the timeout. */
        while ((ChildProcess::START_OK == result) && (false == isEnd) && (GETPROP_TIMEOUT_MS > (SystemOps::getUptimeMs() - startMs)))
        {
            struct pollfd entry;
            char          buffer[64U];

            entry.fd      = fds[0U];
            entry.events  = POLLIN;
            entry.revents = 0;

            if (0 < poll(&entry, 1U, GETPROP_POLL_MS))
            {
                const ssize_t count = read(fds[0U], buffer, sizeof(buffer));

                if (0 >= count)
                {
                    isEnd = true;
                }
                else if (MAX_PROPERTY_SIZE >= (value.size() + static_cast<size_t>(count)))
                {
                    (void)value.append(buffer, static_cast<size_t>(count));
                }
                else
                {
                    /* Too long, the rest is discarded. */
                }
            }
        }

        (void)close(fds[0U]);

        if (ChildProcess::START_OK != result)
        {
            SupervisorLog::write("Failed to run %s.", GETPROP_PATH);
        }
        else
        {
            isSuccessful = helper.waitExit(GETPROP_TIMEOUT_MS);
        }

        value = DeviceText::trim(value);
    }

    return isSuccessful;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool InitServices::waitStopped(const char* name)
{
    const std::string property  = std::string("init.svc.") + name;
    bool              isStopped = false;

    for (uint32_t pollIdx = 0U; (pollIdx < STOP_POLLS) && (false == isStopped); ++pollIdx)
    {
        std::string state;

        if (0U < pollIdx)
        {
            SystemOps::sleepMs(STOP_POLL_MS);
        }

        /* An empty state means, that the device has no such service. */
        if ((true == getProperty(property.c_str(), state)) && ((true == state.empty()) || ("stopped" == state)))
        {
            isStopped = true;
        }
    }

    if (false == isStopped)
    {
        SupervisorLog::write("The %s service did not stop.", name);
    }

    return isStopped;
}

bool InitServices::startService(const char* name)
{
    bool isStarted = false;

    for (uint32_t attempt = 0U; (attempt < START_ATTEMPTS) && (false == isStarted); ++attempt)
    {
        if (0U < attempt)
        {
            SystemOps::sleepMs(START_RETRY_MS);
        }

        isStarted = SystemOps::setProperty("ctl.start", name);
    }

    if (false == isStarted)
    {
        SupervisorLog::write("Could not start the %s service.", name);
    }

    return isStarted;
}

void InitServices::killPixelixInstances()
{
    DIR* dir = opendir("/proc");

    if (nullptr == dir)
    {
        SupervisorLog::write("Failed to list the processes.");
    }
    else
    {
        const pid_t    ownPid = getpid();
        struct dirent* entry  = readdir(dir);
        size_t         count  = 0U;

        while ((nullptr != entry) && (MAX_PROC_ENTRIES > count))
        {
            std::string cmdline;

            if ((true == servicesIsPid(entry->d_name)) && (true == DeviceInfo::readText(std::string("/proc/") + entry->d_name + "/cmdline", cmdline)))
            {
                const pid_t pid = static_cast<pid_t>(atoi(entry->d_name));

                if ((ownPid != pid) && (true == DeviceText::isPixelixCommandLine(cmdline)))
                {
                    SupervisorLog::write("Kill the Pixelix instance %d.", static_cast<int>(pid));
                    (void)kill(pid, SIGKILL);
                }
            }

            ++count;
            entry = readdir(dir);
        }

        (void)closedir(dir);
    }
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Is a directory entry of /proc the one of a process?
 *
 * @param[in] name  Name of the entry
 *
 * @return If it consists of digits only, it returns true otherwise false.
 */
static bool servicesIsPid(const char* name)
{
    bool   isPid = ('\0' != name[0U]);
    size_t idx   = 0U;

    while ((true == isPid) && ('\0' != name[idx]))
    {
        isPid = (('0' <= name[idx]) && ('9' >= name[idx]));
        ++idx;
    }

    return isPid;
}
