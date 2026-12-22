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
 * @file   DeviceText.h
 * @brief  Parsers of the device texts, which the jobs read
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef DEVICE_TEXT_H
#define DEVICE_TEXT_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stddef.h>
#include <stdint.h>
#include <string>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Parsers of the texts, which the device jobs read from /proc, /sys and res.
 * It contains no I/O.
 */
class DeviceText
{
public:

    /** res holds the stock app. */
    static constexpr const char* RES_STOCK   = "stock";

    /** res holds the Pixelix bootstrap. */
    static constexpr const char* RES_PIXELIX = "pixelix";

    /** res is neither stock nor Pixelix. */
    static constexpr const char* RES_UNKNOWN = "unknown";

    /**
     * Get MemAvailable of /proc/meminfo.
     *
     * @param[in]  meminfo  Content of /proc/meminfo
     * @param[out] kib      MemAvailable in KiB, only written on success
     *
     * @return If the value was found, it returns true otherwise false.
     */
    static bool parseMemAvailableKib(const std::string& meminfo, uint64_t& kib);

    /**
     * Get the index of a MTD partition from /proc/mtd, e.g. 3 for the line
     * mtd3: 00800000 00010000 "res".
     *
     * @param[in]  procMtd  Content of /proc/mtd
     * @param[in]  name     Name of the partition without quotes
     * @param[out] index    Index of the partition, only written on success
     *
     * @return If the partition was found, it returns true otherwise false.
     */
    static bool parseMtdIndex(const std::string& procMtd, const std::string& name, uint32_t& index);

    /**
     * Check a MAC address (e.g. of /sys/class/net/wlan0/address): white space
     * around it is removed, it is converted to lower case and must have the
     * form xx:xx:xx:xx:xx:xx with hex digits.
     *
     * @param[in]  text Text
     * @param[out] mac  MAC address in lower case, only written on success
     *
     * @return If it is a MAC address, it returns true otherwise false.
     */
    static bool normalizeMac(const std::string& text, std::string& mac);

    /**
     * Is a command line one of a Pixelix instance (started by the developer
     * run script or by the supervisor)?
     *
     * @param[in] cmdline   Content of /proc/\<pid\>/cmdline, arguments separated by NUL
     *
     * @return If it is Pixelix, it returns true otherwise false.
     */
    static bool isPixelixCommandLine(const std::string& cmdline);

    /**
     * Decide the state of res: stock if EasyUI.cfg starts the stock app and
     * there is no bootstrap library, Pixelix if the bootstrap library and the
     * fallback configuration exist, otherwise unknown.
     *
     * @param[in] cfgText           Content of EasyUI.cfg of res
     * @param[in] hasBootLib        Does res hold the bootstrap library?
     * @param[in] hasFallbackCfg    Does res hold the fallback configuration?
     *
     * @return RES_STOCK, RES_PIXELIX or RES_UNKNOWN
     */
    static const char* resState(const std::string& cfgText, bool hasBootLib, bool hasFallbackCfg);

    /**
     * Remove white space (space, tab, CR, LF) on both sides.
     *
     * @param[in] text  Text
     *
     * @return Trimmed text
     */
    static std::string trim(const std::string& text);

    /**
     * Check a Pixelix version text (e.g. of a version file): white space
     * around it is removed, it must not be empty, must not be longer than
     * MAX_VERSION_LENGTH and may contain only letters, digits and the
     * characters . _ : + -, e.g. v9.0.0:b.
     *
     * @param[in]  text     Text
     * @param[out] version  Version, only written on success
     *
     * @return If it is a version, it returns true otherwise false.
     */
    static bool normalizeVersion(const std::string& text, std::string& version);

    /** Maximum length of a version text in characters. */
    static constexpr size_t MAX_VERSION_LENGTH = 64U;

private:

    DeviceText();
    ~DeviceText();
    DeviceText(const DeviceText& text);
    DeviceText& operator=(const DeviceText& text);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* DEVICE_TEXT_H */

/** @} */
