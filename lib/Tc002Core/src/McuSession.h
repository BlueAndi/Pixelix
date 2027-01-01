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
 * @file   McuSession.h
 * @brief  Pixel MCU session
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef MCU_SESSION_H
#define MCU_SESSION_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <WString.h>
#include "McuFrameParser.h"
#include "Tc002Io.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Pixel MCU session. The LED panel only works properly after the MCU version
 * was queried once at start-up.
 */
class McuSession
{
public:

    /** Time to wait for the reply of one attempt in ms. */
    static constexpr uint32_t REPLY_TIMEOUT_MS = 500U;

    /** Number of attempts to query the version. */
    static constexpr uint8_t RETRIES           = 3U;

    /** Max. state of charge in %. */
    static constexpr uint8_t SOC_MAX           = 100U;

    /**
     * Constructs the session.
     *
     * @param[in] port  Serial port to the pixel MCU
     * @param[in] delay Time source
     */
    McuSession(ISerialPort& port, IDelay& delay);

    /**
     * Destroys the session.
     */
    ~McuSession()
    {
    }

    /**
     * Query the MCU version, retrying up to RETRIES times.
     *
     * @return If the version was received, it returns true otherwise false.
     */
    bool begin();

    /**
     * Get the MCU version.
     *
     * @return Version string, empty if not received.
     */
    const String& getVersion() const
    {
        return m_version;
    }

    /**
     * Query the battery state of charge once. Blocks up to REPLY_TIMEOUT_MS.
     * A reply with an unexpected length is rejected. A state of charge above
     * SOC_MAX is limited to SOC_MAX.
     *
     * @param[out] stateOfCharge    State of charge in % [0; 100], only written on success.
     * @param[out] rawVoltage       Raw battery voltage as reported by the MCU, only written on success.
     *
     * @return If a valid battery reply was received, it returns true otherwise false.
     */
    bool queryBattery(uint8_t& stateOfCharge, uint16_t& rawVoltage);

    /**
     * Query the USB state once. Blocks up to REPLY_TIMEOUT_MS.
     * A reply with an unexpected length is rejected.
     *
     * @param[out] usbState Raw USB state as reported by the MCU, only written on success.
     *
     * @return If a valid USB state reply was received, it returns true otherwise false.
     */
    bool queryUsbState(uint8_t& usbState);

    /**
     * Send the USB state query, without waiting for the reply. The reply is
     * received like any other frame, see receiveFrame().
     *
     * @return If the query was sent, it returns true otherwise false.
     */
    bool sendUsbStateQuery();

    /**
     * Send the battery query, without waiting for the reply. The reply is
     * received like any other frame, see receiveFrame().
     *
     * @return If the query was sent, it returns true otherwise false.
     */
    bool sendBatteryQuery();

    /**
     * Receive the next frame of any command. The MCU sends the USB state and
     * the battery state on its own, about every 600 ms. Blocks up to the
     * given time. A partially received frame is kept in the parser and
     * completed by the next call.
     *
     * @param[in] parser    Frame parser, which holds the frame on success.
     * @param[in] timeoutMs Max. time to wait in ms.
     *
     * @return If a complete frame was received, it returns true otherwise false.
     */
    bool receiveFrame(McuFrameParser& parser, uint32_t timeoutMs);

    /**
     * Decode a USB state frame.
     *
     * @param[in]  parser   Frame parser with a complete frame.
     * @param[out] usbState Raw USB state as reported by the MCU, only written on success.
     *
     * @return If it is a valid USB state frame, it returns true otherwise false.
     */
    static bool decodeUsbState(const McuFrameParser& parser, uint8_t& usbState);

    /**
     * Decode a battery frame. A state of charge above SOC_MAX is limited to SOC_MAX.
     *
     * @param[in]  parser           Frame parser with a complete frame.
     * @param[out] stateOfCharge    State of charge in % [0; 100], only written on success.
     * @param[out] rawVoltage       Raw battery voltage as reported by the MCU, only written on success.
     *
     * @return If it is a valid battery frame, it returns true otherwise false.
     */
    static bool decodeBattery(const McuFrameParser& parser, uint8_t& stateOfCharge, uint16_t& rawVoltage);

private:

    ISerialPort& m_port;    /**< Serial port. */
    IDelay&      m_delay;   /**< Time source. */
    String       m_version; /**< MCU version. */

    McuSession();
    McuSession(const McuSession& session);
    McuSession& operator=(const McuSession& session);

    /**
     * Wait for the reply of a command. Other frames are skipped.
     *
     * @param[in] parser    Frame parser, which holds the reply on success.
     * @param[in] cmd       Command of the expected reply.
     *
     * @return If the reply was received, it returns true otherwise false.
     */
    bool waitForReply(McuFrameParser& parser, uint8_t cmd);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* MCU_SESSION_H */

/** @} */
