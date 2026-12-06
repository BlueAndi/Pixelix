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
 * @file   WpaCtrlProtocol.cpp
 * @brief  wpa_supplicant control interface protocol (command building and reply parsing)
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "WpaCtrlProtocol.h"

#include <string.h>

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

static const char* findLineValue(const char* text, const char* key);
static bool        isLineEnd(char character);
static bool        parseInt(const char* text, int32_t& value);
static String      decodeEscaped(const char* text, size_t length);
static int         hexValue(char character);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Lowercase hex digits. */
static const char HEX_DIGITS[]              = "0123456789abcdef";

/** Event name of a connection. */
static const char EVENT_CONNECTED_NAME[]    = "CTRL-EVENT-CONNECTED";

/** Event name of a disconnection. */
static const char EVENT_DISCONNECTED_NAME[] = "CTRL-EVENT-DISCONNECTED";

/** Status value of an established connection. */
static const char STATE_COMPLETED[]         = "COMPLETED";

/******************************************************************************
 * Public Methods
 *****************************************************************************/

String WpaCtrlProtocol::hexEncode(const String& text)
{
    String       result;
    const char*  data   = text.c_str();
    const size_t length = text.length();

    (void)result.reserve(static_cast<unsigned int>(length * 2U));

    for (size_t idx = 0U; idx < length; ++idx)
    {
        const uint8_t byte = static_cast<uint8_t>(data[idx]);
        char          digits[3];

        digits[0]  = HEX_DIGITS[(byte >> 4U) & 0x0FU];
        digits[1]  = HEX_DIGITS[byte & 0x0FU];
        digits[2]  = '\0';
        result    += digits;
    }

    return result;
}

bool WpaCtrlProtocol::isValidPassphrase(const String& passphrase)
{
    const char*  data    = passphrase.c_str();
    const size_t length  = passphrase.length();
    bool         isValid = ((PASSPHRASE_MIN_LEN <= length) && (PASSPHRASE_MAX_LEN >= length));

    for (size_t idx = 0U; (true == isValid) && (idx < length); ++idx)
    {
        const uint8_t character = static_cast<uint8_t>(data[idx]);

        if ((0x20U > character) || (0x7EU < character))
        {
            isValid = false;
        }
    }

    return isValid;
}

String WpaCtrlProtocol::buildSetSsid(int32_t networkId, const String& ssid)
{
    String command("SET_NETWORK ");

    command += String(networkId);
    command += " ssid ";
    command += hexEncode(ssid);

    return command;
}

String WpaCtrlProtocol::buildSetPsk(int32_t networkId, const String& passphrase)
{
    String command("SET_NETWORK ");

    command += String(networkId);
    command += " psk \"";
    command += passphrase;
    command += "\"";

    return command;
}

String WpaCtrlProtocol::buildSetKeyMgmtNone(int32_t networkId)
{
    String command("SET_NETWORK ");

    command += String(networkId);
    command += " key_mgmt NONE";

    return command;
}

bool WpaCtrlProtocol::parseNetworkId(const String& reply, int32_t& networkId)
{
    int32_t value = 0;
    bool    isOk  = parseInt(reply.c_str(), value);

    if ((true == isOk) && (0 > value))
    {
        isOk = false;
    }

    if (true == isOk)
    {
        networkId = value;
    }

    return isOk;
}

bool WpaCtrlProtocol::parseStatus(const String& reply, bool& isCompleted, String& ssid)
{
    const char* state    = findLineValue(reply.c_str(), "wpa_state=");
    const char* ssidText = findLineValue(reply.c_str(), "ssid=");
    bool        isOk     = (nullptr != state);

    ssid                 = "";
    isCompleted          = false;

    if (true == isOk)
    {
        const size_t completedLen = sizeof(STATE_COMPLETED) - 1U;

        isCompleted               = ((0 == strncmp(state, STATE_COMPLETED, completedLen)) && (true == isLineEnd(state[completedLen])));
    }

    if (nullptr != ssidText)
    {
        const char* end = ssidText;

        while (false == isLineEnd(*end))
        {
            ++end;
        }

        ssid = decodeEscaped(ssidText, static_cast<size_t>(end - ssidText));
    }

    return isOk;
}

bool WpaCtrlProtocol::parseSignalPoll(const String& reply, int32_t& rssi)
{
    const char* value  = findLineValue(reply.c_str(), "RSSI=");
    int32_t     parsed = 0;
    bool        isOk   = false;

    if (nullptr != value)
    {
        isOk = parseInt(value, parsed);
    }

    if (true == isOk)
    {
        rssi = parsed;
    }

    return isOk;
}

WpaCtrlProtocol::Event WpaCtrlProtocol::parseEvent(const String& message)
{
    const char* text  = message.c_str();
    Event       event = EVENT_NONE;

    /* Skip the priority prefix <N>. */
    if ('<' == text[0])
    {
        const char* closing = strchr(text, '>');

        if (nullptr != closing)
        {
            text = closing + 1;
        }
    }

    if (0 == strncmp(text, EVENT_CONNECTED_NAME, sizeof(EVENT_CONNECTED_NAME) - 1U))
    {
        event = EVENT_CONNECTED;
    }
    else if (0 == strncmp(text, EVENT_DISCONNECTED_NAME, sizeof(EVENT_DISCONNECTED_NAME) - 1U))
    {
        event = EVENT_DISCONNECTED;
    }
    else
    {
        ;
    }

    return event;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Find the value of a "key=value" line in a multi-line reply.
 * The key must be at the beginning of a line.
 *
 * @param[in] text  Reply text.
 * @param[in] key   Key including the '=' character.
 *
 * @return Pointer to the value or nullptr, if the key is not found.
 */
static const char* findLineValue(const char* text, const char* key)
{
    const size_t keyLen    = strlen(key);
    const char*  line      = text;
    const char*  value     = nullptr;
    bool         isRunning = true;

    while ((true == isRunning) && ('\0' != *line))
    {
        if (0 == strncmp(line, key, keyLen))
        {
            value     = line + keyLen;
            isRunning = false;
        }
        else
        {
            const char* next = strchr(line, '\n');

            if (nullptr == next)
            {
                isRunning = false;
            }
            else
            {
                line = next + 1;
            }
        }
    }

    return value;
}

/**
 * Is the character the end of a line or text?
 *
 * @param[in] character Character to check.
 *
 * @return If it is a line end, it returns true otherwise false.
 */
static bool isLineEnd(char character)
{
    return (('\0' == character) || ('\n' == character) || ('\r' == character));
}

/**
 * Parse an optionally signed decimal integer. It must be followed by the end of the
 * text or a line break.
 *
 * @param[in]   text    Text.
 * @param[out]  value   Parsed value, only valid if true is returned.
 *
 * @return If a number was parsed, it returns true otherwise false.
 */
static bool parseInt(const char* text, int32_t& value)
{
    const char* ptr        = text;
    bool        isNegative = false;
    int64_t     number     = 0;
    size_t      digits     = 0U;
    bool        isOk       = true;

    if ('-' == *ptr)
    {
        isNegative = true;
        ++ptr;
    }

    while (('0' <= *ptr) && ('9' >= *ptr) && (true == isOk))
    {
        number = (number * 10) + static_cast<int64_t>(*ptr - '0');
        ++digits;
        ++ptr;

        if (number > 0x7FFFFFFFLL)
        {
            isOk = false;
        }
    }

    if ((true == isOk) && ((0U == digits) || (false == isLineEnd(*ptr))))
    {
        isOk = false;
    }

    if (true == isOk)
    {
        value = static_cast<int32_t>((true == isNegative) ? -number : number);
    }

    return isOk;
}

/**
 * Get the value of a hex digit.
 *
 * @param[in] character Character to convert.
 *
 * @return Value 0..15 or -1, if it is not a hex digit.
 */
static int hexValue(char character)
{
    int value = -1;

    if (('0' <= character) && ('9' >= character))
    {
        value = character - '0';
    }
    else if (('a' <= character) && ('f' >= character))
    {
        value = character - 'a' + 10;
    }
    else if (('A' <= character) && ('F' >= character))
    {
        value = character - 'A' + 10;
    }
    else
    {
        ;
    }

    return value;
}

/**
 * Decode the printf_encode() format of wpa_supplicant: escaped backslash, quote, control characters and hex bytes.
 * A malformed or unknown sequence (trailing backslash, hex escape with less than two hex digits, or a
 * zero byte, which a String can not hold) is kept literally.
 *
 * @param[in] text      Encoded text.
 * @param[in] length    Length of the encoded text in bytes.
 *
 * @return Decoded text.
 */
static String decodeEscaped(const char* text, size_t length)
{
    String result;
    size_t idx = 0U;

    while (idx < length)
    {
        char   decoded  = text[idx];
        size_t consumed = 1U;
        char   buffer[2];

        if (('\\' == text[idx]) && ((idx + 1U) < length))
        {
            const char next = text[idx + 1U];

            consumed        = 2U;

            switch (next)
            {
            case '\\':
            case '"':
                decoded = next;
                break;

            case 'n':
                decoded = '\n';
                break;

            case 'r':
                decoded = '\r';
                break;

            case 't':
                decoded = '\t';
                break;

            case 'e':
                decoded = '\x1B';
                break;

            case 'x': {
                const int high = ((idx + 3U) < length) ? hexValue(text[idx + 2U]) : -1;
                const int low  = ((idx + 3U) < length) ? hexValue(text[idx + 3U]) : -1;

                if ((0 <= high) && (0 <= low) && ((0 != high) || (0 != low)))
                {
                    decoded  = static_cast<char>((high << 4) | low);
                    consumed = 4U;
                }
                else
                {
                    consumed = 1U;
                }
                break;
            }

            default:
                consumed = 1U;
                break;
            }
        }

        buffer[0]  = decoded;
        buffer[1]  = '\0';
        result    += buffer;
        idx       += consumed;
    }

    return result;
}
