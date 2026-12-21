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
 * @brief  Test the side file of a res backup (port of the tests of the milestone 3 install script).
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <string>
#include <BackupMeta.h>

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

static std::string repeat(const std::string& text, size_t count);
static BackupMeta  makeMeta(const std::string& mac, const std::string& sha256, bool pristine);

static void        testBackupMeta();
static void        testSerializeIsByteIdentical();
static void        testSerializeEscapesLikePython();
static void        testMetaOfMilestone3Parses();
static void        testParseRejectsMalformed();
static void        testCheckRestoreRejectsNonPristine();
static void        testCheckRestoreRejectsOtherMac();
static void        testCheckRestoreForce();
static void        testCheckRestoreRejectsChecksum();
static void        testForceNeverSkipsChecksum();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** MAC address of the fake device. */
static const std::string MAC = "cc:c4:b2:44:26:41";

/******************************************************************************
 * External Functions
 *****************************************************************************/

/**
 * Run all backup side file tests (called by the shared test runner).
 */
void runBackupMetaTests()
{
    RUN_TEST(testBackupMeta);
    RUN_TEST(testSerializeIsByteIdentical);
    RUN_TEST(testSerializeEscapesLikePython);
    RUN_TEST(testMetaOfMilestone3Parses);
    RUN_TEST(testParseRejectsMalformed);
    RUN_TEST(testCheckRestoreRejectsNonPristine);
    RUN_TEST(testCheckRestoreRejectsOtherMac);
    RUN_TEST(testCheckRestoreForce);
    RUN_TEST(testCheckRestoreRejectsChecksum);
    RUN_TEST(testForceNeverSkipsChecksum);
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Repeat a text (like Python text * count).
 *
 * @param[in] text  Text
 * @param[in] count Number of repetitions
 *
 * @return Repeated text
 */
static std::string repeat(const std::string& text, size_t count)
{
    std::string result;

    for (size_t idx = 0U; idx < count; ++idx)
    {
        result += text;
    }

    return result;
}

/**
 * Create a side file content the way json.loads(backup_meta(...)) does in Python.
 *
 * @param[in] mac       MAC address
 * @param[in] sha256    SHA-256
 * @param[in] pristine  Pristine flag
 *
 * @return Parsed side file
 */
static BackupMeta makeMeta(const std::string& mac, const std::string& sha256, bool pristine)
{
    BackupMeta meta;

    TEST_ASSERT_TRUE(BackupMeta::parse(BackupMeta::serialize(mac, sha256, pristine), meta));

    return meta;
}

/**
 * The side file holds MAC, SHA-256 and the pristine flag.
 * Port of test_backup_meta.
 */
static void testBackupMeta()
{
    const BackupMeta meta = makeMeta(MAC, repeat("ab", 32U), true);

    TEST_ASSERT_EQUAL_STRING(MAC.c_str(), meta.mac.c_str());
    TEST_ASSERT_EQUAL_STRING(repeat("ab", 32U).c_str(), meta.sha256.c_str());
    TEST_ASSERT_TRUE(meta.pristine);
}

/**
 * The text is byte identical to json.dumps(..., indent=4) + "\n" of Python, the MAC is lower case.
 */
static void testSerializeIsByteIdentical()
{
    const std::string expected = "{\n    \"mac\": \"cc:c4:b2:44:26:41\",\n    \"sha256\": \"" + repeat("ab", 32U) + "\",\n    \"pristine\": true\n}\n";

    TEST_ASSERT_EQUAL_STRING(expected.c_str(), BackupMeta::serialize("CC:C4:B2:44:26:41", repeat("ab", 32U), true).c_str());
    TEST_ASSERT_EQUAL_STRING("{\n    \"mac\": \"\",\n    \"sha256\": \"\",\n    \"pristine\": false\n}\n", BackupMeta::serialize("", "", false).c_str());
}

/**
 * Special characters are escaped like json.dumps with ensure_ascii and survive a parse.
 */
static void testSerializeEscapesLikePython()
{
    const std::string mac      = "a\"b\\c\n\x01\xC3\xA4\xF0\x9F\x98\x80";
    const std::string expected = "{\n    \"mac\": \"a\\\"b\\\\c\\n\\u0001\\u00e4\\ud83d\\ude00\",\n    \"sha256\": \"x\",\n    \"pristine\": false\n}\n";
    BackupMeta        meta;

    TEST_ASSERT_EQUAL_STRING(expected.c_str(), BackupMeta::serialize(mac, "x", false).c_str());
    TEST_ASSERT_TRUE(BackupMeta::parse(expected, meta));
    TEST_ASSERT_EQUAL_STRING(mac.c_str(), meta.mac.c_str());
    TEST_ASSERT_TRUE(BackupMeta::parse("{\"mac\":\"\\/\\b\\f\\r\\t\\u0041\"}", meta));
    TEST_ASSERT_EQUAL_STRING("/\b\f\r\tA", meta.mac.c_str());
}

/**
 * A side file written by the milestone 3 script on Windows (CRLF line ends) parses.
 */
static void testMetaOfMilestone3Parses()
{
    const std::string sha256 = repeat("0f", 32U);
    const std::string text   = "{\r\n    \"mac\": \"cc:c4:b2:44:26:41\",\r\n    \"sha256\": \"" + sha256 + "\",\r\n    \"pristine\": false\r\n}\r\n";
    BackupMeta        meta;

    meta.pristine = true;
    TEST_ASSERT_TRUE(BackupMeta::parse(text, meta));
    TEST_ASSERT_EQUAL_STRING(MAC.c_str(), meta.mac.c_str());
    TEST_ASSERT_EQUAL_STRING(sha256.c_str(), meta.sha256.c_str());
    TEST_ASSERT_FALSE(meta.pristine);
    TEST_ASSERT_TRUE(nullptr == BackupMeta::checkRestore(meta, MAC, sha256, true));

    /* Key order and white space do not matter, unknown keys are ignored, missing keys keep the defaults. */
    TEST_ASSERT_TRUE(BackupMeta::parse(" {\"pristine\":true,\t\"x\" : \"y\", \"mac\":\"m\"} ", meta));
    TEST_ASSERT_TRUE(meta.pristine);
    TEST_ASSERT_EQUAL_STRING("m", meta.mac.c_str());
    TEST_ASSERT_EQUAL_STRING("", meta.sha256.c_str());
    TEST_ASSERT_TRUE(BackupMeta::parse("{}", meta));
    TEST_ASSERT_FALSE(meta.pristine);
}

/**
 * Anything else than a flat object of strings and booleans is rejected.
 */
static void testParseRejectsMalformed()
{
    BackupMeta meta;

    TEST_ASSERT_FALSE(BackupMeta::parse("", meta));
    TEST_ASSERT_FALSE(BackupMeta::parse("{", meta));
    TEST_ASSERT_FALSE(BackupMeta::parse("{\"mac\":\"a\"", meta));
    TEST_ASSERT_FALSE(BackupMeta::parse("{\"mac\":\"a\",}", meta));
    TEST_ASSERT_FALSE(BackupMeta::parse("{\"mac\" \"a\"}", meta));
    TEST_ASSERT_FALSE(BackupMeta::parse("{\"mac\":1}", meta));
    TEST_ASSERT_FALSE(BackupMeta::parse("{\"mac\":{}}", meta));
    TEST_ASSERT_FALSE(BackupMeta::parse("{\"pristine\":True}", meta));
    TEST_ASSERT_FALSE(BackupMeta::parse("{\"mac\":\"a\\x\"}", meta));
    TEST_ASSERT_FALSE(BackupMeta::parse("{\"mac\":\"a\nb\"}", meta));
    TEST_ASSERT_FALSE(BackupMeta::parse("{} x", meta));
    TEST_ASSERT_FALSE(BackupMeta::parse("[]", meta));
}

/**
 * A backup taken with Pixelix installed is refused.
 * Port of test_check_restore_rejects_non_pristine.
 */
static void testCheckRestoreRejectsNonPristine()
{
    const BackupMeta meta = makeMeta(MAC, repeat("00", 32U), false);

    TEST_ASSERT_EQUAL_STRING(BackupMeta::RESTORE_NOT_PRISTINE, BackupMeta::checkRestore(meta, MAC, repeat("00", 32U), false));
}

/**
 * A backup of another device is refused, the MAC is compared case insensitive.
 * Port of test_check_restore_rejects_other_mac.
 */
static void testCheckRestoreRejectsOtherMac()
{
    const BackupMeta meta = makeMeta(MAC, repeat("00", 32U), true);

    TEST_ASSERT_EQUAL_STRING(BackupMeta::RESTORE_MAC, BackupMeta::checkRestore(meta, "cc:c4:b2:44:26:42", repeat("00", 32U), false));
    TEST_ASSERT_TRUE(nullptr == BackupMeta::checkRestore(meta, "CC:C4:B2:44:26:41", repeat("00", 32U), false));
}

/**
 * Force accepts a foreign or non-pristine backup.
 * Port of test_check_restore_force.
 */
static void testCheckRestoreForce()
{
    const BackupMeta meta = makeMeta(MAC, repeat("00", 32U), false);

    TEST_ASSERT_TRUE(nullptr == BackupMeta::checkRestore(meta, "00:11:22:33:44:55", repeat("00", 32U), true));
}

/**
 * A backup, whose SHA-256 differs from its side file, is refused, before pristine and MAC are looked at.
 * Port of test_restore_checks_hash_before_device.
 */
static void testCheckRestoreRejectsChecksum()
{
    const BackupMeta meta = makeMeta(MAC, repeat("00", 32U), false);

    TEST_ASSERT_EQUAL_STRING(BackupMeta::RESTORE_CHECKSUM, BackupMeta::checkRestore(meta, "00:11:22:33:44:55", repeat("ab", 32U), false));
    TEST_ASSERT_EQUAL_STRING("restore-checksum", BackupMeta::RESTORE_CHECKSUM);
    TEST_ASSERT_EQUAL_STRING("restore-not-pristine", BackupMeta::RESTORE_NOT_PRISTINE);
    TEST_ASSERT_EQUAL_STRING("restore-mac", BackupMeta::RESTORE_MAC);
}

/**
 * Force never skips the checksum.
 */
static void testForceNeverSkipsChecksum()
{
    const BackupMeta meta = makeMeta(MAC, repeat("00", 32U), true);

    TEST_ASSERT_EQUAL_STRING(BackupMeta::RESTORE_CHECKSUM, BackupMeta::checkRestore(meta, MAC, repeat("01", 32U), true));
    TEST_ASSERT_EQUAL_STRING(BackupMeta::RESTORE_CHECKSUM, BackupMeta::checkRestore(meta, MAC, "", true));
}
