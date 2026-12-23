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
 * @file   test_FsPathGuard.cpp
 * @brief  Test the path guard of the native filesystem.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <FS.h>
#include <filesystem>
#include <fstream>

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

static void testSafePaths(void);
static void testDotComponentsRejected(void);
static void testWindowsRules(void);
static void testPosixRules(void);
static void testTraversalBehavesLikeNotFound(void);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/******************************************************************************
 * Public Methods
 *****************************************************************************/

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

/**
 * Main entry point
 *
 * @param[in] argc  Number of command line arguments
 * @param[in] argv  Command line arguments
 */
extern int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    UNITY_BEGIN();

    RUN_TEST(testSafePaths);
    RUN_TEST(testDotComponentsRejected);
    RUN_TEST(testWindowsRules);
    RUN_TEST(testPosixRules);
    RUN_TEST(testTraversalBehavesLikeNotFound);

    return UNITY_END();
}

/**
 * Setup a test. This function will be called before every test by unity.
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

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Regular target paths are accepted on every host.
 */
static void testSafePaths(void)
{
    TEST_ASSERT_TRUE(fs::isSafePath("", false));
    TEST_ASSERT_TRUE(fs::isSafePath("/", false));
    TEST_ASSERT_TRUE(fs::isSafePath("/js/app.js", true));
    TEST_ASSERT_TRUE(fs::isSafePath("//configuration//1.json", true));
    TEST_ASSERT_TRUE(fs::isSafePath("/images/", true));
    TEST_ASSERT_TRUE(fs::isSafePath("/.hidden", true));
    TEST_ASSERT_TRUE(fs::isSafePath("/a..b/c", true));
    /* The current directory never leaves the root path. */
    TEST_ASSERT_TRUE(fs::isSafePath("./test/test_FsPathGuard/x.png", true));
    TEST_ASSERT_TRUE(fs::isSafePath("/./tls", true));
    TEST_ASSERT_TRUE(fs::isSafePath("/a/.", false));
    TEST_ASSERT_FALSE(fs::isSafePath(nullptr, false));
}

/**
 * The parent directory is rejected as path component.
 */
static void testDotComponentsRejected(void)
{
    TEST_ASSERT_FALSE(fs::isSafePath("/js/../tls/key.pem", false));
    TEST_ASSERT_FALSE(fs::isSafePath("/..", false));
    TEST_ASSERT_FALSE(fs::isSafePath("..", false));
    TEST_ASSERT_FALSE(fs::isSafePath("../secret", false));
    TEST_ASSERT_FALSE(fs::isSafePath("/plugins/XPlugin/../../tls/key.pem", false));
    TEST_ASSERT_FALSE(fs::isSafePath("/a/../", false));
}

/**
 * On a Windows host backslashes, drive or stream separators and components
 * with a trailing dot or space are rejected, because Windows resolves them.
 */
static void testWindowsRules(void)
{
    TEST_ASSERT_FALSE(fs::isSafePath("\\tls\\key.pem", true));
    TEST_ASSERT_FALSE(fs::isSafePath("/js/..\\..\\secret", true));
    TEST_ASSERT_FALSE(fs::isSafePath("/js/...", true));
    TEST_ASSERT_FALSE(fs::isSafePath("/tls./key.pem", true));
    TEST_ASSERT_FALSE(fs::isSafePath("/tls /key.pem", true));
    TEST_ASSERT_FALSE(fs::isSafePath("/key.pem::$DATA", true));
    TEST_ASSERT_FALSE(fs::isSafePath("C:/secret", true));
}

/**
 * On a POSIX host these characters are regular parts of a name.
 */
static void testPosixRules(void)
{
    TEST_ASSERT_TRUE(fs::isSafePath("/a\\b", false));
    TEST_ASSERT_TRUE(fs::isSafePath("/name./x", false));
    TEST_ASSERT_TRUE(fs::isSafePath("/name /x", false));
    TEST_ASSERT_TRUE(fs::isSafePath("/a:b", false));
    TEST_ASSERT_TRUE(fs::isSafePath("/...", false));
}

/**
 * A path, which leaves the root directory, behaves like a missing file.
 */
static void testTraversalBehavesLikeNotFound(void)
{
    const std::filesystem::path base    = std::filesystem::temp_directory_path() / "pixelix_test_fspathguard";
    const std::filesystem::path root    = base / "root";
    const std::string           rootStr = root.generic_string();
    fs::FS                      fsys;

    std::filesystem::remove_all(base);
    std::filesystem::create_directories(root / "js");
    std::ofstream(base / "secret.txt") << "secret";
    std::ofstream(root / "inside.txt") << "inside";

    TEST_ASSERT_TRUE(fsys.begin(rootStr.c_str()));

    TEST_ASSERT_TRUE(fsys.exists("/inside.txt"));
    TEST_ASSERT_TRUE(static_cast<bool>(fsys.open("/inside.txt", "r")));

    TEST_ASSERT_FALSE(fsys.exists("/../secret.txt"));
    TEST_ASSERT_FALSE(fsys.exists("/js/../../secret.txt"));
    TEST_ASSERT_FALSE(static_cast<bool>(fsys.open("/js/../../secret.txt", "r")));
    TEST_ASSERT_FALSE(static_cast<bool>(fsys.open("/../traversal.txt", "w")));
    TEST_ASSERT_FALSE(fsys.remove("/../secret.txt"));
    TEST_ASSERT_FALSE(fsys.rename("/../secret.txt", "/stolen.txt"));
    TEST_ASSERT_FALSE(fsys.mkdir("/../created"));

    TEST_ASSERT_TRUE(std::filesystem::exists(base / "secret.txt"));
    TEST_ASSERT_FALSE(std::filesystem::exists(base / "traversal.txt"));
    TEST_ASSERT_FALSE(std::filesystem::exists(base / "created"));

    fsys.end();
    std::filesystem::remove_all(base);
}
