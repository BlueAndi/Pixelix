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
 * @file   AlarmService.h
 * @brief  Alarm service
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * An alarm plays a melody, pauses 1 s after it ended and plays it again, until
 * it is stopped or 5 min elapsed. It is raised by a timer or over REST/MQTT.
 * Without a melody the default melody of the service is played.
 *
 * @addtogroup ALARM_SERVICE
 *
 * @{
 */

#ifndef ALARM_SERVICE_H
#define ALARM_SERVICE_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <IService.hpp>
#include <Mutex.hpp>
#include <WString.h>
#include <ArduinoJson.h>
#include <AlarmCtrl.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * The alarm service repeats a melody until the alarm is stopped or its
 * maximum duration elapsed. It plays through the melody service.
 *
 * The topic handlers call it from the web and MQTT context, the main loop
 * processes it, therefore its state is protected by a mutex.
 */
class AlarmService : public IService
{
public:

    /**
     * Get the alarm service instance.
     *
     * @return Alarm service instance
     */
    static AlarmService& getInstance()
    {
        static AlarmService instance; /* idiom */

        return instance;
    }

    /**
     * Start the alarm service.
     *
     * @return If successful started, it will return true otherwise false.
     */
    bool start() final;

    /**
     * Stop the alarm service. A running alarm is stopped.
     */
    void stop() final;

    /**
     * Process the service. It repeats the alarm melody and must be called cyclic.
     */
    void process() final;

    /**
     * Raise an alarm with the default volume. A running alarm is replaced.
     *
     * @param[in] melody    The melody in RTTTL format, empty for the default melody.
     *
     * @return If the alarm is raised, it will return true otherwise false.
     */
    bool raiseAlarm(const String& melody);

    /**
     * Raise an alarm. A running alarm is replaced.
     *
     * @param[in] melody    The melody in RTTTL format, empty for the default melody.
     * @param[in] volume    The volume (0 to RTTTL::MAX_VOLUME).
     *
     * @return If the alarm is raised, it will return true otherwise false.
     */
    bool raiseAlarm(const String& melody, uint8_t volume);

    /**
     * Stop the alarm. Without an alarm nothing happens.
     */
    void stopAlarm();

    /**
     * Is an alarm active?
     *
     * @return If active, it will return true otherwise false.
     */
    bool isAlarmActive() const;

private:

    static const char*     FILE_NAME;           /**< File name of the alarm settings. */
    static const char*     ENTITY_ID;           /**< Entity id of the topics. */
    static const char*     TOPIC_ALARM;         /**< Topic to raise and stop an alarm. */
    static const char*     TOPIC_CONFIG;        /**< Topic of the alarm settings. */
    static const char*     DEFAULT_MELODY;      /**< Built-in default melody. */
    static const uint8_t   DEFAULT_VOLUME = 6U; /**< Built-in default volume. */

    String                 m_deviceId;         /**< Device id. */
    AlarmCtrl              m_ctrl;             /**< Decides when the melody is played again. */
    String                 m_melody;           /**< Melody of the running alarm. */
    uint8_t                m_volume;           /**< Volume of the running alarm. */
    String                 m_defaultMelody;    /**< Default melody. */
    uint8_t                m_defaultVolume;    /**< Default volume. */
    bool                   m_hasAlarmChanged;  /**< Has the alarm state changed since the last request? */
    bool                   m_hasConfigChanged; /**< Have the settings changed since the last request? */
    mutable MutexRecursive m_mutex;            /**< Protects the state. */
    bool                   m_isRunning;        /**< Is the service running? */

    /**
     * Constructs the alarm service instance.
     */
    AlarmService();

    /**
     * Destroys the alarm service instance.
     */
    ~AlarmService()
    {
        /* Never called. */
    }

    AlarmService(const AlarmService& service);
    AlarmService& operator=(const AlarmService& service);

    /**
     * Is the melody a valid RTTTL melody, which can be played?
     *
     * @param[in] melody    The melody.
     *
     * @return If valid, it will return true otherwise false.
     */
    static bool isValidMelody(const String& melody);

    /**
     * Load the settings from file.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool loadSettings();

    /**
     * Save the settings to file.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool saveSettings();

    /**
     * Get a topic.
     *
     * @param[in]       topic       The topic name.
     * @param[in,out]   jsonValue   The JSON value.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool getTopic(const String& topic, JsonObject& jsonValue);

    /**
     * Has a topic changed since the last request?
     *
     * @param[in] topic The topic name.
     *
     * @return If changed, it will return true otherwise false.
     */
    bool hasTopicChanged(const String& topic);

    /**
     * Set a topic.
     *
     * @param[in] topic     The topic name.
     * @param[in] jsonValue The JSON value.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool setTopic(const String& topic, const JsonObjectConst& jsonValue);

    /**
     * Raise or stop the alarm by the alarm topic.
     *
     * @param[in] jsonValue The JSON value.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool setAlarm(const JsonObjectConst& jsonValue);

    /**
     * Change the settings by the config topic.
     *
     * @param[in] jsonValue The JSON value.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool setConfig(const JsonObjectConst& jsonValue);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* ALARM_SERVICE_H */

/** @} */
