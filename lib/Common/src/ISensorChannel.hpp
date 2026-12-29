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
 * @file   ISensorChannel.hpp
 * @brief  Abstract sensor data channel interface
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef ISENSOR_CHANNEL_HPP
#define ISENSOR_CHANNEL_HPP

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <WString.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Abstract sensor channel, which provides the sensor data.
 */
class ISensorChannel
{
public:

    /**
     * Supported sensor channel data types.
     */
    enum DataType
    {
        DATA_TYPE_INVALID = 0, /**< Invalid data type */
        DATA_TYPE_UINT64,      /**< 64 bit unsigned integer */
        DATA_TYPE_UINT32,      /**< 32 bit unsigned integer */
        DATA_TYPE_INT32,       /**< 32 bit signed integer */
        DATA_TYPE_FLOAT32,     /**< 32 bit float */
        DATA_TYPE_BOOL         /**< Boolean value */
    };

    /**
     * Supported sensor channel type. Note, currently the SI unit is directly bound.
     */
    enum Type
    {
        TYPE_RAW_NONE = 0,               /**< Raw digits */
        TYPE_TEMPERATURE_DEGREE_CELSIUS, /**< Temperature in [°C] */
        TYPE_HUMIDITY_PERCENT,           /**< Humidity in [%] */
        TYPE_ILLUMINANCE_LUX,            /**< Illuminance in [lux] */
        TYPE_STATE_OF_CHARGE_PERCENT,    /**< State of Charge in [%] */
        TYPE_FREE_HEAP_BYTES,            /**< Size in [bytes] */
        TYPE_MIN_FREE_HEAP_BYTES,        /**< Size in [bytes] */
        TYPE_MAX_ALLOC_HEAP_BYTES,       /**< Size in [bytes] */
        TYPE_SIGNAL_STRENGTH_DBM,        /**< Signal strength in [dBm] */
        TYPE_UPTIME_S,                   /**< Uptime in [s] */
        TYPE_EXTERNAL_POWER              /**< External power supply present [true/false] */
    };

    /**
     * Destroys the sensor channel interface.
     */
    ~ISensorChannel()
    {
    }

    /**
     * Get the data type.
     *
     * @return Sensor data type
     */
    virtual DataType getDataType() const                                      = 0;

    /**
     * Get sensor channel type.
     *
     * @return Sensor channel type
     */
    virtual Type getType() const                                              = 0;

    /**
     * Get the value as string.
     *
     * @param[out]  str         Buffer for the value, always zero terminated.
     * @param[in]   size        Size of the buffer in byte, including the terminator.
     * @param[in]   precision   The precision (ignored for integer values) of the value.
     *
     * @return If the value was written, it will return true otherwise false.
     */
    virtual bool getValueAsString(char* str, size_t size, uint32_t precision) = 0;

    /**
     * Get the channel type as string from the corresponding sensor channel type.
     *
     * @param[in] channelType   Channel type
     *
     * @return Unit as string
     */
    static const char* channelTypeToName(ISensorChannel::Type channelType)
    {
        const char* name = "";

        switch (channelType)
        {
        case ISensorChannel::TYPE_RAW_NONE:
            name = "raw";
            break;

        case ISensorChannel::TYPE_TEMPERATURE_DEGREE_CELSIUS:
            name = "temperature";
            break;

        case ISensorChannel::TYPE_HUMIDITY_PERCENT:
            name = "humidity";
            break;

        case ISensorChannel::TYPE_ILLUMINANCE_LUX:
            name = "illuminance";
            break;

        case ISensorChannel::TYPE_STATE_OF_CHARGE_PERCENT:
            name = "soc";
            break;

        case ISensorChannel::TYPE_FREE_HEAP_BYTES:
            name = "freeHeap";
            break;

        case ISensorChannel::TYPE_MIN_FREE_HEAP_BYTES:
            name = "minFreeHeap";
            break;

        case ISensorChannel::TYPE_MAX_ALLOC_HEAP_BYTES:
            name = "maxAllocHeap";
            break;

        case ISensorChannel::TYPE_SIGNAL_STRENGTH_DBM:
            name = "signalStrength";
            break;

        case ISensorChannel::TYPE_UPTIME_S:
            name = "uptime";
            break;

        case ISensorChannel::TYPE_EXTERNAL_POWER:
            name = "externalPower";
            break;

        default:
            break;
        }

        return name;
    }

    /**
     * Get the unit as string from the corresponding sensor channel type.
     *
     * @param[in] channelType   Channel type
     *
     * @return Unit as string
     */
    static String channelTypeToUnit(ISensorChannel::Type channelType)
    {
        String unit;

        switch (channelType)
        {
        case ISensorChannel::TYPE_RAW_NONE:
            unit = "digits";
            break;

        case ISensorChannel::TYPE_TEMPERATURE_DEGREE_CELSIUS:
            unit = "°C";
            break;

        case ISensorChannel::TYPE_HUMIDITY_PERCENT:
            unit = "%";
            break;

        case ISensorChannel::TYPE_ILLUMINANCE_LUX:
            unit = "lux";
            break;

        case ISensorChannel::TYPE_STATE_OF_CHARGE_PERCENT:
            unit = "%";
            break;

        case ISensorChannel::TYPE_FREE_HEAP_BYTES:
            /* fallthrough */
        case ISensorChannel::TYPE_MIN_FREE_HEAP_BYTES:
            /* fallthrough */
        case ISensorChannel::TYPE_MAX_ALLOC_HEAP_BYTES:
            unit = "bytes";
            break;

        case ISensorChannel::TYPE_SIGNAL_STRENGTH_DBM:
            unit = "dBm";
            break;

        default:
            break;
        }

        return unit;
    }

protected:

    /**
     * Constructs the sensor channel interface.
     */
    ISensorChannel()
    {
    }

private:
};

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* ISENSOR_CHANNEL_HPP */

/** @} */