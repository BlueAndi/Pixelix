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
 * @file   TcWiFi.cpp
 * @brief  WiFi of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * Implements the WiFiClass of HalNative/src/WiFi.h, which is compiled out
 * there with CONFIG_HAL_NATIVE_NET_STUB = 0. Every method forwards to the
 * network worker resp. reads its snapshot and never blocks. The private
 * members of the class only cache host-side values (hostnames, access point
 * configuration). The access point address and netmask are used as given by
 * softAPConfig(), default 192.168.4.1/24.
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <WiFi.h>

#include <stdio.h>
#include <string.h>
#include <Logging.h>
#include <NetConfigText.h>

#include "NetWorker.h"

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

#if (0 != CONFIG_HAL_NATIVE_NET_STUB)
#error "HalTc002Net requires CONFIG_HAL_NATIVE_NET_STUB = 0."
#endif /* (0 != CONFIG_HAL_NATIVE_NET_STUB) */

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static uint32_t  toHostOrder(const IPAddress& address);
static IPAddress toIpAddress(uint32_t ip);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

WiFiClass WiFi;

/** Default hostname, as long as none is set. */
static const char* DEFAULT_HOSTNAME = "pixelix";

/**
 * Access point netmask, set by softAPConfig(). The WiFiClass in WiFi.h has no
 * member for it and its layout stays unchanged, therefore it is cached here
 * (there is only one WiFi object).
 */
static uint32_t gApNetmask          = NetWorker::DEFAULT_AP_NETMASK;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

WiFiClass::WiFiClass() :
    m_mode(WIFI_MODE_NULL),
    m_status(WL_IDLE_STATUS),
    m_ssid(),
    m_apSSID(),
    m_apIp(toIpAddress(NetWorker::DEFAULT_AP_IP)),
    m_hostname{ 0 },
    m_apHostname{ 0 }
{
    /* The network worker is not used here, it starts with the first request. */
    strncpy(m_hostname, DEFAULT_HOSTNAME, sizeof(m_hostname) - 1U);
    strncpy(m_apHostname, DEFAULT_HOSTNAME, sizeof(m_apHostname) - 1U);
}

WiFiClass::~WiFiClass()
{
}

bool WiFiClass::mode(wifi_mode_t mode)
{
    bool isSuccessful = false;

    if (WIFI_MODE_NULL == mode)
    {
        NetWorker::getInstance().requestOff();
        isSuccessful = true;
    }
    else if ((WIFI_MODE_STA == mode) || (WIFI_MODE_AP == mode))
    {
        /* The mode is started by begin() resp. softAP(). */
        isSuccessful = true;
    }
    else
    {
        LOG_ERROR("WiFi mode %d not supported.", static_cast<int>(mode));
    }

    return isSuccessful;
}

wifi_mode_t WiFiClass::getMode() const
{
    return NetWorker::getInstance().getSnapshot().mode;
}

wl_status_t WiFiClass::begin(const char* ssid, const char* passphrase)
{
    wl_status_t status = WL_DISCONNECTED;

    if ((nullptr == ssid) || ('\0' == ssid[0]))
    {
        status = WL_NO_SSID_AVAIL;
    }
    else
    {
        const String pass((nullptr == passphrase) ? "" : passphrase);

        /* The connection is established by the network worker. */
        NetWorker::getInstance().requestStation(String(ssid), pass, String(m_hostname));
    }

    return status;
}

bool WiFiClass::disconnect()
{
    NetWorker& worker = NetWorker::getInstance();

    if (WIFI_MODE_STA == worker.getSnapshot().mode)
    {
        worker.requestOff();
    }

    return true;
}

wl_status_t WiFiClass::status() const
{
    return NetWorker::getInstance().getSnapshot().status;
}

bool WiFiClass::isConnected() const
{
    return (WL_CONNECTED == status());
}

String WiFiClass::SSID() const
{
    return NetWorker::getInstance().getSnapshot().ssid;
}

int32_t WiFiClass::RSSI() const
{
    return NetWorker::getInstance().getSnapshot().rssi;
}

IPAddress WiFiClass::localIP() const
{
    const NetWorker::Snapshot snapshot = NetWorker::getInstance().getSnapshot();
    IPAddress                 address;

    if (WIFI_MODE_STA == snapshot.mode)
    {
        address = toIpAddress(snapshot.ip);
    }

    return address;
}

String WiFiClass::macAddress() const
{
    const NetWorker::Snapshot snapshot = NetWorker::getInstance().getSnapshot();
    char                      buffer[18U];

    (void)snprintf(buffer,
        sizeof(buffer),
        "%02X:%02X:%02X:%02X:%02X:%02X",
        static_cast<unsigned int>(snapshot.mac[0U]),
        static_cast<unsigned int>(snapshot.mac[1U]),
        static_cast<unsigned int>(snapshot.mac[2U]),
        static_cast<unsigned int>(snapshot.mac[3U]),
        static_cast<unsigned int>(snapshot.mac[4U]),
        static_cast<unsigned int>(snapshot.mac[5U]));

    return String(buffer);
}

const char* WiFiClass::getHostname() const
{
    return m_hostname;
}

bool WiFiClass::setHostname(const char* hostname)
{
    bool isSuccessful = false;

    if (nullptr != hostname)
    {
        strncpy(m_hostname, hostname, sizeof(m_hostname) - 1U);
        m_hostname[sizeof(m_hostname) - 1U] = '\0';

        isSuccessful                        = true;
    }

    return isSuccessful;
}

bool WiFiClass::setAutoReconnect(bool autoReconnect)
{
    /* wpa_supplicant reconnects on its own. The worker never triggers a
     * reassociation by itself, only a station request (begin()) does.
     */
    (void)autoReconnect;

    return true;
}

void WiFiClass::setScanMethod(wifi_scan_method_t scanMethod)
{
    /* wpa_supplicant selects the access point. */
    (void)scanMethod;
}

void WiFiClass::setSortMethod(wifi_sort_method_t sortMethod)
{
    /* wpa_supplicant selects the access point. */
    (void)sortMethod;
}

void WiFiClass::persistent(bool persistent)
{
    /* The configuration is never stored by the WiFi. */
    (void)persistent;
}

bool WiFiClass::softAP(const char* ssid, const char* passphrase)
{
    bool isSuccessful = false;

    if (nullptr == ssid)
    {
        LOG_ERROR("No access point SSID.");
    }
    else
    {
        const String apSsid(ssid);
        const String pass((nullptr == passphrase) ? "" : passphrase);

        /* Validates SSID and passphrase like the worker uses them, without any I/O. */
        if (true == NetConfigText::hostapdConf(NetWorker::IFACE, apSsid, pass, NetConfigText::DEFAULT_CHANNEL).isEmpty())
        {
            LOG_ERROR("Invalid access point SSID or passphrase.");
        }
        else
        {
            m_apSSID = apSsid;
            NetWorker::getInstance().requestAccessPoint(apSsid, pass, toHostOrder(m_apIp), gApNetmask);

            isSuccessful = true;
        }
    }

    return isSuccessful;
}

bool WiFiClass::softAPConfig(const IPAddress& localIp, const IPAddress& gateway, const IPAddress& subnet)
{
    /* The access point is the gateway of its network. */
    (void)gateway;

    m_apIp     = localIp;
    gApNetmask = toHostOrder(subnet);

    return true;
}

bool WiFiClass::softAPdisconnect()
{
    NetWorker& worker = NetWorker::getInstance();

    if (WIFI_MODE_AP == worker.getSnapshot().mode)
    {
        worker.requestOff();
    }

    m_apSSID.clear();

    return true;
}

IPAddress WiFiClass::softAPIP() const
{
    const NetWorker::Snapshot snapshot = NetWorker::getInstance().getSnapshot();
    IPAddress                 address;

    if (WIFI_MODE_AP == snapshot.mode)
    {
        address = toIpAddress(snapshot.ip);
    }

    return address;
}

const char* WiFiClass::softAPgetHostname() const
{
    return m_apHostname;
}

bool WiFiClass::softAPsetHostname(const char* hostname)
{
    bool isSuccessful = false;

    if (nullptr != hostname)
    {
        strncpy(m_apHostname, hostname, sizeof(m_apHostname) - 1U);
        m_apHostname[sizeof(m_apHostname) - 1U] = '\0';

        isSuccessful                            = true;
    }

    return isSuccessful;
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
 * Convert an IP address to a host byte order value.
 *
 * @param[in] address   IP address
 *
 * @return IPv4 address in host byte order
 */
static uint32_t toHostOrder(const IPAddress& address)
{
    return (static_cast<uint32_t>(address[0]) << 24U) |
           (static_cast<uint32_t>(address[1]) << 16U) |
           (static_cast<uint32_t>(address[2]) << 8U) |
           static_cast<uint32_t>(address[3]);
}

/**
 * Convert a host byte order value to an IP address.
 *
 * @param[in] ip    IPv4 address in host byte order
 *
 * @return IP address
 */
static IPAddress toIpAddress(uint32_t ip)
{
    return IPAddress(static_cast<uint8_t>((ip >> 24U) & 0xFFU),
        static_cast<uint8_t>((ip >> 16U) & 0xFFU),
        static_cast<uint8_t>((ip >> 8U) & 0xFFU),
        static_cast<uint8_t>(ip & 0xFFU));
}
