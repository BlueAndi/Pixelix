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
 * @file   Pages.cpp
 * @brief  Web pages
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "Pages.h"
#include "WebConfig.h"
#include "MyWebServer.h"
#include "Version.h"
#include "DisplayMgr.h"
#include "RestApi.h"
#include "HttpStatus.h"
#include "PluginList.h"
#include "Services.h"
#include "WiFiUtil.h"

#include <WiFi.h>
#include <Board.h>
#include <Logging.h>
#include <MemUtil.h>
#include <Util.h>
#include <ArduinoJson.h>
#include <SettingsService.h>
#include <FileSystem.h>
#include <BitmapWidget.h>

#include <freertos/task.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/**
 * This type defines a template keyword to function.
 */
struct TmplKeyWordFunc
{
    const char* keyword;  /**< Keyword */
    String (*func)(void); /**< Function to call */
};

/**
 * Single HTML page route.
 */
struct HtmlPageRoute
{
    const char*               page;               /**< Page in the filesystem. */
    WebRequestMethodComposite reqMethodComposite; /**< Request method composite */
};

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static String tmplPageProcessor(const String& var);
static void   htmlPage(AsyncWebServerRequest* request);
static void   pageFile(AsyncWebServerRequest* request);
static bool   isNotSourceMapRequest(AsyncWebServerRequest* request);

namespace tmpl
{
static String getEspChipId();
static String getHostname();
static String getIPAddress();
static String getImageFileExtensions();
}; /* namespace tmpl */

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Path to the plugin webpages. */
static const String PLUGIN_PAGE_PATH              = "/plugins/";

/** Path to the service webpages. */
static const String SERVICE_PAGE_PATH             = "/services/";

/**
 * List of all used template keywords and the function how to retrieve the information.
 * The list is alphabetic sorted in ascending order.
 */
static const TmplKeyWordFunc gTmplKeyWordToFunc[] = {
    { "DISPLAY_HEIGHT", []() -> String { return String(CONFIG_LED_MATRIX_HEIGHT); } },
    { "DISPLAY_WIDTH", []() -> String { return String(CONFIG_LED_MATRIX_WIDTH); } },
    { "ARDUINO_IDF_BRANCH", []() -> String { return CONFIG_ARDUINO_IDF_BRANCH; } },
    { "ESP_CHIP_ID", tmpl::getEspChipId },
    { "ESP_CHIP_REV", []() -> String { return String(Board::getInstance().getSystemDrv().getChipRevision()); } },
    { "ESP_CPU_FREQ", []() -> String { return String(Board::getInstance().getSystemDrv().getCpuFreqMHz()); } },
    { "ESP_SDK_VERSION", []() -> String { return Board::getInstance().getSystemDrv().getSdkVersion(); } },
    { "ESP_TYPE", []() -> String { return String(CONFIG_IDF_TARGET); } },
    { "FLASH_CHIP_MODE", []() -> String { return Board::getInstance().getSystemDrv().getFlashChipModeStr(); } },
    { "FLASH_CHIP_SIZE", []() -> String { return String(Board::getInstance().getSystemDrv().getFlashChipSize() / (1024U * 1024U)); } },
    { "FLASH_CHIP_SPEED", []() -> String { return String(Board::getInstance().getSystemDrv().getFlashChipSpeed() / (1000U * 1000U)); } },
    { "FREERTOS_VERSION", []() -> String { return tskKERNEL_VERSION_NUMBER; } },
    { "FS_SIZE", []() -> String { return String(FILESYSTEM.totalBytes()); } },
    { "FS_SIZE_USED", []() -> String { return String(FILESYSTEM.usedBytes()); } },
    { "HEAP_SIZE", []() -> String { return String(MemUtil::getTotalHeapSize()); } },
    { "HEAP_SIZE_AVAILABLE", []() -> String { return String(MemUtil::getFreeHeapSize()); } },
    { "HOSTNAME", tmpl::getHostname },
    { "IMAGE_FILE_EXTENSIONS", []() -> String { return tmpl::getImageFileExtensions(); } },
    { "IPV4", tmpl::getIPAddress },
    { "LWIP_VERSION", []() -> String { return Board::getInstance().getSystemDrv().getLwIPVersion(); } },
    { "LITTLEFS_VERSION", []() -> String { return Board::getInstance().getSystemDrv().getLittleFSVersion(); } },
    { "MAC_ADDR", []() -> String { return WiFi.macAddress(); } },
    { "MBED_TLS_VERSION", []() -> String { return Board::getInstance().getSystemDrv().getMbedTlsVersion(); } },
    { "PSRAM_SIZE", []() -> String { return String(Board::getInstance().getSystemDrv().getPsramSize()); } },
    { "PSRAM_SIZE_AVAILABLE", []() -> String { return String(Board::getInstance().getSystemDrv().getFreePsram()); } },
    { "RSSI", []() -> String { return String(WiFi.RSSI()); } },
    { "SSID", []() -> String { return WiFi.SSID(); } },
    { "SW_BRANCH", []() -> String { return Version::getSoftwareBranchName(); } },
    { "SW_REVISION", []() -> String { return Version::getSoftwareRevision(); } },
    { "SW_VERSION", []() -> String { return Version::getSoftwareVersion(); } },
    { "TARGET", []() -> String { return Version::getTargetName(); } },
    { "WS_ENDPOINT", []() -> String { return WebConfig::WEBSOCKET_PATH; } },
    { "WS_PORT", []() -> String { return String((true == MyWebServer::isHttpsActive()) ? WebConfig::WEBSOCKET_PORT : WebConfig::WEBSERVER_PORT); } },
    { "WS_PROTOCOL", []() -> String { return (true == MyWebServer::isHttpsActive()) ? WebConfig::WEBSOCKET_PROTOCOL : "ws"; } }
};

/**
 * Standard HTML page routes.
 */
static const HtmlPageRoute gHtmlPageRoutes[] = {
    { "/about.html", HTTP_GET },
    { "/debug.html", HTTP_GET },
    { "/display.html", HTTP_GET },
    { "/edit.html", HTTP_GET },
    { "/icons.html", HTTP_GET },
    { "/index.html", HTTP_GET },
    { "/info.html", HTTP_GET },
    { "/settings.html", HTTP_GET | HTTP_POST },
    { "/update.html", HTTP_GET }
};

/**
 * Static routes to files with enabled cache.
 */
static const char* gStaticRoutesWithCache[] = {
    "/favicon.png",
    "/images/",
    "/js/",
    "/style/"
};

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

void Pages::init(AsyncWebServer& srv)
{
    uint8_t                    pluginTypeListLength = 0U;
    const PluginList::Element* pluginTypeList       = PluginList::getList(pluginTypeListLength);
    uint8_t                    serviceListLength    = 0U;
    const Services::Element*   serviceList          = Services::getList(serviceListLength);
    uint8_t                    idx                  = 0U;
    String                     webLoginUser;
    String                     webLoginPassword;
    SettingsService&           settings = SettingsService::getInstance();

    webLoginUser                        = settings.getWebLoginUser().getValueFromRam();
    webLoginPassword                    = settings.getWebLoginPassword().getValueFromRam();

    /* Serve standard HTML pages. */
    while (UTIL_ARRAY_NUM(gHtmlPageRoutes) > idx)
    {
        const HtmlPageRoute& route = gHtmlPageRoutes[idx];

        (void)srv.on(route.page, route.reqMethodComposite, htmlPage)
            .setAuthentication(webLoginUser.c_str(), webLoginPassword.c_str());

        ++idx;
    }

    /* Redirect root folder access to index.html page. */
    (void)srv.on("/", [](AsyncWebServerRequest* request) {
        if (nullptr != request)
        {
            request->redirect("/index.html");
        }
    });

    /* Serve files with volatile content with disabled cache control. */
    (void)srv.serveStatic("/configuration/", FILESYSTEM, "/configuration/")
        .setAuthentication(webLoginUser.c_str(), webLoginPassword.c_str());

    (void)srv.serveStatic("/tmp/", FILESYSTEM, "/tmp/")
        .setAuthentication(webLoginUser.c_str(), webLoginPassword.c_str());

    /* Serve files with static content with enabled cache control.
     * The client may cache files from filesystem for 1 hour.
     */
    idx = 0U;
    while (UTIL_ARRAY_NUM(gStaticRoutesWithCache) > idx)
    {
        const char* route = gStaticRoutesWithCache[idx];

        (void)srv.serveStatic(route, FILESYSTEM, route, "max-age=3600")
            .setAuthentication(webLoginUser.c_str(), webLoginPassword.c_str())
            .setFilter(isNotSourceMapRequest);

        ++idx;
    }

    /* Add one page per plugin. */
    idx = 0U;
    while (pluginTypeListLength > idx)
    {
        const PluginList::Element* elem = &pluginTypeList[idx];
        String                     uri  = PLUGIN_PAGE_PATH + elem->name;

        (void)srv.on(uri.c_str(),
                     HTTP_GET,
                     pageFile)
            .setAuthentication(webLoginUser.c_str(), webLoginPassword.c_str());

        ++idx;
    }

    /* Add one page per service. */
    idx = 0U;
    while (serviceListLength > idx)
    {
        const Services::Element* elem = &serviceList[idx];
        String                   uri  = SERVICE_PAGE_PATH + elem->name;

        (void)srv.on(uri.c_str(),
                     HTTP_GET,
                     pageFile)
            .setAuthentication(webLoginUser.c_str(), webLoginPassword.c_str());

        ++idx;
    }
}

void Pages::error(AsyncWebServerRequest* request)
{
    if (nullptr == request)
    {
        return;
    }

    LOG_INFO("Invalid web request: %s", request->url().c_str());

#ifdef NATIVE
    AsyncWebServerResponse* response = request->beginResponse(FILESYSTEM, "/error.html", "text/html", false, tmplPageProcessor);

    if (nullptr == response)
    {
        request->send(HttpStatus::STATUS_CODE_NOT_FOUND, "text/plain", "Not Found");
    }
    else
    {
        /* The error page is shown, but the status tells the client that the page doesn't exist. */
        response->setCode(HttpStatus::STATUS_CODE_NOT_FOUND);
        request->send(response);
    }
#else  /* NATIVE */
    /* The ESP32 builds keep their behaviour: the error page with status 200. */
    request->send(FILESYSTEM, "/error.html", "text/html", false, tmplPageProcessor);
#endif /* NATIVE */
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Processor for page template, containing the common part, which is available
 * in every page. It is responsible for the data binding.
 *
 * @param[in] var   Name of variable in the template
 *
 * @return The variable content.
 */
static String tmplPageProcessor(const String& var)
{
    String  result;
    uint8_t index   = 0U;
    bool    isFound = false;

    while ((index < UTIL_ARRAY_NUM(gTmplKeyWordToFunc)) && (false == isFound))
    {
        if (var == gTmplKeyWordToFunc[index].keyword)
        {
            result  = gTmplKeyWordToFunc[index].func();
            isFound = true;
        }

        ++index;
    }

    if (false == isFound)
    {
        result = var;
    }

    return result;
}

/**
 * Standard HTML page with template page processor applied.
 *
 * @param[in] request   HTTP request
 */
static void htmlPage(AsyncWebServerRequest* request)
{
    if (nullptr == request)
    {
        return;
    }

    request->send(FILESYSTEM, request->url(), "text/html", false, tmplPageProcessor);
}

/**
 * File of a plugin or service page. A HTML file is sent with the template page
 * processor applied. In a native build a missing file (or a path, which the
 * filesystem rejects) is answered with the error page (404).
 *
 * @param[in] request   HTTP request
 */
static void pageFile(AsyncWebServerRequest* request)
{
    if (nullptr != request)
    {
        AsyncWebServerResponse* response = nullptr;

        if (true == request->url().endsWith(".html"))
        {
            response = request->beginResponse(FILESYSTEM, request->url(), "text/html", false, tmplPageProcessor);
        }
        else
        {
            response = request->beginResponse(FILESYSTEM, request->url(), String());
        }

        if (nullptr == response)
        {
#ifdef NATIVE
            Pages::error(request);
#else  /* NATIVE */
            /* The ESP32 builds keep their behaviour: without response the web server answers 501. */
#endif /* NATIVE */
        }
        else
        {
            request->send(response);
        }
    }
}

/**
 * Check whether the request is not for a source map file.
 *
 * The source map files are used for debugging and do not contain any sensitive information.
 * They are not needed for the normal operation of the web interface and can be excluded from
 * caching to save memory and improve performance.
 *
 * @param[in] request   HTTP request
 *
 * @return true if request is not a source map request.
 */
static bool isNotSourceMapRequest(AsyncWebServerRequest* request)
{
    bool result = true;

    if (nullptr != request)
    {
        const String& url = request->url();

        if ((true == url.endsWith(".map")) ||
            (true == url.endsWith(".map.gz")))
        {
            result = false;
        }
    }

    return result;
}

/**
 * Functions which are called for the corresponding template keyword.
 */
namespace tmpl
{
/**
 * Get ESP chip id.
 *
 * @return ESP chip id
 */
static String getEspChipId()
{
    String chipId;

    /* Chip id is the same as the factory programmed wifi MAC address. */
    Board::getInstance().getSystemDrv().getChipId(chipId);

    return chipId;
}

/**
 * Get hostname, depended on current WiFi mode.
 *
 * @return Hostname
 */
static String getHostname()
{
    String      result;
    const char* hostname = nullptr;

    if (WIFI_MODE_AP == WiFi.getMode())
    {
        hostname = WiFi.softAPgetHostname();
    }
    else
    {
        hostname = WiFi.getHostname();
    }

    if (nullptr != hostname)
    {
        result = hostname;
    }

    return result;
}

/**
 * Get IP address, depended on WiFi mode.
 *
 * @return IPv4
 */
static String getIPAddress()
{
    String result;

    if (WIFI_MODE_AP == WiFi.getMode())
    {
        result = WiFi.softAPIP().toString();
    }
    else
    {
        result = WiFi.localIP().toString();
    }

    return result;
}

/**
 * Get supported image file extensions for BitmapWidget.
 * The result is a comma separated list of extensions, each starting with a dot.
 *
 * @return Comma separated list of supported image file extensions.
 */
static String getImageFileExtensions()
{
    String  result;
    uint8_t idx;

    for (idx = 0; idx < BitmapWidget::IMAGE_FILE_EXTENSIONS_COUNT; ++idx)
    {
        if (0U < idx)
        {
            result += ",";
        }

        result += ".";
        result += BitmapWidget::IMAGE_FILE_EXTENSIONS[idx];
    }

    return result;
}

}; /* namespace tmpl */
