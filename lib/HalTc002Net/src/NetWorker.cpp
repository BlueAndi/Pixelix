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
 * @file   NetWorker.cpp
 * @brief  Network worker of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "NetWorker.h"

#include <chrono>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include <Logging.h>
#include <NetConfigText.h>
#include <WpaCtrlProtocol.h>

#include "NetBringUp.h"
#include "NetIfConfig.h"
#include "ResolvConf.h"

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

static uint32_t getMonotonicMs();
static uint64_t getNtpTimestamp();
static uint32_t generateXid();
static bool     writeTextFile(const char* path, const String& text);
static void     runHelper(const char* const* argv, uint32_t timeoutMs);
static bool     isCtrlSocketPresent();
static void     removeStaleCtrlSocket();
static void     ipToString(uint32_t ip, char* buffer, size_t size);
static String   getCommandName(const String& command);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Runtime directory for the generated configuration files. */
static const char* RUNTIME_DIR           = "/tmp/pixelix";

/** Control interface directory of wpa_supplicant. */
static const char* CTRL_DIR              = "/tmp/pixelix/wpa_ctrl";

/** Configuration file of wpa_supplicant. */
static const char* WPA_CONF_PATH         = "/tmp/pixelix/wpa_supplicant.conf";

/** Configuration file of hostapd. */
static const char* HOSTAPD_CONF_PATH     = "/tmp/pixelix/hostapd.conf";

/** Lease file of dnsmasq. */
static const char* DNSMASQ_LEASE_PATH    = "/tmp/pixelix/dnsmasq.leases";

/** Seconds between the NTP epoch (1900) and the unix epoch (1970). */
static const uint64_t NTP_UNIX_OFFSET_S  = 2208988800ULL;

/** Max. number of dnsmasq arguments incl. the terminating nullptr. */
static const size_t DNSMASQ_MAX_ARGS     = 16U;

/** Size of the storage for the dnsmasq arguments in bytes. */
static const size_t DNSMASQ_STORAGE_SIZE = 512U;

/** Wait period in ms, while a helper program runs. */
static const uint32_t HELPER_POLL_MS     = 10U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

void NetWorker::requestStation(const String& ssid, const String& passphrase, const String& hostname)
{
    std::lock_guard<std::mutex> guard(m_mutex);

    m_request.type       = REQUEST_STATION;
    m_request.ssid       = ssid;
    m_request.passphrase = passphrase;
    m_request.hostname   = hostname;
    m_request.apIp       = 0U;
    m_request.apNetmask  = 0U;

    if (WIFI_MODE_STA != m_snapshot.mode)
    {
        m_snapshot.mode   = WIFI_MODE_STA;
        m_snapshot.status = WL_DISCONNECTED;
        m_snapshot.rssi   = 0;
        m_snapshot.ip     = 0U;
    }

    m_snapshot.ssid = ssid;
}

void NetWorker::requestAccessPoint(const String& ssid, const String& passphrase, uint32_t apIp, uint32_t netmask)
{
    if (DEFAULT_AP_NETMASK != netmask)
    {
        /* The DHCP range of dnsmasq is always in the /24 network of the access point. */
        LOG_WARNING("Access point netmask is not /24, the DHCP range stays in the /24 network.");
    }

    std::lock_guard<std::mutex> guard(m_mutex);

    m_request.type       = REQUEST_AP;
    m_request.ssid       = ssid;
    m_request.passphrase = passphrase;
    m_request.hostname.clear();
    m_request.apIp      = apIp;
    m_request.apNetmask = netmask;

    m_snapshot.mode     = WIFI_MODE_AP;
    m_snapshot.status   = WL_IDLE_STATUS;
    m_snapshot.rssi     = 0;
    m_snapshot.ip       = apIp;
}

void NetWorker::requestOff()
{
    std::lock_guard<std::mutex> guard(m_mutex);

    m_request.type = REQUEST_OFF;
    m_request.ssid.clear();
    m_request.passphrase.clear();
    m_request.hostname.clear();
    m_request.apIp      = 0U;
    m_request.apNetmask = 0U;

    m_snapshot.mode     = WIFI_MODE_NULL;
    m_snapshot.status   = WL_IDLE_STATUS;
    m_snapshot.rssi     = 0;
    m_snapshot.ip       = 0U;
}

void NetWorker::setTime(const String& timeZone, const String& ntpServer)
{
    std::lock_guard<std::mutex> guard(m_mutex);

    m_reqTimeZone     = timeZone;
    m_reqNtpServer    = ntpServer;
    m_isTimeConfigNew = true;
}

NetWorker::Snapshot NetWorker::getSnapshot() const
{
    std::lock_guard<std::mutex> guard(m_mutex);

    return m_snapshot;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

NetWorker::NetWorker() :
    m_mutex(),
    m_request{ REQUEST_NONE, String(), String(), String(), 0U, 0U },
    m_reqNtpServer(),
    m_reqTimeZone(),
    m_isTimeConfigNew(false),
    m_snapshot{ WIFI_MODE_NULL, WL_IDLE_STATUS, String(), 0, 0U, { 0U } },
    m_isTimeValid(false),
    m_isStopRequested(false),
    m_activeMode(ACTIVE_OFF),
    m_wpaSupplicant(),
    m_hostapd(),
    m_dnsmasq(),
    m_ctrl(),
    m_dhcpSocket(),
    m_dhcp(m_dhcpSocket),
    m_sntpSocket(),
    m_sntp(m_sntpSocket),
    m_mac{ 0U },
    m_staSsid(),
    m_staPassphrase(),
    m_staHostname(),
    m_isWpaStarted(false),
    m_wpaStartMs(0U),
    m_isCtrlReady(false),
    m_networkId(-1),
    m_isAssociated(false),
    m_isLeaseApplied(false),
    m_appliedLease(),
    m_failedLeaseIp(0U),
    m_signalPollMs(0U),
    m_apSsid(),
    m_apPassphrase(),
    m_apIp(DEFAULT_AP_IP),
    m_apNetmask(DEFAULT_AP_NETMASK),
    m_apStartMs(0U),
    m_isApPending(false),
    m_isApRetrying(false),
    m_ntpServer(),
    m_isSntpActive(false),
    m_resolveRefMs(0U),
    m_resolveWaitMs(0U),
    m_thread(&NetWorker::run, this)
{
}

NetWorker::~NetWorker()
{
    m_isStopRequested.store(true);

    if (true == m_thread.joinable())
    {
        m_thread.join();
    }
}

void NetWorker::run()
{
    /* The MAC address is available early, if the interface already exists. */
    if (true == NetIfConfig::exists(IFACE))
    {
        (void)updateMac();
    }

    while (false == m_isStopRequested.load())
    {
        uint32_t nowMs = 0U;

        waitForEvents();

        nowMs = getMonotonicMs();

        handleRequest(nowMs);
        processStation(nowMs);
        processAccessPoint(nowMs);
        processTime(nowMs);
    }

    shutdown();
}

void NetWorker::waitForEvents()
{
    struct pollfd fds[3U];
    nfds_t        count  = 0U;
    const int     fd[3U] = { m_ctrl.getEventFd(), m_dhcpSocket.getFd(), m_sntpSocket.getFd() };
    size_t        index  = 0U;

    for (index = 0U; index < 3U; ++index)
    {
        if (0 <= fd[index])
        {
            fds[count].fd      = fd[index];
            fds[count].events  = POLLIN;
            fds[count].revents = 0;
            ++count;
        }
    }

    /* Only the wake up matters, the sockets are read without waiting afterwards. */
    (void)poll(fds, count, static_cast<int>(TICK_MS));
}

void NetWorker::handleRequest(uint32_t nowMs)
{
    Request request{ REQUEST_NONE, String(), String(), String(), 0U, 0U };

    {
        std::lock_guard<std::mutex> guard(m_mutex);

        if (REQUEST_NONE != m_request.type)
        {
            request        = m_request;
            m_request.type = REQUEST_NONE;
            m_request.ssid.clear();
            m_request.passphrase.clear();
            m_request.hostname.clear();
        }
    }

    switch (request.type)
    {
    case REQUEST_STATION:
        applyStation(request, nowMs);
        break;

    case REQUEST_AP:
        applyAccessPoint(request, nowMs);
        break;

    case REQUEST_OFF:
        LOG_INFO("WiFi off.");
        stopStation();
        stopAccessPoint();
        break;

    case REQUEST_NONE:
    default:
        /* Nothing to do. */
        break;
    }
}

void NetWorker::applyStation(const Request& request, uint32_t nowMs)
{
    const bool isSameNetwork = ((request.ssid == m_staSsid) && (request.passphrase == m_staPassphrase));
    const bool isRunning     = ((ACTIVE_STATION == m_activeMode) && (true == m_isWpaStarted));

    m_staHostname            = request.hostname;

    if (false == isRunning)
    {
        stopStation();
        stopAccessPoint();

        m_staSsid       = request.ssid;
        m_staPassphrase = request.passphrase;
        m_activeMode    = ACTIVE_STATION;

        LOG_INFO("Start station for %s.", m_staSsid.c_str());

        if (false == prepareInterface(Logging::LOG_LEVEL_ERROR))
        {
            LOG_ERROR("WiFi interface not available.");
        }
        else
        {
            startSupplicant(nowMs);
        }
    }
    else if (false == m_isCtrlReady)
    {
        /* The network is configured, as soon as the control interface is available. */
        m_staSsid       = request.ssid;
        m_staPassphrase = request.passphrase;
    }
    else if (true == isSameNetwork)
    {
        /* With the automatic reconnect disabled by the application, it asks
         * again with begin(). wpa_supplicant keeps running, a failed network
         * configuration is done again and a missing association is triggered
         * again.
         */
        if (0 > m_networkId)
        {
            LOG_INFO("Configure the network %s again.", m_staSsid.c_str());

            if (false == configureNetwork())
            {
                LOG_ERROR("Failed to configure the network.");
            }
        }
        else if (false == m_isAssociated)
        {
            String selectCommand("SELECT_NETWORK ");

            selectCommand += m_networkId;

            LOG_INFO("Reconnect to %s.", m_staSsid.c_str());

            /* Unlike REASSOCIATE, it clears the wait after authentication failures. */
            if (false == sendCtrlCommand(selectCommand))
            {
                LOG_WARNING("Reconnect request failed.");
            }
        }
        else
        {
            /* Associated, nothing to trigger. */
            ;
        }

        /* A new attempt may apply an address, which failed before. */
        if (false == m_isLeaseApplied)
        {
            m_failedLeaseIp = 0U;
        }
    }
    else
    {
        LOG_INFO("Reconfigure station for %s.", request.ssid.c_str());

        onDisassociated();

        m_staSsid       = request.ssid;
        m_staPassphrase = request.passphrase;

        if (false == configureNetwork())
        {
            LOG_ERROR("Failed to configure the network.");
        }
    }
}

void NetWorker::applyAccessPoint(const Request& request, uint32_t nowMs)
{
    stopStation();
    stopAccessPoint();

    m_apSsid       = request.ssid;
    m_apPassphrase = request.passphrase;
    m_apIp         = request.apIp;
    m_apNetmask    = request.apNetmask;
    m_isApRetrying = false;

    LOG_INFO("Start access point %s.", m_apSsid.c_str());

    startAccessPoint(nowMs);
}

void NetWorker::startAccessPoint(uint32_t nowMs)
{
    /* Only the first failure of a series of attempts is reported as error. */
    const Logging::LogLevel errorLevel = (true == m_isApRetrying) ? Logging::LOG_LEVEL_DEBUG : Logging::LOG_LEVEL_ERROR;
    bool                    isStarted  = false;

    m_apStartMs                        = nowMs;

    if (false == prepareInterface(errorLevel))
    {
        Logging::getInstance().processLogMessage(__FILE__, __LINE__, errorLevel, "WiFi interface not available.");
    }
    else if (false == NetIfConfig::setAddress(IFACE, m_apIp, m_apNetmask))
    {
        Logging::getInstance().processLogMessage(__FILE__, __LINE__, errorLevel, "Failed to set the access point address.");
    }
    else
    {
        m_activeMode = ACTIVE_AP;

        /* Evaluated in order, dnsmasq is not started if hostapd fails. */
        if ((false == startHostapd(errorLevel)) || (false == startDnsmasq(errorLevel)))
        {
            Logging::getInstance().processLogMessage(__FILE__, __LINE__, errorLevel, "Failed to start the access point programs.");

            stopAccessPoint();
        }
        else
        {
            isStarted = true;
        }
    }

    if (true == isStarted)
    {
        if (true == m_isApRetrying)
        {
            LOG_INFO("Access point started after a retry.");
        }

        m_isApPending  = false;
        m_isApRetrying = false;
    }
    else
    {
        if (false == m_isApRetrying)
        {
            LOG_WARNING("Access point start is retried every %u ms.", static_cast<unsigned int>(AP_RESTART_DELAY_MS));
        }

        /* Set after stopAccessPoint(), which clears it. */
        m_isApPending  = true;
        m_isApRetrying = true;
    }
}

bool NetWorker::prepareInterface(Logging::LogLevel errorLevel)
{
    bool                     isSuccessful   = false;
    static const char* const STOP_SERVICE[] = { "/bin/setprop", "ctl.stop", "wpa_supplicant", nullptr };

    if (false == NetBringUp::ensureInterface(IFACE, IFACE_TIMEOUT_MS))
    {
        Logging::getInstance().processLogMessage(__FILE__, __LINE__, errorLevel, "Interface %s missing.", IFACE);
    }
    else if (false == NetIfConfig::setUp(IFACE, true))
    {
        Logging::getInstance().processLogMessage(__FILE__, __LINE__, errorLevel, "Failed to set %s up.", IFACE);
    }
    else
    {
        if (false == updateMac())
        {
            LOG_WARNING("Failed to read the MAC address.");
        }

        /* Start from a clean interface. A previous run which was killed (e.g. by
         * the run script) can not clean up and leaves its address on wlan0, e.g.
         * the access point address. The DHCP client would then send with this
         * foreign source address and get no answer (measured on a TC002).
         */
        if (false == NetIfConfig::clearDefaultRoute(IFACE))
        {
            LOG_WARNING("Failed to remove the default route of %s.", IFACE);
        }

        if (false == NetIfConfig::clearAddress(IFACE))
        {
            LOG_WARNING("Failed to remove the address of %s.", IFACE);
        }

        /* Only the own wpa_supplicant shall control the interface. */
        runHelper(STOP_SERVICE, HELPER_TIMEOUT_MS);

        if ((0 != mkdir(RUNTIME_DIR, 0755)) && (EEXIST != errno))
        {
            Logging::getInstance().processLogMessage(__FILE__, __LINE__, errorLevel, "Failed to create %s: %s", RUNTIME_DIR, strerror(errno));
        }
        else
        {
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

bool NetWorker::updateMac()
{
    bool    isSuccessful = false;
    uint8_t mac[6U]      = { 0U };

    if (true == NetIfConfig::getMac(IFACE, mac))
    {
        std::lock_guard<std::mutex> guard(m_mutex);

        (void)memcpy(m_mac, mac, sizeof(m_mac));
        (void)memcpy(m_snapshot.mac, mac, sizeof(m_snapshot.mac));

        isSuccessful = true;
    }

    return isSuccessful;
}

void NetWorker::startSupplicant(uint32_t nowMs)
{
    const char* const argv[] = { "/bin/wpa_supplicant", "-i", IFACE, "-c", WPA_CONF_PATH, nullptr };

    m_isCtrlReady            = false;
    m_networkId              = -1;
    m_isAssociated           = false;
    m_wpaStartMs             = nowMs;

    if (false == writeTextFile(WPA_CONF_PATH, NetConfigText::wpaSupplicantConf(CTRL_DIR)))
    {
        LOG_ERROR("Failed to write %s.", WPA_CONF_PATH);
    }
    else
    {
        /* The own instance is stopped here, a left over socket file would
         * prevent the new instance from creating its control interface.
         */
        removeStaleCtrlSocket();

        /* Never daemonized (no -B), the process runner owns the process. */
        m_isWpaStarted = m_wpaSupplicant.start(argv);
    }
}

bool NetWorker::configureNetwork()
{
    bool       isSuccessful = false;
    String     reply;
    int32_t    networkId = -1;
    const bool isOpen    = m_staPassphrase.isEmpty();

    m_networkId          = -1;

    if ((false == isOpen) && (false == WpaCtrlProtocol::isValidPassphrase(m_staPassphrase)))
    {
        LOG_ERROR("Invalid WiFi passphrase.");
    }
    else if (false == sendCtrlCommand("REMOVE_NETWORK all"))
    {
        /* Already reported. */
    }
    else if ((false == m_ctrl.request("ADD_NETWORK", reply, CTRL_REQUEST_TIMEOUT_MS)) ||
             (false == WpaCtrlProtocol::parseNetworkId(reply, networkId)))
    {
        LOG_ERROR("Failed to add the network.");
    }
    else
    {
        const String securityCommand = (true == isOpen) ? WpaCtrlProtocol::buildSetKeyMgmtNone(networkId) : WpaCtrlProtocol::buildSetPsk(networkId, m_staPassphrase);
        String       enableCommand("ENABLE_NETWORK ");
        String       selectCommand("SELECT_NETWORK ");

        enableCommand += networkId;
        selectCommand += networkId;

        /* Evaluated in order, it stops with the first failed command. */
        if ((true == sendCtrlCommand(WpaCtrlProtocol::buildSetSsid(networkId, m_staSsid))) &&
            (true == sendCtrlCommand(securityCommand)) &&
            (true == sendCtrlCommand(enableCommand)) &&
            (true == sendCtrlCommand(selectCommand)))
        {
            m_networkId  = networkId;
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

bool NetWorker::sendCtrlCommand(const String& command)
{
    bool   isSuccessful = false;
    String reply;

    if (false == m_ctrl.request(command, reply, CTRL_REQUEST_TIMEOUT_MS))
    {
        /* The command may contain the passphrase, therefore only its name is logged. */
        LOG_ERROR("No reply to %s.", getCommandName(command).c_str());
    }
    else if (0U == reply.startsWith("OK"))
    {
        reply.trim();
        LOG_ERROR("%s failed: %s", getCommandName(command).c_str(), reply.c_str());
    }
    else
    {
        isSuccessful = true;
    }

    return isSuccessful;
}

void NetWorker::stopStation()
{
    if (ACTIVE_STATION == m_activeMode)
    {
        onDisassociated();

        m_ctrl.close();
        m_isCtrlReady = false;
        m_networkId   = -1;

        m_wpaSupplicant.stop();
        m_isWpaStarted = false;

        m_activeMode   = ACTIVE_OFF;
    }
}

void NetWorker::stopAccessPoint()
{
    /* A pending access point start is given up. */
    m_isApPending = false;

    if (ACTIVE_AP == m_activeMode)
    {
        m_dnsmasq.stop();
        m_hostapd.stop();

        if (false == NetIfConfig::clearAddress(IFACE))
        {
            LOG_WARNING("Failed to remove the access point address.");
        }

        m_activeMode = ACTIVE_OFF;
    }
}

bool NetWorker::startHostapd(Logging::LogLevel errorLevel)
{
    bool              isSuccessful = false;
    const String      conf         = NetConfigText::hostapdConf(IFACE, m_apSsid, m_apPassphrase, NetConfigText::DEFAULT_CHANNEL);
    const char* const argv[]       = { "/bin/hostapd", HOSTAPD_CONF_PATH, nullptr };

    if (true == conf.isEmpty())
    {
        Logging::getInstance().processLogMessage(__FILE__, __LINE__, errorLevel, "Invalid access point SSID or passphrase.");
    }
    else if (false == writeTextFile(HOSTAPD_CONF_PATH, conf))
    {
        Logging::getInstance().processLogMessage(__FILE__, __LINE__, errorLevel, "Failed to write %s.", HOSTAPD_CONF_PATH);
    }
    else
    {
        /* Never daemonized (no -B), the process runner owns the process. */
        isSuccessful = m_hostapd.start(argv);
    }

    return isSuccessful;
}

bool NetWorker::startDnsmasq(Logging::LogLevel errorLevel)
{
    bool        isSuccessful = false;
    const char* argv[DNSMASQ_MAX_ARGS];
    char        storage[DNSMASQ_STORAGE_SIZE];
    size_t      count = 0U;

    /* The arguments contain -k, so dnsmasq stays in the foreground. */
    count             = NetConfigText::dnsmasqArgs(IFACE, m_apIp, DNSMASQ_LEASE_PATH, argv, DNSMASQ_MAX_ARGS, storage, sizeof(storage));

    if (0U == count)
    {
        Logging::getInstance().processLogMessage(__FILE__, __LINE__, errorLevel, "Failed to create the dnsmasq arguments.");
    }
    else
    {
        isSuccessful = m_dnsmasq.start(argv);
    }

    return isSuccessful;
}

void NetWorker::processStation(uint32_t nowMs)
{
    if ((ACTIVE_STATION != m_activeMode) || (false == m_isWpaStarted))
    {
        /* Station not running. */
    }
    else if (false == m_wpaSupplicant.isRunning())
    {
        LOG_ERROR("wpa_supplicant terminated.");

        onDisassociated();

        m_ctrl.close();
        m_isCtrlReady  = false;
        m_networkId    = -1;
        /* The next station request starts it again. */
        m_isWpaStarted = false;
    }
    else if (false == m_isCtrlReady)
    {
        processSupplicantStart(nowMs);
    }
    else
    {
        processSupplicantEvents(nowMs);

        if (true == m_isAssociated)
        {
            m_dhcp.process(nowMs);
            processLease();
            processSignal(nowMs);
        }
    }
}

void NetWorker::processSupplicantStart(uint32_t nowMs)
{
    const bool isTimeout = ((nowMs - m_wpaStartMs) >= CTRL_TIMEOUT_MS);

    if (false == isCtrlSocketPresent())
    {
        /* wpa_supplicant is still starting. */
    }
    else if ((false == m_ctrl.open(CTRL_DIR, IFACE)) || (false == m_ctrl.attach()))
    {
        m_ctrl.close();
    }
    else
    {
        /* Ready even if the configuration failed, a changed configuration
         * is applied with the next station request.
         */
        m_isCtrlReady = true;

        if (false == configureNetwork())
        {
            LOG_ERROR("Failed to configure the network.");
        }
    }

    if ((false == m_isCtrlReady) && (true == isTimeout))
    {
        LOG_ERROR("wpa_supplicant control interface not available.");

        m_ctrl.close();
        m_wpaSupplicant.stop();
        m_isWpaStarted = false;
    }
}

void NetWorker::processSupplicantEvents(uint32_t nowMs)
{
    String   message;
    bool     isEvent = true;
    uint32_t count   = 0U;

    while ((true == isEvent) && (MAX_EVENTS_PER_CYCLE > count))
    {
        isEvent = m_ctrl.readEvent(message, 0U);

        if (true == isEvent)
        {
            const WpaCtrlProtocol::Event event = WpaCtrlProtocol::parseEvent(message);

            if (WpaCtrlProtocol::EVENT_CONNECTED == event)
            {
                onAssociated(nowMs);
            }
            else if (WpaCtrlProtocol::EVENT_DISCONNECTED == event)
            {
                onDisassociated();
            }
            else
            {
                /* Not of interest. */
                ;
            }
        }

        ++count;
    }
}

void NetWorker::onAssociated(uint32_t nowMs)
{
    if (true == m_isAssociated)
    {
        /* Roaming within the network, the lease stays. */
    }
    else if (false == m_dhcpSocket.open(DhcpPacket::CLIENT_PORT, IFACE, true))
    {
        /* Stays not associated, so the next station request reassociates. */
        LOG_ERROR("Failed to open the DHCP socket.");
    }
    else
    {
        String reply;
        bool   isCompleted = false;
        String ssid;

        m_isAssociated  = true;
        m_failedLeaseIp = 0U;

        if ((true == m_ctrl.request("STATUS", reply, CTRL_REQUEST_TIMEOUT_MS)) &&
            (true == WpaCtrlProtocol::parseStatus(reply, isCompleted, ssid)) &&
            (false == ssid.isEmpty()))
        {
            std::lock_guard<std::mutex> guard(m_mutex);

            if (WIFI_MODE_STA == m_snapshot.mode)
            {
                m_snapshot.ssid = ssid;
            }
        }

        LOG_INFO("Associated with %s, request address.", m_staSsid.c_str());

        m_dhcp.start(m_mac, m_staHostname.c_str(), generateXid(), nowMs);
    }
}

void NetWorker::onDisassociated()
{
    if (true == m_isAssociated)
    {
        LOG_INFO("Disassociated.");
    }

    m_isAssociated = false;
    dropConnection();
}

void NetWorker::dropConnection()
{
    m_dhcp.stop();

    /* The applied lease is handled below. */
    discardLeaseEvents();

    m_dhcpSocket.close();

    if (true == m_isLeaseApplied)
    {
        removeLease();
    }

    publishStatus(WL_DISCONNECTED, 0U);
}

void NetWorker::processLease()
{
    /* The events only signal a change, the state of the client is the reference. */
    discardLeaseEvents();

    if (true == m_dhcp.isBound())
    {
        const DhcpLease& lease     = m_dhcp.getLease();
        const bool       isChanged = ((false == m_isLeaseApplied) ||
                                      (lease.ip != m_appliedLease.ip) ||
                                      (lease.netmask != m_appliedLease.netmask) ||
                                      (lease.router != m_appliedLease.router) ||
                                      (lease.dns != m_appliedLease.dns));

        if ((true == isChanged) && (lease.ip != m_failedLeaseIp))
        {
            applyLease(lease);
        }
    }
    else if (true == m_isLeaseApplied)
    {
        LOG_WARNING("DHCP lease lost.");

        removeLease();
        publishStatus(WL_DISCONNECTED, 0U);
    }
    else
    {
        /* Waiting for a lease. */
        ;
    }
}

void NetWorker::discardLeaseEvents()
{
    bool     isGained = false;
    bool     isEvent  = true;
    uint32_t count    = 0U;

    while ((true == isEvent) && (MAX_EVENTS_PER_CYCLE > count))
    {
        isEvent = m_dhcp.takeLeaseEvent(isGained);
        ++count;
    }
}

void NetWorker::applyLease(const DhcpLease& lease)
{
    char ip[16U];

    ipToString(lease.ip, ip, sizeof(ip));

    if (false == NetIfConfig::setAddress(IFACE, lease.ip, lease.netmask))
    {
        LOG_ERROR("Failed to set the address %s.", ip);

        /* Not retried for this lease, a new association starts a new one. */
        m_failedLeaseIp = lease.ip;

        if (true == m_isLeaseApplied)
        {
            removeLease();
            publishStatus(WL_DISCONNECTED, 0U);
        }
    }
    else
    {
        if ((0U != lease.router) && (false == NetIfConfig::setDefaultRoute(IFACE, lease.router)))
        {
            LOG_WARNING("Failed to set the default route.");
        }

        if ((0U != lease.dns) && (false == ResolvConf::apply(lease.dns)))
        {
            LOG_WARNING("Failed to set the DNS server.");
        }

        LOG_INFO("Connected, address %s.", ip);

        m_appliedLease   = lease;
        m_isLeaseApplied = true;
        m_failedLeaseIp  = 0U;

        /* Update the signal strength right away. */
        m_signalPollMs   = getMonotonicMs() - SIGNAL_POLL_PERIOD_MS;

        publishStatus(WL_CONNECTED, lease.ip);
    }
}

void NetWorker::removeLease()
{
    if (false == NetIfConfig::clearDefaultRoute(IFACE))
    {
        LOG_WARNING("Failed to remove the default route.");
    }

    if (false == NetIfConfig::clearAddress(IFACE))
    {
        LOG_WARNING("Failed to remove the address.");
    }

    (void)memset(&m_appliedLease, 0, sizeof(m_appliedLease));
    m_isLeaseApplied = false;
}

void NetWorker::processSignal(uint32_t nowMs)
{
    if ((true == m_isLeaseApplied) && ((nowMs - m_signalPollMs) >= SIGNAL_POLL_PERIOD_MS))
    {
        String  reply;
        int32_t rssi   = 0;

        m_signalPollMs = nowMs;

        if ((true == m_ctrl.request("SIGNAL_POLL", reply, CTRL_REQUEST_TIMEOUT_MS)) &&
            (true == WpaCtrlProtocol::parseSignalPoll(reply, rssi)))
        {
            std::lock_guard<std::mutex> guard(m_mutex);

            if (WIFI_MODE_STA == m_snapshot.mode)
            {
                m_snapshot.rssi = rssi;
            }
        }
    }
}

void NetWorker::processAccessPoint(uint32_t nowMs)
{
    if ((nowMs - m_apStartMs) < AP_RESTART_DELAY_MS)
    {
        /* Wait before the next attempt. */
    }
    else if (true == m_isApPending)
    {
        /* The last start failed, try the full start again. */
        startAccessPoint(nowMs);
    }
    else if (ACTIVE_AP == m_activeMode)
    {
        if (false == m_hostapd.isRunning())
        {
            LOG_WARNING("hostapd terminated, restart it.");

            m_apStartMs = nowMs;
            (void)startHostapd(Logging::LOG_LEVEL_ERROR);
        }

        if (false == m_dnsmasq.isRunning())
        {
            LOG_WARNING("dnsmasq terminated, restart it.");

            m_apStartMs = nowMs;
            (void)startDnsmasq(Logging::LOG_LEVEL_ERROR);
        }
    }
    else
    {
        /* Access point not requested. */
        ;
    }
}

void NetWorker::processTime(uint32_t nowMs)
{
    bool       isNewConfig = false;
    String     timeZone;
    const bool isConnected = ((ACTIVE_STATION == m_activeMode) && (true == m_isLeaseApplied));

    {
        std::lock_guard<std::mutex> guard(m_mutex);

        if (true == m_isTimeConfigNew)
        {
            m_ntpServer       = m_reqNtpServer;
            timeZone          = m_reqTimeZone;
            m_isTimeConfigNew = false;
            isNewConfig       = true;
        }
    }

    if (true == isNewConfig)
    {
        LOG_INFO("NTP server: %s, time zone: %s", m_ntpServer.c_str(), timeZone.c_str());

        stopSntp();
        m_resolveWaitMs = 0U;
    }

    if (false == isConnected)
    {
        stopSntp();

        /* Synchronize right away after the next connection. */
        m_resolveWaitMs = 0U;
    }
    else if (true == m_ntpServer.isEmpty())
    {
        /* Synchronization disabled. */
    }
    else if (false == m_isSntpActive)
    {
        if ((nowMs - m_resolveRefMs) >= m_resolveWaitMs)
        {
            startSntp(nowMs);
        }
    }
    else
    {
        int64_t  unixSec = 0;
        uint32_t usec    = 0U;

        m_sntp.process(nowMs, getNtpTimestamp());

        if (true == m_sntp.takeTime(unixSec, usec))
        {
            struct timeval tv;

            tv.tv_sec  = static_cast<time_t>(unixSec);
            tv.tv_usec = static_cast<suseconds_t>(usec);

            if (0 != settimeofday(&tv, nullptr))
            {
                LOG_ERROR("Failed to set the time: %s", strerror(errno));
            }
            else
            {
                if (false == m_isTimeValid.load())
                {
                    LOG_INFO("Time synchronized.");
                }

                m_isTimeValid.store(true);
            }
        }
        else if (true == m_sntp.hasFailed())
        {
            /* Resolve the name again with the next try, the server may have changed. */
            LOG_WARNING("Time synchronization failed, retry later.");

            stopSntp();
            m_resolveRefMs  = nowMs;
            m_resolveWaitMs = SntpClient::RETRY_INTERVAL_MS;
        }
        else
        {
            /* Waiting. */
            ;
        }
    }
}

void NetWorker::startSntp(uint32_t nowMs)
{
    struct addrinfo  hints;
    struct addrinfo* result = nullptr;
    int              status = 0;

    (void)memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;

    /* It may block some seconds, which is acceptable in the worker thread. */
    status            = getaddrinfo(m_ntpServer.c_str(), nullptr, &hints, &result);

    if ((0 != status) || (nullptr == result) || (nullptr == result->ai_addr))
    {
        LOG_WARNING("Failed to resolve the NTP server %s: %s", m_ntpServer.c_str(), (0 != status) ? gai_strerror(status) : "no address");

        m_resolveRefMs  = nowMs;
        m_resolveWaitMs = SntpClient::RETRY_INTERVAL_MS;
    }
    else
    {
        struct sockaddr_in address;
        uint32_t           serverIp = 0U;

        /* The family is AF_INET, requested by the hints. Copied, because the alignment of ai_addr is not guaranteed for sockaddr_in. */
        (void)memcpy(&address, result->ai_addr, sizeof(address));
        serverIp = ntohl(address.sin_addr.s_addr);

        if (false == m_sntpSocket.open(0U, IFACE, false))
        {
            LOG_ERROR("Failed to open the SNTP socket.");

            m_resolveRefMs  = nowMs;
            m_resolveWaitMs = SntpClient::RETRY_INTERVAL_MS;
        }
        else
        {
            m_sntp.start(serverIp, getMonotonicMs(), getNtpTimestamp());
            m_isSntpActive = true;
        }
    }

    if (nullptr != result)
    {
        freeaddrinfo(result);
    }
}

void NetWorker::stopSntp()
{
    if (true == m_isSntpActive)
    {
        m_sntp.stop();
        m_sntpSocket.close();
        m_isSntpActive = false;
    }
}

void NetWorker::publishStatus(wl_status_t status, uint32_t ip)
{
    std::lock_guard<std::mutex> guard(m_mutex);

    /* A request for another mode may be pending, its state is not overwritten. */
    if (WIFI_MODE_STA == m_snapshot.mode)
    {
        m_snapshot.status = status;
        m_snapshot.ip     = ip;

        if (WL_CONNECTED != status)
        {
            m_snapshot.rssi = 0;
        }
    }
}

void NetWorker::shutdown()
{
    stopSntp();
    stopStation();
    stopAccessPoint();
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Get the monotonic time in ms. It wraps around after about 49 days.
 *
 * @return Monotonic time in ms
 */
static uint32_t getMonotonicMs()
{
    struct timespec ts;
    uint32_t        nowMs = 0U;

    if (0 == clock_gettime(CLOCK_MONOTONIC, &ts))
    {
        const uint64_t ms = (static_cast<uint64_t>(ts.tv_sec) * 1000ULL) + (static_cast<uint64_t>(ts.tv_nsec) / 1000000ULL);

        nowMs             = static_cast<uint32_t>(ms);
    }

    return nowMs;
}

/**
 * Get the system time as NTP timestamp.
 *
 * @return NTP timestamp (seconds since 1900 in the upper 32 bits, fraction in the lower 32 bits)
 */
static uint64_t getNtpTimestamp()
{
    struct timespec ts;
    uint64_t        timestamp = 0U;

    if (0 == clock_gettime(CLOCK_REALTIME, &ts))
    {
        const uint64_t seconds  = (static_cast<uint64_t>(ts.tv_sec) + NTP_UNIX_OFFSET_S) & 0xFFFFFFFFULL;
        const uint64_t fraction = (static_cast<uint64_t>(ts.tv_nsec) << 32U) / 1000000000ULL;

        timestamp               = (seconds << 32U) | (fraction & 0xFFFFFFFFULL);
    }

    return timestamp;
}

/**
 * Generate a DHCP transaction id: random, or time based if no random
 * number is available.
 *
 * @return Transaction id
 */
static uint32_t generateXid()
{
    uint32_t xid = 0U;

    if (static_cast<ssize_t>(sizeof(xid)) != getrandom(&xid, sizeof(xid), GRND_NONBLOCK))
    {
        struct timespec ts;

        (void)clock_gettime(CLOCK_REALTIME, &ts);
        xid = static_cast<uint32_t>(ts.tv_nsec) ^ getMonotonicMs() ^ static_cast<uint32_t>(getpid());
    }

    return xid;
}

/**
 * Write a text file. It is only readable by the owner, because it may contain
 * a passphrase.
 *
 * @param[in] path  File path
 * @param[in] text  File content
 *
 * @return If successful, it will return true otherwise false.
 */
static bool writeTextFile(const char* path, const String& text)
{
    bool      isSuccessful = false;
    const int fd           = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);

    if (0 > fd)
    {
        LOG_ERROR("Failed to open %s: %s", path, strerror(errno));
    }
    else
    {
        const char*  data    = text.c_str();
        const size_t size    = text.length();
        size_t       written = 0U;
        bool         isError = false;

        /* Bounded: every successful write makes progress. */
        while ((false == isError) && (size > written))
        {
            const ssize_t result = write(fd, &data[written], size - written);

            if (0 < result)
            {
                written += static_cast<size_t>(result);
            }
            else if ((0 > result) && (EINTR == errno))
            {
                /* Interrupted, try again. */
                ;
            }
            else
            {
                isError = true;
            }
        }

        if (0 != close(fd))
        {
            isError = true;
        }

        isSuccessful = (false == isError);
    }

    return isSuccessful;
}

/**
 * Run a helper program and wait for its end. If it runs longer than the
 * timeout, it is stopped.
 *
 * @param[in] argv      Null-terminated argument vector
 * @param[in] timeoutMs Max. run time in ms
 */
static void runHelper(const char* const* argv, uint32_t timeoutMs)
{
    ProcessRunner runner;

    if (true == runner.start(argv))
    {
        uint32_t waitedMs = 0U;

        while ((true == runner.isRunning()) && (timeoutMs > waitedMs))
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(HELPER_POLL_MS));
            waitedMs += HELPER_POLL_MS;
        }

        /* No-op if it already terminated. */
        runner.stop();
    }
}

/**
 * Is the control interface socket of wpa_supplicant present?
 *
 * @return If present, it returns true otherwise false.
 */
static bool isCtrlSocketPresent()
{
    char        path[64U];
    struct stat info;
    bool        isPresent = false;

    (void)snprintf(path, sizeof(path), "%s/%s", CTRL_DIR, NetWorker::IFACE);

    if ((0 == stat(path, &info)) && (true == S_ISSOCK(info.st_mode)))
    {
        isPresent = true;
    }

    return isPresent;
}

/**
 * Remove the control interface socket file of wpa_supplicant, if no process
 * owns it anymore (connecting to it is refused).
 */
static void removeStaleCtrlSocket()
{
    struct sockaddr_un address;

    (void)memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    (void)snprintf(address.sun_path, sizeof(address.sun_path), "%s/%s", CTRL_DIR, NetWorker::IFACE);

    if (true == isCtrlSocketPresent())
    {
        const int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);

        if (0 > fd)
        {
            LOG_WARNING("Failed to check %s: %s", address.sun_path, strerror(errno));
        }
        else
        {
            if (0 == connect(fd, reinterpret_cast<const struct sockaddr*>(&address), sizeof(address)))
            {
                LOG_WARNING("%s is used by another process.", address.sun_path);
            }
            else if (0 != unlink(address.sun_path))
            {
                LOG_WARNING("Failed to remove %s: %s", address.sun_path, strerror(errno));
            }
            else
            {
                LOG_INFO("Removed stale %s.", address.sun_path);
            }

            (void)close(fd);
        }
    }
}

/**
 * Convert an IPv4 address to dotted decimal notation.
 *
 * @param[in]  ip       IPv4 address (host byte order)
 * @param[out] buffer   Destination buffer, at least 16 bytes
 * @param[in]  size     Buffer size in bytes
 */
static void ipToString(uint32_t ip, char* buffer, size_t size)
{
    (void)snprintf(buffer,
        size,
        "%u.%u.%u.%u",
        static_cast<unsigned int>((ip >> 24U) & 0xFFU),
        static_cast<unsigned int>((ip >> 16U) & 0xFFU),
        static_cast<unsigned int>((ip >> 8U) & 0xFFU),
        static_cast<unsigned int>(ip & 0xFFU));
}

/**
 * Get the name of a control interface command, which is the first word.
 *
 * @param[in] command   Command
 *
 * @return Command name
 */
static String getCommandName(const String& command)
{
    const int index = command.indexOf(' ');
    String    name  = command;

    if (0 <= index)
    {
        name = command.substring(0U, static_cast<unsigned int>(index));
    }

    return name;
}
