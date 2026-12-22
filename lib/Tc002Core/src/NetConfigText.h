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
 * @file   NetConfigText.h
 * @brief  Text generators for the wpa_supplicant, hostapd and dnsmasq configuration
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef NET_CONFIG_TEXT_H
#define NET_CONFIG_TEXT_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <stddef.h>
#include <WString.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Generates the configuration text and command line of the network tools
 * (wpa_supplicant, hostapd, dnsmasq) which exist on the device.
 */
class NetConfigText
{
public:

    /**
     * Default access point channel.
     */
    static constexpr uint8_t DEFAULT_CHANNEL = 6U;

    /**
     * Generate the wpa_supplicant configuration. Networks are added later over the
     * control socket.
     *
     * @param[in] ctrlDir   Directory of the control socket.
     *
     * @return Configuration text.
     */
    static String wpaSupplicantConf(const char* ctrlDir);

    /**
     * Generate the hostapd configuration. The SSID is always hex encoded (ssid2).
     * With an empty passphrase an open access point is configured, otherwise WPA2-PSK.
     *
     * @param[in] iface         Network interface name.
     * @param[in] ssid          SSID.
     * @param[in] passphrase    Passphrase, empty for an open access point.
     * @param[in] channel       Channel (2.4 GHz).
     *
     * @return Configuration text or an empty string, if the passphrase is invalid or the SSID is empty or longer than 32 bytes.
     */
    static String hostapdConf(const char* iface, const String& ssid, const String& passphrase, uint8_t channel);

    /**
     * Generate the dnsmasq command line, which provides DHCP in the /24 network of the access
     * point (hosts .10 - .100, 255.255.255.0, 1 h lease) and answers every DNS name with the
     * access point IP address. E.g. 192.169.4.1 results in 192.169.4.10 - 192.169.4.100.
     * dnsmasq keeps running as root, because the default user "nobody" may not exist, and
     * writes its pid file to /tmp/pixelix, because the default /var/run does not exist.
     *
     * The formatted argument strings (e.g. "--interface=wlan0") are stored in the storage buffer,
     * argv points into it. The storage must outlive the use of argv.
     *
     * @param[in]   iface       Network interface name.
     * @param[in]   apIp        IPv4 address of the access point (host byte order).
     * @param[in]   leaseFile   Path of the DHCP lease file.
     * @param[out]  argv        Null-terminated argument vector.
     * @param[in]   maxArgs     Number of entries in argv, including the terminating nullptr.
     * @param[out]  storage     Buffer for the formatted argument strings.
     * @param[in]   storageSize Size of the storage buffer in bytes.
     *
     * @return Number of arguments (excluding the terminating nullptr) or 0, if maxArgs or
     *         storageSize is too small.
     */
    static size_t dnsmasqArgs(const char* iface, uint32_t apIp, const char* leaseFile, const char** argv, size_t maxArgs, char* storage, size_t storageSize);

private:

    NetConfigText();
    ~NetConfigText();
    NetConfigText(const NetConfigText& text);
    NetConfigText& operator=(const NetConfigText& text);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* NET_CONFIG_TEXT_H */

/** @} */
