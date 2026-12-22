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
 * @file   UploadStager.cpp
 * @brief  Validates an uploaded firmware or filesystem archive and stages it
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "UploadStager.h"
#include "Tc002UpdatePaths.h"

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

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static uint64_t getSpaceAboveReserve(uint64_t space, uint64_t reserve);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Key of the available memory in /proc/meminfo. */
static const char* MEM_AVAILABLE_KEY   = "MemAvailable:";

/** Maximum number of digits of a /proc/meminfo value, which can not overflow in byte. */
static const size_t MEMINFO_MAX_DIGITS = 15U;

/** Error: the data is no ARM Linux executable. */
static const char* ERR_NOT_EXECUTABLE  = "The file is not an ARM Linux executable.";

/** Error: the firmware is too small. */
static const char* ERR_TOO_SMALL       = "The firmware is too small.";

/** Error: the archive is invalid. */
static const char* ERR_INVALID_ARCHIVE = "The file is not a valid filesystem archive.";

/** Error: the archive is incomplete. */
static const char* ERR_INCOMPLETE      = "The filesystem archive is incomplete.";

/** Error: not enough free space. */
static const char* ERR_NO_SPACE        = "Not enough free space.";

/** Error: the chunk does not continue the upload. */
static const char* ERR_CHUNK           = "Unexpected upload data.";

/** Error: writing the file failed. */
static const char* ERR_WRITE           = "Failed to write the file.";

/** Error: the upload was aborted. */
static const char* ERR_ABORTED         = "The upload was aborted.";

/******************************************************************************
 * Public Methods
 *****************************************************************************/

UploadStager::UploadStager(IFileOps& ops, const std::string& path, Kind kind, uint64_t freeBytes) :
    m_ops(ops),
    m_path(path),
    m_partPath(path + Tc002UpdatePaths::PART_SUFFIX),
    m_kind(kind),
    m_freeBytes(freeBytes),
    m_received(0U),
    m_isOpen(false),
    m_isFinished(false),
    m_error(nullptr),
    m_header(),
    m_headerFill(0U),
    m_sink(),
    m_reader()
{
    m_reader.begin(m_sink);
}

UploadStager::~UploadStager()
{
    abort();
}

bool UploadStager::onChunk(size_t index, const uint8_t* data, size_t size)
{
    bool isSuccessful = false;

    if ((true == m_isFinished) || (nullptr != m_error))
    {
        /* Guard path: the upload is finished or failed already. */
    }
    else if ((nullptr == data) && (0U != size))
    {
        fail(ERR_CHUNK);
    }
    else if (static_cast<uint64_t>(index) != m_received)
    {
        fail(ERR_CHUNK);
    }
    else if (static_cast<uint64_t>(size) > (m_freeBytes - m_received)) /* m_received never exceeds m_freeBytes. */
    {
        fail(ERR_NO_SPACE);
    }
    else if (false == open())
    {
        fail(ERR_WRITE);
    }
    else if (false == validate(data, size))
    {
        /* Error is set already. */
    }
    else if ((0U != size) && (false == m_ops.write(data, size)))
    {
        fail(ERR_WRITE);
    }
    else
    {
        m_received   += static_cast<uint64_t>(size);
        isSuccessful  = true;
    }

    return isSuccessful;
}

bool UploadStager::onFinal()
{
    bool isSuccessful = false;

    if (true == m_isFinished)
    {
        isSuccessful = (nullptr == m_error);
    }
    else if (nullptr != m_error)
    {
        /* Guard path: the upload failed already. */
    }
    else if ((KIND_FIRMWARE == m_kind) && ((ElfCheck::HEADER_SIZE > m_headerFill) || (MIN_FIRMWARE_SIZE > m_received)))
    {
        fail(ERR_TOO_SMALL);
    }
    else if ((KIND_FILESYSTEM == m_kind) && (false == m_reader.isComplete()))
    {
        fail(ERR_INCOMPLETE);
    }
    else if (false == m_isOpen)
    {
        /* Not reachable with the checks above: a valid upload has content. */
        fail(ERR_WRITE);
    }
    else
    {
        const bool isClosed = m_ops.closeWrite();

        m_isOpen            = false;

        if (false == isClosed)
        {
            fail(ERR_WRITE);
        }
        else if (false == m_ops.rename(m_partPath, m_path))
        {
            fail(ERR_WRITE);
        }
        else
        {
            isSuccessful = true;
        }
    }

    m_isFinished = true;

    return isSuccessful;
}

uint64_t UploadStager::getMaxUploadSize(Kind kind, uint64_t tmpFree, uint64_t memAvailable, uint64_t dataFree)
{
    const uint64_t dataReserve = (KIND_FIRMWARE == kind) ? Tc002UpdatePaths::PROGRAM_DATA_RESERVE : Tc002UpdatePaths::ARCHIVE_DATA_RESERVE;
    const uint64_t memSpace    = getSpaceAboveReserve(memAvailable, Tc002UpdatePaths::MEMORY_RESERVE);
    const uint64_t dataSpace   = getSpaceAboveReserve(dataFree, dataReserve);
    uint64_t       maxSize     = Tc002UpdatePaths::MAX_UPLOAD_SIZE;

    if (tmpFree < maxSize)
    {
        maxSize = tmpFree;
    }

    if (memSpace < maxSize)
    {
        maxSize = memSpace;
    }

    if (dataSpace < maxSize)
    {
        maxSize = dataSpace;
    }

    return maxSize;
}

bool UploadStager::parseMemAvailable(const char* text, uint64_t& bytes)
{
    bool        isFound = false;
    const char* key     = (nullptr == text) ? nullptr : strstr(text, MEM_AVAILABLE_KEY);

    /* The key must start a line. Every step moves forward in the text, so the loop ends. */
    while ((nullptr != key) && (text != key) && ('\n' != key[-1]))
    {
        key = strstr(&key[1], MEM_AVAILABLE_KEY);
    }

    if (nullptr != key)
    {
        const char* pos    = &key[strlen(MEM_AVAILABLE_KEY)];
        uint64_t    kib    = 0U;
        size_t      digits = 0U;

        while (' ' == *pos)
        {
            ++pos;
        }

        while ((MEMINFO_MAX_DIGITS > digits) && ('0' <= pos[digits]) && ('9' >= pos[digits]))
        {
            kib = (kib * 10U) + static_cast<uint64_t>(pos[digits] - '0');
            ++digits;
        }

        /* A value with more digits than allowed is rejected, not cut. */
        if ((0U < digits) && (('0' > pos[digits]) || ('9' < pos[digits])))
        {
            bytes   = kib * 1024U;
            isFound = true;
        }
    }

    return isFound;
}

void UploadStager::abort()
{
    if (false == m_isFinished)
    {
        fail(ERR_ABORTED);
        m_isFinished = true;
    }
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool UploadStager::open()
{
    bool isSuccessful = true;

    if (false == m_isOpen)
    {
        const size_t slash = m_path.rfind('/');

        if ((std::string::npos != slash) && (0U < slash) && (false == m_ops.makeDirs(m_path.substr(0U, slash))))
        {
            isSuccessful = false;
        }
        else if (false == m_ops.openWrite(m_partPath))
        {
            isSuccessful = false;
        }
        else
        {
            m_isOpen = true;
        }
    }

    return isSuccessful;
}

bool UploadStager::validate(const uint8_t* data, size_t size)
{
    bool isValid = true;

    if (KIND_FIRMWARE == m_kind)
    {
        if (ElfCheck::HEADER_SIZE > m_headerFill)
        {
            size_t count = ElfCheck::HEADER_SIZE - m_headerFill;

            if (count > size)
            {
                count = size;
            }

            if (0U < count)
            {
                (void)memcpy(&m_header[m_headerFill], data, count);
                m_headerFill += count;
            }

            if ((ElfCheck::HEADER_SIZE == m_headerFill) && (false == ElfCheck::isArmExecutable(m_header, m_headerFill)))
            {
                fail(ERR_NOT_EXECUTABLE);
                isValid = false;
            }
        }
    }
    else if (false == m_reader.feed(data, size))
    {
        fail(ERR_INVALID_ARCHIVE);
        isValid = false;
    }
    else
    {
        /* Valid archive data so far. */
    }

    return isValid;
}

void UploadStager::fail(const char* error)
{
    if (nullptr == m_error)
    {
        m_error = error;
    }

    if (true == m_isOpen)
    {
        (void)m_ops.closeWrite();
        m_isOpen = false;
    }

    (void)m_ops.remove(m_partPath);
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Get the part of a space above a reserve.
 *
 * @param[in] space     Space in byte
 * @param[in] reserve   Reserve in byte
 *
 * @return Space above the reserve in byte, 0 if the space does not exceed the reserve.
 */
static uint64_t getSpaceAboveReserve(uint64_t space, uint64_t reserve)
{
    return (reserve < space) ? (space - reserve) : 0U;
}
