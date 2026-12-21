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
 * @file   ResRules.cpp
 * @brief  Rules of the res partition: EasyUI.cfg, squashfs listing and superblock
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "ResRules.h"

#include <string.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/** Position of the value of "startupLibPath" in EasyUI.cfg. */
typedef struct
{
    size_t count; /**< Number of occurrences of the key */
    size_t start; /**< Start of the value of the first occurrence */
    size_t end;   /**< End (exclusive) of the value of the first occurrence */
} CfgLibValue;

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static bool                     resRulesIsSpace(char value);
static bool                     resRulesIsDigit(char value);
static bool                     resRulesIsOneOf(char value, const char* chars);
static CfgLibValue              resRulesFindCfgLib(const std::string& text);
static bool                     resRulesTakeChar(const std::string& text, size_t& idx, char expected);
static bool                     resRulesTakeDigits(const std::string& text, size_t& idx, size_t count);
static bool                     resRulesTakeSpace(const std::string& text, size_t& idx);
static bool                     resRulesTakeNonSpace(const std::string& text, size_t& idx);
static bool                     resRulesTakeSize(const std::string& text, size_t& idx);
static bool                     resRulesTakeDate(const std::string& text, size_t& idx);
static bool                     resRulesMatchListingLine(const std::string& line, ListingEntry& entry, std::string& path);
static bool                     resRulesIsLsMode(const std::string& token);
static bool                     resRulesParseUint64(const std::string& text, uint64_t& value);
static std::vector<std::string> resRulesSplitLines(const std::string& text);
static std::vector<std::string> resRulesSplitTokens(const std::string& text);
static std::string              resRulesRstrip(const std::string& text);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Key of the startup library in EasyUI.cfg, with its quotes. */
static const char* const CFG_LIB_KEY         = "\"startupLibPath\"";

/** Squashfs images are padded to this size. */
static const uint64_t SQUASHFS_PADDING       = 4096U;

/** Minimum size of a squashfs superblock. */
static const size_t SQUASHFS_SUPERBLOCK_SIZE = 96U;

/** Offset of the creation time in the squashfs superblock. */
static const size_t SQUASHFS_MKFS_TIME_OFS   = 8U;

/** Offset of the used bytes in the squashfs superblock. */
static const size_t SQUASHFS_BYTES_USED_OFS  = 40U;

/** Length of a permission string. */
static const size_t MODE_LENGTH              = 10U;

/** Index of the size token in a line of "ls -l". */
static const size_t LS_SIZE_TOKEN            = 4U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

uint64_t SquashfsInfo::imageSize() const
{
    uint64_t blocks = bytesUsed / SQUASHFS_PADDING;

    if (0U != (bytesUsed % SQUASHFS_PADDING))
    {
        ++blocks;
    }

    return blocks * SQUASHFS_PADDING;
}

bool ResRules::patchEasyUiCfg(const std::string& text, const std::string& libPath, std::string& out)
{
    bool              isSuccessful = false;
    const CfgLibValue value        = resRulesFindCfgLib(text);

    if (1U == value.count)
    {
        out          = text.substr(0U, value.start) + libPath + text.substr(value.end);
        isSuccessful = true;
    }

    return isSuccessful;
}

bool ResRules::isPristineCfg(const std::string& text)
{
    bool              isPristine = false;
    const CfgLibValue value      = resRulesFindCfgLib(text);

    if (1U == value.count)
    {
        isPristine = (0 == text.compare(value.start, value.end - value.start, STOCK_LIB_PATH));
    }

    return isPristine;
}

std::map<std::string, ListingEntry> ResRules::parseListing(const std::string& text)
{
    std::map<std::string, ListingEntry> entries;
    const std::vector<std::string>      lines = resRulesSplitLines(text);

    for (const std::string& line : lines)
    {
        ListingEntry entry;
        std::string  path;

        if (true == resRulesMatchListingLine(resRulesRstrip(line), entry, path))
        {
            size_t separator = std::string::npos;

            if ('l' == entry.mode[0U])
            {
                separator = path.find(" -> ");

                if (std::string::npos != separator)
                {
                    path = path.substr(0U, separator);
                }
            }

            separator = path.find('/');

            if (std::string::npos == separator)
            {
                entries[""] = entry;
            }
            else
            {
                entries[path.substr(separator + 1U)] = entry;
            }
        }
    }

    return entries;
}

std::vector<std::string> ResRules::compareListings(const std::map<std::string, ListingEntry>& oldEntries, const std::map<std::string, ListingEntry>& newEntries)
{
    std::vector<std::string> problems;

    for (const auto& oldPair : oldEntries)
    {
        const std::string   name  = (true == oldPair.first.empty()) ? std::string("/") : oldPair.first;
        const auto          other = newEntries.find(oldPair.first);
        const ListingEntry& entry = oldPair.second;

        if (newEntries.end() == other)
        {
            problems.push_back(name + " is missing");
        }
        else if ((other->second.mode != entry.mode) || (other->second.owner != entry.owner))
        {
            problems.push_back(name + " changed from " + entry.mode + " " + entry.owner + " to " + other->second.mode + " " + other->second.owner);
        }
        else
        {
            /* Unchanged. */
        }
    }

    for (const auto& newPair : newEntries)
    {
        const std::string& path    = newPair.first;
        const bool         isAdded = (FALLBACK_CFG_ENTRY == path) || (BOOT_LIB_ENTRY == path);

        if (oldEntries.end() != oldEntries.find(path))
        {
            /* Checked above. */
        }
        else if (false == isAdded)
        {
            problems.push_back(path + " is unexpected");
        }
        else if (STOCK_OWNER != newPair.second.owner)
        {
            problems.push_back(path + " is owned by " + newPair.second.owner + " instead of " + STOCK_OWNER);
        }
        else
        {
            /* Added as expected. */
        }
    }

    return problems;
}

bool ResRules::parseLsMode(const std::string& line, uint32_t& mode)
{
    bool                           isSuccessful = false;
    const std::vector<std::string> tokens       = resRulesSplitTokens(line);

    if ((false == tokens.empty()) && (true == resRulesIsLsMode(tokens[0U])))
    {
        uint32_t bits = 0U;

        for (size_t idx = 1U; idx < MODE_LENGTH; ++idx)
        {
            bits = (bits << 1U) | ((true == resRulesIsOneOf(tokens[0U][idx], "rwxst")) ? 1U : 0U);
        }

        mode         = bits;
        isSuccessful = true;
    }

    return isSuccessful;
}

bool ResRules::parseLsSize(const std::string& line, uint64_t& size)
{
    bool                           isSuccessful = false;
    const std::vector<std::string> tokens       = resRulesSplitTokens(line);

    if ((LS_SIZE_TOKEN < tokens.size()) && (true == resRulesIsLsMode(tokens[0U])))
    {
        uint64_t value = 0U;

        if (true == resRulesParseUint64(tokens[LS_SIZE_TOKEN], value))
        {
            size         = value;
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

bool ResRules::squashfsInfo(const uint8_t* data, size_t size, SquashfsInfo& out)
{
    bool isSquashfs = false;

    if ((nullptr != data) && (SQUASHFS_SUPERBLOCK_SIZE <= size) && (0 == memcmp(data, "hsqs", 4U)))
    {
        uint32_t mkfsTime  = 0U;
        uint64_t bytesUsed = 0U;

        for (size_t idx = 0U; idx < sizeof(mkfsTime); ++idx)
        {
            mkfsTime |= static_cast<uint32_t>(data[SQUASHFS_MKFS_TIME_OFS + idx]) << (8U * idx);
        }

        for (size_t idx = 0U; idx < sizeof(bytesUsed); ++idx)
        {
            bytesUsed |= static_cast<uint64_t>(data[SQUASHFS_BYTES_USED_OFS + idx]) << (8U * idx);
        }

        if ((SQUASHFS_SUPERBLOCK_SIZE <= bytesUsed) && (static_cast<uint64_t>(size) >= bytesUsed))
        {
            out.bytesUsed = bytesUsed;
            out.mkfsTime  = mkfsTime;
            isSquashfs    = true;
        }
    }

    return isSquashfs;
}

InstallKind ResRules::installKind(const std::map<std::string, ListingEntry>& entries, const std::string& cfgText)
{
    InstallKind kind = InstallKind::Unknown;

    if (entries.end() != entries.find(FALLBACK_CFG_ENTRY))
    {
        kind = InstallKind::Reinstall;
    }
    else if (true == isPristineCfg(cfgText))
    {
        kind = InstallKind::Fresh;
    }
    else
    {
        /* Neither stock nor a Pixelix installation. */
    }

    return kind;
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
 * Is the character white space like \\s of a Python regular expression (ASCII part)?
 *
 * @param[in] value Character
 *
 * @return If white space, it returns true otherwise false.
 */
static bool resRulesIsSpace(char value)
{
    const unsigned char code = static_cast<unsigned char>(value);

    return ((' ' == value) || (('\t' <= value) && ('\r' >= value)) || ((0x1CU <= code) && (0x1FU >= code)));
}

/**
 * Is the character an ASCII digit?
 *
 * @param[in] value Character
 *
 * @return If digit, it returns true otherwise false.
 */
static bool resRulesIsDigit(char value)
{
    return (('0' <= value) && ('9' >= value));
}

/**
 * Is the character one of the given characters?
 *
 * @param[in] value Character
 * @param[in] chars Allowed characters
 *
 * @return If it is one of them, it returns true otherwise false.
 */
static bool resRulesIsOneOf(char value, const char* chars)
{
    return (('\0' != value) && (nullptr != strchr(chars, value)));
}

/**
 * Find the value of "startupLibPath" in EasyUI.cfg, like the Python pattern
 * ("startupLibPath"\\s*:\\s*")([^"]*)(") with finditer.
 *
 * @param[in] text  Content of EasyUI.cfg
 *
 * @return Number of occurrences and position of the first value
 */
static CfgLibValue resRulesFindCfgLib(const std::string& text)
{
    CfgLibValue  value  = { 0U, 0U, 0U };
    const size_t keyLen = strlen(CFG_LIB_KEY);
    size_t       pos    = text.find(CFG_LIB_KEY);

    while (std::string::npos != pos)
    {
        size_t idx         = pos + keyLen;
        size_t next        = pos + 1U;
        bool   isValueNext = false;

        (void)resRulesTakeSpace(text, idx);
        isValueNext = resRulesTakeChar(text, idx, ':');

        if (true == isValueNext)
        {
            (void)resRulesTakeSpace(text, idx);
            isValueNext = resRulesTakeChar(text, idx, '"');
        }

        if (true == isValueNext)
        {
            const size_t end = text.find('"', idx);

            if (std::string::npos != end)
            {
                if (0U == value.count)
                {
                    value.start = idx;
                    value.end   = end;
                }

                ++value.count;
                next = end + 1U;
            }
        }

        pos = text.find(CFG_LIB_KEY, next);
    }

    return value;
}

/**
 * Take one expected character.
 *
 * @param[in]     text      Text
 * @param[in,out] idx       Position, advanced on success
 * @param[in]     expected  Expected character
 *
 * @return If the character is at the position, it returns true otherwise false.
 */
static bool resRulesTakeChar(const std::string& text, size_t& idx, char expected)
{
    bool isTaken = false;

    if ((text.size() > idx) && (expected == text[idx]))
    {
        ++idx;
        isTaken = true;
    }

    return isTaken;
}

/**
 * Take digits.
 *
 * @param[in]     text  Text
 * @param[in,out] idx   Position, advanced on success
 * @param[in]     count Exact number of digits or 0 for at least one (greedy)
 *
 * @return If the digits are at the position, it returns true otherwise false.
 */
static bool resRulesTakeDigits(const std::string& text, size_t& idx, size_t count)
{
    size_t end = idx;
    bool   isTaken;

    while ((text.size() > end) && (true == resRulesIsDigit(text[end])) && ((0U == count) || ((end - idx) < count)))
    {
        ++end;
    }

    if (0U == count)
    {
        isTaken = (end > idx);
    }
    else
    {
        isTaken = ((end - idx) == count);
    }

    if (true == isTaken)
    {
        idx = end;
    }

    return isTaken;
}

/**
 * Take white space (greedy).
 *
 * @param[in]     text  Text
 * @param[in,out] idx   Position, advanced over the white space
 *
 * @return If at least one white space was taken, it returns true otherwise false.
 */
static bool resRulesTakeSpace(const std::string& text, size_t& idx)
{
    const size_t start = idx;

    while ((text.size() > idx) && (true == resRulesIsSpace(text[idx])))
    {
        ++idx;
    }

    return (idx > start);
}

/**
 * Take non white space (greedy).
 *
 * @param[in]     text  Text
 * @param[in,out] idx   Position, advanced over the non white space
 *
 * @return If at least one character was taken, it returns true otherwise false.
 */
static bool resRulesTakeNonSpace(const std::string& text, size_t& idx)
{
    const size_t start = idx;

    while ((text.size() > idx) && (false == resRulesIsSpace(text[idx])))
    {
        ++idx;
    }

    return (idx > start);
}

/**
 * Take the size of a listing line: \\d+ or \\d+,\\s*\\d+ (major, minor of a device node).
 *
 * @param[in]     text  Text
 * @param[in,out] idx   Position, advanced on success
 *
 * @return If a size is at the position, it returns true otherwise false.
 */
static bool resRulesTakeSize(const std::string& text, size_t& idx)
{
    size_t pos      = idx;
    bool   isTaken  = resRulesTakeDigits(text, pos, 0U);
    bool   isDevice = false;

    if (true == isTaken)
    {
        isDevice = resRulesTakeChar(text, pos, ',');
    }

    if (true == isDevice)
    {
        (void)resRulesTakeSpace(text, pos);
        isTaken = resRulesTakeDigits(text, pos, 0U);
    }

    if (true == isTaken)
    {
        idx = pos;
    }

    return isTaken;
}

/**
 * Take the date of a listing line and the following space:
 * \\d{4}-\\d{2}-\\d{2} \\d{2}:\\d{2}(?::\\d{2})? followed by one space.
 *
 * @param[in]     text  Text
 * @param[in,out] idx   Position, advanced on success
 *
 * @return If a date is at the position, it returns true otherwise false.
 */
static bool resRulesTakeDate(const std::string& text, size_t& idx)
{
    size_t pos     = idx;
    bool   isTaken = resRulesTakeDigits(text, pos, 4U) && resRulesTakeChar(text, pos, '-') &&
                   resRulesTakeDigits(text, pos, 2U) && resRulesTakeChar(text, pos, '-') &&
                   resRulesTakeDigits(text, pos, 2U) && resRulesTakeChar(text, pos, ' ') &&
                   resRulesTakeDigits(text, pos, 2U) && resRulesTakeChar(text, pos, ':') &&
                   resRulesTakeDigits(text, pos, 2U);

    if (true == isTaken)
    {
        size_t     withSeconds = pos;
        const bool hasSeconds  = resRulesTakeChar(text, withSeconds, ':') && resRulesTakeDigits(text, withSeconds, 2U) &&
                                resRulesTakeChar(text, withSeconds, ' ');

        if (true == hasSeconds)
        {
            pos = withSeconds;
        }
        else
        {
            isTaken = resRulesTakeChar(text, pos, ' ');
        }
    }

    if (true == isTaken)
    {
        idx = pos;
    }

    return isTaken;
}

/**
 * Match a line of "unsquashfs -lln" like the Python pattern
 * ^([-dlcbps][-rwxsStT]{9}) (\\S+)\\s+(\\d+|\\d+,\\s*\\d+)\\s+\\d{4}-\\d{2}-\\d{2} \\d{2}:\\d{2}(?::\\d{2})? (.+)$
 *
 * @param[in]  line     Line without line feed and trailing white space
 * @param[out] entry    Mode, owner and size (0 if it is no plain number)
 * @param[out] path     Path as listed
 *
 * @return If the line matches, it returns true otherwise false.
 */
static bool resRulesMatchListingLine(const std::string& line, ListingEntry& entry, std::string& path)
{
    bool   isMatch = (MODE_LENGTH < line.size()) && (true == resRulesIsOneOf(line[0U], "-dlcbps")) && (' ' == line[MODE_LENGTH]);
    size_t idx     = 1U;

    while ((true == isMatch) && (MODE_LENGTH > idx))
    {
        isMatch = resRulesIsOneOf(line[idx], "-rwxsStT");
        ++idx;
    }

    if (true == isMatch)
    {
        const size_t ownerStart = MODE_LENGTH + 1U;
        size_t       sizeStart  = 0U;
        size_t       sizeEnd    = 0U;

        idx                     = ownerStart;
        isMatch                 = resRulesTakeNonSpace(line, idx);

        if (true == isMatch)
        {
            entry.mode  = line.substr(0U, MODE_LENGTH);
            entry.owner = line.substr(ownerStart, idx - ownerStart);
            isMatch     = resRulesTakeSpace(line, idx);
            sizeStart   = idx;
        }

        if (true == isMatch)
        {
            isMatch = resRulesTakeSize(line, idx);
            sizeEnd = idx;
        }

        if (true == isMatch)
        {
            isMatch = resRulesTakeSpace(line, idx) && resRulesTakeDate(line, idx) && (line.size() > idx);
        }

        if (true == isMatch)
        {
            uint64_t size = 0U;

            if (false == resRulesParseUint64(line.substr(sizeStart, sizeEnd - sizeStart), size))
            {
                /* Major and minor of a device node. */
                size = 0U;
            }

            entry.size = size;
            path       = line.substr(idx);
        }
    }

    return isMatch;
}

/**
 * Is the token a permission string of ls:
 * ^[-dlcbps][-r][-w][-xsS][-r][-w][-xsS][-r][-w][-xtT]$
 *
 * @param[in] token Token
 *
 * @return If it is a permission string, it returns true otherwise false.
 */
static bool resRulesIsLsMode(const std::string& token)
{
    static const char* const ALLOWED[MODE_LENGTH] = { "-dlcbps", "-r", "-w", "-xsS", "-r", "-w", "-xsS", "-r", "-w", "-xtT" };
    bool                     isMode               = (MODE_LENGTH == token.size());
    size_t                   idx                  = 0U;

    while ((true == isMode) && (MODE_LENGTH > idx))
    {
        isMode = resRulesIsOneOf(token[idx], ALLOWED[idx]);
        ++idx;
    }

    return isMode;
}

/**
 * Parse a decimal number, which consists only of digits.
 *
 * @param[in]  text     Text
 * @param[out] value    Number, only written on success
 *
 * @return If the text is a number, which fits into 64 bit, it returns true otherwise false.
 */
static bool resRulesParseUint64(const std::string& text, uint64_t& value)
{
    const uint64_t MAX_VALUE = UINT64_MAX;
    bool           isNumber  = (false == text.empty());
    uint64_t       number    = 0U;
    size_t         idx       = 0U;

    while ((true == isNumber) && (text.size() > idx))
    {
        const uint64_t digit = static_cast<uint64_t>(text[idx] - '0');

        if ((false == resRulesIsDigit(text[idx])) || (((MAX_VALUE - digit) / 10U) < number))
        {
            isNumber = false;
        }
        else
        {
            number = (number * 10U) + digit;
        }

        ++idx;
    }

    if (true == isNumber)
    {
        value = number;
    }

    return isNumber;
}

/**
 * Split a text into lines like Python str.splitlines (ASCII line boundaries).
 *
 * @param[in] text  Text
 *
 * @return Lines without line boundaries
 */
static std::vector<std::string> resRulesSplitLines(const std::string& text)
{
    std::vector<std::string> lines;
    size_t                   start = 0U;
    size_t                   idx   = 0U;

    while (text.size() > idx)
    {
        const char value = text[idx];

        if (true == resRulesIsOneOf(value, "\n\r\v\f\x1c\x1d\x1e"))
        {
            lines.push_back(text.substr(start, idx - start));

            if (('\r' == value) && ((idx + 1U) < text.size()) && ('\n' == text[idx + 1U]))
            {
                ++idx;
            }

            start = idx + 1U;
        }

        ++idx;
    }

    if (text.size() > start)
    {
        lines.push_back(text.substr(start));
    }

    return lines;
}

/**
 * Split a text at white space like Python str.split without arguments.
 *
 * @param[in] text  Text
 *
 * @return Tokens
 */
static std::vector<std::string> resRulesSplitTokens(const std::string& text)
{
    std::vector<std::string> tokens;
    size_t                   idx = 0U;

    while (text.size() > idx)
    {
        size_t start   = 0U;
        bool   isToken = false;

        (void)resRulesTakeSpace(text, idx);
        start   = idx;
        isToken = resRulesTakeNonSpace(text, idx);

        if (true == isToken)
        {
            tokens.push_back(text.substr(start, idx - start));
        }
    }

    return tokens;
}

/**
 * Remove trailing white space like Python str.rstrip.
 *
 * @param[in] text  Text
 *
 * @return Text without trailing white space
 */
static std::string resRulesRstrip(const std::string& text)
{
    size_t end = text.size();

    while ((0U < end) && (true == resRulesIsSpace(text[end - 1U])))
    {
        --end;
    }

    return text.substr(0U, end);
}
