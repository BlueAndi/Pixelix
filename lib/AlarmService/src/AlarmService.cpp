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
 * @file   AlarmService.cpp
 * @brief  Alarm service
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "AlarmService.h"

#include <Arduino.h>
#include <MelodyService.h>
#include <RTTTL.h>
#include <TopicHandlerService.h>
#include <SettingsService.h>
#include <JsonFile.h>
#include <FileSystem.h>
#include <Json.hpp>
#include <Logging.h>
#include <Util.h>
#include <string.h>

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

static bool parseVolume(JsonVariantConst jsonValue, uint8_t& volume);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/* Initialize constant values. */
const char* AlarmService::FILE_NAME      = "/configuration/alarmService.json";
const char* AlarmService::ENTITY_ID      = "alarmService";
const char* AlarmService::TOPIC_ALARM    = "alarm";
const char* AlarmService::TOPIC_CONFIG   = "config";
const char* AlarmService::DEFAULT_MELODY = "Alarm:d=8,o=6,b=180:c,e,g,c7,4p,c,e,g,c7";

/** JSON size of the alarm settings: a melody with its maximum length and the volume. */
static const size_t SETTINGS_JSON_SIZE   = 512U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

bool AlarmService::start()
{
    if (true == m_isRunning)
    {
        LOG_WARNING("Alarm service is already started.");
    }
    else
    {
        SettingsService&            settings            = SettingsService::getInstance();
        TopicHandlerService&        topicHandlerService = TopicHandlerService::getInstance();
        JsonObjectConst             jsonExtra; /* Empty */
        ITopicHandler::GetTopicFunc getTopicFunc =
            [this](const String& topic, JsonObject& jsonValue) -> bool {
            return this->getTopic(topic, jsonValue);
        };
        TopicHandlerService::HasChangedFunc hasChangedFunc =
            [this](const String& topic) -> bool {
            return this->hasTopicChanged(topic);
        };
        ITopicHandler::SetTopicFunc setTopicFunc =
            [this](const String& topic, const JsonObjectConst& jsonValue) -> bool {
            return this->setTopic(topic, jsonValue);
        };

        m_deviceId = settings.getHostname().getValueFromRam();

        if (false == loadSettings())
        {
            (void)saveSettings();
        }

        topicHandlerService.registerTopic(m_deviceId, ENTITY_ID, TOPIC_ALARM, jsonExtra, getTopicFunc, hasChangedFunc, setTopicFunc, nullptr);
        topicHandlerService.registerTopic(m_deviceId, ENTITY_ID, TOPIC_CONFIG, jsonExtra, getTopicFunc, hasChangedFunc, setTopicFunc, nullptr);

        m_isRunning = true;
        LOG_INFO("Alarm service started.");
    }

    return true;
}

void AlarmService::stop()
{
    TopicHandlerService& topicHandlerService = TopicHandlerService::getInstance();

    topicHandlerService.unregisterTopic(m_deviceId, ENTITY_ID, TOPIC_ALARM);
    topicHandlerService.unregisterTopic(m_deviceId, ENTITY_ID, TOPIC_CONFIG);

    stopAlarm();

    if (true == m_isRunning)
    {
        m_isRunning = false;
        LOG_INFO("Alarm service stopped.");
    }
}

void AlarmService::process()
{
    MutexGuard<MutexRecursive> guard(m_mutex);

    if (true == m_ctrl.isActive())
    {
        MelodyService&    melodyService = MelodyService::getInstance();
        AlarmCtrl::Action action        = m_ctrl.process(millis(), melodyService.isPlaying());

        if (AlarmCtrl::ACTION_PLAY == action)
        {
            if (false == melodyService.playMelody(m_melody, m_volume))
            {
                LOG_WARNING("Alarm melody not played.");
            }
        }
        else if (AlarmCtrl::ACTION_STOP == action)
        {
            melodyService.stopMelody();
            m_melody.clear();
            m_hasAlarmChanged = true;

            LOG_INFO("Alarm ended.");
        }
        else
        {
            /* Nothing to do. */
            ;
        }
    }
}

bool AlarmService::raiseAlarm(const String& melody)
{
    MutexGuard<MutexRecursive> guard(m_mutex);

    return raiseAlarm(melody, m_defaultVolume);
}

bool AlarmService::raiseAlarm(const String& melody, uint8_t volume)
{
    MutexGuard<MutexRecursive> guard(m_mutex);
    bool                       isRaised    = false;
    const String&              alarmMelody = (true == melody.isEmpty()) ? m_defaultMelody : melody;

    if (false == m_isRunning)
    {
        LOG_WARNING("Alarm service is not started.");
    }
    else if (false == isValidMelody(alarmMelody))
    {
        LOG_WARNING("Alarm melody rejected.");
    }
    else
    {
        /* The melody service copies the melody, but the alarm plays it again later. */
        m_melody = alarmMelody;
        m_volume = volume;

        if (false == MelodyService::getInstance().playMelody(m_melody, m_volume))
        {
            LOG_WARNING("Alarm melody not played.");
            m_melody.clear();
        }
        else
        {
            m_ctrl.start(millis());
            m_hasAlarmChanged = true;
            isRaised          = true;

            LOG_INFO("Alarm raised.");
        }
    }

    return isRaised;
}

void AlarmService::stopAlarm()
{
    MutexGuard<MutexRecursive> guard(m_mutex);

    if (true == m_ctrl.isActive())
    {
        m_ctrl.stop();
        MelodyService::getInstance().stopMelody();
        m_melody.clear();
        m_hasAlarmChanged = true;

        LOG_INFO("Alarm stopped.");
    }
}

bool AlarmService::isAlarmActive() const
{
    MutexGuard<MutexRecursive> guard(m_mutex);

    return m_ctrl.isActive();
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

AlarmService::AlarmService() :
    IService(),
    m_deviceId(),
    m_ctrl(),
    m_melody(),
    m_volume(RTTTL::MAX_VOLUME),
    m_defaultMelody(DEFAULT_MELODY),
    m_defaultVolume(RTTTL::MAX_VOLUME),
    m_hasAlarmChanged(true),
    m_hasConfigChanged(true),
    m_mutex(),
    m_isRunning(false)
{
    (void)m_mutex.create();
}

bool AlarmService::isValidMelody(const String& melody)
{
    /* The same rules as the melody player applies, so a stored melody can be played. */
    return (false == melody.isEmpty()) &&
           (RTTTL::MAX_MELODY_LENGTH >= melody.length()) &&
           (0 <= melody.indexOf(':'));
}

bool AlarmService::loadSettings()
{
    bool                isSuccessful = false;
    DynamicJsonDocument jsonDoc(Json::getJsonSize(SETTINGS_JSON_SIZE));
    JsonFile            jsonFile(FILESYSTEM);

    if (false == jsonFile.load(FILE_NAME, jsonDoc))
    {
        LOG_WARNING("Failed to load alarm settings.");
    }
    else
    {
        const char* melody = jsonDoc["melody"].as<const char*>();
        uint8_t     volume = 0U;

        if ((nullptr != melody) && (true == isValidMelody(melody)))
        {
            m_defaultMelody = melody;
        }

        if (true == parseVolume(jsonDoc["volume"], volume))
        {
            m_defaultVolume = volume;
        }

        isSuccessful = true;
    }

    return isSuccessful;
}

bool AlarmService::saveSettings()
{
    bool                isSuccessful = false;
    DynamicJsonDocument jsonDoc(Json::getJsonSize(SETTINGS_JSON_SIZE));
    JsonFile            jsonFile(FILESYSTEM);

    jsonDoc["melody"] = m_defaultMelody;
    jsonDoc["volume"] = m_defaultVolume;

    if (false == jsonFile.save(FILE_NAME, jsonDoc))
    {
        LOG_ERROR("Failed to save alarm settings.");
    }
    else
    {
        isSuccessful = true;
    }

    return isSuccessful;
}

bool AlarmService::getTopic(const String& topic, JsonObject& jsonValue)
{
    MutexGuard<MutexRecursive> guard(m_mutex);
    bool                       isSuccessful = true;

    if (true == topic.equals(TOPIC_ALARM))
    {
        jsonValue["active"] = m_ctrl.isActive();
    }
    else if (true == topic.equals(TOPIC_CONFIG))
    {
        jsonValue["melody"] = m_defaultMelody;
        jsonValue["volume"] = m_defaultVolume;
    }
    else
    {
        isSuccessful = false;
    }

    return isSuccessful;
}

bool AlarmService::hasTopicChanged(const String& topic)
{
    MutexGuard<MutexRecursive> guard(m_mutex);
    bool                       hasChanged = false;

    if (true == topic.equals(TOPIC_ALARM))
    {
        hasChanged        = m_hasAlarmChanged;
        m_hasAlarmChanged = false;
    }
    else if (true == topic.equals(TOPIC_CONFIG))
    {
        hasChanged         = m_hasConfigChanged;
        m_hasConfigChanged = false;
    }
    else
    {
        ;
    }

    return hasChanged;
}

bool AlarmService::setTopic(const String& topic, const JsonObjectConst& jsonValue)
{
    bool isSuccessful = false;

    if (true == topic.equals(TOPIC_ALARM))
    {
        isSuccessful = setAlarm(jsonValue);
    }
    else if (true == topic.equals(TOPIC_CONFIG))
    {
        isSuccessful = setConfig(jsonValue);
    }
    else
    {
        ;
    }

    return isSuccessful;
}

bool AlarmService::setAlarm(const JsonObjectConst& jsonValue)
{
    MutexGuard<MutexRecursive> guard(m_mutex);
    bool                       isSuccessful = false;
    const char*                state        = jsonValue["state"].as<const char*>();
    JsonVariantConst           jsonMelody   = jsonValue["melody"];
    JsonVariantConst           jsonVolume   = jsonValue["volume"];
    uint8_t                    volume       = m_defaultVolume;
    const bool                 isMelodyOk   = (true == jsonMelody.isNull()) || (true == jsonMelody.is<const char*>());
    const bool                 isVolumeOk   = (true == jsonVolume.isNull()) || (true == parseVolume(jsonVolume, volume));

    if (nullptr == state)
    {
        LOG_WARNING("Alarm state is missing.");
    }
    else if (0 == strcmp(state, "off"))
    {
        stopAlarm();
        isSuccessful = true;
    }
    else if (0 != strcmp(state, "on"))
    {
        LOG_WARNING("Invalid alarm state.");
    }
    else if ((false == isMelodyOk) || (false == isVolumeOk))
    {
        LOG_WARNING("Invalid alarm melody or volume.");
    }
    else
    {
        const char* melody = jsonMelody.as<const char*>();

        /* Without a melody the default melody is played. */
        isSuccessful       = raiseAlarm((nullptr == melody) ? String() : String(melody), volume);
    }

    return isSuccessful;
}

bool AlarmService::setConfig(const JsonObjectConst& jsonValue)
{
    MutexGuard<MutexRecursive> guard(m_mutex);
    bool                       isSuccessful = false;
    JsonVariantConst           jsonMelody   = jsonValue["melody"];
    JsonVariantConst           jsonVolume   = jsonValue["volume"];
    const char*                melody       = jsonMelody.as<const char*>();
    uint8_t                    volume       = m_defaultVolume;
    const bool                 isMelodyOk   = (true == jsonMelody.isNull()) || ((nullptr != melody) && (true == isValidMelody(melody)));
    const bool                 isVolumeOk   = (true == jsonVolume.isNull()) || (true == parseVolume(jsonVolume, volume));

    if ((true == jsonMelody.isNull()) && (true == jsonVolume.isNull()))
    {
        LOG_WARNING("Alarm settings are missing.");
    }
    else if ((false == isMelodyOk) || (false == isVolumeOk))
    {
        LOG_WARNING("Invalid alarm melody or volume.");
    }
    else
    {
        if (nullptr != melody)
        {
            m_defaultMelody = melody;
        }

        m_defaultVolume    = volume;
        m_hasConfigChanged = true;

        isSuccessful       = saveSettings();
    }

    return isSuccessful;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Convert a JSON value to a volume. A number and a string with a number are
 * accepted, because REST form parameters arrive as strings.
 *
 * @param[in]   jsonValue   The JSON value to convert.
 * @param[out]  volume      The volume (0 to RTTTL::MAX_VOLUME). Unchanged on failure.
 *
 * @return If successful, it will return true otherwise false.
 */
static bool parseVolume(JsonVariantConst jsonValue, uint8_t& volume)
{
    bool    isSuccessful = false;
    uint8_t value        = 0U;

    /* A negative number is rejected by the unsigned type check already. */
    if (true == jsonValue.is<uint32_t>())
    {
        const uint32_t rawValue = jsonValue.as<uint32_t>();

        if (RTTTL::MAX_VOLUME >= rawValue)
        {
            value        = static_cast<uint8_t>(rawValue);
            isSuccessful = true;
        }
    }
    else if (true == jsonValue.is<const char*>())
    {
        /* The conversion validates the range of the type, the volume range is checked additionally. */
        if ((true == Util::strToUInt8(jsonValue.as<const char*>(), value)) &&
            (RTTTL::MAX_VOLUME >= value))
        {
            isSuccessful = true;
        }
    }
    else
    {
        ;
    }

    if (true == isSuccessful)
    {
        volume = value;
    }

    return isSuccessful;
}
