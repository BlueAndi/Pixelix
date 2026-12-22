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
 * @file   DeviceInfo.h
 * @brief  Facts of the device, which the jobs need
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef DEVICE_INFO_H
#define DEVICE_INFO_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <string>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Reads facts of the device: MAC address of wlan0, MemAvailable, free space
 * of a filesystem, the MTD devices of res and the state of res. Failures are
 * logged.
 */
class DeviceInfo
{
public:

    /**
     * Read a whole text file, also one of /proc or /sys.
     *
     * @param[in]  path File path
     * @param[out] text Content
     *
     * @return If successful, it returns true otherwise false.
     */
    static bool readText(const std::string& path, std::string& text);

    /**
     * Read the MAC address of wlan0.
     *
     * @param[out] mac  MAC address in lower case, only written on success
     *
     * @return If successful, it returns true otherwise false.
     */
    static bool readMac(std::string& mac);

    /**
     * Read MemAvailable of /proc/meminfo.
     *
     * @param[out] kib  MemAvailable in KiB, only written on success
     *
     * @return If successful, it returns true otherwise false.
     */
    static bool readMemAvailableKib(uint64_t& kib);

    /**
     * Get the free space of the filesystem of a path.
     *
     * @param[in]  path Path
     * @param[out] kib  Free space in KiB, only written on success
     *
     * @return If successful, it returns true otherwise false.
     */
    static bool readFreeKib(const std::string& path, uint64_t& kib);

    /**
     * Find the MTD devices of res by its name in /proc/mtd. The character
     * device /dev/mtd/mtd\<n\> is preferred, otherwise /dev/mtd\<n\> is used
     * and created, if it is missing.
     *
     * @param[out] charDevice   MTD character device
     * @param[out] blockDevice  MTD block device (/dev/block/mtdblock\<n\>)
     *
     * @return If successful, it returns true otherwise false.
     */
    static bool findResMtd(std::string& charDevice, std::string& blockDevice);

    /**
     * Get the state of res from the mounted /res.
     *
     * @return DeviceText::RES_STOCK, DeviceText::RES_PIXELIX or DeviceText::RES_UNKNOWN
     */
    static const char* readResState();

private:

    DeviceInfo();
    ~DeviceInfo();
    DeviceInfo(const DeviceInfo& info);
    DeviceInfo& operator=(const DeviceInfo& info);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* DEVICE_INFO_H */

/** @} */
