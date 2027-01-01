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
 * @file   BrightnessCtrl.cpp
 * @brief  Brightness controller
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "BrightnessCtrl.h"
#include "AmbientLight.h"
#include "SensorDataProvider.h"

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

void BrightnessCtrl::init(uint8_t minBrightnessHardLimit, uint8_t maxBrightnessHardLimit)
{
    SensorDataProvider& sensorDataProv = SensorDataProvider::getInstance();
    uint8_t             sensorIdx      = 0U;
    uint8_t             channelIdx     = 0U;

    m_minBrightnessHardLimit           = (minBrightnessHardLimit < maxBrightnessHardLimit) ? minBrightnessHardLimit : maxBrightnessHardLimit;
    m_maxBrightnessHardLimit           = (maxBrightnessHardLimit > minBrightnessHardLimit) ? maxBrightnessHardLimit : minBrightnessHardLimit;
    m_minBrightnessSoftLimit           = m_minBrightnessHardLimit;
    m_maxBrightnessSoftLimit           = m_maxBrightnessHardLimit;
    m_brightnessGoal                   = m_minBrightnessHardLimit;

    /* Find a sensor channel, which provides the current illuminance. */
    if (true == sensorDataProv.find(sensorIdx, channelIdx, ISensorChannel::TYPE_ILLUMINANCE_LUX, ISensorChannel::DATA_TYPE_FLOAT32))
    {
        ISensor*        sensor  = sensorDataProv.getSensor(sensorIdx);
        ISensorChannel* channel = (nullptr != sensor) ? sensor->getChannel(channelIdx) : nullptr;

        if (nullptr != channel)
        {
            m_illuminanceChannel = static_cast<SensorChannelFloat32*>(channel);
        }
    }

    if (nullptr != m_illuminanceChannel)
    {
        resetAmbientLight();
    }
}

bool BrightnessCtrl::enable(bool state)
{
    bool status = true;

    /* Disable automatic brightness adjustment? */
    if (false == state)
    {
        m_autoBrightnessTimer.stop();
        m_lightSensorDebounceTimer.stop();
    }
    /* If no ambient light sensor is available, enable it makes no sense. */
    else if (nullptr == m_illuminanceChannel)
    {
        status = false;
    }
    /* Enable automatic brightness adjustment */
    else
    {
        resetAmbientLight();

        /* Display brightness will be automatically adjusted in the process() method. */
        m_autoBrightnessTimer.start(AUTO_ADJUST_PERIOD);

        startLightSensorDebounce();
    }

    return status;
}

bool BrightnessCtrl::isEnabled() const
{
    return m_autoBrightnessTimer.isTimerRunning();
}

void BrightnessCtrl::process()
{
    /* Ambient light sensor available for automatic brightness adjustment? */
    if ((true == m_autoBrightnessTimer.isTimerRunning()) &&
        (true == m_autoBrightnessTimer.isTimeout()))
    {
        float lightNormalized  = getNormalizedLight();
        float shortTermAverage = m_recentShortTermAverage.calc(lightNormalized, AUTO_ADJUST_PERIOD);
        float longTermAverage  = m_recentLongTermAverage.calc(lightNormalized, AUTO_ADJUST_PERIOD);

        updateBrightness();

        /* The ambient environment appears to be brightening. */
        if ((m_brighteningThreshold < shortTermAverage) &&
            (m_brighteningThreshold < longTermAverage))
        {
            handleAmbientLightChange(AMBIENT_LIGHT_DIRECTION_BRIGHTER);
        }
        /* The ambient environment appears to be darkening. */
        else if ((m_darkeningThreshold > shortTermAverage) &&
                 (m_darkeningThreshold > longTermAverage))
        {
            handleAmbientLightChange(AMBIENT_LIGHT_DIRECTION_DARKER);
        }
        else
        {
            /* Do nothing! */
        }

        m_autoBrightnessTimer.restart();
    }
}

void BrightnessCtrl::setSoftLimits(uint8_t minBrightnessSoftLimit, uint8_t maxBrightnessSoftLimit)
{
    m_minBrightnessSoftLimit = (minBrightnessSoftLimit < maxBrightnessSoftLimit) ? minBrightnessSoftLimit : maxBrightnessSoftLimit;
    m_maxBrightnessSoftLimit = (maxBrightnessSoftLimit > minBrightnessSoftLimit) ? maxBrightnessSoftLimit : minBrightnessSoftLimit;

    /* Lower than the hard limit is not allowed. */
    if (m_minBrightnessSoftLimit < m_minBrightnessHardLimit)
    {
        m_minBrightnessSoftLimit = m_minBrightnessHardLimit;
    }

    /* Greater than the hard limit is not allowed. */
    if (m_maxBrightnessSoftLimit > m_maxBrightnessHardLimit)
    {
        m_maxBrightnessSoftLimit = m_maxBrightnessHardLimit;
    }

    /* Apply soft limits. The brightness goal is derived from them. */
    setBrightness(m_brightness);
    updateBrightnessGoal();
}

void BrightnessCtrl::getSoftLimits(uint8_t& minBrightness, uint8_t& maxBrightness) const
{
    minBrightness = m_minBrightnessSoftLimit;
    maxBrightness = m_maxBrightnessSoftLimit;
}

void BrightnessCtrl::setBrightness(uint8_t level)
{
    /* Automatic brightness adjustment disabled? */
    if (false == isEnabled())
    {
        /* Ensure that the level is inside the limits. */
        if (m_minBrightnessSoftLimit > level)
        {
            m_brightness = m_minBrightnessSoftLimit;
        }
        else if (m_maxBrightnessSoftLimit < level)
        {
            m_brightness = m_maxBrightnessSoftLimit;
        }
        else
        {
            m_brightness = level;
        }
    }
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

BrightnessCtrl::BrightnessCtrl() :
    m_illuminanceChannel(nullptr),
    m_autoBrightnessTimer(),
    m_brightness(0U),
    m_minBrightnessHardLimit(0U),
    m_maxBrightnessHardLimit(0U),
    m_minBrightnessSoftLimit(0U),
    m_maxBrightnessSoftLimit(0U),
    m_recentShortTermAverage(SHORT_TERM_AVG_LIGHT_TIME_CONST, 0.0F),
    m_recentLongTermAverage(LONG_TERM_AVG_LIGHT_TIME_CONST, 0.0F),
    m_brighteningThreshold(0.0F),
    m_darkeningThreshold(0.0F),
    m_ambientLight(0.0F),
    m_lightSensorDebounceTimer(),
    m_direction(AMBIENT_LIGHT_DIRECTION_BRIGHTER),
    m_brightnessGoal(0U)
{
}

BrightnessCtrl::~BrightnessCtrl()
{
}

float BrightnessCtrl::getNormalizedLight()
{
    float lightNormalized = 0.0F;

    if (nullptr != m_illuminanceChannel)
    {
        float illuminance = m_illuminanceChannel->getValue();

        lightNormalized   = AmbientLight::normalizeIlluminance(illuminance);
    }

    return lightNormalized;
}

void BrightnessCtrl::setAmbientLight(float light)
{
    m_ambientLight         = light;
    m_brighteningThreshold = m_ambientLight * (1.0F + BRIGHTENING_LIGHT_HYSTERESIS);
    m_darkeningThreshold   = m_ambientLight * (1.0F - DARKENING_LIGHT_HYSTERESIS);

    LOG_DEBUG("Light: %0.3f (b-thr %0.3f < x < d-thr %0.3f)", m_ambientLight, m_brighteningThreshold, m_darkeningThreshold);
}

void BrightnessCtrl::resetAmbientLight()
{
    float lightNormalized = getNormalizedLight();

    m_recentShortTermAverage.setStartValue(lightNormalized);
    m_recentLongTermAverage.setStartValue(lightNormalized);

    setAmbientLight(lightNormalized);
    updateBrightnessGoal();
}

void BrightnessCtrl::startLightSensorDebounce()
{
    if (AMBIENT_LIGHT_DIRECTION_BRIGHTER == m_direction)
    {
        m_lightSensorDebounceTimer.start(BRIGHTENING_LIGHT_DEBOUNCE);
    }
    else
    {
        m_lightSensorDebounceTimer.start(DARKENING_LIGHT_DEBOUNCE);
    }
}

void BrightnessCtrl::handleAmbientLightChange(AmbientLightDirection direction)
{
    if (direction != m_direction)
    {
        m_direction = direction;
        startLightSensorDebounce();

        if (AMBIENT_LIGHT_DIRECTION_BRIGHTER == m_direction)
        {
            LOG_INFO("Light: Its getting brighter.");
        }
        else
        {
            LOG_INFO("Light: Its getting darker.");
        }
    }
    else if ((true == m_lightSensorDebounceTimer.isTimerRunning()) &&
             (true == m_lightSensorDebounceTimer.isTimeout()))
    {
        setAmbientLight(m_recentShortTermAverage.getValue());
        updateBrightnessGoal();

        /* A further change in the same direction shall be debounced too. */
        startLightSensorDebounce();
    }
    else
    {
        /* Debouncing in progress. */
        ;
    }
}

void BrightnessCtrl::updateBrightnessGoal()
{
    float fCorrectedBrightness    = powf(m_ambientLight, 1.0F / GAMMA);
    float fBrightnessDynamicRange = static_cast<float>(m_maxBrightnessSoftLimit - m_minBrightnessSoftLimit);
    float fMinBrightness          = static_cast<float>(m_minBrightnessSoftLimit);
    float fBrightness             = fMinBrightness + (fBrightnessDynamicRange * fCorrectedBrightness);

    m_brightnessGoal              = static_cast<uint8_t>(fBrightness);

    LOG_DEBUG("Change brightness goal to %u.", m_brightnessGoal);
}

void BrightnessCtrl::updateBrightness()
{
    const int16_t STEP = 32;
    int16_t       diff = static_cast<int16_t>(m_brightnessGoal) - static_cast<int16_t>(m_brightness);

    /* Approach the brightness goal stepwise. */
    if (STEP < diff)
    {
        m_brightness = static_cast<uint8_t>(m_brightness + STEP);
    }
    else if (-STEP > diff)
    {
        m_brightness = static_cast<uint8_t>(m_brightness - STEP);
    }
    else
    {
        m_brightness = m_brightnessGoal;
    }
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
