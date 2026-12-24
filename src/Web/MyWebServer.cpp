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
 * @file   MyWebServer.cpp
 * @brief  Web server
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "MyWebServer.h"
#include "WebConfig.h"
#include "CaptivePortal.h"
#include "Pages.h"
#include "RestApi.h"
#include "WebSocket.h"
#include "WebTlsCredentials.h"

#include <MemUtil.h>
#include <Logging.h>
#include <HttpStatus.h>
#include <HttpsRedirect.h>

#if (0 != CONFIG_WEB_HTTPS)
#include <HttpsDecision.hpp>
#endif /* (0 != CONFIG_WEB_HTTPS) */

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

static void            error(AsyncWebServerRequest* request);
static void            rejectIfLowMemory(AsyncWebServerRequest* request, ArMiddlewareNext next);
static AsyncWebServer& getPageServer();

#if (0 != CONFIG_WEB_HTTPS)
static void redirectToHttps(AsyncWebServerRequest* request);
static void answerHttpsUnavailable(AsyncWebServerRequest* request);
#endif /* (0 != CONFIG_WEB_HTTPS) */

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/**
 * The HTTP web server instance. It serves the web pages, if HTTPS is not
 * active. Otherwise it redirects every request to the HTTPS web server.
 *
 * @return Its not a function, it's a variable! Doxygen just gets confused here.
 */
static AsyncWebServer gHttpServer(WebConfig::WEBSERVER_PORT);

#if (0 != CONFIG_WEB_HTTPS)

/**
 * The HTTPS web server instance. It serves the web pages, if HTTPS is active.
 *
 * @return Its not a function, it's a variable! Doxygen just gets confused here.
 */
static AsyncWebServer gHttpsServer(WebConfig::WEBSERVER_HTTPS_PORT);

/**
 * Which server serves the web pages and the REST API? Decided once by
 * prepare(), before the first handler (e.g. a REST topic of a service) is
 * registered, because every handler is registered on the server, which serves
 * it. It never changes afterwards.
 */
static HttpsDecision gHttpsDecision;

/**
 * Are the web pages served over HTTPS? Set by init(): the decision, except in
 * captive portal mode, which serves plain HTTP only.
 */
static bool gIsHttpsActive = false;

#endif /* (0 != CONFIG_WEB_HTTPS) */

/** Is captive portal enabled? */
static bool gIsCaptivePortalEnabled            = false;

/**
 * Hard limit for the largest allocatable internal heap block. Below this a web
 * request is always rejected with HTTP 503 to avoid an out-of-memory situation
 * on boards without PSRAM.
 * The largest free block (not the total free heap) is used, because the heap is
 * fragmented and this is what predicts whether the next allocation succeeds.
 */
static const size_t MIN_FREE_BLOCK_FOR_REQUEST = 12U * 1024U;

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

#if (0 != CONFIG_WEB_HTTPS)

void MyWebServer::prepare()
{
    if (true == gHttpsDecision.isDecided())
    {
        /* A handler was registered before, the server can't change anymore. */
        if (true == gHttpsDecision.isImplicit())
        {
            LOG_ERROR("Web server used before it was prepared, HTTPS disabled.");
        }
    }
    /* The TLS credentials are required, before the first handler is registered. */
    else if (false == gHttpsDecision.decide(WebTlsCredentials::ensure()))
    {
        LOG_ERROR("HTTPS disabled, no usable TLS credentials.");
    }
    else
    {
        LOG_INFO("Web pages and REST API are served over HTTPS.");
    }
}

#endif /* (0 != CONFIG_WEB_HTTPS) */

void MyWebServer::init(bool initCaptivePortal)
{
#if (0 != CONFIG_WEB_HTTPS)
    /* Usually done already, before the services registered their handlers. */
    prepare();
#endif /* (0 != CONFIG_WEB_HTTPS) */

    if (false == initCaptivePortal)
    {
#if (0 != CONFIG_WEB_HTTPS)
        gIsHttpsActive = gHttpsDecision.isHttps();

        if (true == gIsHttpsActive)
        {
            /* The HTTP server only redirects to the HTTPS server. */
            gHttpServer.onNotFound(redirectToHttps);
        }
#endif /* (0 != CONFIG_WEB_HTTPS) */

        AsyncWebServer& pageServer = getPageServer();

        /* Reject requests with HTTP 503 if the internal heap is too low. */
        pageServer.addMiddleware(rejectIfLowMemory);

        /* Register all web pages */
        Pages::init(pageServer);
        RestApi::init(pageServer);

        pageServer.onNotFound(error);

        /* Register websocket */
        WebSocketSrv::getInstance().init(pageServer);
    }
    else
    {
#if (0 != CONFIG_WEB_HTTPS)
        /* Captive portal detection works over HTTP only. The HTTPS server
         * doesn't begin, therefore the handlers which were registered on it
         * (e.g. REST topics of the services) are not available.
         */
        gIsHttpsActive = false;
#endif /* (0 != CONFIG_WEB_HTTPS) */

        CaptivePortal::init(gHttpServer);
    }

    gIsCaptivePortalEnabled = initCaptivePortal;
}

void MyWebServer::begin()
{
#if (0 != CONFIG_WEB_HTTPS)
    /* Called only once, because a TLS server must not begin again while TLS
     * clients are alive, see AsyncServer::beginSecure().
     */
    if (true == gIsHttpsActive)
    {
        gHttpsServer.onSslFileRequest(WebTlsCredentials::loadFile, nullptr);
        gHttpsServer.beginSecure(WebConfig::TLS_CERT_FILE, WebConfig::TLS_KEY_FILE, nullptr);

        /* A redirect to a HTTPS server, which doesn't listen (e.g. port in use),
         * would make the web interface unreachable. The web pages are registered
         * on the HTTPS server, therefore the HTTP server can only tell it. A
         * restart tries it again.
         */
        if (LISTEN != gHttpsServer.state())
        {
            LOG_ERROR("HTTPS server not listening on port %u, HTTP answers 503.", WebConfig::WEBSERVER_HTTPS_PORT);
            gHttpServer.onNotFound(answerHttpsUnavailable);
        }
    }
#endif /* (0 != CONFIG_WEB_HTTPS) */

    /* Start webserver */
    gHttpServer.begin();
}

void MyWebServer::end()
{
    /* Stop webserver */
#if (0 != CONFIG_WEB_HTTPS)
    /* Ending a server, which never began, is harmless. */
    gHttpsServer.end();
#endif /* (0 != CONFIG_WEB_HTTPS) */

    gHttpServer.end();
}

void MyWebServer::process()
{
    if (false == gIsCaptivePortalEnabled)
    {
        WebSocketSrv::getInstance().process();
    }
}

AsyncWebServer& MyWebServer::getInstance()
{
    return getPageServer();
}

#if (0 != CONFIG_WEB_HTTPS)

bool MyWebServer::isHttpsActive()
{
    return gIsHttpsActive;
}

#endif /* (0 != CONFIG_WEB_HTTPS) */

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Common error handler used in case a requested path was not found.
 *
 * @param[in] request   Web request
 */
static void error(AsyncWebServerRequest* request)
{
    if (nullptr == request)
    {
        return;
    }

    const String& url = request->url();

    /* Source maps are optional debug artifacts. Fast-path them to a tiny 404 response to avoid routing through the
     * heavier error page handling.
     */
    if ((true == url.endsWith(".map")) ||
        (true == url.endsWith(".map.gz")))
    {
        request->send(HttpStatus::STATUS_CODE_NOT_FOUND, "text/plain", "Not Found");
    }
    /* REST request? */
    else if (true == url.startsWith(RestApi::BASE_URI))
    {
        RestApi::error(request);
    }
    else
    {
        Pages::error(request);
    }
}

/**
 * Middleware which rejects a request with HTTP 503 if the internal heap is too
 * low. It runs before any handler allocates memory and asks the client to retry
 * later instead of risking an out-of-memory crash. The largest free block
 * naturally drops when an outgoing request (incl. its memory hungry TLS
 * handshake) is in flight, so this also covers that case without disturbing
 * concurrent requests while enough heap is available.
 *
 * @param[in] request   Web request
 * @param[in] next      Callback to continue the middleware chain
 */
static void rejectIfLowMemory(AsyncWebServerRequest* request, ArMiddlewareNext next)
{
    size_t largestFreeBlock = MemUtil::getLargestFreeBlockSize();

    if (MIN_FREE_BLOCK_FOR_REQUEST <= largestFreeBlock)
    {
        next();
    }
    else
    {
        AsyncWebServerResponse* response = request->beginResponse(
            HttpStatus::STATUS_CODE_SERVICE_UNAVAILABLE,
            "application/json",
            "{\"status\":\"error\",\"error\":{\"msg\":\"Service temporarily unavailable, please retry.\"}}");

        if (nullptr == response)
        {
            /* Not even a small response could be allocated. */
            request->send(HttpStatus::STATUS_CODE_SERVICE_UNAVAILABLE);
        }
        else
        {
            response->addHeader("Retry-After", "2");
            request->send(response);
        }

        LOG_WARNING("Request rejected (HTTP 503), largest free heap block: %u byte.", largestFreeBlock);
    }
}

/**
 * Get the web server, which serves the web pages.
 *
 * @return Web server
 */
static AsyncWebServer& getPageServer()
{
    AsyncWebServer* server = &gHttpServer;

#if (0 != CONFIG_WEB_HTTPS)
    /* The server never changes after the first use. */
    if (true == gHttpsDecision.use())
    {
        server = &gHttpsServer;
    }
#endif /* (0 != CONFIG_WEB_HTTPS) */

    return *server;
}

#if (0 != CONFIG_WEB_HTTPS)

/**
 * Redirect a request permanently to the HTTPS web server. The path and the
 * query parameters are kept.
 *
 * @param[in] request   Web request
 */
static void redirectToHttps(AsyncWebServerRequest* request)
{
    if (nullptr != request)
    {
        /* The web server provides the path and the query parameters only decoded. */
        String urlWithQuery = HttpsRedirect::encodePath(request->url());
        size_t paramCount   = request->params();
        bool   isFirstParam = true;
        size_t idx          = 0U;
        String location;

        for (idx = 0U; idx < paramCount; ++idx)
        {
            const AsyncWebParameter* param = request->getParam(idx);

            if ((nullptr != param) &&
                (false == param->isPost()) &&
                (false == param->isFile()))
            {
                urlWithQuery += (true == isFirstParam) ? "?" : "&";
                urlWithQuery += HttpsRedirect::encodeQueryComponent(param->name());
                urlWithQuery += "=";
                urlWithQuery += HttpsRedirect::encodeQueryComponent(param->value());

                isFirstParam  = false;
            }
        }

        location = HttpsRedirect::buildUrl(request->host(), static_cast<uint16_t>(WebConfig::WEBSERVER_HTTPS_PORT), urlWithQuery);

        if (true == location.isEmpty())
        {
            request->send(HttpStatus::STATUS_CODE_BAD_REQUEST, "text/plain", "Bad Request");
        }
        else
        {
            /* Keep the method and the body of a request, which is not GET or HEAD. */
            bool                    isGetOrHead = (HTTP_GET == request->method()) || (HTTP_HEAD == request->method());
            AsyncWebServerResponse* response    = request->beginResponse(HttpsRedirect::getStatusCode(isGetOrHead));

            if (nullptr == response)
            {
                request->send(HttpStatus::STATUS_CODE_SERVICE_UNAVAILABLE);
            }
            else
            {
                response->addHeader("Location", location);
                request->send(response);
            }
        }
    }
}

/**
 * Answer a request with 503, because the HTTPS server, which serves the web
 * pages, is not available.
 *
 * @param[in] request   Web request
 */
static void answerHttpsUnavailable(AsyncWebServerRequest* request)
{
    if (nullptr != request)
    {
        request->send(HttpStatus::STATUS_CODE_SERVICE_UNAVAILABLE, "text/plain", "HTTPS unavailable, see log.");
    }
}

#endif /* (0 != CONFIG_WEB_HTTPS) */
