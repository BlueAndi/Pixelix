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
 * @file   ResRules.h
 * @brief  Rules of the res partition: EasyUI.cfg, squashfs listing and superblock
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef RES_RULES_H
#define RES_RULES_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stddef.h>
#include <stdint.h>
#include <map>
#include <string>
#include <vector>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/** An entry of a squashfs listing ("unsquashfs -lln"). */
struct ListingEntry
{
    std::string mode;  /**< Permission string, e.g. -rwxrwx--- */
    std::string owner; /**< Owner as uid/gid, e.g. 1000/1000 */
    uint64_t    size;  /**< Size in byte, 0 for a device node */

    /**
     * Constructs an empty entry.
     */
    ListingEntry() :
        mode(),
        owner(),
        size(0U)
    {
    }

    /**
     * Constructs an entry.
     *
     * @param[in] entryMode     Permission string
     * @param[in] entryOwner    Owner as uid/gid
     * @param[in] entrySize     Size in byte
     */
    ListingEntry(const std::string& entryMode, const std::string& entryOwner, uint64_t entrySize) :
        mode(entryMode),
        owner(entryOwner),
        size(entrySize)
    {
    }
};

/** Fields of a squashfs superblock. */
struct SquashfsInfo
{
    uint64_t bytesUsed; /**< Used bytes of the image */
    uint32_t mkfsTime;  /**< Creation time of the image */

    /**
     * Constructs the fields with 0.
     */
    SquashfsInfo() :
        bytesUsed(0U),
        mkfsTime(0U)
    {
    }

    /**
     * Size of the image file, which mksquashfs writes (padded to 4 KiB).
     *
     * @return Size in byte
     */
    uint64_t imageSize() const;
};

/** Kind of an install, decided by the current res. */
enum class InstallKind
{
    Fresh,     /**< Stock res: the stock EasyUI.cfg becomes EasyUI-ulanzi.cfg. */
    Reinstall, /**< Pixelix is installed: EasyUI-ulanzi.cfg of res is kept. */
    Unknown    /**< res is neither stock nor a Pixelix installation. */
};

/**
 * Rules of the res partition (mtd3), a read-only squashfs, which holds the
 * stock app and its configuration EasyUI.cfg. It contains no I/O.
 * It replaces the res rules of the milestone 3 install script.
 */
class ResRules
{
public:

    /** Size of the res partition in byte. */
    static constexpr size_t RES_SIZE                = 8388608U;

    /** Startup library of the stock app, as named in EasyUI.cfg. */
    static constexpr const char* STOCK_LIB_PATH     = "/res/lib/libzkgui.so";

    /** Bootstrap library, as named in EasyUI.cfg. */
    static constexpr const char* BOOT_LIB_PATH      = "/res/lib/libpixelix-boot.so";

    /** Path of EasyUI.cfg inside res. */
    static constexpr const char* CFG_ENTRY          = "etc/EasyUI.cfg";

    /** Path of the fallback configuration inside res. */
    static constexpr const char* FALLBACK_CFG_ENTRY = "etc/EasyUI-ulanzi.cfg";

    /** Path of the stock library inside res. */
    static constexpr const char* STOCK_LIB_ENTRY    = "lib/libzkgui.so";

    /** Path of the bootstrap library inside res. */
    static constexpr const char* BOOT_LIB_ENTRY     = "lib/libpixelix-boot.so";

    /** Owner of the stock files in res, as listed by unsquashfs. */
    static constexpr const char* STOCK_OWNER        = "1000/1000";

    /**
     * Set the startup library in the content of EasyUI.cfg.
     * Only the value of "startupLibPath" changes, all other bytes stay as they are.
     *
     * @param[in]  text     Content of EasyUI.cfg
     * @param[in]  libPath  New startup library
     * @param[out] out      Changed content, only written on success
     *
     * @return If the key exists exactly once, it returns true otherwise false.
     */
    static bool patchEasyUiCfg(const std::string& text, const std::string& libPath, std::string& out);

    /**
     * Decide if EasyUI.cfg starts the stock app.
     *
     * @param[in] text  Content of EasyUI.cfg
     *
     * @return If "startupLibPath" exists once and is the stock library, it returns true otherwise false.
     */
    static bool isPristineCfg(const std::string& text);

    /**
     * Parse the output of "unsquashfs -lln".
     *
     * @param[in] text  Output of unsquashfs
     *
     * @return Path relative to the image root (empty for the root) to entry
     */
    static std::map<std::string, ListingEntry> parseListing(const std::string& text);

    /**
     * Check the rebuilt image against the current one.
     * Every entry of the current image must still exist with the same mode and
     * owner. The new image may only add the bootstrap library and the fallback
     * configuration, owned like the stock files.
     *
     * @param[in] oldEntries    Listing of the current res
     * @param[in] newEntries    Listing of the rebuilt image
     *
     * @return Problems, empty if the image is fine
     */
    static std::vector<std::string> compareListings(const std::map<std::string, ListingEntry>& oldEntries, const std::map<std::string, ListingEntry>& newEntries);

    /**
     * Get the permission bits from a line of "ls -l".
     *
     * @param[in]  line Output line of ls
     * @param[out] mode Permission bits (without setuid, setgid, sticky), only written on success
     *
     * @return If the line starts with a permission string, it returns true otherwise false.
     */
    static bool parseLsMode(const std::string& line, uint32_t& mode);

    /**
     * Get the size of a file from a line of "ls -l".
     *
     * @param[in]  line Output line of ls
     * @param[out] size Size in byte, only written on success
     *
     * @return If the line holds a size, it returns true otherwise false.
     */
    static bool parseLsSize(const std::string& line, uint64_t& size);

    /**
     * Read the superblock of a squashfs image.
     *
     * @param[in]  data Image or partition content
     * @param[in]  size Size of the content in byte
     * @param[out] out  Superblock fields, only written on success
     *
     * @return If it is a squashfs, it returns true otherwise false.
     */
    static bool squashfsInfo(const uint8_t* data, size_t size, SquashfsInfo& out);

    /**
     * Decide the kind of the install from the current res. A res with the
     * fallback configuration is a reinstall, otherwise a res whose EasyUI.cfg
     * starts the stock app is a fresh install.
     *
     * @param[in] entries   Listing of the current res
     * @param[in] cfgText   Content of EasyUI.cfg of the current res
     *
     * @return Kind of the install
     */
    static InstallKind installKind(const std::map<std::string, ListingEntry>& entries, const std::string& cfgText);

private:

    ResRules();
    ~ResRules();
    ResRules(const ResRules& rules);
    ResRules& operator=(const ResRules& rules);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* RES_RULES_H */

/** @} */
