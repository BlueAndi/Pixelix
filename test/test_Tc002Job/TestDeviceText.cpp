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
 * @brief  Test the parsers of the device texts and the SHA-256.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <string>
#include <DeviceText.h>
#include <Sha256.h>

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

static std::string sha256Of(const std::string& text);

static void        testMemAvailable();
static void        testMtdIndex();
static void        testNormalizeMac();
static void        testNormalizeVersion();
static void        testPixelixCommandLine();
static void        testResState();
static void        testSha256Vectors();
static void        testSha256Chunked();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** EasyUI.cfg of the stock app (shortened). */
static const char* STOCK_CFG   = "{\n    \"startupLibPath\" : \"/res/lib/libzkgui.so\",\n    \"screenWidth\" : 320\n}\n";

/** EasyUI.cfg of an installed Pixelix (shortened). */
static const char* PIXELIX_CFG = "{\n    \"startupLibPath\" : \"/res/lib/libpixelix-boot.so\",\n    \"screenWidth\" : 320\n}\n";

/******************************************************************************
 * External Functions
 *****************************************************************************/

/**
 * Run all device text tests (called by the shared test runner).
 */
void runDeviceTextTests()
{
    RUN_TEST(testMemAvailable);
    RUN_TEST(testMtdIndex);
    RUN_TEST(testNormalizeMac);
    RUN_TEST(testNormalizeVersion);
    RUN_TEST(testPixelixCommandLine);
    RUN_TEST(testResState);
    RUN_TEST(testSha256Vectors);
    RUN_TEST(testSha256Chunked);
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Get the SHA-256 of a text in one update.
 *
 * @param[in] text  Text
 *
 * @return Hex digest (lower case)
 */
static std::string sha256Of(const std::string& text)
{
    Sha256 sha;

    sha.update(reinterpret_cast<const uint8_t*>(text.data()), text.size());

    return sha.finishHex();
}

/**
 * MemAvailable is taken from /proc/meminfo, a missing key fails.
 */
static void testMemAvailable()
{
    uint64_t kib = 0U;

    TEST_ASSERT_TRUE(DeviceText::parseMemAvailableKib("MemTotal:          36120 kB\nMemFree:            2100 kB\nMemAvailable:      14336 kB\n", kib));
    TEST_ASSERT_EQUAL_UINT64(14336U, kib);

    kib = 7U;
    TEST_ASSERT_FALSE(DeviceText::parseMemAvailableKib("MemTotal: 36120 kB\nMemFree: 2100 kB\n", kib));
    TEST_ASSERT_EQUAL_UINT64(7U, kib);
    TEST_ASSERT_FALSE(DeviceText::parseMemAvailableKib("MemAvailable: x kB\n", kib));
    TEST_ASSERT_FALSE(DeviceText::parseMemAvailableKib("", kib));
}

/**
 * The index of a MTD partition is taken from /proc/mtd by its name.
 */
static void testMtdIndex()
{
    const std::string procMtd =
        "dev:    size   erasesize  name\n"
        "mtd0: 00060000 00010000 \"BOOT\"\n"
        "mtd2: 00300000 00010000 \"KERNEL\"\n"
        "mtd3: 00800000 00010000 \"res\"\n"
        "mtd4: 00800000 00010000 \"resource\"\n";
    uint32_t index = 99U;

    TEST_ASSERT_TRUE(DeviceText::parseMtdIndex(procMtd, "res", index));
    TEST_ASSERT_EQUAL_UINT32(3U, index);
    TEST_ASSERT_TRUE(DeviceText::parseMtdIndex(procMtd, "resource", index));
    TEST_ASSERT_EQUAL_UINT32(4U, index);

    index = 99U;
    TEST_ASSERT_FALSE(DeviceText::parseMtdIndex(procMtd, "re", index));
    TEST_ASSERT_FALSE(DeviceText::parseMtdIndex("mtdx: 00800000 00010000 \"res\"\n", "res", index));
    TEST_ASSERT_EQUAL_UINT32(99U, index);
}

/**
 * The MAC address is trimmed and converted to lower case, anything else fails.
 */
static void testNormalizeMac()
{
    std::string mac = "unchanged";

    TEST_ASSERT_TRUE(DeviceText::normalizeMac("CC:C4:B2:44:26:41\n", mac));
    TEST_ASSERT_EQUAL_STRING("cc:c4:b2:44:26:41", mac.c_str());

    mac = "unchanged";
    TEST_ASSERT_FALSE(DeviceText::normalizeMac("", mac));
    TEST_ASSERT_FALSE(DeviceText::normalizeMac("cc:c4:b2:44:26", mac));
    TEST_ASSERT_FALSE(DeviceText::normalizeMac("cc:c4:b2:44:26:4g", mac));
    TEST_ASSERT_FALSE(DeviceText::normalizeMac("cc-c4-b2-44-26-41", mac));
    TEST_ASSERT_FALSE(DeviceText::normalizeMac("cc:c4:b2:44:26:411", mac));
    TEST_ASSERT_EQUAL_STRING("unchanged", mac.c_str());
}

/**
 * A version file is trimmed; empty, too long texts and texts with other
 * characters, e.g. a second line or an equal sign, are rejected.
 */
static void testNormalizeVersion()
{
    std::string version = "unchanged";

    TEST_ASSERT_TRUE(DeviceText::normalizeVersion("v9.0.0:uc:lc:b\n", version));
    TEST_ASSERT_EQUAL_STRING("v9.0.0:uc:lc:b", version.c_str());
    TEST_ASSERT_TRUE(DeviceText::normalizeVersion(std::string(DeviceText::MAX_VERSION_LENGTH, 'a'), version));

    version = "unchanged";
    TEST_ASSERT_FALSE(DeviceText::normalizeVersion("", version));
    TEST_ASSERT_FALSE(DeviceText::normalizeVersion(" \r\n", version));
    TEST_ASSERT_FALSE(DeviceText::normalizeVersion(std::string(DeviceText::MAX_VERSION_LENGTH + 1U, 'a'), version));
    TEST_ASSERT_FALSE(DeviceText::normalizeVersion("v9.0.0\nv8.0.0", version));
    TEST_ASSERT_FALSE(DeviceText::normalizeVersion("v9 beta", version));
    TEST_ASSERT_FALSE(DeviceText::normalizeVersion("a=b", version));
    TEST_ASSERT_EQUAL_STRING("unchanged", version.c_str());
}

/**
 * The Pixelix instances of the developer run script and of the supervisor are
 * found by their command line (arguments separated by NUL as in /proc).
 */
static void testPixelixCommandLine()
{
    const std::string runScript("/tmp/pixelix/program\0--work-dir\0/data/pixelix\0", 46U);
    const std::string supervised("./program\0--work-dir\0/tmp/pixelix\0", 34U);
    const std::string job("/tmp/pixelix-job/supervisor\0job\0backup\0/tmp/pixelix-job\0", 56U);

    TEST_ASSERT_TRUE(DeviceText::isPixelixCommandLine(runScript));
    TEST_ASSERT_TRUE(DeviceText::isPixelixCommandLine(supervised));
    TEST_ASSERT_TRUE(DeviceText::isPixelixCommandLine(std::string("/data/pixelix/bin/program\0--work-dir\0/data/pixelix", 50U)));
    TEST_ASSERT_FALSE(DeviceText::isPixelixCommandLine(job));
    TEST_ASSERT_FALSE(DeviceText::isPixelixCommandLine(""));
    TEST_ASSERT_FALSE(DeviceText::isPixelixCommandLine(std::string("/bin/zkgui\0", 11U)));
}

/**
 * The state of res: stock, Pixelix (bootstrap library and fallback
 * configuration) or unknown.
 */
static void testResState()
{
    TEST_ASSERT_EQUAL_STRING("stock", DeviceText::resState(STOCK_CFG, false, false));
    TEST_ASSERT_EQUAL_STRING("pixelix", DeviceText::resState(PIXELIX_CFG, true, true));
    TEST_ASSERT_EQUAL_STRING("unknown", DeviceText::resState(PIXELIX_CFG, true, false));
    TEST_ASSERT_EQUAL_STRING("unknown", DeviceText::resState(STOCK_CFG, true, false));
    TEST_ASSERT_EQUAL_STRING("unknown", DeviceText::resState("", false, false));
}

/**
 * The SHA-256 of the FIPS 180-2 test vectors.
 */
static void testSha256Vectors()
{
    TEST_ASSERT_EQUAL_STRING("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", sha256Of("").c_str());
    TEST_ASSERT_EQUAL_STRING("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", sha256Of("abc").c_str());
    TEST_ASSERT_EQUAL_STRING("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
        sha256Of("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq").c_str());
}

/**
 * Many small updates give the same digest as one, also across block borders.
 */
static void testSha256Chunked()
{
    const std::string text(1000000U, 'a');
    Sha256            sha;
    size_t            pos = 0U;

    while (text.size() > pos)
    {
        const size_t chunk = ((text.size() - pos) < 13U) ? (text.size() - pos) : 13U;

        sha.update(reinterpret_cast<const uint8_t*>(&text[pos]), chunk);
        pos += chunk;
    }

    TEST_ASSERT_EQUAL_STRING("cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", sha.finishHex().c_str());
}
