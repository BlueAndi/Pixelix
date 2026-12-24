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
 * @file   TestDataMerger.cpp
 * @brief  Tests of the data merger
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <stdio.h>
#include <string.h>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include <DataMerger.h>
#include <TarReader.h>
#include "UpdateTestHelper.h"

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/** Archive file: path and content. */
typedef std::pair<std::string, std::string> ArchiveFile;

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void testMergeOverwritesAndKeepsState();
static void testMergeRemovesStaleFiles();
static void testManifestWrittenLast();
static void testTruncatedInFirstFileLeavesDataUnchanged();
static void testTruncatedAfterFirstFileReplacesOnlyCompleteFiles();
static void testAbortRemovesTmp();
static void testNoOldManifest();
static void testStaleKeyWithDotDotIsNotRemoved();
static void testStaleTlsKeyIsNotRemoved();
static void testArchiveWithTlsEntryIsRejected();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Work directory of the tests. */
static const char* WORK = "/data/pixelix";

/******************************************************************************
 * Public Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

/**
 * Run all data merger tests (called by the shared test runner).
 */
void runDataMergerTests()
{
    RUN_TEST(testMergeOverwritesAndKeepsState);
    RUN_TEST(testMergeRemovesStaleFiles);
    RUN_TEST(testManifestWrittenLast);
    RUN_TEST(testTruncatedInFirstFileLeavesDataUnchanged);
    RUN_TEST(testTruncatedAfterFirstFileReplacesOnlyCompleteFiles);
    RUN_TEST(testAbortRemovesTmp);
    RUN_TEST(testNoOldManifest);
    RUN_TEST(testStaleKeyWithDotDotIsNotRemoved);
    RUN_TEST(testStaleTlsKeyIsNotRemoved);
    RUN_TEST(testArchiveWithTlsEntryIsRejected);
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Build a manifest text.
 *
 * @param[in] keys  Keys
 *
 * @return Manifest
 */
static std::string makeManifest(const std::vector<std::string>& keys)
{
    std::string text = "{";

    for (size_t i = 0U; i < keys.size(); ++i)
    {
        text += (0U == i) ? "" : ",";
        text += "\"" + keys[i] + "\":[1,\"x\"]";
    }

    return text + "}";
}

/**
 * Feed bytes to the reader.
 *
 * @param[in] reader    Reader
 * @param[in] archive   Archive
 * @param[in] size      Number of bytes to feed
 *
 * @return Result of the reader
 */
static bool feed(TarReader& reader, const std::string& archive, size_t size)
{
    return reader.feed(reinterpret_cast<const uint8_t*>(archive.data()), size);
}

/**
 * Build the archive: files and the manifest, with end marker.
 *
 * @param[in] manifestKeys  Keys of the new manifest
 * @param[in] files         Archive paths and contents
 *
 * @return Archive
 */
static std::string makeArchive(const std::vector<std::string>& manifestKeys, const std::vector<ArchiveFile>& files)
{
    std::string archive;

    for (size_t i = 0U; i < files.size(); ++i)
    {
        archive += makeTarEntry(files[i].first, files[i].second);
    }

    archive += makeTarEntry("data.manifest", makeManifest(manifestKeys));
    archive += std::string(1024U, '\0');

    return archive;
}

/**
 * Apply an archive completely.
 *
 * @param[in] ops       File operations
 * @param[in] archive   Archive
 *
 * @return true if everything succeeded
 */
static bool applyArchive(FakeFileOps& ops, const std::string& archive)
{
    DataMerger merger(ops, WORK);
    TarReader  reader;
    bool       isOk = merger.begin();

    reader.begin(merger);
    isOk = isOk && feed(reader, archive, archive.size()) && reader.isComplete() && merger.finish();

    return isOk;
}

/**
 * Existing state outside the manifest survives, manifest files are replaced.
 */
static void testMergeOverwritesAndKeepsState()
{
    FakeFileOps ops;

    ops.files["/data/pixelix/data/configuration/slot.json"] = "state";
    ops.files["/data/pixelix/data/a.txt"]                   = "old";
    ops.files["/data/pixelix/data.manifest"]                = makeManifest({ "a.txt" });

    TEST_ASSERT_TRUE(applyArchive(ops, makeArchive({ "a.txt" }, { { "data/a.txt", "new" } })));

    TEST_ASSERT_EQUAL_STRING("state", ops.files["/data/pixelix/data/configuration/slot.json"].c_str());
    TEST_ASSERT_EQUAL_STRING("new", ops.files["/data/pixelix/data/a.txt"].c_str());
    TEST_ASSERT_TRUE(ops.files.end() == ops.files.find("/data/pixelix/data/a.txt.tmp"));
    TEST_ASSERT_TRUE(ops.files.end() != ops.files.find("/data/pixelix/data.manifest"));
}

/**
 * A key of the old manifest, which is missing in the new one, is removed.
 */
static void testMergeRemovesStaleFiles()
{
    FakeFileOps ops;

    ops.files["/data/pixelix/data/old.js"]   = "old";
    ops.files["/data/pixelix/data/a.txt"]    = "old";
    ops.files["/data/pixelix/data.manifest"] = makeManifest({ "old.js", "a.txt" });

    TEST_ASSERT_TRUE(applyArchive(ops, makeArchive({ "a.txt" }, { { "data/a.txt", "new" } })));

    TEST_ASSERT_TRUE(ops.files.end() == ops.files.find("/data/pixelix/data/old.js"));
    TEST_ASSERT_TRUE(ops.files.end() != ops.files.find("/data/pixelix/data/a.txt"));
}

/**
 * The manifest is the last file which is put in place.
 */
static void testManifestWrittenLast()
{
    FakeFileOps ops;

    TEST_ASSERT_TRUE(applyArchive(ops, makeArchive({ "a.txt", "b.txt" }, { { "data/a.txt", "a" }, { "data/b.txt", "b" } })));

    TEST_ASSERT_EQUAL_UINT32(3U, static_cast<uint32_t>(ops.renames.size()));
    TEST_ASSERT_EQUAL_STRING("/data/pixelix/data.manifest", ops.renames.back().c_str());
    TEST_ASSERT_EQUAL_STRING(makeManifest({ "a.txt", "b.txt" }).c_str(), ops.files["/data/pixelix/data.manifest"].c_str());
}

/**
 * A truncation inside the first file changes nothing except the removed old
 * manifest and the temporary file.
 */
static void testTruncatedInFirstFileLeavesDataUnchanged()
{
    FakeFileOps ops;

    ops.files["/data/pixelix/data/a.txt"]       = "old";
    ops.files["/data/pixelix/data/old.js"]      = "old";
    ops.files["/data/pixelix/data.manifest"]    = makeManifest({ "a.txt", "old.js" });

    std::map<std::string, std::string> expected = ops.files;
    expected.erase("/data/pixelix/data.manifest");

    const std::string archive = makeArchive({ "a.txt" }, { { "data/a.txt", std::string(1000U, 'n') }, { "data/b.txt", "b" } });
    DataMerger        merger(ops, WORK);
    TarReader         reader;

    TEST_ASSERT_TRUE(merger.begin());
    reader.begin(merger);
    TEST_ASSERT_TRUE(feed(reader, archive, 800U));
    TEST_ASSERT_FALSE(reader.isComplete());

    /* finish() is not called. */
    ops.files.erase("/data/pixelix/data/a.txt.tmp");
    TEST_ASSERT_TRUE(expected == ops.files);
}

/**
 * Files are replaced one by one: complete files are in place, the rest is untouched.
 */
static void testTruncatedAfterFirstFileReplacesOnlyCompleteFiles()
{
    FakeFileOps ops;

    ops.files["/data/pixelix/data/a.txt"]    = "old";
    ops.files["/data/pixelix/data/b.txt"]    = "old";
    ops.files["/data/pixelix/data.manifest"] = makeManifest({ "a.txt", "b.txt" });

    const std::string archive                = makeArchive({ "a.txt", "b.txt" }, { { "data/a.txt", "new" }, { "data/b.txt", std::string(1000U, 'n') } });
    DataMerger        merger(ops, WORK);
    TarReader         reader;

    TEST_ASSERT_TRUE(merger.begin());
    reader.begin(merger);
    TEST_ASSERT_TRUE(feed(reader, archive, 1024U + 512U + 100U));
    TEST_ASSERT_FALSE(reader.isComplete());

    TEST_ASSERT_EQUAL_STRING("new", ops.files["/data/pixelix/data/a.txt"].c_str());
    TEST_ASSERT_EQUAL_STRING("old", ops.files["/data/pixelix/data/b.txt"].c_str());
    TEST_ASSERT_TRUE(ops.files.end() == ops.files.find("/data/pixelix/data.manifest"));
    TEST_ASSERT_FALSE(merger.finish());
}

/**
 * An abort closes the open file and removes the temporary file.
 */
static void testAbortRemovesTmp()
{
    FakeFileOps ops;
    DataMerger  merger(ops, WORK);
    const char  content[] = "abc";

    TEST_ASSERT_TRUE(merger.begin());
    TEST_ASSERT_TRUE(merger.onFileBegin("data/a.txt", 10U));
    TEST_ASSERT_TRUE(merger.onFileData(reinterpret_cast<const uint8_t*>(content), 3U));
    TEST_ASSERT_TRUE(ops.isWriting);
    TEST_ASSERT_FALSE(merger.finish());

    merger.abort();

    TEST_ASSERT_FALSE(ops.isWriting);
    TEST_ASSERT_TRUE(ops.files.end() == ops.files.find("/data/pixelix/data/a.txt.tmp"));
    TEST_ASSERT_TRUE(ops.files.end() == ops.files.find("/data/pixelix/data/a.txt"));
}

/**
 * Without an old manifest nothing is removed.
 */
static void testNoOldManifest()
{
    FakeFileOps ops;

    ops.files["/data/pixelix/data/keep.txt"] = "keep";

    TEST_ASSERT_TRUE(applyArchive(ops, makeArchive({ "a.txt" }, { { "data/a.txt", "new" } })));

    TEST_ASSERT_EQUAL_STRING("keep", ops.files["/data/pixelix/data/keep.txt"].c_str());
    TEST_ASSERT_EQUAL_STRING("new", ops.files["/data/pixelix/data/a.txt"].c_str());
}

/**
 * A stale key with a parent directory component is untrusted and not removed.
 */
static void testStaleKeyWithDotDotIsNotRemoved()
{
    FakeFileOps ops;

    ops.files["/data/pixelix/data/../victim.txt"] = "victim";
    ops.files["/data/pixelix/data/old.js"]        = "old";
    ops.files["/data/pixelix/data.manifest"]      = makeManifest({ "../victim.txt", "/abs.txt", "old.js" });

    TEST_ASSERT_TRUE(applyArchive(ops, makeArchive({ "a.txt" }, { { "data/a.txt", "new" } })));

    TEST_ASSERT_TRUE(ops.files.end() != ops.files.find("/data/pixelix/data/../victim.txt"));
    for (size_t i = 0U; i < ops.removes.size(); ++i)
    {
        TEST_ASSERT_TRUE(std::string::npos == ops.removes[i].find(".."));
        TEST_ASSERT_TRUE(std::string::npos == ops.removes[i].find("abs.txt"));
    }
    TEST_ASSERT_TRUE(ops.files.end() == ops.files.find("/data/pixelix/data/old.js"));
}

/**
 * A stale key in the protected TLS directory is never removed, the TLS
 * credentials of the web server are generated at runtime.
 */
static void testStaleTlsKeyIsNotRemoved()
{
    FakeFileOps ops;

    ops.files["/data/pixelix/data/tls/key.pem"]  = "key";
    ops.files["/data/pixelix/data/tls/cert.pem"] = "cert";
    ops.files["/data/pixelix/data.manifest"]     = makeManifest({ "tls/key.pem", "TLS/cert.pem", "./tls/cert.pem" });

    TEST_ASSERT_TRUE(applyArchive(ops, makeArchive({ "a.txt" }, { { "data/a.txt", "new" } })));

    TEST_ASSERT_EQUAL_STRING("key", ops.files["/data/pixelix/data/tls/key.pem"].c_str());
    TEST_ASSERT_EQUAL_STRING("cert", ops.files["/data/pixelix/data/tls/cert.pem"].c_str());
    for (size_t i = 0U; i < ops.removes.size(); ++i)
    {
        TEST_ASSERT_TRUE(std::string::npos == ops.removes[i].find("tls"));
        TEST_ASSERT_TRUE(std::string::npos == ops.removes[i].find("TLS"));
    }
}

/**
 * An archive, which would write into the protected TLS directory, is rejected
 * and the TLS credentials are kept.
 */
static void testArchiveWithTlsEntryIsRejected()
{
    FakeFileOps ops;

    ops.files["/data/pixelix/data/tls/key.pem"] = "key";

    TEST_ASSERT_FALSE(applyArchive(ops, makeArchive({ "tls/key.pem" }, { { "data/tls/key.pem", "evil" } })));
    TEST_ASSERT_EQUAL_STRING("key", ops.files["/data/pixelix/data/tls/key.pem"].c_str());
    TEST_ASSERT_TRUE(ops.files.end() == ops.files.find("/data/pixelix/data/tls/key.pem.tmp"));

    TEST_ASSERT_FALSE(applyArchive(ops, makeArchive({ "x" }, { { "data/TLS./key.pem", "evil" } })));
    TEST_ASSERT_TRUE(ops.files.end() == ops.files.find("/data/pixelix/data/TLS./key.pem"));
}
