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
 * only user of the serial port: it initializes the MCU and receives the
 * battery state and the USB state in an own thread. The MCU sends both on its
 * own about every 600 ms, therefore every received frame is evaluated; a
 * query is only sent, if a state was not received for a while.
 */
class PixelMcu
{
public:

    /** Max. time in ms to wait for a frame, before the thread checks whether to stop. */
    static constexpr uint32_t RECEIVE_TIMEOUT_MS    = 100U;

    /** If a state was not received for this time in ms, it is queried. */
    static constexpr uint32_t QUERY_TIMEOUT_MS      = 3000U;

    /** If a state was not received for this time in ms, a warning is logged once. */
    static constexpr uint32_t MISSING_TIMEOUT_MS    = 10000U;

    /** Period in ms of the battery state log on debug level. */
    static constexpr uint32_t BATTERY_LOG_PERIOD_MS = 30000U;

    /** Numerator of the raw voltage to mV scale (45 / 34 = 1.3235294). */
    static constexpr uint32_t RAW_VOLTAGE_TO_MV_NUM = 45U;

    /** Denominator of the raw voltage to mV scale (45 / 34 = 1.3235294). */
    static constexpr uint32_t RAW_VOLTAGE_TO_MV_DEN = 34U;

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

    /**
     * Get whether the device is externally powered, e.g. by the charging dock.
     * It is derived from the last received USB state, which is 0 without and
     * not 0 with external power (verified on a device). It doesn't block and
     * may be called from any thread.
     *
     * @param[out] isExternalPower  Is the device externally powered? Only written on success.
     *
     * @return If a USB state was received, it will return true otherwise false.
     */
    bool getExternalPower(bool& isExternalPower) const;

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
    bool                    m_hasUsbState;      /**< Was a USB state received? Protected by mutex. */
    uint8_t                 m_usbState;         /**< Last received raw USB state. Protected by mutex. */
    std::thread             m_thread;           /**< Poll thread. */

    /**
     * Supervision of a state, which the MCU sends periodically.
     */
    struct StateMonitor
    {
        const char* name;      /**< Name of the state, used for logging. */
        uint32_t    lastRxMs;  /**< Timestamp of the last received state in ms. */
        uint32_t    lastTxMs;  /**< Timestamp of the last sent query in ms. */
        bool        isMissing; /**< Is the state missing for at least MISSING_TIMEOUT_MS? */
    };

    PixelMcu(const PixelMcu& mcu);
    PixelMcu& operator=(const PixelMcu& mcu);

    /**
     * Initialize the pixel MCU via the serial port.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool init();

    /**
     * Receive thread, which evaluates the battery state and the USB state
     * frames of the MCU and queries a state, if it was not received for a while.
     */
    void run();

    /**
     * Evaluate a received frame. Other frames than battery and USB state are skipped.
     *
     * @param[in]       parser          Frame parser with a complete frame.
     * @param[in]       nowMs           Current timestamp in ms.
     * @param[in,out]   usbMonitor      Supervision of the USB state.
     * @param[in,out]   batteryMonitor  Supervision of the battery state.
     * @param[in,out]   lastLogMs       Timestamp of the last battery state log in ms.
     */
    void handleFrame(const McuFrameParser& parser, uint32_t nowMs, StateMonitor& usbMonitor, StateMonitor& batteryMonitor, uint32_t& lastLogMs);

    /**
     * Store the USB state. A changed USB state is logged.
     *
     * @param[in] usbState  Raw USB state as reported by the MCU.
     */
    void storeUsbState(uint8_t usbState);

    /**
     * Store the battery state. A changed state of charge is logged together
     * with the raw voltage, otherwise on debug level every BATTERY_LOG_PERIOD_MS.
     *
     * @param[in]       stateOfCharge   State of charge in % [0; 100]
     * @param[in]       rawVoltage      Raw battery voltage as reported by the MCU.
     * @param[in]       nowMs           Current timestamp in ms.
     * @param[in,out]   lastLogMs       Timestamp of the last battery state log in ms.
     */
    void storeBattery(uint8_t stateOfCharge, uint16_t rawVoltage, uint32_t nowMs, uint32_t& lastLogMs);

    /**
     * Supervise a state: query it, if it was not received for QUERY_TIMEOUT_MS,
     * and log once, if it is missing for MISSING_TIMEOUT_MS.
     *
     * @param[in,out]   monitor     Supervision of the state.
     * @param[in]       nowMs       Current timestamp in ms.
     * @param[in]       isUsbState  Is it the USB state (true) or the battery state (false)?
     */
    void supervise(StateMonitor& monitor, uint32_t nowMs, bool isUsbState);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* PIXEL_MCU_H */

/** @} */
