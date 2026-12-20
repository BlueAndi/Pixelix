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
 * @brief  Test the ELF check, the tar reader and the manifest parser.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include <ElfCheck.h>
#include <TarReader.h>
#include <ManifestKeys.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/** Sink which records all events as text. */
class RecordingSink : public ITarSink
{
public:

    RecordingSink() :
        ITarSink(),
        events(),
        content()
    {
    }

    bool onDirectory(const std::string& path) final
    {
        events.push_back("D:" + path);
        return true;
    }

    bool onFileBegin(const std::string& path, uint32_t size) final
    {
        events.push_back("B:" + path + ":" + std::to_string(size));
        return true;
    }

    bool onFileData(const uint8_t* data, size_t size) final
    {
        content.append(reinterpret_cast<const char*>(data), size);
        return true;
    }

    bool onFileEnd() final
    {
        events.push_back("E");
        return true;
    }

    std::vector<std::string> events;  /**< Recorded events */
    std::string              content; /**< Received file content */
};

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void testElfAcceptsArmExecutable();
static void testElfRejectsX86AndShort();
static void testTarSingleFileAnyChunkSize();
static void testTarDirectory();
static void testTarRejectsDotDot();
static void testTarRejectsAbsolute();
static void testTarRejectsSymlink();
static void testTarRejectsBadChecksum();
static void testTarRejectsOtherTopLevel();
static void testTarIncompleteIsNotComplete();
static void testTarPrefixAndManifest();
static void testManifestKeys();
static void testManifestRejectsArray();
static void testManifestEmptyAndWhitespace();
static void testManifestRejectsBadShape();

/** Tests of the data merger (TestDataMerger.cpp). */
extern void runDataMergerTests();

/** Tests of the upload stager (TestUploadStager.cpp). */
extern void runUploadStagerTests();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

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

    RUN_TEST(testElfAcceptsArmExecutable);
    RUN_TEST(testElfRejectsX86AndShort);
    RUN_TEST(testTarSingleFileAnyChunkSize);
    RUN_TEST(testTarDirectory);
    RUN_TEST(testTarRejectsDotDot);
    RUN_TEST(testTarRejectsAbsolute);
    RUN_TEST(testTarRejectsSymlink);
    RUN_TEST(testTarRejectsBadChecksum);
    RUN_TEST(testTarRejectsOtherTopLevel);
    RUN_TEST(testTarIncompleteIsNotComplete);
    RUN_TEST(testTarPrefixAndManifest);
    RUN_TEST(testManifestKeys);
    RUN_TEST(testManifestRejectsArray);
    RUN_TEST(testManifestEmptyAndWhitespace);
    RUN_TEST(testManifestRejectsBadShape);
    runDataMergerTests();
    runUploadStagerTests();

    return UNITY_END();
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Build a ustar header block.
 *
 * @param[in] name      Name field
 * @param[in] size      File size
 * @param[in] typeflag  Type flag
 * @param[in] prefix    Prefix field
 *
 * @return 512 byte header
 */
static std::string makeHeader(const char* name, uint32_t size, char typeflag, const char* prefix = "")
{
    std::string h(512U, '\0');
    char        buf[16];

    memcpy(&h[0], name, strlen(name));
    memcpy(&h[100], "0000644", 7U);
    snprintf(buf, sizeof(buf), "%011o", static_cast<unsigned int>(size));
    memcpy(&h[124], buf, 11U);
    memcpy(&h[136], "00000000000", 11U);
    memset(&h[148], ' ', 8U);
    h[156] = typeflag;
    memcpy(&h[257], "ustar", 5U);
    memcpy(&h[263], "00", 2U);
    memcpy(&h[345], prefix, strlen(prefix));

    unsigned int sum = 0U;
    for (size_t i = 0U; i < h.size(); ++i)
    {
        sum += static_cast<uint8_t>(h[i]);
    }
    snprintf(buf, sizeof(buf), "%06o", sum);
    memcpy(&h[148], buf, 6U);
    h[154] = '\0';
    h[155] = ' ';

    return h;
}

/**
 * Build a file entry (header, padded content).
 *
 * @param[in] name      Name
 * @param[in] content   Content
 *
 * @return Entry bytes
 */
static std::string makeFile(const char* name, const std::string& content)
{
    std::string e  = makeHeader(name, static_cast<uint32_t>(content.size()), '0');
    e             += content;
    e.append((512U - (content.size() % 512U)) % 512U, '\0');
    return e;
}

/**
 * The end of archive marker.
 *
 * @return Two zero blocks
 */
static std::string endMarker()
{
    return std::string(1024U, '\0');
}

/**
 * Feed an archive in chunks.
 *
 * @param[in] reader    Reader
 * @param[in] archive   Archive bytes
 * @param[in] chunk     Chunk size
 *
 * @return false if the reader failed
 */
static bool feedAll(TarReader& reader, const std::string& archive, size_t chunk)
{
    bool   ok  = true;
    size_t pos = 0U;

    while ((true == ok) && (pos < archive.size()))
    {
        size_t n = archive.size() - pos;
        if (n > chunk)
        {
            n = chunk;
        }
        ok   = reader.feed(reinterpret_cast<const uint8_t*>(archive.data() + pos), n);
        pos += n;
    }

    return ok;
}

/**
 * A valid ARM executable header is accepted.
 */
static void testElfAcceptsArmExecutable()
{
    uint8_t h[52U] = { 0x7FU, 'E', 'L', 'F', 1U, 1U, 1U };

    h[16]          = 2U;
    h[18]          = 40U;
    TEST_ASSERT_TRUE(ElfCheck::isArmExecutable(h, sizeof(h)));

    h[16] = 3U; /* PIE */
    TEST_ASSERT_TRUE(ElfCheck::isArmExecutable(h, sizeof(h)));
}

/**
 * Other machines, types, classes and short headers are rejected.
 */
static void testElfRejectsX86AndShort()
{
    uint8_t h[52U] = { 0x7FU, 'E', 'L', 'F', 1U, 1U, 1U };

    h[16]          = 2U;
    h[18]          = 3U; /* x86 */
    TEST_ASSERT_FALSE(ElfCheck::isArmExecutable(h, sizeof(h)));

    h[18] = 40U;
    TEST_ASSERT_FALSE(ElfCheck::isArmExecutable(h, 51U));
    TEST_ASSERT_FALSE(ElfCheck::isArmExecutable(nullptr, 52U));

    h[16] = 1U; /* relocatable */
    TEST_ASSERT_FALSE(ElfCheck::isArmExecutable(h, sizeof(h)));

    h[16] = 2U;
    h[4]  = 2U; /* 64 bit */
    TEST_ASSERT_FALSE(ElfCheck::isArmExecutable(h, sizeof(h)));

    h[4] = 1U;
    h[5] = 2U; /* big endian */
    TEST_ASSERT_FALSE(ElfCheck::isArmExecutable(h, sizeof(h)));

    h[5] = 1U;
    h[0] = 0U;
    TEST_ASSERT_FALSE(ElfCheck::isArmExecutable(h, sizeof(h)));
}

/**
 * A single file is delivered with any chunk size.
 */
static void testTarSingleFileAnyChunkSize()
{
    const std::string content(700U, 'x');
    const std::string archive  = makeFile("data/a.txt", content) + endMarker();
    const size_t      chunks[] = { 1U, 7U, 512U, 100000U };

    for (size_t i = 0U; i < (sizeof(chunks) / sizeof(chunks[0])); ++i)
    {
        RecordingSink sink;
        TarReader     reader;

        reader.begin(sink);
        TEST_ASSERT_TRUE(feedAll(reader, archive, chunks[i]));
        TEST_ASSERT_TRUE(reader.isComplete());
        TEST_ASSERT_EQUAL_UINT32(2U, sink.events.size());
        TEST_ASSERT_EQUAL_STRING("B:data/a.txt:700", sink.events[0].c_str());
        TEST_ASSERT_EQUAL_STRING("E", sink.events[1].c_str());
        TEST_ASSERT_TRUE(content == sink.content);
    }
}

/**
 * A directory has its trailing slash removed.
 */
static void testTarDirectory()
{
    RecordingSink     sink;
    TarReader         reader;
    const std::string archive = makeHeader("data/js/", 0U, '5') + makeFile("data/js/x", "") + endMarker();

    reader.begin(sink);
    TEST_ASSERT_TRUE(feedAll(reader, archive, 13U));
    TEST_ASSERT_TRUE(reader.isComplete());
    TEST_ASSERT_EQUAL_UINT32(3U, sink.events.size());
    TEST_ASSERT_EQUAL_STRING("D:data/js", sink.events[0].c_str());
    TEST_ASSERT_EQUAL_STRING("B:data/js/x:0", sink.events[1].c_str());
    TEST_ASSERT_EQUAL_STRING("E", sink.events[2].c_str());
}

/**
 * A path with a parent component is rejected.
 */
static void testTarRejectsDotDot()
{
    RecordingSink sink;
    TarReader     reader;

    reader.begin(sink);
    TEST_ASSERT_FALSE(feedAll(reader, makeFile("data/../x", "a") + endMarker(), 512U));
    TEST_ASSERT_FALSE(reader.isComplete());
    TEST_ASSERT_FALSE(reader.feed(reinterpret_cast<const uint8_t*>("a"), 1U)); /* stays failed */
}

/**
 * An absolute path is rejected.
 */
static void testTarRejectsAbsolute()
{
    RecordingSink sink;
    TarReader     reader;

    reader.begin(sink);
    TEST_ASSERT_FALSE(feedAll(reader, makeFile("/data/x", "a") + endMarker(), 512U));
}

/**
 * A symbolic link is rejected.
 */
static void testTarRejectsSymlink()
{
    RecordingSink sink;
    TarReader     reader;

    reader.begin(sink);
    TEST_ASSERT_FALSE(feedAll(reader, makeHeader("data/l", 0U, '2') + endMarker(), 512U));
}

/**
 * A wrong header checksum is rejected.
 */
static void testTarRejectsBadChecksum()
{
    RecordingSink sink;
    TarReader     reader;
    std::string   archive = makeFile("data/a", "a") + endMarker();

    archive[0]            = 'e'; /* changes the name, checksum no longer matches */
    reader.begin(sink);
    TEST_ASSERT_FALSE(feedAll(reader, archive, 512U));
}

/**
 * Other top level names are rejected.
 */
static void testTarRejectsOtherTopLevel()
{
    const char* names[] = { "etc/x", "database", "data2/x", "data.manifest2" };

    for (size_t i = 0U; i < (sizeof(names) / sizeof(names[0])); ++i)
    {
        RecordingSink sink;
        TarReader     reader;

        reader.begin(sink);
        TEST_ASSERT_FALSE(feedAll(reader, makeFile(names[i], "a") + endMarker(), 512U));
    }
}

/**
 * Without the end of archive marker it is not complete.
 */
static void testTarIncompleteIsNotComplete()
{
    RecordingSink sink;
    TarReader     reader;

    reader.begin(sink);
    TEST_ASSERT_TRUE(feedAll(reader, makeFile("data/a", "abc"), 512U));
    TEST_ASSERT_FALSE(reader.isComplete());
    TEST_ASSERT_TRUE(feedAll(reader, std::string(512U, '\0'), 512U));
    TEST_ASSERT_FALSE(reader.isComplete());
    TEST_ASSERT_TRUE(feedAll(reader, std::string(512U, '\0'), 512U));
    TEST_ASSERT_TRUE(reader.isComplete());
}

/**
 * The ustar prefix is joined and the manifest name is accepted.
 */
static void testTarPrefixAndManifest()
{
    RecordingSink sink;
    TarReader     reader;
    std::string   archive = makeFile("data.manifest", "{}") + makeHeader("x.txt", 0U, '\0', "data/sub") + endMarker();

    reader.begin(sink);
    TEST_ASSERT_TRUE(feedAll(reader, archive, 64U));
    TEST_ASSERT_TRUE(reader.isComplete());
    TEST_ASSERT_EQUAL_UINT32(4U, sink.events.size());
    TEST_ASSERT_EQUAL_STRING("B:data.manifest:2", sink.events[0].c_str());
    TEST_ASSERT_EQUAL_STRING("B:data/sub/x.txt:0", sink.events[2].c_str());
}

/**
 * The manifest keys are returned as UTF-8.
 */
static void testManifestKeys()
{
    /* json.dumps({"a/b.js":[1,"x"],"ä.txt":[2,"y"]}) */
    const char               text[] = "{\"a/b.js\": [1, \"x\"], \"\\u00e4.txt\": [2, \"y\"]}";
    std::vector<std::string> keys;

    TEST_ASSERT_TRUE(ManifestKeys::parse(text, strlen(text), keys));
    TEST_ASSERT_EQUAL_UINT32(2U, keys.size());
    TEST_ASSERT_EQUAL_STRING("a/b.js", keys[0].c_str());
    TEST_ASSERT_EQUAL_STRING("\xC3\xA4.txt", keys[1].c_str());

    /* Surrogate pair U+1F600 */
    const char text2[] = "{\"\\ud83d\\ude00\": [0, \"\"]}";
    TEST_ASSERT_TRUE(ManifestKeys::parse(text2, strlen(text2), keys));
    TEST_ASSERT_EQUAL_UINT32(1U, keys.size());
    TEST_ASSERT_EQUAL_STRING("\xF0\x9F\x98\x80", keys[0].c_str());
}

/**
 * An array at the top level is rejected.
 */
static void testManifestRejectsArray()
{
    const char               text[] = "[\"a\"]";
    std::vector<std::string> keys;

    TEST_ASSERT_FALSE(ManifestKeys::parse(text, strlen(text), keys));
}

/**
 * Empty object and JSON whitespace are accepted.
 */
static void testManifestEmptyAndWhitespace()
{
    std::vector<std::string> keys;
    const char               empty[] = "{}";
    const char               ws[]    = " \r\n{\n\t\"a\" :\n[ 12 ,\t\"s\" ]\r\n,\n\"b\":[0,\"\"]\n}\n ";

    TEST_ASSERT_TRUE(ManifestKeys::parse(empty, strlen(empty), keys));
    TEST_ASSERT_EQUAL_UINT32(0U, keys.size());
    TEST_ASSERT_TRUE(ManifestKeys::parse(ws, strlen(ws), keys));
    TEST_ASSERT_EQUAL_UINT32(2U, keys.size());
    TEST_ASSERT_EQUAL_STRING("a", keys[0].c_str());
    TEST_ASSERT_EQUAL_STRING("b", keys[1].c_str());
}

/**
 * Wrong shapes are rejected.
 */
static void testManifestRejectsBadShape()
{
    const char* bad[] = {
        "",
        "{",
        "{} x",
        "{\"a\": 1}",
        "{\"a\": [1]}",
        "{\"a\": [1, \"x\", 2]}",
        "{\"a\": [\"1\", \"x\"]}",
        "{\"a\": [-1, \"x\"]}",
        "{\"a\": [1.5, \"x\"]}",
        "{\"a\": [01, \"x\"]}",
        "{\"a\": [1, 2]}",
        "{\"a\": [1, \"x\"],}",
        "{\"a\": [1, \"x\"] \"b\": [1, \"x\"]}",
        "{a: [1, \"x\"]}",
        "{\"\\ud83d\": [1, \"x\"]}",
        "{\"\\q\": [1, \"x\"]}",
        "{\"a\": [1, \"x\"]"
    };

    for (size_t i = 0U; i < (sizeof(bad) / sizeof(bad[0])); ++i)
    {
        std::vector<std::string> keys;
        TEST_ASSERT_FALSE_MESSAGE(ManifestKeys::parse(bad[i], strlen(bad[i]), keys), bad[i]);
    }
}
