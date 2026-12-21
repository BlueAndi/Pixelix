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
 * @file   DeviceInfo.cpp
 * @brief  Facts of the device, which the jobs need
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "DeviceInfo.h"
#include "SupervisorLog.h"

#include <DeviceText.h>
#include <LinuxFileOps.h>
#include <errno.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/types.h>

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

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** MAC address of the Wi-Fi interface. */
static const char* MAC_PATH              = "/sys/class/net/wlan0/address";

/** Memory information of the kernel. */
static const char* MEMINFO_PATH          = "/proc/meminfo";

/** MTD partitions of the kernel. */
static const char* PROC_MTD_PATH         = "/proc/mtd";

/** Name of the res partition in /proc/mtd. */
static const char* RES_MTD_NAME          = "res";

/** Major number of the MTD character devices, the minor number is twice the index. */
static const unsigned int MTD_CHAR_MAJOR = 90U;

/** EasyUI.cfg of the mounted res. */
static const char* RES_CFG_PATH          = "/res/etc/EasyUI.cfg";

/** Bootstrap library in the mounted res. */
static const char* RES_BOOT_LIB_PATH     = "/res/lib/libpixelix-boot.so";

/** Fallback configuration in the mounted res. */
static const char* RES_FALLBACK_PATH     = "/res/etc/EasyUI-ulanzi.cfg";

/******************************************************************************
 * Public Methods
 *****************************************************************************/

bool DeviceInfo::readText(const std::string& path, std::string& text)
{
    LinuxFileOps fileOps;

    return fileOps.readText(path, text);
}

bool DeviceInfo::readMac(std::string& mac)
{
    bool        isSuccessful = false;
    std::string text;

    if (false == readText(MAC_PATH, text))
    {
        SupervisorLog::write("Failed to read %s.", MAC_PATH);
    }
    else if (false == DeviceText::normalizeMac(text, mac))
    {
        SupervisorLog::write("No MAC address in %s.", MAC_PATH);
    }
    else
    {
        isSuccessful = true;
    }

    return isSuccessful;
}

bool DeviceInfo::readMemAvailableKib(uint64_t& kib)
{
    bool        isSuccessful = false;
    std::string text;

    if (false == readText(MEMINFO_PATH, text))
    {
        SupervisorLog::write("Failed to read %s.", MEMINFO_PATH);
    }
    else if (false == DeviceText::parseMemAvailableKib(text, kib))
    {
        SupervisorLog::write("No MemAvailable in %s.", MEMINFO_PATH);
    }
    else
    {
        isSuccessful = true;
    }

    return isSuccessful;
}

bool DeviceInfo::readFreeKib(const std::string& path, uint64_t& kib)
{
    uint64_t   bytes        = 0U;
    const bool isSuccessful = LinuxFileOps::getFreeSpace(path, bytes);

    if (true == isSuccessful)
    {
        kib = bytes / 1024U;
    }
    else
    {
        SupervisorLog::write("Failed to get the free space of %s.", path.c_str());
    }

    return isSuccessful;
}

bool DeviceInfo::findResMtd(std::string& charDevice, std::string& blockDevice)
{
    bool        isSuccessful = false;
    std::string text;
    uint32_t    index = 0U;

    if (false == readText(PROC_MTD_PATH, text))
    {
        SupervisorLog::write("Failed to read %s.", PROC_MTD_PATH);
    }
    else if (false == DeviceText::parseMtdIndex(text, RES_MTD_NAME, index))
    {
        SupervisorLog::write("No partition %s in %s.", RES_MTD_NAME, PROC_MTD_PATH);
    }
    else
    {
        const std::string number    = std::to_string(index);
        const std::string preferred = "/dev/mtd/mtd" + number;
        const std::string fallback  = "/dev/mtd" + number;
        struct stat       info;

        blockDevice = "/dev/block/mtdblock" + number;

        if ((0 == stat(preferred.c_str(), &info)) && (true == S_ISCHR(info.st_mode)))
        {
            charDevice   = preferred;
            isSuccessful = true;
        }
        else if ((0 == stat(fallback.c_str(), &info)) && (true == S_ISCHR(info.st_mode)))
        {
            charDevice   = fallback;
            isSuccessful = true;
        }
        else if (0 != mknod(fallback.c_str(), S_IFCHR | 0600, makedev(MTD_CHAR_MAJOR, 2U * index)))
        {
            SupervisorLog::write("Failed to create %s: %s", fallback.c_str(), strerror(errno));
        }
        else
        {
            charDevice   = fallback;
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

const char* DeviceInfo::readResState()
{
    std::string cfgText;

    /* A missing EasyUI.cfg gives an empty text, which is neither stock nor Pixelix. */
    (void)readText(RES_CFG_PATH, cfgText);

    return DeviceText::resState(cfgText, LinuxFileOps::exists(RES_BOOT_LIB_PATH), LinuxFileOps::exists(RES_FALLBACK_PATH));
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
