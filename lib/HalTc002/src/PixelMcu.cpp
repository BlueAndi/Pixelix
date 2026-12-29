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
 * @file   PixelMcu.cpp
 * @brief  Pixel MCU of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "PixelMcu.h"

#include <chrono>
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

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/******************************************************************************
 * Public Methods
 *****************************************************************************/

PixelMcu::PixelMcu() :
    m_serialPort(),
    m_delay(),
    m_mcuSession(m_serialPort, m_delay),
    m_sessionMutex(),
    m_mutex(),
    m_condition(),
    m_isReady(false),
    m_isRunning(false),
    m_hasStateOfCharge(false),
    m_stateOfCharge(0U),
    m_hasUsbState(false),
    m_usbState(0U),
    m_thread()
{
}

PixelMcu::~PixelMcu()
{
    stop();
}

bool PixelMcu::begin()
{
    bool isReady = false;

    {
        std::lock_guard<std::mutex> lock(m_mutex);

        isReady = m_isReady;
    }

    /* The poll thread doesn't use the session before the MCU is ready. */
    if (false == isReady)
    {
        isReady = init();

        std::lock_guard<std::mutex> lock(m_mutex);

        m_isReady = isReady;
    }

    if (false == m_thread.joinable())
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);

            m_isRunning = true;
        }

        m_thread = std::thread(&PixelMcu::run, this);
    }

    return isReady;
}

void PixelMcu::stop()
{
    if (true == m_thread.joinable())
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);

            m_isRunning = false;
        }

        m_condition.notify_one();
        m_thread.join();
    }
}

bool PixelMcu::getStateOfCharge(uint8_t& stateOfCharge) const
{
    std::lock_guard<std::mutex> lock(m_mutex);

    if (true == m_hasStateOfCharge)
    {
        stateOfCharge = m_stateOfCharge;
    }

    return m_hasStateOfCharge;
}

bool PixelMcu::getExternalPower(bool& isExternalPower) const
{
    std::lock_guard<std::mutex> lock(m_mutex);

    if (true == m_hasUsbState)
    {
        isExternalPower = (0U != m_usbState);
    }

    return m_hasUsbState;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool PixelMcu::init()
{
    bool                        isSuccessful = false;
    std::lock_guard<std::mutex> lock(m_sessionMutex);

    if (false == m_serialPort.open())
    {
        LOG_ERROR("Pixel MCU not initialized, serial port not available.");
    }
    else if (false == m_mcuSession.begin())
    {
        LOG_ERROR("Pixel MCU did not answer, LEDs may stay dark.");
    }
    else
    {
        LOG_INFO("Pixel MCU version: %s", m_mcuSession.getVersion().c_str());
        isSuccessful = true;
    }

    return isSuccessful;
}

void PixelMcu::run()
{
    McuFrameParser parser;
    const uint32_t startMs        = m_delay.nowMs();
    StateMonitor   usbMonitor     = { "USB state", startMs, startMs - QUERY_TIMEOUT_MS, false };
    StateMonitor   batteryMonitor = { "battery state", startMs, startMs - QUERY_TIMEOUT_MS, false };
    uint32_t       lastLogMs      = startMs - BATTERY_LOG_PERIOD_MS;
    bool           isRunning      = true;

    while (true == isRunning)
    {
        bool isReady = false;

        {
            std::lock_guard<std::mutex> lock(m_mutex);

            isReady = m_isReady;
        }

        if (false == isReady)
        {
            /* The session is not used before the MCU is initialized. */
            std::unique_lock<std::mutex> lock(m_mutex);

            (void)m_condition.wait_for(lock, std::chrono::milliseconds(RECEIVE_TIMEOUT_MS), [this]() {
                return (false == m_isRunning);
            });
        }
        else
        {
            bool     isFrame = false;
            uint32_t nowMs   = 0U;

            {
                std::lock_guard<std::mutex> lock(m_sessionMutex);

                isFrame = m_mcuSession.receiveFrame(parser, RECEIVE_TIMEOUT_MS);
            }

            nowMs = m_delay.nowMs();

            if (true == isFrame)
            {
                handleFrame(parser, nowMs, usbMonitor, batteryMonitor, lastLogMs);
            }

            supervise(usbMonitor, nowMs, true);
            supervise(batteryMonitor, nowMs, false);
        }

        {
            std::lock_guard<std::mutex> lock(m_mutex);

            isRunning = m_isRunning;
        }
    }
}

void PixelMcu::handleFrame(const McuFrameParser& parser, uint32_t nowMs, StateMonitor& usbMonitor, StateMonitor& batteryMonitor, uint32_t& lastLogMs)
{
    uint8_t  usbState      = 0U;
    uint8_t  stateOfCharge = 0U;
    uint16_t rawVoltage    = 0U;

    if (true == McuSession::decodeUsbState(parser, usbState))
    {
        usbMonitor.lastRxMs = nowMs;
        storeUsbState(usbState);
    }
    else if (true == McuSession::decodeBattery(parser, stateOfCharge, rawVoltage))
    {
        batteryMonitor.lastRxMs = nowMs;
        storeBattery(stateOfCharge, rawVoltage, nowMs, lastLogMs);
    }
    else
    {
        /* Other frames, e.g. mic reports, are not used. */
    }
}

void PixelMcu::storeUsbState(uint8_t usbState)
{
    bool isChanged = false;

    {
        std::lock_guard<std::mutex> lock(m_mutex);

        isChanged     = (false == m_hasUsbState) || (usbState != m_usbState);
        m_usbState    = usbState;
        m_hasUsbState = true;
    }

    if (true == isChanged)
    {
        LOG_INFO("External power: %s (USB state 0x%02X).", (0U != usbState) ? "yes" : "no", usbState);
    }
}

void PixelMcu::storeBattery(uint8_t stateOfCharge, uint16_t rawVoltage, uint32_t nowMs, uint32_t& lastLogMs)
{
    bool isChanged = false;

    {
        std::lock_guard<std::mutex> lock(m_mutex);

        isChanged          = (false == m_hasStateOfCharge) || (stateOfCharge != m_stateOfCharge);
        m_stateOfCharge    = stateOfCharge;
        m_hasStateOfCharge = true;
    }

    /* The raw voltage helps to judge the state of charge reported by the MCU.
     * The scale to mV is taken from another implementation and not verified.
     * The MCU reports about every 600 ms, therefore an unchanged state is
     * logged only periodically.
     */
    if ((true == isChanged) || (BATTERY_LOG_PERIOD_MS <= (nowMs - lastLogMs)))
    {
        const uint32_t voltageMilliVolt = (static_cast<uint32_t>(rawVoltage) * RAW_VOLTAGE_TO_MV_NUM + (RAW_VOLTAGE_TO_MV_DEN / 2U)) / RAW_VOLTAGE_TO_MV_DEN;

        if (true == isChanged)
        {
            LOG_INFO("Battery: %u %%, raw voltage %u (approx. %u mV).", stateOfCharge, rawVoltage, voltageMilliVolt);
        }
        else
        {
            LOG_DEBUG("Battery: %u %%, raw voltage %u (approx. %u mV).", stateOfCharge, rawVoltage, voltageMilliVolt);
        }

        lastLogMs = nowMs;
    }
}

void PixelMcu::supervise(StateMonitor& monitor, uint32_t nowMs, bool isUsbState)
{
    const uint32_t sinceRxMs = nowMs - monitor.lastRxMs;

    /* Log only the changes, to avoid flooding the log. */
    if ((MISSING_TIMEOUT_MS <= sinceRxMs) && (false == monitor.isMissing))
    {
        LOG_WARNING("Pixel MCU did not report the %s.", monitor.name);
        monitor.isMissing = true;
    }
    else if ((MISSING_TIMEOUT_MS > sinceRxMs) && (true == monitor.isMissing))
    {
        LOG_INFO("Pixel MCU reports the %s again.", monitor.name);
        monitor.isMissing = false;
    }
    else
    {
        ;
    }

    /* Normally the MCU sends the state on its own. A query is sent only if it
     * was not received for a while, at most once per QUERY_TIMEOUT_MS.
     */
    if ((QUERY_TIMEOUT_MS <= sinceRxMs) && (QUERY_TIMEOUT_MS <= (nowMs - monitor.lastTxMs)))
    {
        std::lock_guard<std::mutex> lock(m_sessionMutex);

        if (true == isUsbState)
        {
            (void)m_mcuSession.sendUsbStateQuery();
        }
        else
        {
            (void)m_mcuSession.sendBatteryQuery();
        }

        monitor.lastTxMs = nowMs;
    }
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
