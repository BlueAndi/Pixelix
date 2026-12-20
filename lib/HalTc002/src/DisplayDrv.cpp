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
 * @file   DisplayDrv.cpp
 * @brief  Display driver for the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "DisplayDrv.h"

#include <string.h>
#include <ColorDef.hpp>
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

DisplayDrv::DisplayDrv() :
    IDisplayDrv(),
    m_latch(CONFIG_TC002_GPIO_LATCH),
    m_spi(),
    m_serialPort(),
    m_delay(),
    m_transmitter(m_latch, m_spi, m_delay),
    m_mcuSession(m_serialPort, m_delay),
    m_isMcuReady(false),
    m_mutex(),
    m_condition(),
    m_backBuffer(),
    m_brightness(0U),
    m_isOn(false),
    m_isFramePending(false),
    m_isBlackPending(false),
    m_isRunning(false),
    m_isTransmitting(false),
    m_worker(),
    m_frame{ 0U }
{
}

DisplayDrv::~DisplayDrv()
{
    stop();
}

bool DisplayDrv::begin()
{
    /* The pixel MCU is initialized first, because the panel may not work
     * without it. A failed initialization is retried with the next call.
     */
    if (false == m_isMcuReady)
    {
        m_isMcuReady = initMcu();
    }

    if ((false == m_worker.joinable()) && (true == openFrameDevices()))
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);

            m_isRunning = true;
        }

        m_worker = std::thread(&DisplayDrv::run, this);
    }

    this->clear();
    this->on();

    /* A silent pixel MCU is not fatal, it is logged by initMcu() only. */
    return m_worker.joinable();
}

void DisplayDrv::show(const YAGfxBitmap& bitmap)
{
    std::lock_guard<std::mutex> lock(m_mutex);

    if (true == m_isOn)
    {
        const uint16_t width  = (bitmap.getWidth() < m_backBuffer.getWidth()) ? bitmap.getWidth() : m_backBuffer.getWidth();
        const uint16_t height = (bitmap.getHeight() < m_backBuffer.getHeight()) ? bitmap.getHeight() : m_backBuffer.getHeight();
        uint16_t       y      = 0U;

        for (y = 0U; y < height; ++y)
        {
            uint16_t x = 0U;

            for (x = 0U; x < width; ++x)
            {
                m_backBuffer.drawPixel(static_cast<int16_t>(x), static_cast<int16_t>(y), bitmap.getColor(static_cast<int16_t>(x), static_cast<int16_t>(y)));
            }
        }

        m_isFramePending = true;
        m_condition.notify_one();
    }
}

bool DisplayDrv::isReady() const
{
    std::lock_guard<std::mutex> lock(m_mutex);

    return (false == m_isRunning) ||
           ((false == m_isFramePending) && (false == m_isBlackPending) && (false == m_isTransmitting));
}

void DisplayDrv::setBrightness(uint8_t brightness)
{
    std::lock_guard<std::mutex> lock(m_mutex);

    m_brightness = brightness;
}

void DisplayDrv::clear()
{
    std::lock_guard<std::mutex> lock(m_mutex);

    m_backBuffer.fillScreen(ColorDef::BLACK);

    if (true == m_isOn)
    {
        m_isFramePending = true;
        m_condition.notify_one();
    }
}

void DisplayDrv::off()
{
    std::lock_guard<std::mutex> lock(m_mutex);

    if (true == m_isOn)
    {
        m_isOn           = false;
        m_isBlackPending = true;
        m_condition.notify_one();
    }
}

void DisplayDrv::on()
{
    std::lock_guard<std::mutex> lock(m_mutex);

    m_isOn = true;
}

bool DisplayDrv::isOn() const
{
    std::lock_guard<std::mutex> lock(m_mutex);

    return m_isOn;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool DisplayDrv::openFrameDevices()
{
    /* Both are opened, so every missing device is logged. */
    const bool isLatchOpen = m_latch.open();
    const bool isSpiOpen   = m_spi.open();

    return (true == isLatchOpen) && (true == isSpiOpen);
}

bool DisplayDrv::initMcu()
{
    bool isSuccessful = false;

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

void DisplayDrv::stop()
{
    if (true == m_worker.joinable())
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);

            m_isRunning = false;
        }

        m_condition.notify_one();
        m_worker.join();
    }

    m_transmitter.stop();
}

void DisplayDrv::run()
{
    bool isRunning       = true;
    bool isTransmitError = false;

    while (true == isRunning)
    {
        {
            std::unique_lock<std::mutex> lock(m_mutex);

            m_isTransmitting = false;

            m_condition.wait(lock, [this]() {
                return (false == m_isRunning) || (true == m_isFramePending) || (true == m_isBlackPending);
            });

            if (false == m_isRunning)
            {
                isRunning = false;
            }
            else if (true == m_isBlackPending)
            {
                /* A frame, which was shown before the power off, is dropped.
                 * The panel shows a frame immediately (measured on a TC002),
                 * therefore it is transmitted once.
                 */
                (void)memset(m_frame, 0, sizeof(m_frame));
                m_isBlackPending = false;
                m_isFramePending = false;
                m_isTransmitting = true;
            }
            else
            {
                FrameEncoder::encode(m_backBuffer, m_brightness, m_frame);
                m_isFramePending = false;
                m_isTransmitting = true;
            }
        }

        /* The transmission blocks for the frame pacing, therefore it is done
         * without holding the mutex.
         */
        if (true == isRunning)
        {
            const bool isTransmitted = m_transmitter.transmit(m_frame);

            /* Log only the changes, to avoid flooding the log. */
            if ((false == isTransmitted) && (false == isTransmitError))
            {
                LOG_ERROR("Failed to transmit the frame.");
            }
            else if ((true == isTransmitted) && (true == isTransmitError))
            {
                LOG_INFO("Frame transmission recovered.");
            }
            else
            {
                ;
            }

            isTransmitError = (false == isTransmitted);
        }
    }
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
