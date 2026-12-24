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
 * @file   MyWebServer.h
 * @brief  Web server
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup WEB
 *
 * @{
 */

#ifndef MYWEBSERVER_H
#define MYWEBSERVER_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <ESPAsyncWebServer.h>
#include <stdint.h>
#include "WebConfig.h"

/** Web server */
namespace MyWebServer
{

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

/**
 * Prepare the web server: decide which server serves the web pages and the
 * REST API (HTTPS if enabled and usable TLS credentials are available, the
 * self-signed certificate is generated if necessary).
 *
 * Call it after the filesystem is mounted and before the first handler is
 * registered via getInstance(), e.g. by a service, which registers its REST
 * topics on start. The decision never changes afterwards. If getInstance() was
 * used before, the web pages are served over HTTP (error logged).
 */
#if (0 != CONFIG_WEB_HTTPS)
void prepare();
#else  /* (0 != CONFIG_WEB_HTTPS) */
inline void prepare()
{
    /* Without HTTPS support there is only one web server. */
}
#endif /* (0 != CONFIG_WEB_HTTPS) */

/**
 * Initialize web server. Prepares it, if not done yet, see prepare().
 *
 * @param[in] initCaptivePortal Initialize captive portal or normal webpages.
 *                              The captive portal is served over HTTP only.
 */
void init(bool initCaptivePortal);

/**
 * Start web server, which is running in a separate task.
 */
void begin();

/**
 * Stop web server and its task.
 */
void end();

/**
 * Process web server.
 */
void process();

/**
 * Get webserver instance, which serves the web pages and the REST API.
 * Call prepare() before the first use.
 *
 * @return Webserver instance.
 */
AsyncWebServer& getInstance();

/**
 * Are the web pages served over HTTPS?
 * Valid after init(). If HTTPS is enabled by the build configuration, but no
 * usable TLS credentials are available, the web pages are served over HTTP.
 *
 * @return If served over HTTPS, it will return true otherwise false.
 */
#if (0 != CONFIG_WEB_HTTPS)
bool isHttpsActive();
#else  /* (0 != CONFIG_WEB_HTTPS) */
inline bool isHttpsActive()
{
    /* Without HTTPS support the result is known at compile time. */
    return false;
}
#endif /* (0 != CONFIG_WEB_HTTPS) */

} // namespace MyWebServer

#endif /* MYWEBSERVER_H */

/** @} */