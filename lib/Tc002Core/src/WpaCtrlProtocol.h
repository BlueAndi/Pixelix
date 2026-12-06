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
 * @file   WpaCtrlProtocol.h
 * @brief  wpa_supplicant control interface protocol (command building and reply parsing)
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef WPA_CTRL_PROTOCOL_H
#define WPA_CTRL_PROTOCOL_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <stddef.h>
#include <WString.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Text protocol of the wpa_supplicant control socket. It only builds commands and parses
 * replies, the socket handling is not part of it.
 */
class WpaCtrlProtocol
{
public:

    /** Minimum passphrase length in characters. */
    static constexpr size_t PASSPHRASE_MIN_LEN = 8U;

    /** Maximum passphrase length in characters. */
    static constexpr size_t PASSPHRASE_MAX_LEN = 63U;

    /** Unsolicited events of interest. */
    enum Event
    {
        EVENT_NONE = 0,    /**< Not an event of interest */
        EVENT_CONNECTED,   /**< CTRL-EVENT-CONNECTED */
        EVENT_DISCONNECTED /**< CTRL-EVENT-DISCONNECTED */
    };

    /**
     * Encode every byte of the text as two lowercase hex digits, without separators.
     *
     * @param[in] text  Text to encode.
     *
     * @return Hex string.
     */
    static String hexEncode(const String& text);

    /**
     * Is the passphrase a valid WPA passphrase? It must have 8..63 characters and
     * every character must be printable ASCII (0x20..0x7E).
     * An empty passphrase is not valid, the caller shall configure an open network
     * (key_mgmt NONE) instead.
     *
     * @param[in] passphrase    Passphrase to check.
     *
     * @return If valid, it returns true otherwise false.
     */
    static bool isValidPassphrase(const String& passphrase);

    /**
     * Build the command to set the SSID of a network. The SSID is always sent hex encoded,
     * so any byte value is possible.
     *
     * @param[in] networkId Network id.
     * @param[in] ssid      SSID.
     *
     * @return Command.
     */
    static String buildSetSsid(int32_t networkId, const String& ssid);

    /**
     * Build the command to set the passphrase of a network.
     * The passphrase shall be checked with isValidPassphrase() before.
     *
     * @param[in] networkId     Network id.
     * @param[in] passphrase    Passphrase.
     *
     * @return Command.
     */
    static String buildSetPsk(int32_t networkId, const String& passphrase);

    /**
     * Build the command to configure an open network.
     *
     * @param[in] networkId Network id.
     *
     * @return Command.
     */
    static String buildSetKeyMgmtNone(int32_t networkId);

    /**
     * Parse the reply of ADD_NETWORK.
     *
     * @param[in]   reply       Reply.
     * @param[out]  networkId   Network id, only valid if true is returned.
     *
     * @return If the reply contains a network id, it returns true otherwise false.
     */
    static bool parseNetworkId(const String& reply, int32_t& networkId);

    /**
     * Parse the reply of STATUS.
     *
     * @param[in]   reply       Reply.
     * @param[out]  isCompleted Is the wpa_state COMPLETED?
     * @param[out]  ssid        SSID of the current connection, empty if not provided. The printf-escaped
     *                          text of wpa_supplicant (escaped backslash, quote, control characters and hex bytes)
     *                          is decoded to the raw bytes. A malformed sequence is kept literally.
     *
     * @return If the reply contains a wpa_state, it returns true otherwise false.
     */
    static bool parseStatus(const String& reply, bool& isCompleted, String& ssid);

    /**
     * Parse the reply of SIGNAL_POLL.
     *
     * @param[in]   reply   Reply.
     * @param[out]  rssi    RSSI in dBm, only valid if true is returned.
     *
     * @return If the reply contains a RSSI, it returns true otherwise false.
     */
    static bool parseSignalPoll(const String& reply, int32_t& rssi);

    /**
     * Parse an unsolicited message. The leading priority prefix (&lt;N&gt;) is ignored.
     *
     * @param[in] message   Message.
     *
     * @return Event
     */
    static Event parseEvent(const String& message);

private:

    WpaCtrlProtocol();
    ~WpaCtrlProtocol();
    WpaCtrlProtocol(const WpaCtrlProtocol& protocol);
    WpaCtrlProtocol& operator=(const WpaCtrlProtocol& protocol);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* WPA_CTRL_PROTOCOL_H */

/** @} */
