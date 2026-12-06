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
 * @file   NetWorker.h
 * @brief  Network worker of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef NET_WORKER_H
#define NET_WORKER_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <atomic>
#include <mutex>
#include <thread>
#include <WString.h>
#include <WiFi.h>
#include <DhcpClient.h>
#include <SntpClient.h>
#include <Logging.h>

#include "ProcessRunner.h"
#include "UdpSocket.h"
#include "WpaCtrlSocket.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * The network worker owns the WiFi interface of the TC002: it runs
 * wpa_supplicant (station) or hostapd and dnsmasq (access point) as child
 * processes, the DHCP client and the SNTP client.
 *
 * Everything is done in one own thread, which waits with poll() for the
 * wpa_supplicant events, the DHCP and the SNTP socket or a 100 ms tick.
 * The public methods only post requests and read a snapshot of the state
 * under a mutex, they never block on network work.
 *
 * The worker thread and every child process are stopped by the destructor,
 * which runs at the normal program exit (static destruction). A termination by
 * signal doesn't run it; the children get SIGTERM by the kernel then
 * (PR_SET_PDEATHSIG, see ProcessRunner).
 */
class NetWorker
{
public:

    /**
     * State of the network, which the application reads.
     */
    struct Snapshot
    {
        wifi_mode_t mode;    /**< Requested WiFi mode */
        wl_status_t status;  /**< Station connection status */
        String      ssid;    /**< SSID of the remote network */
        int32_t     rssi;    /**< Signal strength in dBm, 0 if not connected */
        uint32_t    ip;      /**< Station resp. access point IPv4 address (host byte order), 0 if none */
        uint8_t     mac[6U]; /**< MAC address of the interface, all 0 if unknown */
    };

    /** Network interface. */
    static constexpr const char* IFACE           = "wlan0";

    /** Default access point IPv4 address (192.168.4.1), if none is configured. */
    static constexpr uint32_t DEFAULT_AP_IP      = 0xC0A80401U;

    /** Default access point netmask (255.255.255.0), if none is configured. */
    static constexpr uint32_t DEFAULT_AP_NETMASK = 0xFFFFFF00U;

    /** Time in ms between two polls of the worker thread without events. */
    static constexpr uint32_t TICK_MS            = 100U;

    /**
     * Get the network worker. The worker thread is started with the first call.
     *
     * @return Network worker
     */
    static NetWorker& getInstance()
    {
        static NetWorker instance; /* singleton idiom to force initialization in the first usage. */

        return instance;
    }

    /**
     * Request the station mode: connect to the remote network. If the station
     * is already running with the same credentials, it only reassociates if
     * not associated. Changed credentials reconfigure the running station.
     *
     * @param[in] ssid          SSID of the remote network
     * @param[in] passphrase    Passphrase, empty for an open network
     * @param[in] hostname      Hostname, sent to the DHCP server
     */
    void requestStation(const String& ssid, const String& passphrase, const String& hostname);

    /**
     * Request the access point mode. The DHCP server provides the hosts
     * .10 - .100 of the /24 network of the access point address.
     *
     * @param[in] ssid          SSID of the access point
     * @param[in] passphrase    Passphrase, empty for an open access point
     * @param[in] apIp          IPv4 address of the access point (host byte order)
     * @param[in] netmask       Netmask of the access point network (host byte order).
     *                          Other than /24 is applied to the interface, but the
     *                          DHCP range stays in the /24 network (warning).
     */
    void requestAccessPoint(const String& ssid, const String& passphrase, uint32_t apIp, uint32_t netmask);

    /**
     * Request to switch the WiFi off: station and access point are stopped.
     */
    void requestOff();

    /**
     * Set the time configuration. The time is synchronized by SNTP, while the
     * station is connected.
     *
     * @param[in] timeZone  Time zone in POSIX format (only logged, the caller sets TZ)
     * @param[in] ntpServer NTP server name or address, empty disables the synchronization
     */
    void setTime(const String& timeZone, const String& ntpServer);

    /**
     * Get a snapshot of the network state.
     *
     * @return Snapshot
     */
    Snapshot getSnapshot() const;

    /**
     * Is the system time valid? It is valid after the first successful SNTP
     * synchronization.
     *
     * @return If valid, it returns true otherwise false.
     */
    bool isTimeValid() const
    {
        return m_isTimeValid.load();
    }

private:

    /** Kind of a pending request. */
    enum RequestType
    {
        REQUEST_NONE = 0, /**< No request pending */
        REQUEST_STATION,  /**< Station mode requested */
        REQUEST_AP,       /**< Access point mode requested */
        REQUEST_OFF       /**< WiFi off requested */
    };

    /** Mode, which the worker runs. */
    enum ActiveMode
    {
        ACTIVE_OFF = 0, /**< Nothing runs */
        ACTIVE_STATION, /**< Station */
        ACTIVE_AP       /**< Access point */
    };

    /** Request, posted by the application to the worker. */
    struct Request
    {
        RequestType type;       /**< Kind of request */
        String      ssid;       /**< SSID */
        String      passphrase; /**< Passphrase */
        String      hostname;   /**< Hostname (station) */
        uint32_t    apIp;       /**< Access point address (access point) */
        uint32_t    apNetmask;  /**< Access point netmask (access point) */
    };

    /** Max. time in ms to wait for the network interface. */
    static constexpr uint32_t IFACE_TIMEOUT_MS        = 10000U;

    /** Max. time in ms to wait for the control interface of a started wpa_supplicant. */
    static constexpr uint32_t CTRL_TIMEOUT_MS         = 10000U;

    /** Max. time in ms to wait for the reply of a control interface command. */
    static constexpr uint32_t CTRL_REQUEST_TIMEOUT_MS = 2000U;

    /** Max. time in ms to wait for the end of a helper program (setprop). */
    static constexpr uint32_t HELPER_TIMEOUT_MS       = 2000U;

    /** Period in ms of the signal strength update while connected. */
    static constexpr uint32_t SIGNAL_POLL_PERIOD_MS   = 5000U;

    /** Min. time in ms between two restarts of a terminated access point program. */
    static constexpr uint32_t AP_RESTART_DELAY_MS     = 10000U;

    /** Max. number of events, which are read in one cycle. */
    static constexpr uint32_t MAX_EVENTS_PER_CYCLE    = 16U;

    /* ----- Shared state, protected by m_mutex. ----- */

    mutable std::mutex m_mutex;           /**< Protects the request, the time configuration and the snapshot. */
    Request            m_request;         /**< Pending request */
    String             m_reqNtpServer;    /**< Configured NTP server */
    String             m_reqTimeZone;     /**< Configured time zone */
    bool               m_isTimeConfigNew; /**< Is the time configuration changed? */
    Snapshot           m_snapshot;        /**< Published network state */
    std::atomic<bool>  m_isTimeValid;     /**< Is the system time synchronized? */
    std::atomic<bool>  m_isStopRequested; /**< Shall the worker thread stop? */

    /* ----- Worker thread state, only accessed by the worker thread. ----- */

    ActiveMode    m_activeMode;     /**< Mode, which runs */
    ProcessRunner m_wpaSupplicant;  /**< wpa_supplicant process */
    ProcessRunner m_hostapd;        /**< hostapd process */
    ProcessRunner m_dnsmasq;        /**< dnsmasq process */
    WpaCtrlSocket m_ctrl;           /**< wpa_supplicant control interface */
    UdpSocket     m_dhcpSocket;     /**< DHCP client socket */
    DhcpClient    m_dhcp;           /**< DHCP client */
    UdpSocket     m_sntpSocket;     /**< SNTP client socket */
    SntpClient    m_sntp;           /**< SNTP client */
    uint8_t       m_mac[6U];        /**< MAC address, all 0 if unknown */
    String        m_staSsid;        /**< Station SSID */
    String        m_staPassphrase;  /**< Station passphrase */
    String        m_staHostname;    /**< Station hostname */
    bool          m_isWpaStarted;   /**< Is wpa_supplicant started by the worker? */
    uint32_t      m_wpaStartMs;     /**< Start time of wpa_supplicant */
    bool          m_isCtrlReady;    /**< Is the control interface open and the network configured? */
    int32_t       m_networkId;      /**< Network id in wpa_supplicant, -1 if none */
    bool          m_isAssociated;   /**< Is the station associated? */
    bool          m_isLeaseApplied; /**< Is a DHCP lease applied to the interface? */
    DhcpLease     m_appliedLease;   /**< Applied DHCP lease */
    uint32_t      m_failedLeaseIp;  /**< Address of a lease, which failed to apply, 0 if none */
    uint32_t      m_signalPollMs;   /**< Time of the last signal strength update */
    String        m_apSsid;         /**< Access point SSID */
    String        m_apPassphrase;   /**< Access point passphrase */
    uint32_t      m_apIp;           /**< Access point address */
    uint32_t      m_apNetmask;      /**< Access point netmask */
    uint32_t      m_apStartMs;      /**< Time of the last start of the access point programs */
    bool          m_isApPending;    /**< Is the access point requested, but its start failed? */
    bool          m_isApRetrying;   /**< Is a failed access point start retried (failures reported already)? */
    String        m_ntpServer;      /**< NTP server, which the worker uses */
    bool          m_isSntpActive;   /**< Is the SNTP client running? */
    uint32_t      m_resolveRefMs;   /**< Reference time of the wait before the next name resolution */
    uint32_t      m_resolveWaitMs;  /**< Wait time before the next name resolution */
    std::thread   m_thread;         /**< Worker thread, the last member, because it is started in the constructor. */

    /**
     * Constructs the network worker and starts the worker thread.
     */
    NetWorker();

    /**
     * Destroys the network worker. The worker thread and all child processes are stopped.
     */
    ~NetWorker();

    NetWorker(const NetWorker& worker);
    NetWorker& operator=(const NetWorker& worker);

    /**
     * Worker thread.
     */
    void run();

    /**
     * Wait with poll() for events or the tick.
     */
    void waitForEvents();

    /**
     * Take the pending request and handle it.
     *
     * @param[in] nowMs Current time in ms
     */
    void handleRequest(uint32_t nowMs);

    /**
     * Start the station or adapt a running one to the requested credentials.
     *
     * @param[in] request   Station request
     * @param[in] nowMs     Current time in ms
     */
    void applyStation(const Request& request, uint32_t nowMs);

    /**
     * Start the access point.
     *
     * @param[in] request   Access point request
     * @param[in] nowMs     Current time in ms
     */
    void applyAccessPoint(const Request& request, uint32_t nowMs);

    /**
     * Start the access point with the stored configuration: interface, address,
     * hostapd and dnsmasq. If it fails, the start stays pending and is retried
     * by processAccessPoint().
     *
     * @param[in] nowMs     Current time in ms
     */
    void startAccessPoint(uint32_t nowMs);

    /**
     * Bring up the network interface and read the MAC address.
     * The stock wpa_supplicant service is stopped.
     *
     * @param[in] errorLevel    Log level of the failure messages
     *
     * @return If successful, it will return true otherwise false.
     */
    bool prepareInterface(Logging::LogLevel errorLevel);

    /**
     * Read the MAC address of the interface into the worker state and the snapshot.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool updateMac();

    /**
     * Start wpa_supplicant with a new configuration file.
     *
     * @param[in] nowMs Current time in ms
     */
    void startSupplicant(uint32_t nowMs);

    /**
     * Configure the station network over the control interface.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool configureNetwork();

    /**
     * Send a control interface command, which is answered with "OK".
     *
     * @param[in] command   Command
     *
     * @return If the reply is "OK", it returns true otherwise false.
     */
    bool sendCtrlCommand(const String& command);

    /**
     * Stop the station: DHCP client, address and wpa_supplicant.
     */
    void stopStation();

    /**
     * Stop the access point: dnsmasq, hostapd and the address.
     * A pending access point start is given up.
     */
    void stopAccessPoint();

    /**
     * Write the hostapd configuration and start hostapd.
     *
     * @param[in] errorLevel    Log level of the failure messages
     *
     * @return If started, it will return true otherwise false.
     */
    bool startHostapd(Logging::LogLevel errorLevel);

    /**
     * Start dnsmasq (DHCP server and DNS, which answers every name with the
     * access point address).
     *
     * @param[in] errorLevel    Log level of the failure messages
     *
     * @return If started, it will return true otherwise false.
     */
    bool startDnsmasq(Logging::LogLevel errorLevel);

    /**
     * Station processing: control interface, events, DHCP and signal strength.
     *
     * @param[in] nowMs Current time in ms
     */
    void processStation(uint32_t nowMs);

    /**
     * Open the control interface of the started wpa_supplicant, as soon as it is available.
     *
     * @param[in] nowMs Current time in ms
     */
    void processSupplicantStart(uint32_t nowMs);

    /**
     * Read and handle the pending wpa_supplicant events.
     *
     * @param[in] nowMs Current time in ms
     */
    void processSupplicantEvents(uint32_t nowMs);

    /**
     * Handle the association: start the DHCP client.
     *
     * @param[in] nowMs Current time in ms
     */
    void onAssociated(uint32_t nowMs);

    /**
     * Handle the loss of the association.
     */
    void onDisassociated();

    /**
     * Stop the DHCP client and remove an applied lease.
     */
    void dropConnection();

    /**
     * Apply a new resp. remove a lost DHCP lease.
     */
    void processLease();

    /**
     * Discard the pending lease events of the DHCP client.
     */
    void discardLeaseEvents();

    /**
     * Apply the DHCP lease to the interface.
     *
     * @param[in] lease DHCP lease
     */
    void applyLease(const DhcpLease& lease);

    /**
     * Remove the applied DHCP lease from the interface.
     */
    void removeLease();

    /**
     * Update the signal strength periodically.
     *
     * @param[in] nowMs Current time in ms
     */
    void processSignal(uint32_t nowMs);

    /**
     * Access point processing: retry a failed start and restart terminated programs.
     *
     * @param[in] nowMs Current time in ms
     */
    void processAccessPoint(uint32_t nowMs);

    /**
     * Time processing: run the SNTP client while connected and set the system time.
     *
     * @param[in] nowMs Current time in ms
     */
    void processTime(uint32_t nowMs);

    /**
     * Resolve the NTP server and start the SNTP client.
     *
     * @param[in] nowMs Current time in ms
     */
    void startSntp(uint32_t nowMs);

    /**
     * Stop the SNTP client.
     */
    void stopSntp();

    /**
     * Set the station status in the snapshot.
     *
     * @param[in] status    Status
     * @param[in] ip        IPv4 address, 0 if none
     */
    void publishStatus(wl_status_t status, uint32_t ip);

    /**
     * Stop all child processes and sockets, used at shutdown.
     */
    void shutdown();
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* NET_WORKER_H */

/** @} */
