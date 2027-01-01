/* MIT License
 *
 * Copyright (c) 2019 - 2027 Andreas Merkle <web@blue-andi.de>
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
 * @file   BatteryPlugin.h
 * @brief  Shows current battery state of charge.
 * @author Andreas Merkle <web@blue-andi.de>
 * @addtogroup PLUGIN
 *
 * @{
 */

#ifndef BATTERYPLUGIN_H
#define BATTERYPLUGIN_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "./internal/View.h"

#include <stdint.h>
#include <Plugin.hpp>
#include <SimpleTimer.hpp>
#include <ISensorChannel.hpp>
#include <Mutex.hpp>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * This plugins displays the battery state of charge in a graphical way.
 */
class BatteryPlugin : public Plugin
{
public:

    /**
     * Constructs the plugin.
     *
     * @param[in] name  Plugin name (must exist over lifetime)
     * @param[in] uid   Unique id
     */
    BatteryPlugin(const char* name, uint16_t uid) :
        Plugin(name, uid),
        m_view(),
        m_mutex(),
        m_sensorUpdateTimer(),
        m_externalPowerUpdateTimer(),
        m_socSensorCh(nullptr),
        m_externalPowerSensorCh(nullptr),
        m_stateOfCharge(0U),
        m_isExternalPower(false)
    {
        (void)m_mutex.create();
    }

    /**
     * Destroys the plugin.
     */
    ~BatteryPlugin()
    {
        m_mutex.destroy();
    }

    /**
     * Plugin creation method, used to register on the plugin manager.
     *
     * @param[in] name  Plugin name (must exist over lifetime)
     * @param[in] uid   Unique id
     *
     * @return If successful, it will return the pointer to the plugin instance, otherwise nullptr.
     */
    static IPluginMaintenance* create(const char* name, uint16_t uid)
    {
        return new (std::nothrow) BatteryPlugin(name, uid);
    }

    /**
     * Start the plugin. This is called only once during plugin lifetime.
     * It can be used as deferred initialization (after the constructor)
     * and provides the canvas size.
     *
     * If your display layout depends on canvas or font size, calculate it
     * here.
     *
     * Overwrite it if your plugin needs to know that it was installed.
     *
     * @param[in] width     Display width in pixel
     * @param[in] height    Display height in pixel
     */
    void start(uint16_t width, uint16_t height) final;

    /**
     * Stop the plugin. This is called only once during plugin lifetime.
     * It can be used as a first clean-up, before the plugin will be destroyed.
     *
     * Overwrite it if your plugin needs to know that it will be uninstalled.
     */
    void stop() final;

    /**
     * Process the plugin.
     * Overwrite it if your plugin has cyclic stuff to do without being in a
     * active slot.
     *
     * @param[in] isConnected   The network connection status. If network
     *                          connection is established, it will be true otherwise false.
     */
    void process(bool isConnected) final;

    /**
     * Update the display.
     * The scheduler will call this method periodically.
     *
     * @param[in] gfx   Display graphics interface
     */
    void update(YAGfx& gfx) final;

private:

    /**
     * Read sensor only every 10s.
     */
    static const uint32_t SENSOR_UPDATE_PERIOD         = SIMPLE_TIMER_SECONDS(10U);

    /**
     * Read the external power state every second, so plugging in is shown quickly.
     */
    static const uint32_t EXTERNAL_POWER_UPDATE_PERIOD = SIMPLE_TIMER_SECONDS(1U);

    _BatteryPlugin::View  m_view;                     /**< View with all widgets. */
    MutexRecursive        m_mutex;                    /**< Mutex to protect against concurrent access. */
    SimpleTimer           m_sensorUpdateTimer;        /**< Time used for cyclic sensor reading. */
    SimpleTimer           m_externalPowerUpdateTimer; /**< Time used for cyclic external power reading. */
    ISensorChannel*       m_socSensorCh;              /**< Battery sensor SOC channel. */
    ISensorChannel*       m_externalPowerSensorCh;    /**< External power channel, nullptr if not available. */
    uint32_t              m_stateOfCharge;            /**< Last read state of charge in [0; 100] %. */
    bool                  m_isExternalPower;          /**< Last read external power state. */
};

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* BATTERYPLUGIN_H */

/** @} */