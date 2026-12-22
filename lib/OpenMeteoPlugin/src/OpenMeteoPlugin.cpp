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
 * @file   OpenMeteoPlugin.cpp
 * @brief  Open-Meteo plugin
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "OpenMeteoPlugin.h"

#include <Logging.h>
#include <ArduinoJson.h>
#include <Util.h>
#include <math.h>
#include <string.h>
#include <HttpStatus.h>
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

static bool isUnitSupported(const char* unit, const char* const* supportedUnits, size_t supportedUnitCnt);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Supported temperature units. */
static const char* TEMPERATURE_UNITS[] = {
    "celsius",
    "fahrenheit"
};

/** Supported wind speed units. */
static const char* WIND_SPEED_UNITS[] = {
    "mph",
    "kmh",
    "ms",
    "kn"
};

/* Initialize Open-Meteo base URI.
 * Use http:// instead of https:// for less required heap memory for SSL connection.
 */
const char* OpenMeteoPlugin::OPEN_METEO_BASE_URI = "http://api.open-meteo.com";

/* Initialize plugin topic. */
const char* OpenMeteoPlugin::TOPIC_CONFIG        = "omweather";

/* Initialize image path for the weather condition icons. */
const char* OpenMeteoPlugin::IMAGE_PATH          = "/plugins/OpenMeteoPlugin/";

/******************************************************************************
 * Public Methods
 *****************************************************************************/

void OpenMeteoPlugin::getTopics(JsonArray& topics) const
{
    (void)topics.add(TOPIC_CONFIG);
}

bool OpenMeteoPlugin::getTopic(const String& topic, JsonObject& value) const
{
    bool isSuccessful = false;

    if (true == topic.equals(TOPIC_CONFIG))
    {
        getConfiguration(value);
        isSuccessful = true;
    }

    return isSuccessful;
}

bool OpenMeteoPlugin::setTopic(const String& topic, const JsonObjectConst& value)
{
    bool isSuccessful = false;

    if (true == topic.equals(TOPIC_CONFIG))
    {
        const size_t      JSON_DOC_SIZE = Json::getJsonSize(512U);
        PsramJsonDocument jsonDoc(JSON_DOC_SIZE);
        JsonObject        jsonCfg             = jsonDoc.to<JsonObject>();
        JsonVariantConst  jsonUpdatePeriod    = value["updatePeriod"];
        JsonVariantConst  jsonLatitude        = value["latitude"];
        JsonVariantConst  jsonLongitude       = value["longitude"];
        JsonVariantConst  jsonTemperatureUnit = value["temperatureUnit"];
        JsonVariantConst  jsonWindSpeedUnit   = value["windSpeedUnit"];
        JsonVariantConst  jsonWeatherInfo     = value["weatherInfo"];

        /* The received configuration may not contain all single key/value pair.
         * Therefore read first the complete internal configuration and
         * overwrite them with the received ones.
         */
        getConfiguration(jsonCfg);

        /* Note:
         * Check only for the key/value pair availability.
         * The type check will follow in the setConfiguration().
         */

        if (false == jsonUpdatePeriod.isNull())
        {
            jsonCfg["updatePeriod"] = jsonUpdatePeriod.as<uint32_t>();
            isSuccessful            = true;
        }

        if (false == jsonLatitude.isNull())
        {
            jsonCfg["latitude"] = jsonLatitude.as<const char*>();
            isSuccessful        = true;
        }

        if (false == jsonLongitude.isNull())
        {
            jsonCfg["longitude"] = jsonLongitude.as<const char*>();
            isSuccessful         = true;
        }

        if (false == jsonTemperatureUnit.isNull())
        {
            jsonCfg["temperatureUnit"] = jsonTemperatureUnit.as<const char*>();
            isSuccessful               = true;
        }

        if (false == jsonWindSpeedUnit.isNull())
        {
            jsonCfg["windSpeedUnit"] = jsonWindSpeedUnit.as<const char*>();
            isSuccessful             = true;
        }

        if (false == jsonWeatherInfo.isNull())
        {
            jsonCfg["weatherInfo"] = jsonWeatherInfo.as<uint32_t>();
            isSuccessful           = true;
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

    return isSuccessful;
}

bool OpenMeteoPlugin::hasTopicChanged(const String& topic)
{
    MutexGuard<MutexRecursive> guard(m_mutex);
    bool                       hasTopicChanged = m_hasTopicChanged;

    /* Only a single topic, therefore its not necessary to check. */
    PLUGIN_NOT_USED(topic);

    m_hasTopicChanged = false;

    return hasTopicChanged;
}

void OpenMeteoPlugin::setSlot(const ISlotPlugin* slotInterf)
{
    m_slotInterf = slotInterf;
}

void OpenMeteoPlugin::start(uint16_t width, uint16_t height)
{
    MutexGuard<MutexRecursive> guard(m_mutex);

    m_view.init(width, height);
    m_view.setImagePath(IMAGE_PATH);
    setViewUnits();

    PluginWithConfig::start(width, height);
}

void OpenMeteoPlugin::stop()
{
    MutexGuard<MutexRecursive> guard(m_mutex);

    m_requestTimer.stop();

    PluginWithConfig::stop();

    m_isAllowedToSend = false;

    if (RestService::INVALID_REST_ID != m_dynamicRestId)
    {
        RestService::getInstance().abortRequest(m_dynamicRestId);
        m_dynamicRestId = RestService::INVALID_REST_ID;
    }
}

void OpenMeteoPlugin::active(YAGfx& gfx)
{
    UTIL_NOT_USED(gfx);
    m_view.restartWeatherInfo();
}

void OpenMeteoPlugin::inactive()
{
    /* Nothing to do. */
}

void OpenMeteoPlugin::process(bool isConnected)
{
    uint32_t dynamicRestId;

    /* Acquire mutex for initial state check and update. */
    {
        MutexGuard<MutexRecursive> guard(m_mutex);
        bool                       isRestRequestRequired = false;

        PluginWithConfig::process(isConnected);

        /* Only if a network connection is established the required information
         * shall be periodically requested via REST API.
         */
        if (false == m_requestTimer.isTimerRunning())
        {
            if (true == isConnected)
            {
                isRestRequestRequired = true;
            }
        }
        else
        {
            /* If the connection is lost, stop periodically requesting information
             * via REST API.
             */
            if (false == isConnected)
            {
                m_requestTimer.stop();
            }
            /* Network connection is available and next request may be necessary for
             * information update.
             */
            else if (true == m_requestTimer.isTimeout())
            {
                isRestRequestRequired = true;
            }
        }

        /* Request of new weather information via REST API required? */
        if (true == isRestRequestRequired)
        {
            /* Only one request can be sent at a time. */
            if (true == m_isAllowedToSend)
            {
                if (false == startHttpRequest())
                {
                    m_requestTimer.start(UPDATE_PERIOD_SHORT);
                }
                else
                {
                    m_requestTimer.start(m_updatePeriod);
                    m_isAllowedToSend = false;
                }
            }
        }

        if (nullptr != m_slotInterf)
        {
            m_view.setViewDuration(m_slotInterf->getDuration());
        }

        dynamicRestId = m_dynamicRestId;
    } /* Mutex released here to avoid lock inversion deadlock with RestService. */

    if (RestService::INVALID_REST_ID != dynamicRestId)
    {
        PsramJsonDocument jsonDoc(0U);
        bool              isValidResponse;

        /* Get the response from the REST service. */
        if (true == RestService::getInstance().getResponse(dynamicRestId, isValidResponse, jsonDoc))
        {
            if (true == isValidResponse)
            {
                handleWebResponse(jsonDoc);
            }
            else
            {
                LOG_WARNING("Connection error.");

                MutexGuard<MutexRecursive> guard(m_mutex);
                m_requestTimer.start(UPDATE_PERIOD_SHORT);
            }

            MutexGuard<MutexRecursive> guard(m_mutex);
            m_dynamicRestId   = RestService::INVALID_REST_ID;
            m_isAllowedToSend = true;
        }
    }
}

void OpenMeteoPlugin::update(YAGfx& gfx)
{
    MutexGuard<MutexRecursive> guard(m_mutex);

    m_view.update(gfx);
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

void OpenMeteoPlugin::getConfiguration(JsonObject& jsonCfg) const
{
    MutexGuard<MutexRecursive> guard(m_mutex);

    jsonCfg["updatePeriod"]    = m_updatePeriod / (60U * 1000U); /* Conversion from ms to minutes. */
    jsonCfg["latitude"]        = m_latitude;
    jsonCfg["longitude"]       = m_longitude;
    jsonCfg["temperatureUnit"] = m_temperatureUnit;
    jsonCfg["windSpeedUnit"]   = m_windUnit;
    jsonCfg["weatherInfo"]     = m_view.getWeatherInfo();
}

bool OpenMeteoPlugin::setConfiguration(const JsonObjectConst& jsonCfg)
{
    bool             status                    = false;
    JsonVariantConst jsonUpdatePeriod          = jsonCfg["updatePeriod"];
    JsonVariantConst jsonLatitude              = jsonCfg["latitude"];
    JsonVariantConst jsonLongitude             = jsonCfg["longitude"];
    JsonVariantConst jsonTemperatureUnit       = jsonCfg["temperatureUnit"];
    JsonVariantConst jsonWindSpeedUnit         = jsonCfg["windSpeedUnit"];
    JsonVariantConst jsonWeatherInfo           = jsonCfg["weatherInfo"];

    const uint32_t   UPDATE_PERIOD_LOWER_LIMIT = 1U;   /* minutes */
    const uint32_t   UPDATE_PERIOD_UPPER_LIMIT = 120U; /* minutes */

    if (false == jsonUpdatePeriod.is<uint32_t>())
    {
        LOG_WARNING("Update period not found or invalid type.");
    }
    else if (false == jsonLatitude.is<String>())
    {
        LOG_WARNING("Latitude not found or invalid type.");
    }
    else if (false == jsonLongitude.is<String>())
    {
        LOG_WARNING("Longitude not found or invalid type.");
    }
    else if (false == jsonTemperatureUnit.is<String>())
    {
        LOG_WARNING("Temperature unit not found or invalid type.");
    }
    else if (false == isUnitSupported(jsonTemperatureUnit.as<const char*>(), TEMPERATURE_UNITS, UTIL_ARRAY_NUM(TEMPERATURE_UNITS)))
    {
        LOG_WARNING("Temperature unit is not supported.");
    }
    else if (false == jsonWindSpeedUnit.is<String>())
    {
        LOG_WARNING("Wind unit not found or invalid type.");
    }
    else if (false == isUnitSupported(jsonWindSpeedUnit.as<const char*>(), WIND_SPEED_UNITS, UTIL_ARRAY_NUM(WIND_SPEED_UNITS)))
    {
        LOG_WARNING("Wind unit is not supported.");
    }
    else if (false == jsonWeatherInfo.is<uint32_t>())
    {
        LOG_WARNING("Weather info not found or invalid type.");
    }
    else
    {
        MutexGuard<MutexRecursive> guard(m_mutex);

        m_updatePeriod = jsonUpdatePeriod.as<uint32_t>();

        if ((UPDATE_PERIOD_LOWER_LIMIT > m_updatePeriod) ||
            (UPDATE_PERIOD_UPPER_LIMIT < m_updatePeriod))
        {
            m_updatePeriod = UPDATE_PERIOD;
        }
        else
        {
            m_updatePeriod = SIMPLE_TIMER_MINUTES(m_updatePeriod);
        }

        m_latitude        = jsonLatitude.as<const char*>();
        m_longitude       = jsonLongitude.as<const char*>();
        m_temperatureUnit = jsonTemperatureUnit.as<const char*>();
        m_windUnit        = jsonWindSpeedUnit.as<const char*>();

        m_view.setWeatherInfo(jsonWeatherInfo.as<uint32_t>());
        setViewUnits();

        /* Force update on display */
        m_requestTimer.start(UPDATE_PERIOD_SHORT);

        m_hasTopicChanged = true;

        status            = true;
    }

    return status;
}

bool OpenMeteoPlugin::startHttpRequest()
{
    bool                            status = false;
    RestService::PreProcessCallback preProcessCallback =
        [this](const char* payload, size_t size, PsramJsonDocument& doc) {
            return this->preProcessAsyncWebResponse(payload, size, doc);
        };

    if ((false == m_latitude.isEmpty()) &&
        (false == m_longitude.isEmpty()) &&
        (false == m_temperatureUnit.isEmpty()) &&
        (false == m_windUnit.isEmpty()))
    {
        String url       = OPEN_METEO_BASE_URI;

        /* Documentation:
         * https://open-meteo.com/en/docs#current=temperature_2m,relative_humidity_2m,is_day,weather_code,wind_speed_10m&hourly=&daily=weather_code,temperature_2m_max,temperature_2m_min,uv_index_max
         */
        url             += "/v1/forecast?latitude=";
        url             += m_latitude;
        url             += "&longitude=";
        url             += m_longitude;
        url             += "&current=temperature_2m,relative_humidity_2m,is_day,weather_code,wind_speed_10m,uv_index";
        url             += "&daily=weather_code,temperature_2m_max,temperature_2m_min";
        url             += "&timezone=auto";
        url             += "&temperature_unit=";
        url             += m_temperatureUnit;
        url             += "&wind_speed_unit=";
        url             += m_windUnit;

        m_dynamicRestId  = RestService::getInstance().get(url, preProcessCallback);

        if (RestService::INVALID_REST_ID == m_dynamicRestId)
        {
            LOG_WARNING("GET %s failed.", url.c_str());
        }
        else
        {
            status = true;
        }
    }

    return status;
}

RestService::PreProcessResult OpenMeteoPlugin::preProcessAsyncWebResponse(const char* payload, size_t payloadSize, PsramJsonDocument& jsonDoc)
{
    RestService::PreProcessResult result      = RestService::PreProcessResult::FAILED;
    const size_t                  FILTER_SIZE = Json::getJsonSize(640U);
    PsramJsonDocument             jsonFilterDoc(FILTER_SIZE);

    /* Example:
        {
            "latitude": 52.52,
            "longitude": 13.419998,
            "generationtime_ms": 0.1684427261352539,
            "utc_offset_seconds": 0,
            "timezone": "GMT",
            "timezone_abbreviation": "GMT",
            "elevation": 38.0,
            "current_units": {
                "time": "iso8601",
                "interval": "seconds",
                "temperature_2m": "°C",
                "relative_humidity_2m": "%",
                "is_day": "",
                "weather_code": "wmo code",
                "wind_speed_10m": "m/s",
                "uv_index": ""
            },
            "current": {
                "time": "2025-02-01T17:15",
                "interval": 900,
                "temperature_2m": 3.1,
                "relative_humidity_2m": 87,
                "is_day": 0,
                "weather_code": 2,
                "wind_speed_10m": 1.36,
                "uv_index": 0.00
            },
            "daily_units": {
                "time": "iso8601",
                "weather_code": "wmo code",
                "temperature_2m_max": "°C",
                "temperature_2m_min": "°C"
            },
            "daily": {
                "time": [
                    "2025-02-01",
                    "2025-02-02",
                    "2025-02-03",
                    "2025-02-04",
                    "2025-02-05",
                    "2025-02-06",
                    "2025-02-07"
                ],
                "weather_code": [
                    45,
                    45,
                    45,
                    3,
                    3,
                    3,
                    3
                ],
                "temperature_2m_max": [
                    4.6,
                    1.8,
                    2.3,
                    3.5,
                    2.4,
                    5.4,
                    2.4
                ],
                "temperature_2m_min": [
                    0.5,
                    -1.0,
                    -2.7,
                    -1.4,
                    -1.6,
                    0.6,
                    -0.5
                ]
            }
        }

    */

    jsonFilterDoc["current"]["temperature_2m"]       = true;
    jsonFilterDoc["current"]["relative_humidity_2m"] = true;
    jsonFilterDoc["current"]["is_day"]               = true;
    jsonFilterDoc["current"]["weather_code"]         = true;
    jsonFilterDoc["current"]["wind_speed_10m"]       = true;
    jsonFilterDoc["current"]["uv_index"]             = true;

    jsonFilterDoc["daily"]["weather_code"]           = true;
    jsonFilterDoc["daily"]["temperature_2m_max"]     = true;
    jsonFilterDoc["daily"]["temperature_2m_min"]     = true;

    if (true == jsonFilterDoc.overflowed())
    {
        LOG_ERROR("JSON document size exceeded.");
    }
    else if ((nullptr == payload) ||
             (0U == payloadSize))
    {
        LOG_ERROR("No payload.");
    }
    else
    {
        result = RestService::toPreProcessResult(deserializeJson(jsonDoc, payload, payloadSize, DeserializationOption::Filter(jsonFilterDoc)));
    }

    return result;
}

void OpenMeteoPlugin::setViewUnits()
{
    /* Temperature unit */
    if (true == m_temperatureUnit.equals("fahrenheit"))
    {
        m_view.setTemperatureUnit("°F");
    }
    else if (true == m_temperatureUnit.equals("celsius"))
    {
        m_view.setTemperatureUnit("°C");
    }
    else
    {
        m_view.setTemperatureUnit("?");
    }

    /* Wind speed unit */
    if (true == m_windUnit.equals("mph"))
    {
        m_view.setWindSpeedUnit("mph");
    }
    else if (true == m_windUnit.equals("kmh"))
    {
        m_view.setWindSpeedUnit("km/h");
    }
    else if (true == m_windUnit.equals("ms"))
    {
        m_view.setWindSpeedUnit("m/s");
    }
    else if (true == m_windUnit.equals("kn"))
    {
        m_view.setWindSpeedUnit("kn");
    }
    else
    {
        m_view.setWindSpeedUnit("?");
    }
}

bool OpenMeteoPlugin::isPartOf(const uint8_t* weatherCodes, size_t length, uint8_t weatherCode) const
{
    bool isPartOf = false;

    if (nullptr != weatherCodes)
    {
        for (size_t idx = 0U; idx < length; ++idx)
        {
            if (weatherCodes[idx] == weatherCode)
            {
                isPartOf = true;
                break;
            }
        }
    }

    return isPartOf;
}

String OpenMeteoPlugin::getIconIdFromWeatherCode(uint8_t weatherCode, bool isDay)
{
    String        iconId;
    const uint8_t WEATHER_CODE_CLEAR_SKY[]        = { 0U };
    const uint8_t WEATHER_CODE_FEW_CLOUDS[]       = { 1U, 2U };
    const uint8_t WEATHER_CODE_SCATTERED_CLOUDS[] = { 3U };
    const uint8_t WEATHER_CODE_MIST[]             = { 45U, 48U };
    const uint8_t WEATHER_CODE_DRIZZLE[]          = { 51U, 53U, 55U };
    const uint8_t WEATHER_CODE_FREEZING_RAIN[]    = { 56U, 57U, 66U, 67U };
    const uint8_t WEATHER_CODE_RAIN[]             = { 61U, 63U, 65U };
    const uint8_t WEATHER_CODE_SNOW[]             = { 71U, 73U, 75U, 77U, 85U, 86U };
    const uint8_t WEATHER_CODE_SHOWER_RAIN[]      = { 80U, 81U, 82U };
    const uint8_t WEATHER_CODE_THUNDERSTORM[]     = { 95U };
    const uint8_t WEATHER_CODE_HAIL[]             = { 96U, 99U };

    /* Weather codes:
     * https://www.nodc.noaa.gov/archive/arc0021/0002199/1.1/data/0-data/HTML/WMO-CODE/WMO4677.HTM
     *
     * The icon ids follow OpenWeather. Drizzle, freezing rain and hail have no
     * OpenWeather counterpart and use own icon ids.
     *
     * | Weather            | OpenWeather      | Open-Meteo             |
     * | ------------------ | ---------------- | ---------------------- |
     * | Clear sky          | 01d, 01n         | 0                      |
     * | Few clouds         | 02d, 02n         | 1, 2                   |
     * | Scattered clouds   | 03d, 03n         | 3                      |
     * | Broken clouds      | 04d, 04n         |                        |
     * | Mist               | 50d, 50n         | 45, 48                 |
     * | Drizzle            | (drizzle)        | 51, 53, 55             |
     * | Freezing rain      | (sleet)          | 56, 57, 66, 67         |
     * | Rain               | 10d, 10n         | 61, 63, 65             |
     * | Snow               | 13d, 13n         | 71, 73, 75, 77, 85, 86 |
     * | Shower rain        | 09d, 09n         | 80, 81, 82             |
     * | Thunderstorm       | 11d, 11n         | 95                     |
     * | Thunderstorm, hail | (hail)           | 96, 99                 |
     */

    /* Clear sky? */
    if (true == isPartOf(WEATHER_CODE_CLEAR_SKY, UTIL_ARRAY_NUM(WEATHER_CODE_CLEAR_SKY), weatherCode))
    {
        iconId = "01";
    }
    /* Few clouds? */
    else if (true == isPartOf(WEATHER_CODE_FEW_CLOUDS, UTIL_ARRAY_NUM(WEATHER_CODE_FEW_CLOUDS), weatherCode))
    {
        iconId = "02";
    }
    /* Scattered clouds? */
    else if (true == isPartOf(WEATHER_CODE_SCATTERED_CLOUDS, UTIL_ARRAY_NUM(WEATHER_CODE_SCATTERED_CLOUDS), weatherCode))
    {
        iconId = "03";
    }
    /* Mist? */
    else if (true == isPartOf(WEATHER_CODE_MIST, UTIL_ARRAY_NUM(WEATHER_CODE_MIST), weatherCode))
    {
        iconId = "50";
    }
    /* Drizzle? */
    else if (true == isPartOf(WEATHER_CODE_DRIZZLE, UTIL_ARRAY_NUM(WEATHER_CODE_DRIZZLE), weatherCode))
    {
        iconId = "drizzle";
    }
    /* Freezing rain? */
    else if (true == isPartOf(WEATHER_CODE_FREEZING_RAIN, UTIL_ARRAY_NUM(WEATHER_CODE_FREEZING_RAIN), weatherCode))
    {
        iconId = "sleet";
    }
    /* Rain? */
    else if (true == isPartOf(WEATHER_CODE_RAIN, UTIL_ARRAY_NUM(WEATHER_CODE_RAIN), weatherCode))
    {
        iconId = "10";
    }
    /* Snow? */
    else if (true == isPartOf(WEATHER_CODE_SNOW, UTIL_ARRAY_NUM(WEATHER_CODE_SNOW), weatherCode))
    {
        iconId = "13";
    }
    /* Shower rain? */
    else if (true == isPartOf(WEATHER_CODE_SHOWER_RAIN, UTIL_ARRAY_NUM(WEATHER_CODE_SHOWER_RAIN), weatherCode))
    {
        iconId = "09";
    }
    /* Thunderstorm? */
    else if (true == isPartOf(WEATHER_CODE_THUNDERSTORM, UTIL_ARRAY_NUM(WEATHER_CODE_THUNDERSTORM), weatherCode))
    {
        iconId = "11";
    }
    /* Thunderstorm with hail? */
    else if (true == isPartOf(WEATHER_CODE_HAIL, UTIL_ARRAY_NUM(WEATHER_CODE_HAIL), weatherCode))
    {
        iconId = "hail";
    }
    else
    {
        ;
    }

    if (false == iconId.isEmpty())
    {
        if (false == isDay)
        {
            iconId += "n";
        }
        else
        {
            iconId += "d";
        }
    }
    else
    {
        iconId = "std";
    }

    return iconId;
}

void OpenMeteoPlugin::handleWebResponse(const PsramJsonDocument& jsonDoc)
{
    if (true == jsonDoc.containsKey("current"))
    {
        _OpenMeteoPlugin::View::WeatherInfoCurrent currentWeatherInfo;
        uint8_t                                    weatherCode = jsonDoc["current"]["weather_code"].as<uint8_t>();
        bool                                       isDay       = jsonDoc["current"]["is_day"].as<bool>();

        currentWeatherInfo.humidity                            = jsonDoc["current"]["relative_humidity_2m"].as<uint8_t>();
        currentWeatherInfo.iconId                              = getIconIdFromWeatherCode(weatherCode, isDay);
        currentWeatherInfo.temperature                         = jsonDoc["current"]["temperature_2m"].as<float>();
        currentWeatherInfo.uvIndex                             = jsonDoc["current"]["uv_index"].as<float>();
        currentWeatherInfo.windSpeed                           = jsonDoc["current"]["wind_speed_10m"].as<float>();

        LOG_INFO("Icon id: %s", currentWeatherInfo.iconId.c_str());
        LOG_INFO("Temperature: %0.2f", currentWeatherInfo.temperature);
        LOG_INFO("Humidity: %u", currentWeatherInfo.humidity);
        LOG_INFO("UV-Index: %0.2f", currentWeatherInfo.uvIndex);
        LOG_INFO("Wind speed: %0.2f", currentWeatherInfo.windSpeed);

        m_view.setWeatherInfoCurrent(currentWeatherInfo);
    }

    if (true == _OpenMeteoPlugin::View::isWeatherForecastSupported())
    {
        if (true == jsonDoc.containsKey("daily"))
        {
            uint8_t                                     day;
            _OpenMeteoPlugin::View::WeatherInfoForecast weatherInfo;

            for (day = 0U; day < _OpenMeteoPlugin::View::FORECAST_DAYS; ++day)
            {
                weatherInfo.iconId         = getIconIdFromWeatherCode(jsonDoc["daily"]["weather_code"][day].as<uint16_t>(), true);
                weatherInfo.temperatureMin = jsonDoc["daily"]["temperature_2m_min"][day].as<float>();
                weatherInfo.temperatureMax = jsonDoc["daily"]["temperature_2m_max"][day].as<float>();

                LOG_INFO("Day: %u", day);
                LOG_INFO("Icon id: %s", weatherInfo.iconId.c_str());
                LOG_INFO("Temperature min.: %0.2f", weatherInfo.temperatureMin);
                LOG_INFO("Temperature max.: %0.2f", weatherInfo.temperatureMax);

                m_view.setWeatherInfoForecast(day, weatherInfo);
            }
        }
    }
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Is the given unit supported?
 *
 * @param[in] unit              The unit to check. May be nullptr.
 * @param[in] supportedUnits    List of supported units.
 * @param[in] supportedUnitCnt  Number of supported units in the list.
 *
 * @return If the unit is supported, it will return true otherwise false.
 */
static bool isUnitSupported(const char* unit, const char* const* supportedUnits, size_t supportedUnitCnt)
{
    bool   isSupported = false;
    size_t idx         = 0U;

    if (nullptr != unit)
    {
        while ((supportedUnitCnt > idx) && (false == isSupported))
        {
            if (0 == strcmp(supportedUnits[idx], unit))
            {
                isSupported = true;
            }

            ++idx;
        }
    }

    return isSupported;
}
