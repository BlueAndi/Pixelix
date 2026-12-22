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
 * @file   NetConfigText.cpp
 * @brief  Text generators for the wpa_supplicant, hostapd and dnsmasq configuration
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "NetConfigText.h"

#include <stdio.h>
#include <string.h>

#include "WpaCtrlProtocol.h"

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

static bool addArg(const char** argv, size_t& count, size_t maxArgs, char* storage, size_t& used, size_t storageSize, const char* prefix, const char* value);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** First host part of the DHCP range of the access point. */
static const uint32_t DHCP_RANGE_FIRST_HOST = 10U;

/** Last host part of the DHCP range of the access point. */
static const uint32_t DHCP_RANGE_LAST_HOST  = 100U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

String NetConfigText::wpaSupplicantConf(const char* ctrlDir)
{
    String conf("ctrl_interface=");

    conf += ctrlDir;
    conf += "\nupdate_config=0\n";

    return conf;
}

String NetConfigText::hostapdConf(const char* iface, const String& ssid, const String& passphrase, uint8_t channel)
{
    String     conf;
    const bool isOpen      = (0U == passphrase.length());

    const bool isSsidValid = ((0U < ssid.length()) && (32U >= ssid.length()));

    if ((true == isSsidValid) && ((true == isOpen) || (true == WpaCtrlProtocol::isValidPassphrase(passphrase))))
    {
        conf  = "interface=";
        conf += iface;
        conf += "\ndriver=nl80211\nssid2=";
        conf += WpaCtrlProtocol::hexEncode(ssid);
        conf += "\nhw_mode=g\nchannel=";
        conf += String(static_cast<unsigned int>(channel));
        conf += "\n";

        if (false == isOpen)
        {
            conf += "wpa=2\nwpa_key_mgmt=WPA-PSK\nrsn_pairwise=CCMP\nwpa_passphrase=";
            conf += passphrase;
            conf += "\n";
        }
    }

    return conf;
}

size_t NetConfigText::dnsmasqArgs(const char* iface, uint32_t apIp, const char* leaseFile, const char** argv, size_t maxArgs, char* storage, size_t storageSize)
{
    size_t         count   = 0U;
    size_t         used    = 0U;
    bool           isOk    = ((nullptr != argv) && (nullptr != storage));
    const uint32_t network = apIp & 0xFFFFFF00U;
    char           apIpText[16U];
    char           range[64U];

    (void)snprintf(apIpText,
        sizeof(apIpText),
        "%u.%u.%u.%u",
        static_cast<unsigned int>((apIp >> 24U) & 0xFFU),
        static_cast<unsigned int>((apIp >> 16U) & 0xFFU),
        static_cast<unsigned int>((apIp >> 8U) & 0xFFU),
        static_cast<unsigned int>(apIp & 0xFFU));

    /* Hosts .10 - .100 of the /24 network of the access point. */
    (void)snprintf(range,
        sizeof(range),
        "%u.%u.%u.%u,%u.%u.%u.%u,255.255.255.0,1h",
        static_cast<unsigned int>((network >> 24U) & 0xFFU),
        static_cast<unsigned int>((network >> 16U) & 0xFFU),
        static_cast<unsigned int>((network >> 8U) & 0xFFU),
        static_cast<unsigned int>(DHCP_RANGE_FIRST_HOST),
        static_cast<unsigned int>((network >> 24U) & 0xFFU),
        static_cast<unsigned int>((network >> 16U) & 0xFFU),
        static_cast<unsigned int>((network >> 8U) & 0xFFU),
        static_cast<unsigned int>(DHCP_RANGE_LAST_HOST));

    if (true == isOk)
    {
        isOk = addArg(argv, count, maxArgs, storage, used, storageSize, "/bin/dnsmasq", nullptr);
    }
    if (true == isOk)
    {
        isOk = addArg(argv, count, maxArgs, storage, used, storageSize, "-k", nullptr);
    }
    if (true == isOk)
    {
        isOk = addArg(argv, count, maxArgs, storage, used, storageSize, "-C", nullptr);
    }
    if (true == isOk)
    {
        isOk = addArg(argv, count, maxArgs, storage, used, storageSize, "/dev/null", nullptr);
    }
    if (true == isOk)
    {
        isOk = addArg(argv, count, maxArgs, storage, used, storageSize, "--interface=", iface);
    }
    if (true == isOk)
    {
        isOk = addArg(argv, count, maxArgs, storage, used, storageSize, "--bind-interfaces", nullptr);
    }
    if (true == isOk)
    {
        isOk = addArg(argv, count, maxArgs, storage, used, storageSize, "--no-resolv", nullptr);
    }
    if (true == isOk)
    {
        isOk = addArg(argv, count, maxArgs, storage, used, storageSize, "--dhcp-range=", range);
    }
    if (true == isOk)
    {
        isOk = addArg(argv, count, maxArgs, storage, used, storageSize, "--address=/#/", apIpText);
    }
    if (true == isOk)
    {
        isOk = addArg(argv, count, maxArgs, storage, used, storageSize, "--dhcp-leasefile=", leaseFile);
    }

    /* dnsmasq drops to the user "nobody" by default, which Android-like systems often lack. */
    if (true == isOk)
    {
        isOk = addArg(argv, count, maxArgs, storage, used, storageSize, "--user=root", nullptr);
    }

    /* The default pid file directory /var/run does not exist on the device, dnsmasq would exit. */
    if (true == isOk)
    {
        isOk = addArg(argv, count, maxArgs, storage, used, storageSize, "--pid-file=/tmp/pixelix/dnsmasq.pid", nullptr);
    }

    /* One entry is needed for the terminating nullptr. */
    if ((true == isOk) && (count < maxArgs))
    {
        argv[count] = nullptr;
    }
    else
    {
        count = 0U;
    }

    return count;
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
 * Append an argument "prefix + value" to the argument vector. The string is stored
 * in the storage buffer.
 *
 * @param[in,out]   argv        Argument vector.
 * @param[in,out]   count       Number of arguments in argv.
 * @param[in]       maxArgs     Capacity of argv, including the terminating nullptr.
 * @param[in,out]   storage     Storage buffer.
 * @param[in,out]   used        Used bytes in the storage buffer.
 * @param[in]       storageSize Size of the storage buffer.
 * @param[in]       prefix      Argument text (first part).
 * @param[in]       value       Second part of the argument text, may be nullptr.
 *
 * @return If the argument was added, it returns true otherwise false.
 */
static bool addArg(const char** argv, size_t& count, size_t maxArgs, char* storage, size_t& used, size_t storageSize, const char* prefix, const char* value)
{
    const size_t prefixLen = strlen(prefix);
    const size_t valueLen  = (nullptr != value) ? strlen(value) : 0U;
    const size_t needed    = prefixLen + valueLen + 1U;
    bool         isOk      = false;

    /* Keep one argv entry free for the terminating nullptr. */
    if (((count + 1U) < maxArgs) && (needed <= (storageSize - used)))
    {
        char* dst = &storage[used];

        (void)memcpy(dst, prefix, prefixLen);
        if (0U < valueLen)
        {
            (void)memcpy(&dst[prefixLen], value, valueLen);
        }
        dst[prefixLen + valueLen] = '\0';

        argv[count]               = dst;
        ++count;
        used += needed;
        isOk  = true;
    }

    return isOk;
}
