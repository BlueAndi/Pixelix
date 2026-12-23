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
 * @file   HttpsRedirect.cpp
 * @brief  Build the target URL of a redirect from HTTP to HTTPS
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "HttpsRedirect.h"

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

static String getHostWithoutPort(const String& hostHeader);
static bool   isValidHost(const String& host);
static String percentEncode(const String& text, bool isSlashKept);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Default port of HTTPS, which is omitted in the URL. */
static const uint16_t HTTPS_DEFAULT_PORT             = 443U;

/** HTTP status code: Moved Permanently, the client may change the method to GET. */
static const uint16_t STATUS_CODE_MOVED_PERMANENTLY  = 301U;

/** HTTP status code: Permanent Redirect, the client keeps the method and the body. */
static const uint16_t STATUS_CODE_PERMANENT_REDIRECT = 308U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

String HttpsRedirect::buildUrl(const String& hostHeader, uint16_t httpsPort, const String& urlWithQuery)
{
    String url;
    String host = getHostWithoutPort(hostHeader);

    /* If the host is invalid, the URL stays empty and the caller answers with a bad request. */
    if (true == isValidHost(host))
    {
        url  = "https://";
        url += host;

        if (HTTPS_DEFAULT_PORT != httpsPort)
        {
            url += ":";
            url += String(static_cast<unsigned int>(httpsPort));
        }

        if (true == urlWithQuery.startsWith("/"))
        {
            url += urlWithQuery;
        }
        else
        {
            url += "/";
        }
    }

    return url;
}

uint16_t HttpsRedirect::getStatusCode(bool isGetOrHead)
{
    return (true == isGetOrHead) ? STATUS_CODE_MOVED_PERMANENTLY : STATUS_CODE_PERMANENT_REDIRECT;
}

String HttpsRedirect::encodePath(const String& path)
{
    return percentEncode(path, true);
}

String HttpsRedirect::encodeQueryComponent(const String& component)
{
    return percentEncode(component, false);
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Get the host of the host header without its port.
 * A IPv6 address is enclosed in brackets, e.g. "[::1]:8080", which are kept.
 *
 * @param[in] hostHeader    Value of the HTTP host header.
 *
 * @return The host or an empty string, if the host header is invalid.
 */
static String getHostWithoutPort(const String& hostHeader)
{
    String host;

    if (true == hostHeader.startsWith("["))
    {
        int closingBracketIdx = hostHeader.indexOf(']');

        /* Without the closing bracket the host is invalid. */
        if (0 < closingBracketIdx)
        {
            host = hostHeader.substring(0U, static_cast<unsigned int>(closingBracketIdx) + 1U);
        }
    }
    else
    {
        int colonIdx = hostHeader.indexOf(':');

        if (0 > colonIdx)
        {
            host = hostHeader;
        }
        else
        {
            host = hostHeader.substring(0U, static_cast<unsigned int>(colonIdx));
        }
    }

    return host;
}

/**
 * Is the host valid to be used in the URL of the location header?
 * It must not be empty and must not contain characters, which would change
 * the meaning of the URL or the header, like a path, user info or a line break.
 * Only printable ASCII characters are accepted (an internationalized hostname
 * is sent in its ASCII form by the browser).
 *
 * @param[in] host  Host without port.
 *
 * @return If valid, it will return true otherwise false.
 */
static bool isValidHost(const String& host)
{
    bool         isValid = (0U < host.length());
    unsigned int idx     = 0U;

    while ((true == isValid) && (host.length() > idx))
    {
        char character = host[idx];

        if ((' ' >= character) ||
            ('/' == character) ||
            ('\\' == character) ||
            ('@' == character) ||
            ('?' == character) ||
            ('#' == character) ||
            ('\x7f' == character))
        {
            isValid = false;
        }

        ++idx;
    }

    return isValid;
}

/**
 * Percent-encode every character except the unreserved ones (RFC 3986).
 *
 * @param[in] text          Text to encode.
 * @param[in] isSlashKept   If true, the slash is not encoded.
 *
 * @return Encoded text
 */
static String percentEncode(const String& text, bool isSlashKept)
{
    static const char HEX_DIGITS[] = "0123456789ABCDEF";
    String            encoded;
    unsigned int      idx = 0U;

    while (text.length() > idx)
    {
        uint8_t value        = static_cast<uint8_t>(text[idx]);
        bool    isUnreserved = (('A' <= value) && ('Z' >= value)) ||
                               (('a' <= value) && ('z' >= value)) ||
                               (('0' <= value) && ('9' >= value)) ||
                               ('-' == value) ||
                               ('.' == value) ||
                               ('_' == value) ||
                               ('~' == value);

        if ((true == isUnreserved) ||
            ((true == isSlashKept) && ('/' == value)))
        {
            encoded += static_cast<char>(value);
        }
        else
        {
            encoded += '%';
            encoded += HEX_DIGITS[(value >> 4U) & 0x0FU];
            encoded += HEX_DIGITS[value & 0x0FU];
        }

        ++idx;
    }

    return encoded;
}
