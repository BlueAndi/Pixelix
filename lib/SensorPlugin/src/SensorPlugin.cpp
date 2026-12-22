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
 * @file   SensorPlugin.cpp
 * @brief  Sensor plugin
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "SensorPlugin.h"

#include <Logging.h>
#include <ArduinoJson.h>
#include <SensorDataProvider.h>
#include <SensorChannelType.hpp>
#include <Json.hpp>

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

/* Initialize plugin topic. */
const char* SensorPlugin::TOPIC_CONFIG       = "channel";

/* Initialize default format. */
const char* SensorPlugin::FORMAT_DEFAULT     = "{hr}%s";

/* Initialize format placeholder. */
const char* SensorPlugin::FORMAT_PLACEHOLDER = "%s";

/******************************************************************************
 * Public Methods
 *****************************************************************************/

void SensorPlugin::getTopics(JsonArray& topics) const
{
    (void)topics.add(TOPIC_CONFIG);
}

bool SensorPlugin::getTopic(const String& topic, JsonObject& value) const
{
    bool isSuccessful = false;

    if (true == topic.equals(TOPIC_CONFIG))
    {
        getConfiguration(value);
        isSuccessful = true;
    }

    return isSuccessful;
}

bool SensorPlugin::setTopic(const String& topic, const JsonObjectConst& value)
{
    bool isSuccessful = false;

    if (true == topic.equals(TOPIC_CONFIG))
    {
        const size_t        JSON_DOC_SIZE = Json::getJsonSize(512U);
        DynamicJsonDocument jsonDoc(JSON_DOC_SIZE);
        JsonObject          jsonCfg          = jsonDoc.to<JsonObject>();
        JsonVariantConst    jsonSensorIndex  = value["sensorIndex"];
        JsonVariantConst    jsonChannelIndex = value["channelIndex"];
        JsonVariantConst    jsonIconFileName = value["iconFileName"];
        JsonVariantConst    jsonFormat       = value["format"];

        /* The received configuration may not contain all single key/value pair.
         * Therefore read first the complete internal configuration and
         * overwrite them with the received ones.
         */
        getConfiguration(jsonCfg);

        /* Note:
         * Check only for the key/value pair availability.
         * The type check will follow in the setConfiguration().
         */

        if (false == jsonSensorIndex.isNull())
        {
            jsonCfg["sensorIndex"] = jsonSensorIndex.as<uint8_t>();
            isSuccessful           = true;
        }

        if (false == jsonChannelIndex.isNull())
        {
            jsonCfg["channelIndex"] = jsonChannelIndex.as<uint8_t>();
            isSuccessful            = true;
        }

        if (false == jsonIconFileName.isNull())
        {
            jsonCfg["iconFileName"] = jsonIconFileName.as<const char*>();
            isSuccessful            = true;
        }

        if (false == jsonFormat.isNull())
        {
            jsonCfg["format"] = jsonFormat.as<const char*>();
            isSuccessful      = true;
        }

        if (true == isSuccessful)
        {
            JsonObjectConst jsonCfgConst = jsonCfg;

            isSuccessful                 = setConfiguration(jsonCfgConst);

            if (true == isSuccessful)
            {
                requestStoreToPersistentMemory();
            }
        }
    }
    else
    {
        ;
    }

    return isSuccessful;
}

bool SensorPlugin::hasTopicChanged(const String& topic)
{
    MutexGuard<MutexRecursive> guard(m_mutex);
    bool                       hasTopicChanged = m_hasTopicChanged;

    /* Only a single topic, therefore its not necessary to check. */
    PLUGIN_NOT_USED(topic);

    m_hasTopicChanged = false;

    return hasTopicChanged;
}

void SensorPlugin::start(uint16_t width, uint16_t height)
{
    MutexGuard<MutexRecursive> guard(m_mutex);

    m_view.init(width, height);

    PluginWithConfig::start(width, height);

    m_sensorChannel = getChannel(m_sensorIdx, m_channelIdx);

    /* Force update. */
    m_updateTimer.start(0U);
}

void SensorPlugin::stop()
{
    MutexGuard<MutexRecursive> guard(m_mutex);

    PluginWithConfig::stop();
}

void SensorPlugin::process(bool isConnected)
{
    MutexGuard<MutexRecursive> guard(m_mutex);

    PluginWithConfig::process(isConnected);
}

void SensorPlugin::update(YAGfx& gfx)
{
    MutexGuard<MutexRecursive> guard(m_mutex);

    if (true == m_updateTimer.isTimeout())
    {
        update();
        m_updateTimer.start(UPDATE_PERIOD);
    }

    m_view.update(gfx);
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

void SensorPlugin::getConfiguration(JsonObject& jsonCfg) const
{
    MutexGuard<MutexRecursive> guard(m_mutex);
    bool                       isAvailable = (nullptr != m_sensorChannel) ? true : false;

    jsonCfg["sensorIndex"]                 = m_sensorIdx;
    jsonCfg["channelIndex"]                = m_channelIdx;
    jsonCfg["isAvailable"]                 = isAvailable;
    jsonCfg["iconFileName"]                = m_iconFileName;
    jsonCfg["format"]                      = m_format;
}

bool SensorPlugin::setConfiguration(const JsonObjectConst& jsonCfg)
{
    bool             status           = false;
    JsonVariantConst jsonSensorIndex  = jsonCfg["sensorIndex"];
    JsonVariantConst jsonChannelIndex = jsonCfg["channelIndex"];
    JsonVariantConst jsonIconFileName = jsonCfg["iconFileName"];
    JsonVariantConst jsonFormat       = jsonCfg["format"];

    /* The icon file name and the format are optional, because older
     * configurations don't contain them.
     */
    if (false == jsonSensorIndex.is<uint8_t>())
    {
        LOG_WARNING("Sensor index not found or invalid type.");
    }
    else if (false == jsonChannelIndex.is<uint8_t>())
    {
        LOG_WARNING("Channel index not found or invalid type.");
    }
    else if ((false == jsonIconFileName.isNull()) && (false == jsonIconFileName.is<String>()))
    {
        LOG_WARNING("Icon file name has invalid type.");
    }
    else if ((false == jsonFormat.isNull()) && (false == jsonFormat.is<String>()))
    {
        LOG_WARNING("Format has invalid type.");
    }
    else
    {
        MutexGuard<MutexRecursive> guard(m_mutex);

        m_sensorIdx     = jsonSensorIndex.as<uint8_t>();
        m_channelIdx    = jsonChannelIndex.as<uint8_t>();
        m_sensorChannel = getChannel(m_sensorIdx, m_channelIdx);

        if (false == jsonFormat.isNull())
        {
            m_format = jsonFormat.as<String>();
        }

        if ((false == jsonIconFileName.isNull()) && (m_iconFileName != jsonIconFileName.as<String>()))
        {
            m_iconFileName = jsonIconFileName.as<String>();
            updateIcon();
        }

        /* Show the change immediately. */
        m_updateTimer.start(0U);

        m_hasTopicChanged = true;

        status            = true;
    }

    return status;
}

void SensorPlugin::update()
{
    String         text;
    const uint32_t PRECISION      = 2U;
    const size_t   VALUE_STR_SIZE = 24U;

    if (nullptr == m_sensorChannel)
    {
        text = "{hc}-";
    }
    else
    {
        char   valueStr[VALUE_STR_SIZE];
        String valueWithUnit;

        if (false == m_sensorChannel->getValueAsString(valueStr, sizeof(valueStr), PRECISION))
        {
            valueStr[0U] = '\0';
        }

        valueWithUnit  = valueStr;
        valueWithUnit += " ";
        valueWithUnit += ISensorChannel::channelTypeToUnit(m_sensorChannel->getType());

        /* The placeholder is replaced as plain text and not by snprintf(),
         * so any other % in the format is shown as it is.
         */
        text           = (true == m_format.isEmpty()) ? String(FORMAT_DEFAULT) : m_format;
        text.replace(FORMAT_PLACEHOLDER, valueWithUnit);
    }

    m_view.setFormatText(text);
}

void SensorPlugin::updateIcon()
{
    m_view.clearIcon();

    if (false == m_iconFileName.isEmpty())
    {
        if (false == m_view.loadIcon(m_iconFileName))
        {
            LOG_WARNING("Couldn't load icon: %s", m_iconFileName.c_str());
        }
    }
}

ISensorChannel* SensorPlugin::getChannel(uint8_t sensorIdx, uint8_t channelIdx)
{
    ISensor*        sensor  = SensorDataProvider::getInstance().getSensor(sensorIdx);
    ISensorChannel* channel = nullptr;

    if ((nullptr != sensor) &&
        (true == sensor->isAvailable()))
    {
        channel = sensor->getChannel(channelIdx);
    }

    return channel;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
