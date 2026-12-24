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
 * @file   PixelMcu.h
 * @brief  Pixel MCU of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef PIXEL_MCU_H
#define PIXEL_MCU_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <McuSession.h>
#include "SerialPort.h"
#include "SystemDelay.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Pixel MCU of the Ulanzi TC002, connected via the serial port. It is the
 * only user of the serial port: it initializes the MCU and polls the battery
 * state of charge in an own thread, because a request blocks until the reply
 * or its timeout.
 */
class PixelMcu
{
public:

    /** Battery poll period in ms. */
    static constexpr uint32_t BATTERY_POLL_PERIOD_MS = 30000U;

    /** Numerator of the raw voltage to mV scale (45 / 34 = 1.3235294). */
    static constexpr uint32_t RAW_VOLTAGE_TO_MV_NUM  = 45U;

    /** Denominator of the raw voltage to mV scale (45 / 34 = 1.3235294). */
    static constexpr uint32_t RAW_VOLTAGE_TO_MV_DEN  = 34U;

    /**
     * Constructs the pixel MCU. No device is accessed yet.
     */
    PixelMcu();

    /**
     * Destroys the pixel MCU. The poll thread is stopped.
     */
    ~PixelMcu();

    /**
     * Initialize the pixel MCU and start the poll thread. Blocks up to 1.5 s,
     * if the pixel MCU doesn't reply. Calling it again only retries the
     * initialization, if it failed before.
     *
     * @return If the pixel MCU is initialized, it will return true otherwise false.
     */
    bool begin();

    /**
     * Stop the poll thread.
     */
    void stop();

    /**
     * Get the last received battery state of charge. It doesn't block and
     * may be called from any thread.
     *
     * @param[out] stateOfCharge    State of charge in % [0; 100], only written on success.
     *
     * @return If a state of charge was received, it will return true otherwise false.
     */
    bool getStateOfCharge(uint8_t& stateOfCharge) const;

private:

    SerialPort              m_serialPort;       /**< Serial port to the pixel MCU. */
    SystemDelay             m_delay;            /**< Time source. */
    McuSession              m_mcuSession;       /**< Pixel MCU session. */
    std::mutex              m_sessionMutex;     /**< Serializes the access to the session and the serial port. */
    mutable std::mutex      m_mutex;            /**< Protects the members below. */
    std::condition_variable m_condition;        /**< Wakes up the poll thread to stop. */
    bool                    m_isReady;          /**< Is the pixel MCU initialized? Protected by mutex. */
    bool                    m_isRunning;        /**< Shall the poll thread run? Protected by mutex. */
    bool                    m_hasStateOfCharge; /**< Was a state of charge received? Protected by mutex. */
    uint8_t                 m_stateOfCharge;    /**< Last received state of charge in %. Protected by mutex. */
    std::thread             m_thread;           /**< Poll thread. */

    PixelMcu(const PixelMcu& mcu);
    PixelMcu& operator=(const PixelMcu& mcu);

    /**
     * Initialize the pixel MCU via the serial port.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool init();

    /**
     * Poll thread, which queries the battery state of charge periodically.
     */
    void run();

    /**
     * Query the battery state of charge and store it. A changed state of charge
     * is logged together with the raw voltage, every reply on debug level.
     *
     * @param[in] isQueryError  Did the previous query fail? Used to log only changes.
     *
     * @return If the query failed, it will return true otherwise false.
     */
    bool pollBattery(bool isQueryError);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* PIXEL_MCU_H */

/** @} */
