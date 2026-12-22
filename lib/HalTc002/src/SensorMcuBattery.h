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
 * @file   SensorMcuBattery.h
 * @brief  Battery sensor of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup SENSORS
 *
 * @{
 */

#ifndef SENSOR_MCU_BATTERY_H
#define SENSOR_MCU_BATTERY_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <ISensor.hpp>
#include <SensorChannelType.hpp>
#include "PixelMcu.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * State of charge channel of the battery sensor.
 */
class McuBatteryChannelSoC : public SensorChannelUInt32
{
public:

    /**
     * Constructs the SoC channel of the battery sensor.
     */
    McuBatteryChannelSoC() :
        m_pixelMcu(nullptr),
        m_offset(0U)
    {
    }

    /**
     * Destroys the SoC channel of the battery sensor.
     */
    ~McuBatteryChannelSoC()
    {
    }

    /**
     * Get sensor channel type.
     *
     * @return Sensor channel type
     */
    Type getType() const final
    {
        return ISensorChannel::TYPE_STATE_OF_CHARGE_PERCENT;
    }

    /**
     * Get the state of charge, which the pixel MCU reported last. It doesn't
     * block. Before the first report it is 0 %.
     *
     * @return State of charge in %.
     */
    uint32_t getValue() final;

    /**
     * Set the pixel MCU, which provides the state of charge.
     *
     * @param[in] pixelMcu  Pixel MCU
     */
    void setPixelMcu(const PixelMcu* pixelMcu)
    {
        m_pixelMcu = pixelMcu;
    }

    /**
     * Get the correction offset, used for sensor tolerance compensation.
     *
     * @return Offset value in %.
     */
    uint32_t getOffset() const final
    {
        return m_offset;
    }

    /**
     * Set correction offset to compensate sensor tolerance.
     *
     * @param[in] offset    The correction offset value in %.
     */
    void setOffset(uint32_t offset) final
    {
        m_offset = offset;
    }

private:

    const PixelMcu* m_pixelMcu; /**< Pixel MCU, which provides the state of charge. */
    uint32_t        m_offset;   /**< State of charge offset in %. */

    McuBatteryChannelSoC(const McuBatteryChannelSoC& channel);
    McuBatteryChannelSoC& operator=(const McuBatteryChannelSoC& channel);
};

/**
 * Battery sensor of the Ulanzi TC002. The pixel MCU measures the battery and
 * reports its state of charge, see PixelMcu.
 */
class SensorMcuBattery : public ISensor
{
public:

    /**
     * Constructs the battery sensor.
     */
    SensorMcuBattery() :
        m_isAvailable(false),
        m_socChannel()
    {
    }

    /**
     * Destroys the battery sensor.
     */
    ~SensorMcuBattery()
    {
    }

    /**
     * Configures the sensor, so it is able to provide sensor data.
     */
    void begin() final;

    /**
     * Process the sensor driver. The pixel MCU is polled in its own thread,
     * therefore there is nothing to do.
     */
    void process() final
    {
        /* Nothing to do. */
    }

    /**
     * Get sensor name.
     *
     * @return Sensor name
     */
    const char* getName() const final
    {
        return "Battery";
    }

    /**
     * Is sensor available?
     * The Ulanzi TC002 always has a battery, therefore it is available after begin().
     *
     * @return If sensor is available, it will return true otherwise false.
     */
    bool isAvailable() const final
    {
        return m_isAvailable;
    }

    /**
     * Get number of data channels.
     *
     * @return Number of data channels.
     */
    uint8_t getNumChannels() const final
    {
        return static_cast<uint8_t>(CHANNEL_ID_MAX);
    }

    /**
     * Get data channel by index.
     * If sensor is not available or channel index is out of bounds, it will
     * return nullptr.
     *
     * @param[in] index Index of the data channel.
     *
     * @return Data channel
     */
    ISensorChannel* getChannel(uint8_t index) final;

private:

    /**
     * Supported channels.
     */
    enum ChannelId
    {
        CHANNEL_ID_SOC = 0, /**< Id of SOC channel. */
        CHANNEL_ID_MAX      /**< Max. number of supported channels. */
    };

    bool                 m_isAvailable; /**< Is the sensor available? */
    McuBatteryChannelSoC m_socChannel;  /**< State of charge channel. */

    SensorMcuBattery(const SensorMcuBattery& sensor);
    SensorMcuBattery& operator=(const SensorMcuBattery& sensor);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* SENSOR_MCU_BATTERY_H */

/** @} */
