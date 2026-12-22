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
 * @file   TestFileUtil.cpp
 * @brief  Test file utility functions.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <FileUtil.h>
#include <Util.h>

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

static void testCreateDirectories(void);
static void testCreateDirectoriesLongPath(void);
static void testCreateDirectoriesTwice(void);
static void testCreateDirectoriesLongNestedPath(void);
static void testCreateDirectoriesEmptyPath(void);
static void testCreateDirectoriesTrailingSlash(void);
static void testCreateDirectoriesNoLeadingSlash(void);
static void removeTestDirectories(void);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Filesystem of the test, mounted at the current working directory. */
static FS gFs;

/** Base directory of the test, relative to the filesystem root. */
static const char* TEST_DIR        = "/test_FileUtil_tmp";

/** Sub directory of the test. */
static const char* TEST_SUB_DIR    = "/test_FileUtil_tmp/a";

/** Sub sub directory of the test. */
static const char* TEST_SUBSUB_DIR = "/test_FileUtil_tmp/a/b";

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
    UTIL_NOT_USED(argc);
    UTIL_NOT_USED(argv);

    (void)gFs.begin(".");

    UNITY_BEGIN();

    RUN_TEST(testCreateDirectories);
    RUN_TEST(testCreateDirectoriesLongPath);
    RUN_TEST(testCreateDirectoriesTwice);
    RUN_TEST(testCreateDirectoriesLongNestedPath);
    RUN_TEST(testCreateDirectoriesEmptyPath);
    RUN_TEST(testCreateDirectoriesTrailingSlash);
    RUN_TEST(testCreateDirectoriesNoLeadingSlash);

    return UNITY_END();
}

/**
 * Setup a test. This function will be called before every test by unity.
 */
extern void setUp(void)
{
    removeTestDirectories();
}

/**
 * Clean up test. This function will be called after every test by unity.
 */
extern void tearDown(void)
{
    removeTestDirectories();
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Test the creation of all directories of a file path.
 */
static void testCreateDirectories(void)
{
    String path  = TEST_SUBSUB_DIR;

    path        += "/file.txt";

    TEST_ASSERT_TRUE(FileUtil::createDirectories(path, gFs));
    TEST_ASSERT_TRUE(gFs.rmdir(TEST_SUBSUB_DIR)); /* Exists, if it can be removed. */
    TEST_ASSERT_TRUE(gFs.rmdir(TEST_SUB_DIR));
    TEST_ASSERT_TRUE(gFs.rmdir(TEST_DIR));

    /* A file in the root needs no directory. */
    TEST_ASSERT_TRUE(FileUtil::createDirectories("/file.txt", gFs));
}

/**
 * Test a path, which is longer than 255 characters. A too small index type
 * would overflow and the function would never return.
 */
static void testCreateDirectoriesLongPath(void)
{
    const size_t PATH_LENGTH = 300U;
    String       path        = "/";

    while (PATH_LENGTH > path.length())
    {
        path += "a";
    }

    TEST_ASSERT_TRUE(FileUtil::createDirectories(path, gFs));
}

/**
 * Test the creation of directories, which exist already. The filesystem
 * must report an existing directory, otherwise the creation fails.
 */
static void testCreateDirectoriesTwice(void)
{
    String path  = TEST_SUBSUB_DIR;

    path        += "/file.txt";

    TEST_ASSERT_TRUE(FileUtil::createDirectories(path, gFs));
    TEST_ASSERT_TRUE(gFs.exists(TEST_SUBSUB_DIR));
    TEST_ASSERT_TRUE(gFs.exists(TEST_DIR));

    /* A trailing separator must not matter for a directory. */
    TEST_ASSERT_TRUE(gFs.exists(String(TEST_DIR) + "/"));

    TEST_ASSERT_TRUE(FileUtil::createDirectories(path, gFs));

    /* A file exists, but not with a trailing separator. */
    File fd = gFs.open(path, FILE_WRITE);

    TEST_ASSERT_TRUE(fd);
    fd.close();
    TEST_ASSERT_TRUE(gFs.exists(path));
    TEST_ASSERT_FALSE(gFs.exists(path + "/"));
    TEST_ASSERT_TRUE(gFs.remove(path));

    TEST_ASSERT_TRUE(gFs.rmdir(TEST_SUBSUB_DIR));
    TEST_ASSERT_TRUE(gFs.rmdir(TEST_SUB_DIR));
    TEST_ASSERT_TRUE(gFs.rmdir(TEST_DIR));

    TEST_ASSERT_FALSE(gFs.exists(TEST_DIR));
}

/**
 * Test a nested path, whose directory name is longer than 255 characters.
 * No filesystem supports such a name, therefore the creation fails, but the
 * function must return.
 */
static void testCreateDirectoriesLongNestedPath(void)
{
    const size_t NAME_LENGTH = 300U;
    String       path        = "/";

    while (NAME_LENGTH >= path.length())
    {
        path += "a";
    }

    path += "/f";

    TEST_ASSERT_FALSE(FileUtil::createDirectories(path, gFs));
}

/**
 * Test an empty path. There is nothing to create.
 */
static void testCreateDirectoriesEmptyPath(void)
{
    TEST_ASSERT_TRUE(FileUtil::createDirectories("", gFs));
}

/**
 * Test a path with a trailing slash. All directories of it are created.
 */
static void testCreateDirectoriesTrailingSlash(void)
{
    String path  = TEST_SUB_DIR;

    path        += "/";

    TEST_ASSERT_TRUE(FileUtil::createDirectories(path, gFs));
    TEST_ASSERT_TRUE(gFs.rmdir(TEST_SUB_DIR)); /* Exists, if it can be removed. */
    TEST_ASSERT_TRUE(gFs.rmdir(TEST_DIR));
}

/**
 * Test a path without a leading slash. The directories are created relative
 * to the filesystem root.
 */
static void testCreateDirectoriesNoLeadingSlash(void)
{
    /* Skip the leading slash. */
    String path  = &TEST_SUB_DIR[1];

    path        += "/file.txt";

    TEST_ASSERT_TRUE(FileUtil::createDirectories(path, gFs));
    TEST_ASSERT_TRUE(gFs.rmdir(TEST_SUB_DIR)); /* Exists, if it can be removed. */
    TEST_ASSERT_TRUE(gFs.rmdir(TEST_DIR));
}

/**
 * Remove the directories of the test, if they exist.
 */
static void removeTestDirectories(void)
{
    (void)gFs.rmdir(TEST_SUBSUB_DIR);
    (void)gFs.rmdir(TEST_SUB_DIR);
    (void)gFs.rmdir(TEST_DIR);
}
