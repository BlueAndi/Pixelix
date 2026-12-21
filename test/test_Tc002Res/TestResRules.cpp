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
 * @brief  Test the res rules (port of the tests of the milestone 3 install script).
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <stdint.h>
#include <map>
#include <string>
#include <vector>
#include <ResRules.h>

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

static std::string          replaceFirst(const std::string& text, const std::string& from, const std::string& to);
static std::string          replaceAll(const std::string& text, const std::string& from, const std::string& to);
static std::vector<uint8_t> makeImage(uint64_t bytesUsed, uint32_t mkfsTime);

static void                 testPatchEasyUiCfgKeepsOtherBytes();
static void                 testPatchEasyUiCfgMissingKeyFails();
static void                 testIsPristineCfg();
static void                 testSquashfsInfo();
static void                 testParseListing();
static void                 testCompareListings();
static void                 testParseLsModeAndSize();
static void                 testFreshInstall();
static void                 testReinstallKeepsFallbackCfg();
static void                 testUnknownInstall();

/** Tests of the backup side file (TestBackupMeta.cpp). */
extern void runBackupMetaTests();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Stock EasyUI.cfg of the TC002 (tabs, no line feed at the end). */
static const std::string STOCK_CFG =
    "{\n\t\"baud\":\"115200\",\n\t\"rotateTouch\":0,\n\t\"startupLibPath\":\"/res/lib/libzkgui.so\",\n"
    "\t\"languageCode\":\"zh_CN\",\n\t\"resPath\":\"/res/ui/\"\n}";

/** Listing of the stock res partition (unsquashfs -lln). */
static const std::string STOCK_LISTING =
    "Parallel unsquashfs: Using 1 processor\n"
    "6 inodes (4 blocks) to write\n"
    "\n"
    "drwxrwx--- 1000/1000                80 2026-11-13 10:59 squashfs-root\n"
    "drwxrwx--- 1000/1000                33 2026-11-13 10:59 squashfs-root/etc\n"
    "-rwxrwx--- 1000/1000               318 2026-11-13 10:59 squashfs-root/etc/EasyUI.cfg\n"
    "drwxrwx--- 1000/1000                80 2026-11-13 10:59 squashfs-root/lib\n"
    "-rwxrwx--- 1000/1000           8287376 2026-11-13 10:09 squashfs-root/lib/libzkgui.so\n"
    "lrwxrwxrwx 1000/1000                 9 2026-11-13 10:09 squashfs-root/lib/link.so -> libzkgui.so\n";

/** Listing of the rebuilt image. */
static const std::string NEW_LISTING =
    STOCK_LISTING +
    "-rwxrwx--- 1000/1000               318 2026-12-20 10:59 squashfs-root/etc/EasyUI-ulanzi.cfg\n"
    "-rwxrwx--- 1000/1000              2508 2026-12-20 10:59 squashfs-root/lib/libpixelix-boot.so\n";

/******************************************************************************
 * External Functions
 *****************************************************************************/

/**
 * Set up a test. This function will be called before every test by unity.
 */
extern void setUp(void)
{
    /* Not used. */
}

/**
 * Clean up test. This function will be called after every test by unity.
 */
extern void tearDown(void)
{
    /* Not used. */
}

/**
 * Main entry point
 *
 * @param[in] argc  Number of arguments
 * @param[in] argv  Arguments
 *
 * @return Test result
 */
int main(int argc, char** argv)
{
    UNITY_BEGIN();

    RUN_TEST(testPatchEasyUiCfgKeepsOtherBytes);
    RUN_TEST(testPatchEasyUiCfgMissingKeyFails);
    RUN_TEST(testIsPristineCfg);
    RUN_TEST(testSquashfsInfo);
    RUN_TEST(testParseListing);
    RUN_TEST(testCompareListings);
    RUN_TEST(testParseLsModeAndSize);
    RUN_TEST(testFreshInstall);
    RUN_TEST(testReinstallKeepsFallbackCfg);
    RUN_TEST(testUnknownInstall);
    runBackupMetaTests();

    return UNITY_END();
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Replace the first occurrence of a text (like Python str.replace with count 1).
 *
 * @param[in] text  Text
 * @param[in] from  Text to replace
 * @param[in] to    Replacement
 *
 * @return Changed text
 */
static std::string replaceFirst(const std::string& text, const std::string& from, const std::string& to)
{
    std::string  result = text;
    const size_t pos    = result.find(from);

    if (std::string::npos != pos)
    {
        result.replace(pos, from.size(), to);
    }

    return result;
}

/**
 * Replace all occurrences of a text (like Python str.replace).
 *
 * @param[in] text  Text
 * @param[in] from  Text to replace
 * @param[in] to    Replacement
 *
 * @return Changed text
 */
static std::string replaceAll(const std::string& text, const std::string& from, const std::string& to)
{
    std::string result;
    size_t      start = 0U;
    size_t      pos   = text.find(from);

    while (std::string::npos != pos)
    {
        result += text.substr(start, pos - start);
        result += to;
        start   = pos + from.size();
        pos     = text.find(from, start);
    }

    result += text.substr(start);

    return result;
}

/**
 * Create a fake res partition with a squashfs superblock.
 *
 * @param[in] bytesUsed Used bytes in the superblock
 * @param[in] mkfsTime  Creation time in the superblock
 *
 * @return Partition content of 8 MiB
 */
static std::vector<uint8_t> makeImage(uint64_t bytesUsed, uint32_t mkfsTime)
{
    std::vector<uint8_t> image(ResRules::RES_SIZE, 0U);
    const uint32_t       INODES = 0x1F5U;

    image[0U]                   = 'h';
    image[1U]                   = 's';
    image[2U]                   = 'q';
    image[3U]                   = 's';

    for (size_t idx = 0U; idx < 4U; ++idx)
    {
        image[4U + idx] = static_cast<uint8_t>((INODES >> (8U * idx)) & 0xFFU);
        image[8U + idx] = static_cast<uint8_t>((mkfsTime >> (8U * idx)) & 0xFFU);
    }

    for (size_t idx = 0U; idx < 8U; ++idx)
    {
        image[40U + idx] = static_cast<uint8_t>((bytesUsed >> (8U * idx)) & 0xFFU);
    }

    return image;
}

/**
 * Only the value of startupLibPath changes, everything else stays byte for byte.
 * Port of test_patch_easyui_cfg_keeps_other_bytes.
 */
static void testPatchEasyUiCfgKeepsOtherBytes()
{
    std::string patched;
    std::string again;
    std::string spaced;

    TEST_ASSERT_TRUE(ResRules::patchEasyUiCfg(STOCK_CFG, "/res/lib/libpixelix-boot.so", patched));
    TEST_ASSERT_EQUAL_STRING(replaceAll(STOCK_CFG, "/res/lib/libzkgui.so", "/res/lib/libpixelix-boot.so").c_str(), patched.c_str());
    TEST_ASSERT_TRUE(ResRules::patchEasyUiCfg(patched, "/res/lib/libpixelix-boot.so", again));
    TEST_ASSERT_EQUAL_STRING(patched.c_str(), again.c_str());
    TEST_ASSERT_TRUE(ResRules::patchEasyUiCfg("{ \"startupLibPath\" : \"/a.so\" ,\r\n\"x\":1}", "/b.so", spaced));
    TEST_ASSERT_EQUAL_STRING("{ \"startupLibPath\" : \"/b.so\" ,\r\n\"x\":1}", spaced.c_str());
}

/**
 * A configuration without startupLibPath (or with two) is rejected.
 * Port of test_patch_easyui_cfg_missing_key_raises.
 */
static void testPatchEasyUiCfgMissingKeyFails()
{
    std::string out;

    TEST_ASSERT_FALSE(ResRules::patchEasyUiCfg("{\"baud\":\"115200\"}", "/res/lib/libpixelix-boot.so", out));
    TEST_ASSERT_FALSE(ResRules::patchEasyUiCfg("{\"startupLibPath\":\"/a\",\"startupLibPath\":\"/b\"}", "/c", out));
}

/**
 * Only the stock startup library counts as pristine.
 * Port of test_is_pristine_cfg.
 */
static void testIsPristineCfg()
{
    std::string patched;

    TEST_ASSERT_TRUE(ResRules::isPristineCfg(STOCK_CFG));
    TEST_ASSERT_TRUE(ResRules::patchEasyUiCfg(STOCK_CFG, "/res/lib/libpixelix-boot.so", patched));
    TEST_ASSERT_FALSE(ResRules::isPristineCfg(patched));
    TEST_ASSERT_FALSE(ResRules::isPristineCfg("{\"baud\":\"115200\"}"));
}

/**
 * Used bytes and creation time are read from the superblock, other data is rejected.
 * Port of test_squashfs_info.
 */
static void testSquashfsInfo()
{
    const std::vector<uint8_t> image = makeImage(4097U, 1234U);
    const std::vector<uint8_t> zeros(64U, 0U);
    const uint8_t              magicOnly[] = { 'h', 's', 'q', 's' };
    SquashfsInfo               info;

    TEST_ASSERT_TRUE(ResRules::squashfsInfo(image.data(), image.size(), info));
    TEST_ASSERT_EQUAL_UINT64(4097U, info.bytesUsed);
    TEST_ASSERT_EQUAL_UINT32(1234U, info.mkfsTime);
    TEST_ASSERT_EQUAL_UINT64(8192U, info.imageSize());
    TEST_ASSERT_FALSE(ResRules::squashfsInfo(zeros.data(), zeros.size(), info));
    TEST_ASSERT_FALSE(ResRules::squashfsInfo(magicOnly, sizeof(magicOnly), info));
    TEST_ASSERT_FALSE(ResRules::squashfsInfo(nullptr, 0U, info));
}

/**
 * The long listing gives path, mode, owner and size, the root is an empty path.
 * Port of test_parse_listing.
 */
static void testParseListing()
{
    const std::map<std::string, ListingEntry> entries    = ResRules::parseListing(STOCK_LISTING);
    const char* const                         EXPECTED[] = { "", "etc", "etc/EasyUI.cfg", "lib", "lib/libzkgui.so", "lib/link.so" };
    const size_t                              COUNT      = sizeof(EXPECTED) / sizeof(EXPECTED[0]);

    TEST_ASSERT_EQUAL_UINT32(COUNT, entries.size());

    for (size_t idx = 0U; idx < COUNT; ++idx)
    {
        TEST_ASSERT_TRUE(entries.end() != entries.find(EXPECTED[idx]));
    }

    TEST_ASSERT_EQUAL_STRING("-rwxrwx---", entries.at("lib/libzkgui.so").mode.c_str());
    TEST_ASSERT_EQUAL_STRING("1000/1000", entries.at("lib/libzkgui.so").owner.c_str());
    TEST_ASSERT_EQUAL_UINT64(8287376U, entries.at("lib/libzkgui.so").size);
    TEST_ASSERT_EQUAL_CHAR('l', entries.at("lib/link.so").mode[0U]);
}

/**
 * Stock entries must keep mode and owner, the new entries must be owned by 1000/1000.
 * Port of test_compare_listings.
 */
static void testCompareListings()
{
    const std::map<std::string, ListingEntry> oldEntries   = ResRules::parseListing(STOCK_LISTING);
    const std::map<std::string, ListingEntry> newEntries   = ResRules::parseListing(NEW_LISTING);
    const std::string                         renamed      = replaceAll(STOCK_LISTING, "squashfs-root/lib/link.so", "squashfs-root/x");
    const std::string                         foreignNew   = replaceAll(NEW_LISTING, "1000/1000              2508", "0/0              2508");
    const std::string                         changedStock = replaceAll(NEW_LISTING, "1000/1000           8287376", "0/0           8287376");

    TEST_ASSERT_TRUE(ResRules::compareListings(oldEntries, newEntries).empty());
    TEST_ASSERT_FALSE(ResRules::compareListings(oldEntries, ResRules::parseListing(renamed)).empty());
    TEST_ASSERT_FALSE(ResRules::compareListings(oldEntries, ResRules::parseListing(foreignNew)).empty());
    TEST_ASSERT_FALSE(ResRules::compareListings(oldEntries, ResRules::parseListing(changedStock)).empty());

    /* The problem texts are the ones of the Python original. */
    {
        const std::vector<std::string> problems = ResRules::compareListings(oldEntries, ResRules::parseListing(foreignNew));

        TEST_ASSERT_EQUAL_UINT32(1U, problems.size());
        TEST_ASSERT_EQUAL_STRING("lib/libpixelix-boot.so is owned by 0/0 instead of 1000/1000", problems[0U].c_str());
    }
    {
        const std::vector<std::string> problems = ResRules::compareListings(oldEntries, ResRules::parseListing(changedStock));

        TEST_ASSERT_EQUAL_UINT32(1U, problems.size());
        TEST_ASSERT_EQUAL_STRING("lib/libzkgui.so changed from -rwxrwx--- 1000/1000 to -rwxrwx--- 0/0", problems[0U].c_str());
    }
    {
        const std::vector<std::string> problems = ResRules::compareListings(oldEntries, ResRules::parseListing(replaceFirst(STOCK_LISTING, "drwxrwx--- 1000/1000                80 2026-11-13 10:59 squashfs-root\n", "")));

        TEST_ASSERT_EQUAL_UINT32(1U, problems.size());
        TEST_ASSERT_EQUAL_STRING("/ is missing", problems[0U].c_str());
    }
    {
        const std::vector<std::string> problems = ResRules::compareListings(oldEntries, ResRules::parseListing(renamed));

        TEST_ASSERT_EQUAL_UINT32(2U, problems.size());
        TEST_ASSERT_EQUAL_STRING("lib/link.so is missing", problems[0U].c_str());
        TEST_ASSERT_EQUAL_STRING("x is unexpected", problems[1U].c_str());
    }
}

/**
 * Permission bits and size are read from ls -ln.
 * Port of test_parse_ls_mode_and_size.
 */
static void testParseLsModeAndSize()
{
    const std::string LINE = "-rwxrwx---    1 1000     1000       8287376 Nov 13 10:09 /res/lib/libzkgui.so";
    uint32_t          mode = 0U;
    uint64_t          size = 0U;

    TEST_ASSERT_TRUE(ResRules::parseLsMode(LINE, mode));
    TEST_ASSERT_EQUAL_UINT32(0770U, mode);
    TEST_ASSERT_TRUE(ResRules::parseLsSize(LINE, size));
    TEST_ASSERT_EQUAL_UINT64(8287376U, size);
    TEST_ASSERT_TRUE(ResRules::parseLsMode("-rwxr-xr-x 1 0 0 5 Jan 1 1970 x", mode));
    TEST_ASSERT_EQUAL_UINT32(0755U, mode);
    TEST_ASSERT_FALSE(ResRules::parseLsMode("ls: x: No such file or directory", mode));
    TEST_ASSERT_FALSE(ResRules::parseLsSize("garbage", size));
}

/**
 * A stock res without the fallback configuration is a fresh install.
 * Port of the fresh install decision of _stage_files.
 */
static void testFreshInstall()
{
    TEST_ASSERT_TRUE(InstallKind::Fresh == ResRules::installKind(ResRules::parseListing(STOCK_LISTING), STOCK_CFG));
}

/**
 * A res with EasyUI-ulanzi.cfg is a reinstall, which keeps the fallback configuration,
 * whatever EasyUI.cfg starts. Port of the decision in test_reinstall_replaces_boot_lib.
 */
static void testReinstallKeepsFallbackCfg()
{
    const std::map<std::string, ListingEntry> entries = ResRules::parseListing(NEW_LISTING);
    std::string                               patched;

    TEST_ASSERT_TRUE(ResRules::patchEasyUiCfg(STOCK_CFG, ResRules::BOOT_LIB_PATH, patched));
    TEST_ASSERT_TRUE(InstallKind::Reinstall == ResRules::installKind(entries, patched));
    TEST_ASSERT_TRUE(InstallKind::Reinstall == ResRules::installKind(entries, STOCK_CFG));
}

/**
 * A res, which is neither stock nor a Pixelix installation, is refused.
 * Port of the error path of _stage_files.
 */
static void testUnknownInstall()
{
    const std::map<std::string, ListingEntry> entries = ResRules::parseListing(STOCK_LISTING);
    std::string                               patched;

    TEST_ASSERT_TRUE(ResRules::patchEasyUiCfg(STOCK_CFG, "/res/lib/other.so", patched));
    TEST_ASSERT_TRUE(InstallKind::Unknown == ResRules::installKind(entries, patched));
    TEST_ASSERT_TRUE(InstallKind::Unknown == ResRules::installKind(entries, "{\"baud\":\"115200\"}"));
}
