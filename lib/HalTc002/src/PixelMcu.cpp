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
    bool isRunning    = true;
    bool isQueryError = false;

    while (true == isRunning)
    {
        bool isReady = false;

        {
            std::lock_guard<std::mutex> lock(m_mutex);

            isReady = m_isReady;
        }

        if (true == isReady)
        {
            isQueryError = pollBattery(isQueryError);
        }

        {
            std::unique_lock<std::mutex> lock(m_mutex);

            (void)m_condition.wait_for(lock, std::chrono::milliseconds(BATTERY_POLL_PERIOD_MS), [this]() {
                return (false == m_isRunning);
            });

            isRunning = m_isRunning;
        }
    }
}

bool PixelMcu::pollBattery(bool isQueryError)
{
    uint8_t  stateOfCharge = 0U;
    uint16_t rawVoltage    = 0U;
    bool     isReceived    = false;
    bool     isChanged     = false;

    {
        std::lock_guard<std::mutex> lock(m_sessionMutex);

        isReceived = m_mcuSession.queryBattery(stateOfCharge, rawVoltage);
    }

    if (true == isReceived)
    {
        std::lock_guard<std::mutex> lock(m_mutex);

        isChanged          = (false == m_hasStateOfCharge) || (stateOfCharge != m_stateOfCharge);
        m_stateOfCharge    = stateOfCharge;
        m_hasStateOfCharge = true;
    }

    if (true == isReceived)
    {
        /* The raw voltage helps to judge the state of charge reported by the MCU.
         * The scale to mV is taken from another implementation and not verified.
         */
        const uint32_t voltageMilliVolt = (static_cast<uint32_t>(rawVoltage) * RAW_VOLTAGE_TO_MV_NUM + (RAW_VOLTAGE_TO_MV_DEN / 2U)) / RAW_VOLTAGE_TO_MV_DEN;

        if (true == isChanged)
        {
            LOG_INFO("Battery: %u %%, raw voltage %u (approx. %u mV).", stateOfCharge, rawVoltage, voltageMilliVolt);
        }
        else
        {
            LOG_DEBUG("Battery: %u %%, raw voltage %u (approx. %u mV).", stateOfCharge, rawVoltage, voltageMilliVolt);
        }
    }

    /* Log only the changes, to avoid flooding the log. */
    if ((false == isReceived) && (false == isQueryError))
    {
        LOG_WARNING("Pixel MCU did not report the battery state.");
    }
    else if ((true == isReceived) && (true == isQueryError))
    {
        LOG_INFO("Pixel MCU reports the battery state again.");
    }
    else
    {
        ;
    }

    return (false == isReceived);
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
