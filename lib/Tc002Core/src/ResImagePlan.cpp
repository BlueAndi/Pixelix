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
 * @file   ResImagePlan.cpp
 * @brief  Plan and check of the rebuilt res image: pseudo files and mksquashfs arguments
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "ResImagePlan.h"
#include "JobSequence.h"

#include <stddef.h>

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

static bool        resImagePlanIsDigits(const std::string& text);
static std::string resImagePlanOctal(uint32_t value);
static std::string resImagePlanBaseName(const std::string& path);
static bool        resImagePlanAddFile(const std::map<std::string, ListingEntry>& entries, const char* entry, const char* stockEntry, const std::string& staged, std::vector<std::string>& args);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/**
 * Options of mksquashfs, sized for the 36 MB RAM of the TC002 (4M is the
 * smallest -mem), see _MKSQUASHFS_OPTIONS of scripts/tc002_install.py.
 */
static const char* const MKSQUASHFS_OPTIONS[] = { "-comp", "xz", "-b", "128K", "-noappend", "-processors", "1", "-mem", "4M", "-no-progress" };

/** Entries, which the rebuilt image must contain. */
static const char* const REQUIRED_ENTRIES[]   = { ResRules::STOCK_LIB_ENTRY, ResRules::BOOT_LIB_ENTRY, ResRules::FALLBACK_CFG_ENTRY };

/** Upper bound of the octal digits of a mode. */
static const size_t MAX_OCTAL_DIGITS          = 12U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

bool ResImagePlan::pseudoFile(const std::string& entry, const ListingEntry& stock, const std::string& staged, std::string& out)
{
    bool         isSuccessful = false;
    uint32_t     mode         = 0U;
    const size_t slash        = stock.owner.find('/');

    if ((false == ResRules::parseLsMode(stock.mode, mode)) || (std::string::npos == slash))
    {
        /* Unknown permissions or owner. */
    }
    else
    {
        const std::string uid = stock.owner.substr(0U, slash);
        const std::string gid = stock.owner.substr(slash + 1U);

        if ((true == resImagePlanIsDigits(uid)) && (true == resImagePlanIsDigits(gid)))
        {
            out          = entry + " f " + resImagePlanOctal(mode) + " " + uid + " " + gid + " cat " + staged;
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

const char* ResImagePlan::plan(const std::map<std::string, ListingEntry>& entries, const std::string& cfgText, uint32_t mkfsTime, const ImagePaths& paths, ImagePlan& out)
{
    const char*       error   = JobSequence::ERROR_UNKNOWN_RES;
    const InstallKind kind    = ResRules::installKind(entries, cfgText);
    const bool        isFresh = (InstallKind::Fresh == kind);
    ImagePlan         result;
    StagedFile        cfg;
    StagedFile        fallback;

    cfg.path         = paths.stageDir + "/" + resImagePlanBaseName(ResRules::CFG_ENTRY);
    fallback.path    = paths.stageDir + "/" + resImagePlanBaseName(ResRules::FALLBACK_CFG_ENTRY);
    fallback.content = cfgText;
    result.kind      = kind;
    result.args.push_back(SOURCE_DIR);
    result.args.push_back(paths.imagePath);

    for (size_t idx = 0U; idx < (sizeof(MKSQUASHFS_OPTIONS) / sizeof(MKSQUASHFS_OPTIONS[0U])); ++idx)
    {
        result.args.push_back(MKSQUASHFS_OPTIONS[idx]);
    }

    if (InstallKind::Unknown == kind)
    {
        /* res is neither stock nor a Pixelix installation. */
    }
    else if (false == ResRules::patchEasyUiCfg(cfgText, ResRules::BOOT_LIB_PATH, cfg.content))
    {
        /* EasyUI.cfg has no single startup library. */
    }
    else if (false == resImagePlanAddFile(entries, ResRules::CFG_ENTRY, ResRules::CFG_ENTRY, cfg.path, result.args))
    {
        /* Unknown permissions of the stock EasyUI.cfg. */
    }
    else if ((true == isFresh) && (false == resImagePlanAddFile(entries, ResRules::FALLBACK_CFG_ENTRY, ResRules::CFG_ENTRY, fallback.path, result.args)))
    {
        /* Unknown permissions of the stock EasyUI.cfg. */
    }
    else if (false == resImagePlanAddFile(entries, ResRules::BOOT_LIB_ENTRY, ResRules::STOCK_LIB_ENTRY, paths.bootLibPath, result.args))
    {
        /* The stock library is missing or its permissions are unknown. */
    }
    else
    {
        result.staged.push_back(cfg);

        if (true == isFresh)
        {
            result.staged.push_back(fallback);
        }
        else
        {
            result.args.push_back("-mkfs-time");
            result.args.push_back(std::to_string(mkfsTime));
        }

        result.args.push_back("-e");
        result.args.push_back(ResRules::CFG_ENTRY);

        if (entries.end() != entries.find(ResRules::BOOT_LIB_ENTRY))
        {
            result.args.push_back(ResRules::BOOT_LIB_ENTRY);
        }

        out   = result;
        error = nullptr;
    }

    return error;
}

const char* ResImagePlan::checkImage(const std::map<std::string, ListingEntry>& oldEntries, const std::map<std::string, ListingEntry>& newEntries, uint64_t size, std::string& message)
{
    const char* error = nullptr;
    std::string missing;

    for (size_t idx = 0U; idx < (sizeof(REQUIRED_ENTRIES) / sizeof(REQUIRED_ENTRIES[0U])); ++idx)
    {
        if (newEntries.end() == newEntries.find(REQUIRED_ENTRIES[idx]))
        {
            missing += (true == missing.empty()) ? "" : ", ";
            missing += REQUIRED_ENTRIES[idx];
        }
    }

    if (ResRules::RES_SIZE < size)
    {
        error   = JobSequence::ERROR_IMAGE_TOO_LARGE;
        message = "The new image has " + std::to_string(size) + " bytes, at most " + std::to_string(ResRules::RES_SIZE) + " fit.";
    }
    else if (false == missing.empty())
    {
        error   = JobSequence::ERROR_IMAGE_CHECK;
        message = "The new image lacks " + missing + ".";
    }
    else
    {
        const std::vector<std::string> problems = ResRules::compareListings(oldEntries, newEntries);

        if (false == problems.empty())
        {
            error   = JobSequence::ERROR_IMAGE_CHECK;
            message = "The new image is not fine:";

            for (size_t idx = 0U; idx < problems.size(); ++idx)
            {
                message += ((0U == idx) ? " " : "; ") + problems[idx];
            }
        }
    }

    return error;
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
 * Does a text consist of decimal digits only?
 *
 * @param[in] text  Text
 *
 * @return If it is not empty and has only digits, it returns true otherwise false.
 */
static bool resImagePlanIsDigits(const std::string& text)
{
    bool isDigits = (false == text.empty());

    for (size_t idx = 0U; (idx < text.size()) && (true == isDigits); ++idx)
    {
        isDigits = ('0' <= text[idx]) && ('9' >= text[idx]);
    }

    return isDigits;
}

/**
 * Format a value in octal without leading zero, like the "o" format of Python.
 *
 * @param[in] value Value
 *
 * @return Octal digits
 */
static std::string resImagePlanOctal(uint32_t value)
{
    const uint32_t OCTAL_BASE = 8U;
    std::string    digits;
    uint32_t       rest = value;

    /* Bounded by the digits of a 32 bit value. */
    do
    {
        digits.insert(digits.begin(), static_cast<char>('0' + static_cast<char>(rest % OCTAL_BASE)));
        rest /= OCTAL_BASE;
    }
    while ((0U < rest) && (MAX_OCTAL_DIGITS > digits.size()));

    return digits;
}

/**
 * Get the file name of a path.
 *
 * @param[in] path  Path
 *
 * @return File name
 */
static std::string resImagePlanBaseName(const std::string& path)
{
    const size_t slash = path.rfind('/');

    return (std::string::npos == slash) ? path : path.substr(slash + 1U);
}

/**
 * Add the pseudo file option of a file, which takes the permissions and
 * owner of a stock entry.
 *
 * @param[in]      entries      Listing of the current res
 * @param[in]      entry        Path of the file in the new image
 * @param[in]      stockEntry   Path of the stock file in the current res
 * @param[in]      staged       File on the device with the content
 * @param[in, out] args         Arguments of mksquashfs
 *
 * @return If the stock entry exists with known permissions, it returns true otherwise false.
 */
static bool resImagePlanAddFile(const std::map<std::string, ListingEntry>& entries, const char* entry, const char* stockEntry, const std::string& staged, std::vector<std::string>& args)
{
    bool                                                      isAdded = false;
    const std::map<std::string, ListingEntry>::const_iterator stock   = entries.find(stockEntry);
    std::string                                               definition;

    if ((entries.end() != stock) && (true == ResImagePlan::pseudoFile(entry, stock->second, staged, definition)))
    {
        args.push_back("-p");
        args.push_back(definition);
        isAdded = true;
    }

    return isAdded;
}
