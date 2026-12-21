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
 * @brief  Test the plan of the rebuilt res image: pseudo files, mksquashfs arguments and image check.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <map>
#include <string>
#include <vector>
#include <JobSequence.h>
#include <ResImagePlan.h>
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

static ImagePaths  makePaths();
static std::string replaceAll(const std::string& text, const std::string& from, const std::string& to);

static void        testPseudoFile();
static void        testPseudoFileRejectsUnknownPermissions();
static void        testPlanFreshInstall();
static void        testPlanReinstall();
static void        testPlanUnknownRes();
static void        testCheckImage();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Stock EasyUI.cfg, as in scripts/test_tc002_install.py. */
static const std::string STOCK_CFG =
    "{\n\t\"baud\":\"115200\",\n\t\"rotateTouch\":0,\n\t\"startupLibPath\":\"/res/lib/libzkgui.so\",\n"
    "\t\"languageCode\":\"zh_CN\",\n\t\"resPath\":\"/res/ui/\"\n}";

/** Listing of the stock res partition (unsquashfs -lln), as in scripts/test_tc002_install.py. */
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

/** Options of mksquashfs before the pseudo files, see _MKSQUASHFS_OPTIONS of scripts/tc002_install.py. */
static const char* const BASE_ARGS[] = {
    "/res", "/data/pixelix/install/new.bin", "-comp", "xz", "-b", "128K", "-noappend", "-processors", "1", "-mem", "4M", "-no-progress"
};

/** Number of BASE_ARGS. */
static const size_t BASE_COUNT = sizeof(BASE_ARGS) / sizeof(BASE_ARGS[0U]);

/******************************************************************************
 * External Functions
 *****************************************************************************/

/**
 * Run all image plan tests (called by the shared test runner).
 */
void runResImagePlanTests()
{
    RUN_TEST(testPseudoFile);
    RUN_TEST(testPseudoFileRejectsUnknownPermissions);
    RUN_TEST(testPlanFreshInstall);
    RUN_TEST(testPlanReinstall);
    RUN_TEST(testPlanUnknownRes);
    RUN_TEST(testCheckImage);
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Create the paths of the job on the device.
 *
 * @return Paths
 */
static ImagePaths makePaths()
{
    ImagePaths paths;

    paths.stageDir    = "/tmp/pixelix-job/stage";
    paths.bootLibPath = "/tmp/pixelix-job/libpixelix-boot.so";
    paths.imagePath   = "/data/pixelix/install/new.bin";

    return paths;
}

/**
 * Replace every occurrence of a text.
 *
 * @param[in] text  Text
 * @param[in] from  Text to replace
 * @param[in] to    Replacement
 *
 * @return Changed text
 */
static std::string replaceAll(const std::string& text, const std::string& from, const std::string& to)
{
    std::string result = text;
    size_t      pos    = result.find(from);

    while (std::string::npos != pos)
    {
        result.replace(pos, from.size(), to);
        pos = result.find(from, pos + to.size());
    }

    return result;
}

/**
 * A pseudo definition adds a staged file with the permissions (octal) and
 * owner of a stock file, see _pseudo_file of scripts/tc002_install.py.
 */
static void testPseudoFile()
{
    std::string definition;

    TEST_ASSERT_TRUE(ResImagePlan::pseudoFile("etc/EasyUI.cfg", ListingEntry("-rwxrwx---", "1000/1000", 318U), "/tmp/pixelix-job/stage/EasyUI.cfg", definition));
    TEST_ASSERT_EQUAL_STRING("etc/EasyUI.cfg f 770 1000 1000 cat /tmp/pixelix-job/stage/EasyUI.cfg", definition.c_str());

    TEST_ASSERT_TRUE(ResImagePlan::pseudoFile("lib/x.so", ListingEntry("-rw-r--r--", "0/2000", 1U), "/s/x.so", definition));
    TEST_ASSERT_EQUAL_STRING("lib/x.so f 644 0 2000 cat /s/x.so", definition.c_str());
}

/**
 * A stock file with unknown permissions or owner gives no pseudo definition.
 */
static void testPseudoFileRejectsUnknownPermissions()
{
    std::string definition = "unchanged";

    TEST_ASSERT_FALSE(ResImagePlan::pseudoFile("a", ListingEntry("", "1000/1000", 1U), "/s/a", definition));
    TEST_ASSERT_FALSE(ResImagePlan::pseudoFile("a", ListingEntry("-rwx", "1000/1000", 1U), "/s/a", definition));
    TEST_ASSERT_FALSE(ResImagePlan::pseudoFile("a", ListingEntry("-rwxrwx---", "root/1000", 1U), "/s/a", definition));
    TEST_ASSERT_FALSE(ResImagePlan::pseudoFile("a", ListingEntry("-rwxrwx---", "1000", 1U), "/s/a", definition));
    TEST_ASSERT_FALSE(ResImagePlan::pseudoFile("a", ListingEntry("-rwxrwx---", "1000/", 1U), "/s/a", definition));
    TEST_ASSERT_EQUAL_STRING("unchanged", definition.c_str());
}

/**
 * Fresh install: EasyUI.cfg is excluded and added patched, the stock one
 * becomes EasyUI-ulanzi.cfg, the bootstrap library gets the permissions of
 * the stock library; the exclude option is the last one (mksquashfs takes all
 * following arguments as excludes). Command line of
 * test_install_dry_run_never_writes in scripts/test_tc002_install.py.
 */
static void testPlanFreshInstall()
{
    const std::map<std::string, ListingEntry> entries = ResRules::parseListing(STOCK_LISTING);
    ImagePlan                                 plan;
    std::string                               patched;

    TEST_ASSERT_TRUE(ResRules::patchEasyUiCfg(STOCK_CFG, ResRules::BOOT_LIB_PATH, patched));
    TEST_ASSERT_NULL(ResImagePlan::plan(entries, STOCK_CFG, 1782000000U, makePaths(), plan));
    TEST_ASSERT_EQUAL(InstallKind::Fresh, plan.kind);

    TEST_ASSERT_EQUAL_UINT32(2U, plan.staged.size());
    TEST_ASSERT_EQUAL_STRING("/tmp/pixelix-job/stage/EasyUI.cfg", plan.staged[0U].path.c_str());
    TEST_ASSERT_EQUAL_STRING(patched.c_str(), plan.staged[0U].content.c_str());
    TEST_ASSERT_EQUAL_STRING("/tmp/pixelix-job/stage/EasyUI-ulanzi.cfg", plan.staged[1U].path.c_str());
    TEST_ASSERT_EQUAL_STRING(STOCK_CFG.c_str(), plan.staged[1U].content.c_str());

    TEST_ASSERT_EQUAL_UINT32(BASE_COUNT + 8U, plan.args.size());

    for (size_t idx = 0U; idx < BASE_COUNT; ++idx)
    {
        TEST_ASSERT_EQUAL_STRING(BASE_ARGS[idx], plan.args[idx].c_str());
    }

    TEST_ASSERT_EQUAL_STRING("-p", plan.args[BASE_COUNT + 0U].c_str());
    TEST_ASSERT_EQUAL_STRING("etc/EasyUI.cfg f 770 1000 1000 cat /tmp/pixelix-job/stage/EasyUI.cfg", plan.args[BASE_COUNT + 1U].c_str());
    TEST_ASSERT_EQUAL_STRING("-p", plan.args[BASE_COUNT + 2U].c_str());
    TEST_ASSERT_EQUAL_STRING("etc/EasyUI-ulanzi.cfg f 770 1000 1000 cat /tmp/pixelix-job/stage/EasyUI-ulanzi.cfg", plan.args[BASE_COUNT + 3U].c_str());
    TEST_ASSERT_EQUAL_STRING("-p", plan.args[BASE_COUNT + 4U].c_str());
    TEST_ASSERT_EQUAL_STRING("lib/libpixelix-boot.so f 770 1000 1000 cat /tmp/pixelix-job/libpixelix-boot.so", plan.args[BASE_COUNT + 5U].c_str());
    TEST_ASSERT_EQUAL_STRING("-e", plan.args[BASE_COUNT + 6U].c_str());
    TEST_ASSERT_EQUAL_STRING("etc/EasyUI.cfg", plan.args[BASE_COUNT + 7U].c_str());
}

/**
 * Reinstall: EasyUI-ulanzi.cfg of res is kept, the old bootstrap library is
 * excluded too and the creation time of the current image is kept, see
 * test_reinstall_replaces_boot_lib in scripts/test_tc002_install.py.
 */
static void testPlanReinstall()
{
    const std::map<std::string, ListingEntry> entries = ResRules::parseListing(NEW_LISTING);
    ImagePlan                                 plan;
    std::string                               patched;
    const size_t                              last = BASE_COUNT + 8U;

    TEST_ASSERT_TRUE(ResRules::patchEasyUiCfg(STOCK_CFG, ResRules::BOOT_LIB_PATH, patched));
    TEST_ASSERT_NULL(ResImagePlan::plan(entries, patched, 1782000000U, makePaths(), plan));
    TEST_ASSERT_EQUAL(InstallKind::Reinstall, plan.kind);

    TEST_ASSERT_EQUAL_UINT32(1U, plan.staged.size());
    TEST_ASSERT_EQUAL_STRING("/tmp/pixelix-job/stage/EasyUI.cfg", plan.staged[0U].path.c_str());
    TEST_ASSERT_EQUAL_STRING(patched.c_str(), plan.staged[0U].content.c_str());

    TEST_ASSERT_EQUAL_UINT32(last + 1U, plan.args.size());
    TEST_ASSERT_EQUAL_STRING("etc/EasyUI.cfg f 770 1000 1000 cat /tmp/pixelix-job/stage/EasyUI.cfg", plan.args[BASE_COUNT + 1U].c_str());
    TEST_ASSERT_EQUAL_STRING("lib/libpixelix-boot.so f 770 1000 1000 cat /tmp/pixelix-job/libpixelix-boot.so", plan.args[BASE_COUNT + 3U].c_str());
    TEST_ASSERT_EQUAL_STRING("-mkfs-time", plan.args[BASE_COUNT + 4U].c_str());
    TEST_ASSERT_EQUAL_STRING("1782000000", plan.args[BASE_COUNT + 5U].c_str());
    TEST_ASSERT_EQUAL_STRING("-e", plan.args[BASE_COUNT + 6U].c_str());
    TEST_ASSERT_EQUAL_STRING("etc/EasyUI.cfg", plan.args[BASE_COUNT + 7U].c_str());
    TEST_ASSERT_EQUAL_STRING("lib/libpixelix-boot.so", plan.args[last].c_str());

    for (size_t idx = 0U; idx < plan.args.size(); ++idx)
    {
        TEST_ASSERT_EQUAL(std::string::npos, plan.args[idx].find("EasyUI-ulanzi.cfg f"));
    }
}

/**
 * A res, which is neither stock nor a Pixelix installation, or whose stock
 * files are missing, gives no plan.
 */
static void testPlanUnknownRes()
{
    const std::map<std::string, ListingEntry> entries   = ResRules::parseListing(STOCK_LISTING);
    const std::string                         otherCfg  = replaceAll(STOCK_CFG, "/res/lib/libzkgui.so", "/res/lib/other.so");
    const std::string                         noLibList = replaceAll(STOCK_LISTING, "squashfs-root/lib/libzkgui.so", "squashfs-root/lib/x.so");
    ImagePlan                                 plan;

    TEST_ASSERT_EQUAL_STRING(JobSequence::ERROR_UNKNOWN_RES, ResImagePlan::plan(entries, otherCfg, 0U, makePaths(), plan));
    TEST_ASSERT_EQUAL_STRING(JobSequence::ERROR_UNKNOWN_RES, ResImagePlan::plan(entries, "{}", 0U, makePaths(), plan));
    TEST_ASSERT_EQUAL_STRING(JobSequence::ERROR_UNKNOWN_RES, ResImagePlan::plan(ResRules::parseListing(noLibList), STOCK_CFG, 0U, makePaths(), plan));
    TEST_ASSERT_EQUAL_STRING(JobSequence::ERROR_UNKNOWN_RES,
        ResImagePlan::plan(ResRules::parseListing(replaceAll(STOCK_LISTING, "-rwxrwx--- 1000/1000               318", "-rwxrwx--- x/1000               318")), STOCK_CFG, 0U, makePaths(), plan));
}

/**
 * The new image must fit into res, list the required entries and keep every
 * stock entry, see test_bad_image_is_never_flashed in scripts/test_tc002_install.py.
 */
static void testCheckImage()
{
    const std::map<std::string, ListingEntry> oldEntries = ResRules::parseListing(STOCK_LISTING);
    const std::map<std::string, ListingEntry> newEntries = ResRules::parseListing(NEW_LISTING);
    const std::string                         foreignNew = replaceAll(NEW_LISTING, "1000/1000              2508", "0/0              2508");
    std::string                               message;

    TEST_ASSERT_NULL(ResImagePlan::checkImage(oldEntries, newEntries, 3000000U, message));
    TEST_ASSERT_NULL(ResImagePlan::checkImage(oldEntries, newEntries, ResRules::RES_SIZE, message));

    TEST_ASSERT_EQUAL_STRING(JobSequence::ERROR_IMAGE_TOO_LARGE, ResImagePlan::checkImage(oldEntries, newEntries, ResRules::RES_SIZE + 4096U, message));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, message.find("8392704"));

    TEST_ASSERT_EQUAL_STRING(JobSequence::ERROR_IMAGE_CHECK, ResImagePlan::checkImage(oldEntries, oldEntries, 3000000U, message));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, message.find("lib/libpixelix-boot.so"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, message.find("etc/EasyUI-ulanzi.cfg"));

    TEST_ASSERT_EQUAL_STRING(JobSequence::ERROR_IMAGE_CHECK, ResImagePlan::checkImage(oldEntries, ResRules::parseListing(foreignNew), 3000000U, message));
    TEST_ASSERT_FALSE(message.empty());
}
