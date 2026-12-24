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
