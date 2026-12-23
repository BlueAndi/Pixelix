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
 * @file   HttpsRedirect.h
 * @brief  Build the target URL of a redirect from HTTP to HTTPS
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup UTILITIES
 *
 * @{
 */

#ifndef HTTPS_REDIRECT_H
#define HTTPS_REDIRECT_H

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <WString.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

/** Redirect from HTTP to HTTPS */
namespace HttpsRedirect
{

/**
 * Build the URL, which a plain HTTP request is redirected to.
 *
 * The port of the host header (e.g. "localhost:8080" or "[::1]:8080") is
 * replaced by the HTTPS port. The HTTPS port is omitted, if it is the
 * default port 443.
 *
 * @param[in] hostHeader    Value of the HTTP host header, with or without port.
 * @param[in] httpsPort     Port of the HTTPS server.
 * @param[in] urlWithQuery  Path of the request incl. the query, starting with "/".
 *
 * @return The HTTPS URL or an empty string, if the host header is empty or invalid.
 */
extern String buildUrl(const String& hostHeader, uint16_t httpsPort, const String& urlWithQuery);

/**
 * Get the HTTP status code of the redirect. A GET or HEAD request is
 * redirected with 301 (Moved Permanently). Every other method gets 308
 * (Permanent Redirect), because a client keeps the method and the body then,
 * while it changes a POST to a GET for 301.
 *
 * @param[in] isGetOrHead   Is the request method GET or HEAD?
 *
 * @return HTTP status code
 */
extern uint16_t getStatusCode(bool isGetOrHead);

/**
 * Encode the path of a request for the use in a URL. Every character except
 * the unreserved ones (RFC 3986) and the slash is percent-encoded.
 *
 * @param[in] path  Decoded path, e.g. "/display.html".
 *
 * @return Encoded path
 */
extern String encodePath(const String& path);

/**
 * Encode the name or the value of a query parameter for the use in a URL.
 * Every character except the unreserved ones (RFC 3986) is percent-encoded.
 *
 * @param[in] component Decoded name or value.
 *
 * @return Encoded name or value
 */
extern String encodeQueryComponent(const String& component);

} /* namespace HttpsRedirect */

#endif /* HTTPS_REDIRECT_H */

/** @} */
