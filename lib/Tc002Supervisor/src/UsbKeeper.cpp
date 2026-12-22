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
 * @file   UsbKeeper.cpp
 * @brief  Keeps the USB gadget of the Ulanzi TC002 reachable after the boot
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "UsbKeeper.h"
#include "SupervisorLog.h"
#include "SystemOps.h"

#include <errno.h>
#include <signal.h>
#include <string.h>
#include <sys/wait.h>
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

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/******************************************************************************
 * Public Methods
 *****************************************************************************/

UsbKeeper::UsbKeeper() :
    m_schedule(),
    m_childPid(-1),
    m_childStartMs(0U),
    m_isChildKilled(false)
{
}

UsbKeeper::~UsbKeeper()
{
}

void UsbKeeper::begin(uint32_t nowMs)
{
    m_schedule.begin(nowMs);
}

void UsbKeeper::process(uint32_t nowMs)
{
    if (0 < m_childPid)
    {
        pollChild(nowMs);
    }
    else if (true == m_schedule.isCheckDue(nowMs))
    {
        checkHost(nowMs);
    }
    else
    {
        /* No USB check due. */
    }
}

bool UsbKeeper::isFinished() const
{
    const bool isChildPending = (0 < m_childPid) && (false == m_isChildKilled);

    return (true == m_schedule.isFinished()) && (false == isChildPending);
}

void UsbKeeper::run()
{
    UsbKeeper keeper;

    SupervisorLog::write("USB keeper started (pid %d).", static_cast<int>(getpid()));
    keeper.begin(SystemOps::getUptimeMs());

    /* Bounded: the last check is due 30 s after the begin, a reconnect child is killed after 2 s. */
    while (false == keeper.isFinished())
    {
        SystemOps::sleepMs(TICK_MS);
        keeper.process(SystemOps::getUptimeMs());
    }

    SupervisorLog::write("USB keeper finished.");
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

void UsbKeeper::pollChild(uint32_t nowMs)
{
    int         status = 0;
    const pid_t result = waitpid(static_cast<pid_t>(m_childPid), &status, WNOHANG);

    if (static_cast<pid_t>(m_childPid) == result)
    {
        if ((true == WIFEXITED(status)) && (0 == WEXITSTATUS(status)))
        {
            SupervisorLog::write("USB reconnected.");
        }
        else
        {
            SupervisorLog::write("USB reconnect failed (status 0x%x).", static_cast<unsigned int>(status));
        }

        m_childPid = -1;
    }
    else if (0 > result)
    {
        SupervisorLog::write("USB reconnect process %d is lost: %s", m_childPid, strerror(errno));
        m_childPid = -1;
    }
    else if ((false == m_isChildKilled) && (RECONNECT_TIMEOUT_MS <= (nowMs - m_childStartMs)))
    {
        /* Blocked in a sysfs write: it is reaped by a later poll, if it ever ends. */
        SupervisorLog::write("USB reconnect process %d hangs, kill it.", m_childPid);
        (void)kill(static_cast<pid_t>(m_childPid), SIGKILL);
        m_isChildKilled = true;
    }
    else
    {
        /* The reconnect runs. */
    }
}

void UsbKeeper::checkHost(uint32_t nowMs)
{
    const unsigned int checkNumber = static_cast<unsigned int>(m_schedule.getChecksDone());

    if (false == SystemOps::isUsbHostLost())
    {
        SupervisorLog::write("USB check %u: host connected, nothing to do.", checkNumber);
    }
    else
    {
        m_childPid      = SystemOps::startUsbReconnect();
        m_childStartMs  = nowMs;
        m_isChildKilled = false;

        if (0 > m_childPid)
        {
            SupervisorLog::write("USB check %u: host lost, reconnect not started: %s", checkNumber, strerror(errno));
        }
        else
        {
            SupervisorLog::write("USB check %u: host lost, reconnect started (pid %d).", checkNumber, m_childPid);
        }
    }
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
