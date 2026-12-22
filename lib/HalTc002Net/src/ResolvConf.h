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
 * @file   ResolvConf.h
 * @brief  DNS resolver configuration
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef RESOLV_CONF_H
#define RESOLV_CONF_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Configures the DNS server of the C library resolver, which reads
 * /etc/resolv.conf on each lookup. If /etc/resolv.conf is not writeable
 * (read-only root filesystem; unverified on a device), a file in /tmp/pixelix
 * is bind-mounted over it once. It is used by one thread only.
 */
class ResolvConf
{
public:

    /** Resolver configuration file of the C library. */
    static constexpr const char* SYSTEM_PATH  = "/etc/resolv.conf";

    /** Writeable directory for the replacement file. */
    static constexpr const char* RUNTIME_DIR  = "/tmp/pixelix";

    /** Replacement file, which is bind-mounted over the system file. */
    static constexpr const char* RUNTIME_PATH = "/tmp/pixelix/resolv.conf";

    /**
     * Set the DNS server.
     *
     * @param[in] dnsIp DNS server IPv4 address in host byte order, must not be 0.
     *
     * @return If successful, it will return true otherwise false.
     */
    static bool apply(uint32_t dnsIp);

private:

    /** Is the replacement file bind-mounted over the system file by this process? */
    static bool m_isBindMounted;

    ResolvConf();
    ~ResolvConf();
    ResolvConf(const ResolvConf& conf);
    ResolvConf& operator=(const ResolvConf& conf);

    /**
     * Replace the content of a file.
     *
     * @param[in] path      File path
     * @param[in] content   Null-terminated content
     *
     * @return 0 if successful, otherwise the errno value.
     */
    static int writeFile(const char* path, const char* content);

    /**
     * Write the replacement file and bind-mount it over the system file.
     *
     * @param[in] content   Null-terminated content
     *
     * @return If successful, it will return true otherwise false.
     */
    static bool applyByBindMount(const char* content);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* RESOLV_CONF_H */

/** @} */
