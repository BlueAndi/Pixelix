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
 * @file   McuProtocol.h
 * @brief  Frame builder of the pixel MCU protocol
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef MCU_PROTOCOL_H
#define MCU_PROTOCOL_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <stddef.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Builds frames of the pixel MCU protocol: FF 55 cmd len payload sum16-BE.
 */
class McuProtocol
{
public:

    /** Command: Query the USB state. */
    static constexpr uint8_t CMD_USB_STATE      = 0x02U;

    /** Command: Query the battery state. */
    static constexpr uint8_t CMD_BATTERY        = 0x03U;

    /** Command: Query the MCU version. */
    static constexpr uint8_t CMD_VERSION        = 0x11U;

    /** Maximum payload length in bytes. */
    static constexpr size_t MAX_PAYLOAD         = 32U;

    /** Size of the frame overhead (header, command, length, checksum) in bytes. */
    static constexpr size_t FRAME_OVERHEAD      = 6U;

    /** Payload length of the battery reply in bytes: state of charge in %, then the 16-bit big endian raw voltage. */
    static constexpr size_t BATTERY_REPLY_LEN   = 3U;

    /** Payload length of the USB state reply in bytes. */
    static constexpr size_t USB_STATE_REPLY_LEN = 1U;

    /**
     * Build a frame.
     *
     * @param[in]  cmd          Command
     * @param[in]  payload      Payload, may be nullptr if payloadLen is 0
     * @param[in]  payloadLen   Payload length in bytes
     * @param[out] buffer       Frame buffer
     * @param[in]  size         Frame buffer size in bytes
     *
     * @return Frame size in bytes. If the buffer is too small or the payload too long, it returns 0.
     */
    static size_t buildFrame(uint8_t cmd, const uint8_t* payload, size_t payloadLen, uint8_t* buffer, size_t size);

    /**
     * Build the query version frame.
     *
     * @param[out] buffer   Frame buffer
     * @param[in]  size     Frame buffer size in bytes
     *
     * @return Frame size in bytes. If the buffer is too small, it returns 0.
     */
    static size_t buildVersionQuery(uint8_t* buffer, size_t size);

    /**
     * Build the query battery frame.
     *
     * @param[out] buffer   Frame buffer
     * @param[in]  size     Frame buffer size in bytes
     *
     * @return Frame size in bytes. If the buffer is too small, it returns 0.
     */
    static size_t buildBatteryQuery(uint8_t* buffer, size_t size);

    /**
     * Build the query USB state frame.
     *
     * @param[out] buffer   Frame buffer
     * @param[in]  size     Frame buffer size in bytes
     *
     * @return Frame size in bytes. If the buffer is too small, it returns 0.
     */
    static size_t buildUsbStateQuery(uint8_t* buffer, size_t size);

private:

    McuProtocol();
    ~McuProtocol();
    McuProtocol(const McuProtocol& protocol);
    McuProtocol& operator=(const McuProtocol& protocol);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* MCU_PROTOCOL_H */

/** @} */
