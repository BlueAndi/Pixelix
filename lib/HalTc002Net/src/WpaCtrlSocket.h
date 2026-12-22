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
 * @file   WpaCtrlSocket.h
 * @brief  Client of the wpa_supplicant control interface
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef WPA_CTRL_SOCKET_H
#define WPA_CTRL_SOCKET_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <stddef.h>
#include <sys/un.h>
#include <WString.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Client of the wpa_supplicant (or hostapd) control interface, which is a
 * Unix datagram socket at \<ctrlDir\>/\<iface\>. It uses two sockets: one for
 * requests and one, which is attached to receive the events. The client
 * sockets are bound to /tmp/pixelix/wpa_ctrl_\<pid\>_\<n\>_req and
 * /tmp/pixelix/wpa_ctrl_\<pid\>_\<n\>_evt, where n is unique for every opened
 * socket of the process. It is used by one thread at a time. The first open()
 * of a process removes the socket files of processes which ended without
 * closing them, e.g. by a restart (quick_exit) or a kill.
 */
class WpaCtrlSocket
{
public:

    /** Directory of the client sockets. */
    static constexpr const char* CLIENT_DIR = "/tmp/pixelix";

    /**
     * Constructs the control interface client. Nothing is opened yet.
     */
    WpaCtrlSocket();

    /**
     * Destroys the control interface client and closes it.
     */
    ~WpaCtrlSocket();

    /**
     * Open the request and the event socket and connect both to the control
     * interface. An already open client is closed first.
     *
     * @param[in] ctrlDir   Control interface directory, e.g. "/tmp/pixelix/wpa_ctrl"
     * @param[in] iface     Interface name, e.g. "wlan0"
     *
     * @return If successful, it will return true otherwise false.
     */
    bool open(const char* ctrlDir, const char* iface);

    /**
     * Close both sockets and remove their socket files. An attached event
     * socket is detached first. Calling it on a closed client is a no-op.
     */
    void close();

    /**
     * Send a command and wait for its reply. Unsolicited messages are ignored.
     * On a timeout the request socket is replaced, so a late reply is lost.
     *
     * @param[in]  command      Command, e.g. "STATUS"
     * @param[out] reply        Reply
     * @param[in]  timeoutMs    Maximum wait time in ms for the reply
     *
     * @return If a reply was received, it returns true otherwise false.
     */
    bool request(const String& command, String& reply, uint32_t timeoutMs);

    /**
     * Attach the event socket, so it receives the events of wpa_supplicant.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool attach();

    /**
     * Read an event from the attached event socket. It waits until an event
     * is available or the timeout elapsed.
     *
     * @param[out] message      Event message, e.g. "<3>CTRL-EVENT-CONNECTED ..."
     * @param[in]  timeoutMs    Maximum wait time in ms
     *
     * @return If an event was read, it returns true otherwise false.
     */
    bool readEvent(String& message, uint32_t timeoutMs);

    /**
     * Get the file descriptor of the event socket, e.g. to wait with poll()
     * for events together with other file descriptors.
     *
     * @return File descriptor, -1 if closed.
     */
    int getEventFd() const
    {
        return m_evtFd;
    }

private:

    /** Size of a Unix socket path including the string termination. */
    static constexpr size_t SOCKET_PATH_SIZE    = sizeof(sockaddr_un::sun_path);

    /** Maximum size of a received message in bytes. */
    static constexpr size_t MESSAGE_MAX_SIZE    = 4096U;

    /** Maximum wait time in ms for the reply of ATTACH. */
    static constexpr uint32_t ATTACH_TIMEOUT_MS = 1000U;

    int                       m_reqFd;                        /**< Request socket, -1 if closed. */
    int                       m_evtFd;                        /**< Event socket, -1 if closed. */
    char                      m_reqPath[SOCKET_PATH_SIZE];    /**< Path of the bound request socket, empty if none. */
    char                      m_evtPath[SOCKET_PATH_SIZE];    /**< Path of the bound event socket, empty if none. */
    char                      m_serverPath[SOCKET_PATH_SIZE]; /**< Path of the control interface socket, empty if closed. */
    bool                      m_isAttached;                   /**< Is the event socket attached? */

    WpaCtrlSocket(const WpaCtrlSocket& ctrl);
    WpaCtrlSocket& operator=(const WpaCtrlSocket& ctrl);

    /**
     * Create a socket, bind it to a new unique client path and connect it to
     * the control interface. A stale socket file of the client path is removed.
     *
     * @param[in]  serverPath   Path of the control interface socket
     * @param[in]  suffix       Client path suffix, "req" or "evt"
     * @param[out] clientPath   Bound client path, empty on failure
     *
     * @return File descriptor of the socket, -1 on failure.
     */
    static int openSocket(const char* serverPath, const char* suffix, char (&clientPath)[SOCKET_PATH_SIZE]);

    /**
     * Replace the request socket by a new one with a new client path. A late
     * reply of a timed out request is sent to the old path then and is never
     * taken as reply of a later request, because the protocol has no request id.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool reopenRequestSocket();

    /**
     * Close a socket and remove its socket file.
     *
     * @param[in,out] fd            File descriptor, set to -1
     * @param[in,out] clientPath    Bound client path, set to empty
     */
    static void closeSocket(int& fd, char (&clientPath)[SOCKET_PATH_SIZE]);

    /**
     * Send a message on a socket.
     *
     * @param[in] fd        File descriptor
     * @param[in] message   Message
     * @param[in] size      Message size in bytes
     *
     * @return If successful, it will return true otherwise false.
     */
    static bool sendMessage(int fd, const char* message, size_t size);

    /**
     * Receive a message from a socket. It waits until a message is available
     * or the timeout elapsed.
     *
     * @param[in]  fd                   File descriptor
     * @param[out] message              Received message
     * @param[in]  timeoutMs            Maximum wait time in ms
     * @param[in]  isUnsolicitedSkipped If true, unsolicited messages (starting with '<') are skipped.
     *
     * @return If a message was received, it returns true otherwise false.
     */
    static bool receiveMessage(int fd, String& message, uint32_t timeoutMs, bool isUnsolicitedSkipped);

    /**
     * Discard all pending messages of a socket, e.g. a late reply of a
     * request, which timed out.
     *
     * @param[in] fd    File descriptor
     */
    static void discardPending(int fd);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* WPA_CTRL_SOCKET_H */

/** @} */
