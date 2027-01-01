/* MIT License
 *
 * Copyright (c) 2019 - 2027 Andreas Merkle <web@blue-andi.de>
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
 * @file   BatteryPlugin.cpp
 * @brief  Shows current battery state of charge.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <BatteryPlugin.h>
#include <FileSystem.h>
#include <SensorDataProvider.h>
#include <Board.h>
#include <SensorChannelType.hpp>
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

void BatteryPlugin::start(uint16_t width, uint16_t height)
{
    uint8_t                    sensorIdx  = 0U;
    uint8_t                    channelIdx = 0U;
    MutexGuard<MutexRecursive> guard(m_mutex);
    SensorDataProvider&        sensorDataProv = SensorDataProvider::getInstance();

    m_view.init(width, height);

    /* Use just the first found sensor for battery state of charge. */
    if (true == sensorDataProv.find(sensorIdx, channelIdx, ISensorChannel::TYPE_STATE_OF_CHARGE_PERCENT, ISensorChannel::DATA_TYPE_UINT32))
    {
        m_socSensorCh = sensorDataProv.getSensor(sensorIdx)->getChannel(channelIdx);
    }

    /* The external power state is optional, e.g. the charging dock of the Ulanzi TC002. */
    if (true == sensorDataProv.find(sensorIdx, channelIdx, ISensorChannel::TYPE_EXTERNAL_POWER, ISensorChannel::DATA_TYPE_BOOL))
    {
        m_externalPowerSensorCh = sensorDataProv.getSensor(sensorIdx)->getChannel(channelIdx);
    }
}

void BatteryPlugin::stop()
{
    MutexGuard<MutexRecursive> guard(m_mutex);

    m_sensorUpdateTimer.stop();
    m_externalPowerUpdateTimer.stop();
}

void BatteryPlugin::process(bool isConnected)
{
    MutexGuard<MutexRecursive> guard(m_mutex);

    PLUGIN_NOT_USED(isConnected);

    /* Read only if update period not reached or sensor has never been read. */
    if ((false == m_sensorUpdateTimer.isTimerRunning()) ||
        (true == m_sensorUpdateTimer.isTimeout()))
    {
        if (nullptr != m_socSensorCh)
        {
            if (ISensorChannel::DATA_TYPE_UINT32 == m_socSensorCh->getDataType())
            {
                SensorChannelUInt32* channel = static_cast<SensorChannelUInt32*>(m_socSensorCh);

                m_stateOfCharge              = channel->getValue();
            }
        }

        m_sensorUpdateTimer.start(SENSOR_UPDATE_PERIOD);
    }

    if ((false == m_externalPowerUpdateTimer.isTimerRunning()) ||
        (true == m_externalPowerUpdateTimer.isTimeout()))
    {
        if (nullptr != m_externalPowerSensorCh)
        {
            if (ISensorChannel::DATA_TYPE_BOOL == m_externalPowerSensorCh->getDataType())
            {
                SensorChannelBool* channel = static_cast<SensorChannelBool*>(m_externalPowerSensorCh);

                m_isExternalPower          = channel->getValue();
            }
        }

        m_externalPowerUpdateTimer.start(EXTERNAL_POWER_UPDATE_PERIOD);
    }
}

void BatteryPlugin::update(YAGfx& gfx)
{
    MutexGuard<MutexRecursive> guard(m_mutex);

    if (nullptr == m_socSensorCh)
    {
        m_view.setStateOfChargeUnknown();
    }
    else
    {
        /* Limit before narrowing to avoid a wrap-around. */
        m_view.setStateOfCharge(static_cast<uint8_t>((100U < m_stateOfCharge) ? 100U : m_stateOfCharge));
    }

    m_view.setExternalPower(m_isExternalPower);

    m_view.update(gfx);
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
