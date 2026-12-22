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
 * @file   TimerService.h
 * @brief  Timer service
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup TIMER_SERVICE
 *
 * @{
 */

#ifndef TIMER_SERVICE_H
#define TIMER_SERVICE_H

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <IService.hpp>
#include <Mutex.hpp>
#include <SimpleTimer.hpp>

#include "TimerSetting.h"

#if (0 != CONFIG_MELODY_SERVICE_ENABLE)

#include <functional>

#endif /* (0 != CONFIG_MELODY_SERVICE_ENABLE) */

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * The timer service provides a timer functionality to switch on/off the
 * display and set the brightness level on specific times. With a melody
 * service a timer may raise an alarm too.
 *
 * Each timer is stored in its own file and has its own topic "timer/<id>"
 * with the id 1 to MAX_TIMER_COUNT.
 */
class TimerService : public IService
{
public:

#if (0 != CONFIG_MELODY_SERVICE_ENABLE)

    /**
     * Raises an alarm with the given melody. An empty melody selects the
     * default alarm melody.
     */
    typedef std::function<void(const String& melody)> AlarmHandler;

#endif /* (0 != CONFIG_MELODY_SERVICE_ENABLE) */

    /**
     * Get the timer service instance.
     *
     * @return Timer service instance
     */
    static TimerService& getInstance()
    {
        static TimerService instance; /* idiom */

        return instance;
    }

    /**
     * Start the timer service.
     *
     * @return If successful started, it will return true otherwise false.
     */
    bool start() final;

    /**
     * Stop the timer service.
     */
    void stop() final;

    /**
     * Process the service.
     */
    void process() final;

#if (0 != CONFIG_MELODY_SERVICE_ENABLE)

    /**
     * Register the alarm handler, which is called when a timer with alarm fires.
     *
     * @param[in] handler   The alarm handler, called in the process context.
     */
    void registerAlarmHandler(AlarmHandler handler);

#endif /* (0 != CONFIG_MELODY_SERVICE_ENABLE) */

private:

    static const uint32_t PROCESS_PERIOD  = 100U; /**< Process period in ms. */
    static const uint8_t  MAX_TIMER_COUNT = 8U;   /**< Maximum number of timer. */
    static const char*    OLD_FILE_NAME;          /**< File name of all timer settings, used by older versions. */
    static const char*    DIRECTORY;              /**< Directory of the timer setting files. */
    static const char*    TOPIC;                  /**< Topic prefix for a timer setting. */
    static const char*    ENTITY_ID;              /**< Entity id for timer settings. */

    String                m_deviceId;                    /**< Device id. */
    TimerSetting          m_settings[MAX_TIMER_COUNT];   /**< Timer settings. */
    bool                  m_hasChanged[MAX_TIMER_COUNT]; /**< Has a timer setting changed since the last request? */
    Mutex                 m_mutex;                       /**< Mutex to protect the settings. */
    SimpleTimer           m_processTimer;                /**< Process timer */
    bool                  m_isRunning;                   /**< Is service running? */

#if (0 != CONFIG_MELODY_SERVICE_ENABLE)

    AlarmHandler m_alarmHandler; /**< Raises an alarm, may be empty. */

#endif /* (0 != CONFIG_MELODY_SERVICE_ENABLE) */

    TimerService(const TimerService& drv);
    TimerService& operator=(const TimerService& drv);

    /**
     * Constructs the timer service instance.
     */
    TimerService() :
        IService(),
        m_deviceId(),
        m_settings(),
        m_hasChanged(),
        m_mutex(),
        m_processTimer(),
        m_isRunning(false)
#if (0 != CONFIG_MELODY_SERVICE_ENABLE)
        ,
        m_alarmHandler()
#endif /* (0 != CONFIG_MELODY_SERVICE_ENABLE) */
    {
    }

    /**
     * Destroys the timer service instance.
     */
    ~TimerService()
    {
        /* Never called. */
    }

    /**
     * Clear all timer settings.
     */
    void clear();

    /**
     * Load the timer settings. Each timer without its own file is taken over
     * from the file of an older version, if it exists, and stored in its own
     * file. The old file is kept, so an older version still finds its timers.
     */
    void loadSettings();

    /**
     * Get the file name of a timer setting.
     *
     * @param[in] idx   Timer index [0; MAX_TIMER_COUNT[
     *
     * @return File name
     */
    static String getFileName(uint8_t idx);

    /**
     * Load a timer setting from its file.
     *
     * @param[in] idx   Timer index [0; MAX_TIMER_COUNT[
     *
     * @return If successful, it will return true otherwise false.
     */
    bool loadTimer(uint8_t idx);

    /**
     * Save a timer setting to its file.
     *
     * @param[in] idx   Timer index [0; MAX_TIMER_COUNT[
     *
     * @return If successful, it will return true otherwise false.
     */
    bool saveTimer(uint8_t idx);

    /**
     * Take the timer settings over from the file of an older version.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool loadOldSettings();

    /**
     * Get the timer index from a topic "timer/<id>".
     *
     * @param[in]   topic   The topic name.
     * @param[out]  idx     Timer index [0; MAX_TIMER_COUNT[
     *
     * @return If the topic is a valid timer topic, it will return true otherwise false.
     */
    static bool getTimerIndex(const String& topic, uint8_t& idx);

    /**
     * Get a timer setting.
     *
     * @param[in]       topic       The topic name.
     * @param[in,out]   jsonValue   The JSON value.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool getTopic(const String& topic, JsonObject& jsonValue);

    /**
     * Has a timer setting changed since last request?
     *
     * @param[in] topic The topic name.
     *
     * @return If changed, it will return true otherwise false.
     */
    bool hasTopicChanged(const String& topic);

    /**
     * Set a timer setting and store it.
     *
     * @param[in] topic The topic name.
     * @param[in] value The JSON value.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool setTopic(const String& topic, const JsonObjectConst& value);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* TIMER_SERVICE_H */

/** @} */