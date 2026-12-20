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
 * @file   TcSystemDrv.cpp
 * @brief  MAC address and chip id of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * Implements SystemDrv::getEFuseMAC() and SystemDrv::getChipId() of
 * HalNative/src/SystemDrv.h, which are compiled out there with
 * CONFIG_HAL_NATIVE_NET_STUB = 0. The TC002 has no eFuse, the MAC address of
 * the Wi-Fi interface is used instead. It identifies the device, e.g. in the
 * name of the setup access point.
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <SystemDrv.h>
#include "NetBringUp.h"

#include <fcntl.h>
#include <mutex>
#include <stdio.h>
#include <unistd.h>
#include <Logging.h>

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

static bool readMacAddress(uint8_t mac[6]);
static bool getMacAddress(uint8_t mac[6]);
static bool parseHexByte(const char* text, uint8_t& value);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/**
 * MAC address of the Wi-Fi interface. The interface exists after the Wi-Fi
 * driver is loaded, independent of the interface state.
 */
static const char* MAC_ADDRESS_PATH    = "/sys/class/net/wlan0/address";

/** Number of bytes of a MAC address. */
static const size_t MAC_SIZE           = 6U;

/** Name of the Wi-Fi interface. */
static const char* IFACE               = "wlan0";

/**
 * Max. time in ms to wait for the Wi-Fi interface. It is the same as the one of
 * the network worker.
 */
static const uint32_t IFACE_TIMEOUT_MS = 10000U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

void SystemDrv::getEFuseMAC(String& macAddr) const
{
    uint8_t mac[MAC_SIZE];

    if (false == getMacAddress(mac))
    {
        macAddr = VIRTUAL_MAC_ADDRESS;
    }
    else
    {
        char buffer[18U];

        (void)snprintf(buffer, sizeof(buffer), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        macAddr = buffer;
    }
}

void SystemDrv::getChipId(String& chipId) const
{
    uint8_t mac[MAC_SIZE];

    if (false == getMacAddress(mac))
    {
        chipId = VIRTUAL_CHIP_ID;
    }
    else
    {
        char buffer[13U];

        (void)snprintf(buffer, sizeof(buffer), "%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        chipId = buffer;
    }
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
 * Get the MAC address of the Wi-Fi interface.
 *
 * On a cold boot without the stock app, the Wi-Fi driver is not loaded yet, when
 * Pixelix starts. Therefore the interface is brought up first (ruling R24). The
 * first attempt is cached in every case, the address or the failure, so later
 * calls never block again. The mutex protects the cache against concurrent calls
 * of different threads.
 *
 * @param[out] mac  MAC address
 *
 * @return If successful, it will return true otherwise false.
 */
static bool getMacAddress(uint8_t mac[6])
{
    static std::mutex s_mutex;
    static uint8_t    s_mac[MAC_SIZE];
    static bool       s_isValid = false;
    static bool       s_isDone  = false;
    bool              isValid   = false;

    {
        const std::lock_guard<std::mutex> guard(s_mutex);

        if (false == s_isDone)
        {
            if (true == NetBringUp::ensureInterface(IFACE, IFACE_TIMEOUT_MS))
            {
                s_isValid = readMacAddress(s_mac);
            }

            if (false == s_isValid)
            {
                LOG_WARNING("MAC address of %s not available, use the virtual one.", IFACE);
            }

            s_isDone = true;
        }

        isValid = s_isValid;

        if (true == isValid)
        {
            for (size_t idx = 0U; idx < MAC_SIZE; ++idx)
            {
                mac[idx] = s_mac[idx];
            }
        }
    }

    return isValid;
}

/**
 * Read the MAC address of the Wi-Fi interface from sysfs.
 *
 * @param[out] mac  MAC address
 *
 * @return If successful, it will return true otherwise false.
 */
static bool readMacAddress(uint8_t mac[6])
{
    bool    isSuccessful = false;
    int     fd           = open(MAC_ADDRESS_PATH, O_RDONLY | O_CLOEXEC);
    char    text[18U];
    ssize_t length = -1;

    if (0 <= fd)
    {
        length = read(fd, text, sizeof(text));
        (void)close(fd);
    }

    /* Format: "cc:c4:b2:44:26:41" */
    if (static_cast<ssize_t>(sizeof(text) - 1U) <= length)
    {
        size_t idx   = 0U;

        isSuccessful = true;

        while ((MAC_SIZE > idx) && (true == isSuccessful))
        {
            const size_t pos = idx * 3U;

            if ((0U < idx) && (':' != text[pos - 1U]))
            {
                isSuccessful = false;
            }
            else
            {
                isSuccessful = parseHexByte(&text[pos], mac[idx]);
            }

            ++idx;
        }
    }

    return isSuccessful;
}

/**
 * Parse two hex digits.
 *
 * @param[in]  text     Text, at least two characters
 * @param[out] value    Parsed value
 *
 * @return If successful, it will return true otherwise false.
 */
static bool parseHexByte(const char* text, uint8_t& value)
{
    bool    isSuccessful = true;
    uint8_t result       = 0U;
    size_t  idx          = 0U;

    while ((2U > idx) && (true == isSuccessful))
    {
        const char digit  = text[idx];
        uint8_t    nibble = 0U;

        if (('0' <= digit) && ('9' >= digit))
        {
            nibble = static_cast<uint8_t>(digit - '0');
        }
        else if (('a' <= digit) && ('f' >= digit))
        {
            nibble = static_cast<uint8_t>(digit - 'a' + 10);
        }
        else if (('A' <= digit) && ('F' >= digit))
        {
            nibble = static_cast<uint8_t>(digit - 'A' + 10);
        }
        else
        {
            isSuccessful = false;
        }

        result = static_cast<uint8_t>((result << 4U) | nibble);
        ++idx;
    }

    if (true == isSuccessful)
    {
        value = result;
    }

    return isSuccessful;
}
