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
 * @file   SensorDataProvider.cpp
 * @brief  Sensor data provider
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "SensorDataProvider.h"
#include <Sensors.h>
#include <Logging.h>
#include <JsonFile.h>
#include <PsramJsonDocument.hpp>
#include <FileSystem.h>
#include <SensorChannelType.hpp>
#include <Util.h>
#include <TopicHandlerService.h>
#include <SettingsService.h>
#include <Json.hpp>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/**
 * The number of sensor topics: temperature, humidity, illuminance, battery,
 * available heap memory, lowest level of available heap memory since boot and
 * largest block of heap memory that can be allocated.
 */
#define SENSOR_TOPICS_COUNT (10U)

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/** This type defines the required data to publish sensor values as topics. */
typedef struct
{
    ISensorChannel::Type sensorChannelType; /**< Sensor channel type. */
    const char*          extraHAFileName;   /**< Filename of extra Home Assistant data in JSON format. */
    uint32_t             updatePeriod;      /**< Max. sensor data update period in ms regarding publishing. */

} SensorTopic;

/** This type defines the runtime data for a sensor topic, required for publishing. */
typedef struct
{
    String   lastValue;     /**< Last published sensor value. */
    uint32_t lastTimestamp; /**< Last timestamp of publishing, used to limit the update period. */

} SensorTopicRunData;

/******************************************************************************
 * Prototypes
 *****************************************************************************/

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/* Initialize file name where to find the sensor calibration values. */
const char* SensorDataProvider::SENSOR_CALIB_FILE_NAME      = "/configuration/sensors.json";

/** Sensor update period for slow changing sensor values. */
static constexpr uint32_t SENSOR_UPDATE_PERIOD_SLOW         = SIMPLE_TIMER_SECONDS(30U);

/** Sensor update period for fast changing sensor values. */
static constexpr uint32_t SENSOR_UPDATE_PERIOD_FAST         = SIMPLE_TIMER_SECONDS(10U);

/**
 * The provided sensor topics.
 * Note: Each channel type must be unique, otherwise the first one will be used.
 */
static const SensorTopic gSensorTopics[SENSOR_TOPICS_COUNT] = {
    { ISensorChannel::TYPE_TEMPERATURE_DEGREE_CELSIUS,
        "/extra/temperature.json",
        SENSOR_UPDATE_PERIOD_SLOW },
    { ISensorChannel::TYPE_HUMIDITY_PERCENT,
        "/extra/humidity.json",
        SENSOR_UPDATE_PERIOD_SLOW },
    { ISensorChannel::TYPE_ILLUMINANCE_LUX,
        "/extra/illuminance.json",
        SENSOR_UPDATE_PERIOD_FAST },
    { ISensorChannel::TYPE_STATE_OF_CHARGE_PERCENT,
        "/extra/battery.json",
        SENSOR_UPDATE_PERIOD_FAST },
    { ISensorChannel::TYPE_FREE_HEAP_BYTES,
        "/extra/heapAvailable.json",
        SENSOR_UPDATE_PERIOD_FAST },
    { ISensorChannel::TYPE_MIN_FREE_HEAP_BYTES,
        "/extra/heapLowest.json",
        SENSOR_UPDATE_PERIOD_FAST },
    { ISensorChannel::TYPE_MAX_ALLOC_HEAP_BYTES,
        "/extra/heapLargest.json",
        SENSOR_UPDATE_PERIOD_FAST },
    { ISensorChannel::TYPE_SIGNAL_STRENGTH_DBM,
        "/extra/wifiSignalStrength.json",
        SENSOR_UPDATE_PERIOD_FAST },
    { ISensorChannel::TYPE_UPTIME_S,
        "/extra/uptime.json",
        SENSOR_UPDATE_PERIOD_FAST },
    { ISensorChannel::TYPE_EXTERNAL_POWER,
        "/extra/externalPower.json",
        SENSOR_UPDATE_PERIOD_FAST }
};

/** The runtime sensor topic data. */
static SensorTopicRunData gSensorLastValue[SENSOR_TOPICS_COUNT] = {
    { String(), 0U },
    { String(), 0U },
    { String(), 0U },
    { String(), 0U },
    { String(), 0U },
    { String(), 0U },
    { String(), 0U },
    { String(), 0U },
    { String(), 0U },
    { String(), 0U },
};

/******************************************************************************
 * Public Methods
 *****************************************************************************/

void SensorDataProvider::begin()
{
    SettingsService& settings = SettingsService::getInstance();

    m_deviceId                = settings.getHostname().getValueFromRam();

    /* Initialize all sensor drivers. */
    m_impl->begin();

    /* Load calibration values. If they are not available, save it with the sensor defaults. */
    if (false == load())
    {
        createCalibrationFile();
    }

    logSensorAvailability();
    registerSensorTopics();

    m_timer.start(SENSOR_PROCESS_PERIOD);
    m_isInitialized = true;
}

void SensorDataProvider::end()
{
    m_isInitialized = false;
    m_timer.stop();
    unregisterSensorTopics();
}

void SensorDataProvider::process()
{
    if ((true == m_isInitialized) &&
        (true == m_timer.isTimeout()))
    {
        m_impl->process();
        m_timer.restart();
    }
}

uint8_t SensorDataProvider::getNumSensors() const
{
    return m_impl->getNumSensors();
}

ISensor* SensorDataProvider::getSensor(uint8_t index)
{
    return m_impl->getSensor(index);
}

bool SensorDataProvider::find(
    uint8_t&                 sensorIndex,
    uint8_t&                 channelIndex,
    ISensorChannel::Type     type,
    ISensorChannel::DataType dataType,
    uint8_t                  sensorStartIdx,
    uint8_t                  channelStartIdx)
{
    uint8_t sensorIdx  = sensorStartIdx;
    uint8_t channelIdx = channelStartIdx;
    uint8_t sensorCnt  = m_impl->getNumSensors();
    bool    isFound    = false;

    while ((sensorCnt > sensorIdx) && (false == isFound))
    {
        ISensor* sensor = m_impl->getSensor(sensorIdx);

        /* A sensor driver must be installed and of course, a physical
         * sensor must be available.
         */
        if ((nullptr != sensor) &&
            (true == sensor->isAvailable()))
        {
            uint8_t channelCnt = sensor->getNumChannels();

            /* Walk through all sensor channels and try to find the requested one. */
            while ((channelCnt > channelIdx) && (false == isFound))
            {
                ISensorChannel* channel = sensor->getChannel(channelIdx);

                if (nullptr != channel)
                {
                    /* The kind of data and its unit must always match. */
                    if (channel->getType() == type)
                    {
                        /* Shall the value data type be considered? */
                        if (ISensorChannel::DATA_TYPE_INVALID != dataType)
                        {
                            if (channel->getDataType() == dataType)
                            {
                                isFound = true;
                            }
                        }
                        else
                        /* Don't consider the value data type. */
                        {
                            isFound = true;
                        }

                        if (true == isFound)
                        {
                            sensorIndex  = sensorIdx;
                            channelIndex = channelIdx;
                        }
                    }
                }

                ++channelIdx;
            }

            /* Don't reset in front of the channel loop to avoid overwritting
             * the initial channel start index.
             */
            channelIdx = 0U;
        }

        ++sensorIdx;
    }

    return isFound;
}

bool SensorDataProvider::load()
{
    bool              status = false;
    JsonFile          jsonFile(FILESYSTEM);
    const size_t      JSON_DOC_SIZE = Json::getJsonSize(512U);
    PsramJsonDocument jsonDoc(JSON_DOC_SIZE);

    if (true == jsonFile.load(SENSOR_CALIB_FILE_NAME, jsonDoc))
    {
        uint8_t       sensorIdx  = 0U;
        const uint8_t SENSOR_CNT = m_impl->getNumSensors();

        while (SENSOR_CNT > sensorIdx)
        {
            ISensor* sensor = m_impl->getSensor(sensorIdx);

            if (nullptr != sensor)
            {
                JsonArrayConst jsonArray = jsonDoc[sensor->getName()];

                if (false == jsonArray.isNull())
                {
                    uint8_t       channelIdx  = 0U;
                    const uint8_t CHANNEL_CNT = sensor->getNumChannels();

                    while (CHANNEL_CNT > channelIdx)
                    {
                        ISensorChannel* channel = sensor->getChannel(channelIdx);

                        if (nullptr != channel)
                        {
                            channelOffsetFromJson(*channel, jsonArray[channelIdx]);
                        }

                        ++channelIdx;
                    }
                }
            }

            ++sensorIdx;
        }

        status = true;
    }

    return status;
}

bool SensorDataProvider::save()
{
    JsonFile          jsonFile(FILESYSTEM);
    const size_t      JSON_DOC_SIZE = Json::getJsonSize(512U);
    PsramJsonDocument jsonDoc(JSON_DOC_SIZE);
    uint8_t           sensorIdx  = 0U;
    const uint8_t     SENSOR_CNT = m_impl->getNumSensors();

    while (SENSOR_CNT > sensorIdx)
    {
        ISensor* sensor = m_impl->getSensor(sensorIdx);

        if (nullptr != sensor)
        {
            JsonArray jsonChannels = jsonDoc.createNestedArray(sensor->getName());

            if (true == sensor->isAvailable())
            {
                uint8_t       channelIdx  = 0U;
                const uint8_t CHANNEL_CNT = sensor->getNumChannels();

                while (CHANNEL_CNT > channelIdx)
                {
                    ISensorChannel* channel = sensor->getChannel(channelIdx);

                    if (nullptr == channel)
                    {
                        (void)jsonChannels.add("null");
                    }
                    else
                    {
                        channelOffsetToJson(jsonChannels, *channel);
                    }

                    ++channelIdx;
                }
            }
        }

        ++sensorIdx;
    }

    return jsonFile.save(SENSOR_CALIB_FILE_NAME, jsonDoc);
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

SensorDataProvider::SensorDataProvider() :
    m_impl(Sensors::getSensorDataProviderImpl()),
    m_deviceId(),
    m_timer(),
    m_isInitialized(false)
{
}

void SensorDataProvider::logSensorAvailability()
{
    uint8_t index = 0U;
    uint8_t cnt   = m_impl->getNumSensors();

    /* For user information, show the sensor driver states. */
    while (cnt > index)
    {
        ISensor* sensor = m_impl->getSensor(index);

        if (nullptr != sensor)
        {
            bool isAvailable = sensor->isAvailable();

            LOG_INFO("Sensor %s: %s", sensor->getName(), (false == isAvailable) ? "-" : "available");
        }

        ++index;
    }
}

void SensorDataProvider::channelOffsetToJson(JsonArray& jsonOffset, const ISensorChannel& channel) const
{
    switch (channel.getDataType())
    {
    case ISensorChannel::DataType::DATA_TYPE_INVALID:
        (void)jsonOffset.add("NaN");
        break;

    case ISensorChannel::DataType::DATA_TYPE_UINT64: {
        const SensorChannelUInt64* uint64Channel = reinterpret_cast<const SensorChannelUInt64*>(&channel);

        (void)jsonOffset.add(uint64Channel->getOffset());
    }
    break;

    case ISensorChannel::DataType::DATA_TYPE_UINT32: {
        const SensorChannelUInt32* uint32Channel = reinterpret_cast<const SensorChannelUInt32*>(&channel);

        (void)jsonOffset.add(uint32Channel->getOffset());
    }
    break;

    case ISensorChannel::DataType::DATA_TYPE_INT32: {
        const SensorChannelInt32* int32Channel = reinterpret_cast<const SensorChannelInt32*>(&channel);

        (void)jsonOffset.add(int32Channel->getOffset());
    }
    break;

    case ISensorChannel::DataType::DATA_TYPE_FLOAT32: {
        const SensorChannelFloat32* float32Channel = reinterpret_cast<const SensorChannelFloat32*>(&channel);

        (void)jsonOffset.add(float32Channel->getOffset());
    }
    break;

    case ISensorChannel::DataType::DATA_TYPE_BOOL:
        (void)jsonOffset.add("NaN");
        break;

    default:
        (void)jsonOffset.add("NaN");
        break;
    }
}

void SensorDataProvider::channelOffsetFromJson(ISensorChannel& channel, JsonVariantConst jsonOffset) const
{
    switch (channel.getDataType())
    {
    case ISensorChannel::DataType::DATA_TYPE_INVALID:
        break;

    case ISensorChannel::DataType::DATA_TYPE_UINT64: {
        SensorChannelUInt64* uint64Channel = reinterpret_cast<SensorChannelUInt64*>(&channel);

        if (true == jsonOffset.is<uint64_t>())
        {
            uint64Channel->setOffset(jsonOffset.as<uint64_t>());
        }
    }
    break;

    case ISensorChannel::DataType::DATA_TYPE_UINT32: {
        SensorChannelUInt32* uint32Channel = reinterpret_cast<SensorChannelUInt32*>(&channel);

        if (true == jsonOffset.is<uint32_t>())
        {
            uint32Channel->setOffset(jsonOffset.as<uint32_t>());
        }
    }
    break;

    case ISensorChannel::DataType::DATA_TYPE_INT32: {
        SensorChannelInt32* int32Channel = reinterpret_cast<SensorChannelInt32*>(&channel);

        if (true == jsonOffset.is<int32_t>())
        {
            int32Channel->setOffset(jsonOffset.as<int32_t>());
        }
    }
    break;

    case ISensorChannel::DataType::DATA_TYPE_FLOAT32: {
        SensorChannelFloat32* float32Channel = reinterpret_cast<SensorChannelFloat32*>(&channel);

        if (true == jsonOffset.is<float>())
        {
            float32Channel->setOffset(jsonOffset.as<float>());
        }
    }
    break;

    case ISensorChannel::DataType::DATA_TYPE_BOOL:
        /* Not supported. */
        break;

    default:
        /* Not supported. */
        break;
    }
}

void SensorDataProvider::createCalibrationFile()
{
    uint8_t                          defaultValues                 = 0U;
    const SensorChannelDefaultValue* sensorChannelDefaultValueList = Sensors::getSensorChannelDefaultValues(defaultValues);

    /* Use the default values. */
    if (nullptr != sensorChannelDefaultValueList)
    {
        uint8_t index = 0U;

        for (index = 0U; index < defaultValues; ++index)
        {
            const SensorChannelDefaultValue* value  = &sensorChannelDefaultValueList[index];
            ISensor*                         sensor = getSensor(value->sensorId);

            if (nullptr == sensor)
            {
                LOG_ERROR("Sensor %u doesn't exists.", value->sensorId);
            }
            else
            {
                ISensorChannel* channel = sensor->getChannel(value->channelId);

                if (nullptr == channel)
                {
                    LOG_ERROR("Sensor %u has no channel %u.", value->sensorId, value->channelId);
                }
                else
                {
                    const size_t      JSON_DOC_SIZE = Json::getJsonSize(256U);
                    PsramJsonDocument jsonDoc(JSON_DOC_SIZE);

                    if (DeserializationError::Ok == deserializeJson(jsonDoc, value->jsonStrValue))
                    {
                        channelOffsetFromJson(*channel, jsonDoc["offset"]);
                    }
                }
            }
        }
    }

    (void)save();
}

void SensorDataProvider::registerSensorTopics()
{
    uint8_t              index               = 0U;
    TopicHandlerService& topicHandlerService = TopicHandlerService::getInstance();
    const size_t         JSON_DOC_SIZE       = Json::getJsonSize(256U);
    PsramJsonDocument    jsonDocExtra(JSON_DOC_SIZE);

    for (index = 0U; index < UTIL_ARRAY_NUM(gSensorTopics); ++index)
    {
        const SensorTopic*  sensorTopic        = &gSensorTopics[index];
        SensorTopicRunData* sensorTopicRunData = &gSensorLastValue[index];
        uint8_t             sensorIndex        = 0U;
        uint8_t             channelIndex       = 0U;
        JsonObjectConst     jsonExtra;

        /* Try to find a sensor channel which provides the required information. */
        if (false == find(sensorIndex, channelIndex, sensorTopic->sensorChannelType))
        {
            LOG_WARNING("Sensor %u, channel %u - %s not found.", sensorIndex, channelIndex, ISensorChannel::channelTypeToName(sensorTopic->sensorChannelType));
        }
        else
        {
            const uint32_t              VALUE_PRECISION = 2U; /* 2 digits after the . */
            const size_t                VALUE_STR_SIZE  = 24U;
            ISensor*                    sensor          = this->getSensor(sensorIndex);
            ISensorChannel*             sensorChannel   = sensor->getChannel(channelIndex);
            String                      channelName     = ISensorChannel::channelTypeToName(sensorTopic->sensorChannelType);
            String                      entityId        = "sensors/";
            ITopicHandler::GetTopicFunc getTopicFunc =
                [sensorTopic, sensorChannel, VALUE_PRECISION](const String& topic, JsonObject& jsonValue) -> bool {
                bool isSuccessful = false;
                char value[VALUE_STR_SIZE];

                if (false == sensorChannel->getValueAsString(value, sizeof(value), VALUE_PRECISION))
                {
                    value[0U] = '\0';
                }

                /* The callback is dedicated to a topic, therefore the
                 * topic parameter is not used.
                 */
                UTIL_NOT_USED(topic);

                /* Floating point channels may provide NaN. */
                if (0 != strcmp(value, "NAN"))
                {
                    jsonValue["value"] = value;

                    isSuccessful       = true;
                }

                return isSuccessful;
            };
            TopicHandlerService::HasChangedFunc hasChangedFunc =
                [sensorTopic, sensorChannel, sensorTopicRunData, VALUE_PRECISION](const String& topic) -> bool {
                bool     hasChanged = false;
                char     value[VALUE_STR_SIZE];
                uint32_t timestamp = millis();
                uint32_t delta     = timestamp - sensorTopicRunData->lastTimestamp;

                if (false == sensorChannel->getValueAsString(value, sizeof(value), VALUE_PRECISION))
                {
                    value[0U] = '\0';
                }

                /* The callback is dedicated to a topic, therefore the
                 * topic parameter is not used.
                 */
                UTIL_NOT_USED(topic);

                if ((0 != strcmp(value, "NAN")) &&              /* Floating point channels may provide NaN. */
                    (sensorTopicRunData->lastValue != value) && /* Value changed? */
                    (sensorTopic->updatePeriod <= delta))       /* Update period expired? */
                {
                    sensorTopicRunData->lastValue     = value;
                    sensorTopicRunData->lastTimestamp = timestamp;

                    hasChanged                        = true;
                }

                return hasChanged;
            };

            entityId           += index;

            jsonDocExtra["ha"]  = sensorTopic->extraHAFileName;
            jsonExtra           = jsonDocExtra.as<JsonObjectConst>();

            topicHandlerService.registerTopic(m_deviceId, entityId, channelName, jsonExtra, getTopicFunc, hasChangedFunc, nullptr, nullptr);
        }
    }
}

void SensorDataProvider::unregisterSensorTopics()
{
    uint8_t              index               = 0U;
    TopicHandlerService& topicHandlerService = TopicHandlerService::getInstance();

    for (index = 0U; index < UTIL_ARRAY_NUM(gSensorTopics); ++index)
    {
        const SensorTopic* sensorTopic  = &gSensorTopics[index];
        String             channelName  = ISensorChannel::channelTypeToName(sensorTopic->sensorChannelType);
        String             entityId     = "sensors/";

        entityId                       += index;

        topicHandlerService.unregisterTopic(m_deviceId, entityId, channelName);
    }
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
