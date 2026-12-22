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
 * @file   TimerService.cpp
 * @brief  Timer service
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "TimerService.h"

#include <JsonFile.h>
#include <ClockDrv.h>
#include <DisplayMgr.h>
#include <FileSystem.h>
#include <TopicHandlerService.h>
#include <SettingsService.h>
#include <Util.h>
#include <Logging.h>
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

/* Initialize constant values. */
const char* TimerService::OLD_FILE_NAME = "/configuration/timerService.json";
const char* TimerService::DIRECTORY     = "/configuration/timerService";
const char* TimerService::TOPIC         = "timer";
const char* TimerService::ENTITY_ID     = "timerService";

/** JSON size of one timer setting, including a melody with its maximum length. */
static const size_t TIMER_JSON_SIZE     = 768U;

/** JSON size of all timer settings in the file of an older version, which had no melodies. */
static const size_t OLD_JSON_SIZE       = 4096U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

bool TimerService::start()
{
    bool isSuccessful = true;

    /* Is service already running? */
    if (true == m_isRunning)
    {
        /* Nothing to do. */
        ;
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

        if (false == m_mutex.create())
        {
            isSuccessful = false;
        }
        else
        {
            uint8_t idx;

            m_deviceId = settings.getHostname().getValueFromRam();

            loadSettings();

            for (idx = 0U; idx < MAX_TIMER_COUNT; ++idx)
            {
                String topic      = String(TOPIC) + "/" + (idx + 1U);

                m_hasChanged[idx] = true;
                topicHandlerService.registerTopic(m_deviceId, ENTITY_ID, topic, jsonExtra, getTopicFunc, hasChangedFunc, setTopicFunc, nullptr);
            }

            m_processTimer.start(PROCESS_PERIOD);
        }
    }

    if (false == isSuccessful)
    {
        stop();
    }
    else if (true == m_isRunning)
    {
        LOG_WARNING("Timer service is already started.");
    }
    else
    {
        m_isRunning = true;
        LOG_INFO("Timer service started.");
    }

    return isSuccessful;
}

void TimerService::stop()
{
    TopicHandlerService& topicHandlerService = TopicHandlerService::getInstance();
    uint8_t              idx;

    for (idx = 0U; idx < MAX_TIMER_COUNT; ++idx)
    {
        topicHandlerService.unregisterTopic(m_deviceId, ENTITY_ID, String(TOPIC) + "/" + (idx + 1U));
    }

    m_processTimer.stop();

    m_mutex.destroy();

    if (true == m_isRunning)
    {
        m_isRunning = false;
        LOG_INFO("Timer service stopped.");
    }
}

void TimerService::process()
{
    if (true == m_isRunning &&
        (true == m_processTimer.isTimerRunning()) &&
        (true == m_processTimer.isTimeout()))
    {
        ClockDrv& clockDrv = ClockDrv::getInstance();
        struct tm time;

        if (true == clockDrv.getTime(time))
        {
            MutexGuard<Mutex> guard(m_mutex);
            size_t            idx;

            for (idx = 0U; idx < MAX_TIMER_COUNT; ++idx)
            {
                if (true == m_settings[idx].isEnabled())
                {
                    if (true == m_settings[idx].isSignalling(time))
                    {
                        TimerSetting::DisplayState displayState = m_settings[idx].getDisplayState();
                        int16_t                    brightness   = m_settings[idx].getBrightness();

                        if (TimerSetting::DISPLAY_STATE_ON == displayState)
                        {
                            LOG_INFO("Timer %u is switching display on.", idx);

                            DisplayMgr::getInstance().displayOn();
                        }
                        else if (TimerSetting::DISPLAY_STATE_OFF == displayState)
                        {
                            LOG_INFO("Timer %u is switching display off.", idx);

                            DisplayMgr::getInstance().displayOff();
                        }
                        else
                        {
                            ;
                        }

                        if ((0 <= brightness) && (255 >= brightness))
                        {
                            LOG_INFO("Timer %u is setting brightness to %d.", idx, brightness);

                            DisplayMgr::getInstance().setBrightness(static_cast<uint8_t>(brightness));
                        }

#if (0 != CONFIG_MELODY_SERVICE_ENABLE)

                        if ((true == m_settings[idx].isAlarm()) && (nullptr != m_alarmHandler))
                        {
                            LOG_INFO("Timer %u is raising an alarm.", static_cast<unsigned int>(idx + 1U));

                            m_alarmHandler(m_settings[idx].getMelody());
                        }

#endif /* (0 != CONFIG_MELODY_SERVICE_ENABLE) */
                    }
                }
            }
        }

        m_processTimer.restart();
    }
}

#if (0 != CONFIG_MELODY_SERVICE_ENABLE)

void TimerService::registerAlarmHandler(AlarmHandler handler)
{
    MutexGuard<Mutex> guard(m_mutex);

    m_alarmHandler = handler;
}

#endif /* (0 != CONFIG_MELODY_SERVICE_ENABLE) */

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

void TimerService::clear()
{
    size_t idx;

    for (idx = 0U; idx < MAX_TIMER_COUNT; ++idx)
    {
        m_settings[idx].clear();
    }
}

void TimerService::loadSettings()
{
    uint8_t idx;
    bool    hasOwnFile[MAX_TIMER_COUNT];
    bool    isAnyMissing = false;

    clear();

    for (idx = 0U; idx < MAX_TIMER_COUNT; ++idx)
    {
        hasOwnFile[idx] = FILESYSTEM.exists(getFileName(idx));

        if (false == hasOwnFile[idx])
        {
            isAnyMissing = true;
        }
    }

    /* Each timer without its own file is taken over from the file of an older
     * version, if it exists. A timer with its own file is never overwritten by
     * it. If writing fails, the next start takes that timer over again.
     */
    if ((true == isAnyMissing) && (true == loadOldSettings()))
    {
        LOG_INFO("Timer settings taken over from %s.", OLD_FILE_NAME);
    }

    for (idx = 0U; idx < MAX_TIMER_COUNT; ++idx)
    {
        if (false == hasOwnFile[idx])
        {
            (void)saveTimer(idx);
        }
        else if (false == loadTimer(idx))
        {
            LOG_WARNING("Failed to load timer setting %u.", idx + 1U);
        }
        else
        {
            ;
        }
    }
}

String TimerService::getFileName(uint8_t idx)
{
    return String(DIRECTORY) + "/timer" + (idx + 1U) + ".json";
}

bool TimerService::loadTimer(uint8_t idx)
{
    bool                isSuccessful = false;
    DynamicJsonDocument jsonDoc(Json::getJsonSize(TIMER_JSON_SIZE));
    JsonFile            jsonFile(FILESYSTEM);

    if (MAX_TIMER_COUNT <= idx)
    {
        ;
    }
    else if (true == jsonFile.load(getFileName(idx), jsonDoc))
    {
        isSuccessful = m_settings[idx].fromJson(jsonDoc.as<JsonObjectConst>());
    }
    else
    {
        ;
    }

    return isSuccessful;
}

bool TimerService::saveTimer(uint8_t idx)
{
    bool                isSuccessful = false;
    DynamicJsonDocument jsonDoc(Json::getJsonSize(TIMER_JSON_SIZE));
    JsonObject          jsonTimerSetting = jsonDoc.to<JsonObject>();
    JsonFile            jsonFile(FILESYSTEM);

    if (MAX_TIMER_COUNT <= idx)
    {
        ;
    }
    else if ((false == FILESYSTEM.exists(DIRECTORY)) && (false == FILESYSTEM.mkdir(DIRECTORY)))
    {
        LOG_ERROR("Failed to create %s.", DIRECTORY);
    }
    else
    {
        m_settings[idx].toJson(jsonTimerSetting);

        if (false == jsonFile.save(getFileName(idx), jsonDoc))
        {
            LOG_ERROR("Failed to save timer setting %u.", idx + 1U);
        }
        else
        {
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

bool TimerService::loadOldSettings()
{
    bool                isSuccessful = false;
    DynamicJsonDocument jsonDoc(Json::getJsonSize(OLD_JSON_SIZE));
    JsonFile            jsonFile(FILESYSTEM);

    if (false == FILESYSTEM.exists(OLD_FILE_NAME))
    {
        /* Nothing to take over. */
        ;
    }
    else if (false == jsonFile.load(OLD_FILE_NAME, jsonDoc))
    {
        LOG_WARNING("Failed to load %s.", OLD_FILE_NAME);
    }
    else
    {
        JsonVariantConst jsonTimerSettings = jsonDoc["timerSettings"];

        if (false == jsonTimerSettings.is<JsonArrayConst>())
        {
            LOG_ERROR("No timer settings found.");
        }
        else
        {
            JsonArrayConst jsonTimerSettingsArray = jsonTimerSettings.as<JsonArrayConst>();
            size_t         count                  = (MAX_TIMER_COUNT >= jsonTimerSettingsArray.size()) ? jsonTimerSettingsArray.size() : MAX_TIMER_COUNT;
            size_t         idx;

            for (idx = 0U; idx < count; ++idx)
            {
                if (false == m_settings[idx].fromJson(jsonTimerSettingsArray[idx]))
                {
                    LOG_WARNING("Failed to take timer setting %u over.", static_cast<unsigned int>(idx + 1U));
                }
            }

            isSuccessful = true;
        }
    }

    return isSuccessful;
}

bool TimerService::getTimerIndex(const String& topic, uint8_t& idx)
{
    bool         isValid = false;
    const String prefix  = String(TOPIC) + "/";

    if (true == topic.startsWith(prefix))
    {
        uint8_t timerId = 0U;

        if ((true == Util::strToUInt8(topic.substring(prefix.length()), timerId)) &&
            (0U < timerId) &&
            (MAX_TIMER_COUNT >= timerId))
        {
            idx     = timerId - 1U;
            isValid = true;
        }
    }

    return isValid;
}

bool TimerService::getTopic(const String& topic, JsonObject& jsonValue)
{
    bool              isSuccessful = false;
    uint8_t           idx          = 0U;
    MutexGuard<Mutex> guard(m_mutex);

    if (true == getTimerIndex(topic, idx))
    {
        m_settings[idx].toJson(jsonValue);
        isSuccessful = true;
    }

    return isSuccessful;
}

bool TimerService::hasTopicChanged(const String& topic)
{
    bool              hasChanged = false;
    uint8_t           idx        = 0U;
    MutexGuard<Mutex> guard(m_mutex);

    if (true == getTimerIndex(topic, idx))
    {
        hasChanged        = m_hasChanged[idx];
        m_hasChanged[idx] = false;
    }

    return hasChanged;
}

bool TimerService::setTopic(const String& topic, const JsonObjectConst& jsonValue)
{
    bool              isSuccessful = false;
    uint8_t           idx          = 0U;
    MutexGuard<Mutex> guard(m_mutex);

    if (false == getTimerIndex(topic, idx))
    {
        ;
    }
    else if (false == m_settings[idx].fromJson(jsonValue))
    {
        LOG_WARNING("Invalid timer setting %u.", idx + 1U);
    }
    else
    {
        m_hasChanged[idx] = true;
        isSuccessful      = saveTimer(idx);
    }

    return isSuccessful;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
