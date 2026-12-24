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
 * @file   WebConfig.h
 * @brief  Webserver configuration
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup WEB
 *
 * @{
 */

#ifndef WEBCONFIG_H
#define WEBCONFIG_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>

/** Webserver configuration constants. */
namespace WebConfig
{

/******************************************************************************
 * Constants
 *****************************************************************************/

#ifndef CONFIG_WEBSERVER_PORT

/** Web server port, can be overwritten by the build configuration.
 * On a host a port below 1024 requires elevated privileges, therefore the
 * native environment uses a higher one.
 */
#define CONFIG_WEBSERVER_PORT (80U)

#endif /* CONFIG_WEBSERVER_PORT */

#ifndef CONFIG_TC002_UPDATE

/** Firmware and filesystem update of the Ulanzi TC002 over the REST API
 * (0: disabled, 1: enabled). Only the TC002 build enables it.
 */
#define CONFIG_TC002_UPDATE (0)

#endif /* CONFIG_TC002_UPDATE */

#ifndef CONFIG_WEB_HTTPS

/** Serve the web interface, the REST API and the websocket over HTTPS
 * (0: disabled, 1: enabled). The HTTP port only redirects to HTTPS then.
 * The TLS server is provided by the native AsyncTCP, therefore only a
 * native build (host, Ulanzi TC002) can enable it.
 */
#define CONFIG_WEB_HTTPS (0)

#endif /* CONFIG_WEB_HTTPS */

#if (0 != CONFIG_WEB_HTTPS) && !defined(NATIVE)
#error "CONFIG_WEB_HTTPS requires the native AsyncTCP (NATIVE build)."
#endif /* (0 != CONFIG_WEB_HTTPS) && !defined(NATIVE) */

#ifndef CONFIG_WEBSERVER_HTTPS_PORT

/** HTTPS web server port, can be overwritten by the build configuration.
 * Used only if CONFIG_WEB_HTTPS is enabled.
 */
#define CONFIG_WEBSERVER_HTTPS_PORT (443U)

#endif /* CONFIG_WEBSERVER_HTTPS_PORT */

/** Web server port */
static const uint32_t WEBSERVER_PORT       = CONFIG_WEBSERVER_PORT;

/** HTTPS web server port */
static const uint32_t WEBSERVER_HTTPS_PORT = CONFIG_WEBSERVER_HTTPS_PORT;

/** Project title, used by the web pages. */
static const char PROJECT_TITLE[]          = "PIXELIX";

#if (0 != CONFIG_WEB_HTTPS)

/** Websocket protocol, if the web interface is served over HTTPS. */
static const char WEBSOCKET_PROTOCOL[] = "wss";

/** Websocket port, served by the same web server as the web interface. */
static const uint32_t WEBSOCKET_PORT   = CONFIG_WEBSERVER_HTTPS_PORT;

#else /* (0 != CONFIG_WEB_HTTPS) */

/** Websocket protocol */
static const char WEBSOCKET_PROTOCOL[] = "ws";

/** Websocket port, served by the same web server. */
static const uint32_t WEBSOCKET_PORT   = CONFIG_WEBSERVER_PORT;

#endif /* (0 != CONFIG_WEB_HTTPS) */

/** Websocket path */
static const char WEBSOCKET_PATH[] = "/ws";

/** TLS certificate of the HTTPS web server (PEM). It must be outside of every
 * static route of the web server and outside of the file manager directory.
 */
static const char TLS_CERT_FILE[]  = "/tls/cert.pem";

/** TLS private key of the HTTPS web server (PEM), see TLS_CERT_FILE. */
static const char TLS_KEY_FILE[]   = "/tls/key.pem";

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

} // namespace WebConfig

#endif /* WEBCONFIG_H */

/** @} */