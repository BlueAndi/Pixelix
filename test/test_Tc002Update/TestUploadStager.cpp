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
 * @file   TestUploadStager.cpp
 * @brief  Test the stager of uploaded firmware and filesystem files.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <string>
#include <UploadStager.h>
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

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void test_firmwareAcceptsArmElf();
static void test_firmwareRejectsTooSmall();
static void test_firmwareRejectsWrongMachine();
static void test_filesystemRejectsIncompleteTar();
static void test_filesystemAcceptsValidTar();
static void test_rejectsWhenOutOfSpace();
static void test_rejectsUnexpectedIndex();
static void test_abortRemovesPart();
static void test_maxUploadSizeTakesSmallestLimit();
static void test_maxUploadSizeUnknownIsZero();
static void test_parseMemAvailable();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Staging path of the firmware. */
static const char* FIRMWARE_PATH   = "/tmp/pixelix/update/program";

/** Staging path of the filesystem archive. */
static const char* FILESYSTEM_PATH = "/tmp/pixelix/update/data.tar";

/** Plenty of free space in byte. */
static const uint64_t LARGE_SPACE  = 16U * 1024U * 1024U;

/** Minimum firmware size in byte. */
static const size_t MIN_FIRMWARE   = 102400U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

/**
 * Run all upload stager tests (called by the shared test runner).
 */
void runUploadStagerTests()
{
    RUN_TEST(test_firmwareAcceptsArmElf);
    RUN_TEST(test_firmwareRejectsTooSmall);
    RUN_TEST(test_firmwareRejectsWrongMachine);
    RUN_TEST(test_filesystemRejectsIncompleteTar);
    RUN_TEST(test_filesystemAcceptsValidTar);
    RUN_TEST(test_rejectsWhenOutOfSpace);
    RUN_TEST(test_rejectsUnexpectedIndex);
    RUN_TEST(test_abortRemovesPart);
    RUN_TEST(test_maxUploadSizeTakesSmallestLimit);
    RUN_TEST(test_maxUploadSizeUnknownIsZero);
    RUN_TEST(test_parseMemAvailable);
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Build a program image: ELF header of the given machine, filled up to size.
 *
 * @param[in] machine   ELF machine (40 is ARM)
 * @param[in] size      Image size in byte
 *
 * @return Image
 */
static std::string makeProgram(uint8_t machine, size_t size)
{
    std::string image(size, '\x55');
    const char  ident[] = { 0x7F, 'E', 'L', 'F', 1, 1, 1 };

    image.replace(0U, sizeof(ident), ident, sizeof(ident));
    image[7U]  = '\0';
    image[16U] = 2; /* ET_EXEC */
    image[17U] = '\0';
    image[18U] = static_cast<char>(machine);
    image[19U] = '\0';

    return image;
}

/**
 * Upload content in chunks like the web server does.
 *
 * @param[in] stager    Stager
 * @param[in] content   Content
 * @param[in] chunk     Chunk size
 *
 * @return Result of the last chunk call
 */
static bool upload(UploadStager& stager, const std::string& content, size_t chunk)
{
    bool   isOk = true;
    size_t pos  = 0U;

    while ((true == isOk) && (pos < content.size()))
    {
        size_t n = content.size() - pos;

        if (n > chunk)
        {
            n = chunk;
        }

        isOk  = stager.onChunk(pos, reinterpret_cast<const uint8_t*>(content.data() + pos), n);
        pos  += n;
    }

    return isOk;
}

/**
 * Build a small valid filesystem archive.
 *
 * @return Archive
 */
static std::string makeArchive()
{
    std::string archive  = makeTarEntry("data/index.html", "<html></html>");

    archive             += makeTarEntry("data.manifest", "{\"index.html\":[1,\"x\"]}");
    archive             += std::string(1024U, '\0');

    return archive;
}

/**
 * An ARM executable of plausible size is staged under the final path.
 */
static void test_firmwareAcceptsArmElf()
{
    FakeFileOps       ops;
    UploadStager      stager(ops, FIRMWARE_PATH, UploadStager::KIND_FIRMWARE, LARGE_SPACE);
    const std::string program = makeProgram(40U, MIN_FIRMWARE);

    /* Chunk size smaller than the ELF header to test its collection. */
    TEST_ASSERT_TRUE(upload(stager, program, 20U));
    TEST_ASSERT_TRUE(stager.onFinal());
    TEST_ASSERT_NULL(stager.getError());

    TEST_ASSERT_TRUE(ops.files.end() != ops.files.find(FIRMWARE_PATH));
    TEST_ASSERT_TRUE(program == ops.files[FIRMWARE_PATH]);
    TEST_ASSERT_TRUE(ops.files.end() == ops.files.find(std::string(FIRMWARE_PATH) + ".part"));
    TEST_ASSERT_FALSE(ops.isWriting);
    TEST_ASSERT_EQUAL_STRING("/tmp/pixelix/update", ops.dirs.front().c_str());
}

/**
 * A program below the minimum size is rejected and nothing is staged.
 */
static void test_firmwareRejectsTooSmall()
{
    FakeFileOps  ops;
    UploadStager stager(ops, FIRMWARE_PATH, UploadStager::KIND_FIRMWARE, LARGE_SPACE);

    TEST_ASSERT_TRUE(upload(stager, makeProgram(40U, MIN_FIRMWARE - 1U), 4096U));
    TEST_ASSERT_FALSE(stager.onFinal());
    TEST_ASSERT_NOT_NULL(stager.getError());

    TEST_ASSERT_TRUE(ops.files.empty());
    TEST_ASSERT_FALSE(ops.isWriting);

    /* An empty upload is rejected too. */
    FakeFileOps  emptyOps;
    UploadStager emptyStager(emptyOps, FIRMWARE_PATH, UploadStager::KIND_FIRMWARE, LARGE_SPACE);

    TEST_ASSERT_FALSE(emptyStager.onFinal());
    TEST_ASSERT_NOT_NULL(emptyStager.getError());
    TEST_ASSERT_TRUE(emptyOps.files.empty());
}

/**
 * A program of another machine is rejected at the header, the part file is removed.
 */
static void test_firmwareRejectsWrongMachine()
{
    FakeFileOps       ops;
    UploadStager      stager(ops, FIRMWARE_PATH, UploadStager::KIND_FIRMWARE, LARGE_SPACE);
    const std::string program = makeProgram(3U, MIN_FIRMWARE);
    const std::string part    = std::string(FIRMWARE_PATH) + ".part";

    TEST_ASSERT_FALSE(upload(stager, program, 4096U));
    TEST_ASSERT_NOT_NULL(stager.getError());

    /* Further chunks and the final call keep failing. */
    TEST_ASSERT_FALSE(stager.onChunk(4096U, reinterpret_cast<const uint8_t*>(program.data()), 16U));
    TEST_ASSERT_FALSE(stager.onFinal());

    TEST_ASSERT_TRUE(ops.files.empty());
    TEST_ASSERT_FALSE(ops.isWriting);
    TEST_ASSERT_FALSE(ops.removes.empty());
    TEST_ASSERT_EQUAL_STRING(part.c_str(), ops.removes.back().c_str());
}

/**
 * A truncated archive is rejected at the end, nothing is staged.
 */
static void test_filesystemRejectsIncompleteTar()
{
    FakeFileOps       ops;
    UploadStager      stager(ops, FILESYSTEM_PATH, UploadStager::KIND_FILESYSTEM, LARGE_SPACE);
    const std::string archive = makeArchive();

    TEST_ASSERT_TRUE(upload(stager, archive.substr(0U, archive.size() - 1024U), 700U));
    TEST_ASSERT_FALSE(stager.onFinal());
    TEST_ASSERT_NOT_NULL(stager.getError());

    TEST_ASSERT_TRUE(ops.files.empty());
    TEST_ASSERT_FALSE(ops.isWriting);
}

/**
 * A complete archive is staged under the final path.
 */
static void test_filesystemAcceptsValidTar()
{
    FakeFileOps       ops;
    UploadStager      stager(ops, FILESYSTEM_PATH, UploadStager::KIND_FILESYSTEM, LARGE_SPACE);
    const std::string archive = makeArchive() + std::string(4096U, '\0'); /* Record padding */

    TEST_ASSERT_TRUE(upload(stager, archive, 333U));
    TEST_ASSERT_TRUE(stager.onFinal());
    TEST_ASSERT_NULL(stager.getError());

    TEST_ASSERT_TRUE(archive == ops.files[FILESYSTEM_PATH]);
    TEST_ASSERT_EQUAL_UINT32(1U, static_cast<uint32_t>(ops.files.size()));
}

/**
 * An upload, which exceeds the free space, is rejected while it is received.
 */
static void test_rejectsWhenOutOfSpace()
{
    FakeFileOps       ops;
    UploadStager      stager(ops, FIRMWARE_PATH, UploadStager::KIND_FIRMWARE, MIN_FIRMWARE + 100U);
    const std::string program = makeProgram(40U, MIN_FIRMWARE + 101U);

    TEST_ASSERT_FALSE(upload(stager, program, 1024U));
    TEST_ASSERT_NOT_NULL(stager.getError());
    TEST_ASSERT_FALSE(stager.onFinal());

    TEST_ASSERT_TRUE(ops.files.empty());
    TEST_ASSERT_FALSE(ops.isWriting);

    /* Exactly the free space is fine. */
    FakeFileOps  fitOps;
    UploadStager fitStager(fitOps, FIRMWARE_PATH, UploadStager::KIND_FIRMWARE, MIN_FIRMWARE + 101U);

    TEST_ASSERT_TRUE(upload(fitStager, program, 1024U));
    TEST_ASSERT_TRUE(fitStager.onFinal());
}

/**
 * A chunk, which does not continue the received data, is rejected.
 */
static void test_rejectsUnexpectedIndex()
{
    FakeFileOps       ops;
    UploadStager      stager(ops, FIRMWARE_PATH, UploadStager::KIND_FIRMWARE, LARGE_SPACE);
    const std::string program = makeProgram(40U, 1024U);
    const uint8_t*    data    = reinterpret_cast<const uint8_t*>(program.data());

    TEST_ASSERT_TRUE(stager.onChunk(0U, data, 512U));
    TEST_ASSERT_FALSE(stager.onChunk(1024U, &data[512U], 512U));
    TEST_ASSERT_NOT_NULL(stager.getError());
    TEST_ASSERT_TRUE(ops.files.empty());
}

/**
 * An aborted upload (e.g. the client disconnected) leaves no part file.
 */
static void test_abortRemovesPart()
{
    FakeFileOps       ops;
    const std::string program = makeProgram(40U, 1024U);

    {
        UploadStager stager(ops, FIRMWARE_PATH, UploadStager::KIND_FIRMWARE, LARGE_SPACE);

        TEST_ASSERT_TRUE(stager.onChunk(0U, reinterpret_cast<const uint8_t*>(program.data()), program.size()));
        TEST_ASSERT_FALSE(ops.files.empty());

        /* Destroyed without onFinal(). */
    }

    TEST_ASSERT_TRUE(ops.files.empty());
    TEST_ASSERT_FALSE(ops.isWriting);
}

/**
 * The maximum upload size is the smallest of the constant limit, the free RAM
 * disk, the memory above 8 MiB and /data above the reserve of the kind.
 */
static void test_maxUploadSizeTakesSmallestLimit()
{
    const uint64_t KIB    = 1024U;
    const uint64_t MIB    = 1024U * KIB;
    const uint64_t PLENTY = 64U * MIB;

    /* Everything plenty: the constant limit of 4 MiB. */
    TEST_ASSERT_EQUAL_UINT64(4U * MIB, UploadStager::getMaxUploadSize(UploadStager::KIND_FIRMWARE, PLENTY, PLENTY, PLENTY));
    TEST_ASSERT_EQUAL_UINT64(4U * MIB, UploadStager::getMaxUploadSize(UploadStager::KIND_FILESYSTEM, PLENTY, PLENTY, PLENTY));

    /* The RAM disk is the smallest. */
    TEST_ASSERT_EQUAL_UINT64(3U * MIB, UploadStager::getMaxUploadSize(UploadStager::KIND_FIRMWARE, 3U * MIB, PLENTY, PLENTY));

    /* The memory above the 8 MiB reserve is the smallest. */
    TEST_ASSERT_EQUAL_UINT64(2U * MIB, UploadStager::getMaxUploadSize(UploadStager::KIND_FIRMWARE, PLENTY, 10U * MIB, PLENTY));
    TEST_ASSERT_EQUAL_UINT64(0U, UploadStager::getMaxUploadSize(UploadStager::KIND_FILESYSTEM, PLENTY, 8U * MIB, PLENTY));

    /* /data: the firmware keeps 64 KiB, the archive 512 KiB. */
    TEST_ASSERT_EQUAL_UINT64((2U * MIB) - (64U * KIB), UploadStager::getMaxUploadSize(UploadStager::KIND_FIRMWARE, PLENTY, PLENTY, 2U * MIB));
    TEST_ASSERT_EQUAL_UINT64((2U * MIB) - (512U * KIB), UploadStager::getMaxUploadSize(UploadStager::KIND_FILESYSTEM, PLENTY, PLENTY, 2U * MIB));
    TEST_ASSERT_EQUAL_UINT64(0U, UploadStager::getMaxUploadSize(UploadStager::KIND_FILESYSTEM, PLENTY, PLENTY, 512U * KIB));
}

/**
 * An unknown value (0) gives no space at all.
 */
static void test_maxUploadSizeUnknownIsZero()
{
    const uint64_t PLENTY = 64U * 1024U * 1024U;

    TEST_ASSERT_EQUAL_UINT64(0U, UploadStager::getMaxUploadSize(UploadStager::KIND_FIRMWARE, 0U, PLENTY, PLENTY));
    TEST_ASSERT_EQUAL_UINT64(0U, UploadStager::getMaxUploadSize(UploadStager::KIND_FIRMWARE, PLENTY, 0U, PLENTY));
    TEST_ASSERT_EQUAL_UINT64(0U, UploadStager::getMaxUploadSize(UploadStager::KIND_FILESYSTEM, PLENTY, PLENTY, 0U));
}

/**
 * MemAvailable is read from the start of a line in KiB; anything else is rejected.
 */
static void test_parseMemAvailable()
{
    uint64_t bytes = 7U;

    TEST_ASSERT_TRUE(UploadStager::parseMemAvailable("MemTotal:          36000 kB\nMemFree:            2000 kB\nMemAvailable:      12345 kB\nBuffers: 1 kB\n", bytes));
    TEST_ASSERT_EQUAL_UINT64(12345U * 1024U, bytes);

    TEST_ASSERT_TRUE(UploadStager::parseMemAvailable("MemAvailable: 1 kB", bytes));
    TEST_ASSERT_EQUAL_UINT64(1024U, bytes);

    /* Not at the start of a line, missing, without digits, too many digits, no text: unchanged. */
    bytes = 7U;
    TEST_ASSERT_FALSE(UploadStager::parseMemAvailable("XMemAvailable: 100 kB\n", bytes));
    TEST_ASSERT_FALSE(UploadStager::parseMemAvailable("MemTotal: 100 kB\n", bytes));
    TEST_ASSERT_FALSE(UploadStager::parseMemAvailable("MemAvailable: kB\n", bytes));
    TEST_ASSERT_FALSE(UploadStager::parseMemAvailable("MemAvailable: 1234567890123456 kB\n", bytes));
    TEST_ASSERT_FALSE(UploadStager::parseMemAvailable(nullptr, bytes));
    TEST_ASSERT_EQUAL_UINT64(7U, bytes);

    /* A later line start is found after a match inside a line. */
    TEST_ASSERT_TRUE(UploadStager::parseMemAvailable("Foo: MemAvailable: 1 kB\nMemAvailable: 2 kB\n", bytes));
    TEST_ASSERT_EQUAL_UINT64(2048U, bytes);
}
