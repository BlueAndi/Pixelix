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
 * @file   TarReader.cpp
 * @brief  Streaming reader of the ustar filesystem archive
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "TarReader.h"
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

static bool   parseOctal(const uint8_t* field, size_t length, uint32_t& value);
static size_t fieldLength(const uint8_t* field, size_t maxLength);
static bool   isPathValid(const std::string& path);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Maximum path length. */
static const size_t MAX_PATH_LENGTH = 255U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

TarReader::TarReader() :
    m_sink(nullptr),
    m_state(STATE_FAILED),
    m_block(),
    m_blockFill(0U),
    m_remaining(0U),
    m_padding(0U),
    m_zeroBlocks(0U)
{
}

void TarReader::begin(ITarSink& sink)
{
    m_sink       = &sink;
    m_state      = STATE_HEADER;
    m_blockFill  = 0U;
    m_remaining  = 0U;
    m_padding    = 0U;
    m_zeroBlocks = 0U;
}

bool TarReader::feed(const uint8_t* data, size_t size)
{
    bool   isOk = (STATE_FAILED != m_state);
    size_t pos  = 0U;

    if ((nullptr == data) && (0U != size))
    {
        isOk = fail();
    }

    while ((true == isOk) && (pos < size))
    {
        const size_t avail = size - pos;

        if (STATE_HEADER == m_state)
        {
            size_t n = BLOCK_SIZE - m_blockFill;

            if (n > avail)
            {
                n = avail;
            }

            memcpy(&m_block[m_blockFill], &data[pos], n);
            m_blockFill += n;
            pos         += n;

            if (BLOCK_SIZE == m_blockFill)
            {
                m_blockFill = 0U;
                isOk        = processHeader();
            }
        }
        else if (STATE_DATA == m_state)
        {
            size_t n = avail;

            if (n > m_remaining)
            {
                n = m_remaining;
            }

            if (false == m_sink->onFileData(&data[pos], n))
            {
                isOk = fail();
            }
            else
            {
                m_remaining -= static_cast<uint32_t>(n);
                pos         += n;

                if (0U == m_remaining)
                {
                    if (false == m_sink->onFileEnd())
                    {
                        isOk = fail();
                    }
                    else
                    {
                        m_state = (0U == m_padding) ? STATE_HEADER : STATE_PADDING;
                    }
                }
            }
        }
        else if (STATE_PADDING == m_state)
        {
            size_t n = avail;

            if (n > m_padding)
            {
                n = m_padding;
            }

            m_padding -= n;
            pos       += n;

            if (0U == m_padding)
            {
                m_state = STATE_HEADER;
            }
        }
        else
        {
            /* Done: ignore trailing bytes. */
            pos = size;
        }
    }

    return isOk;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool TarReader::processHeader()
{
    bool isOk      = true;
    bool isZero    = true;
    bool isHandled = false;

    for (size_t i = 0U; i < BLOCK_SIZE; ++i)
    {
        if (0U != m_block[i])
        {
            isZero = false;
            break;
        }
    }

    if (true == isZero)
    {
        ++m_zeroBlocks;
        if (2U <= m_zeroBlocks)
        {
            m_state = STATE_DONE;
        }
        isHandled = true;
    }
    else
    {
        m_zeroBlocks = 0U;
    }

    if (false == isHandled)
    {
        uint32_t checksum = 0U;
        uint32_t expected = 0U;
        uint32_t sum      = 0U;
        uint32_t size     = 0U;

        for (size_t i = 0U; i < BLOCK_SIZE; ++i)
        {
            const bool isChecksumField  = ((148U <= i) && (156U > i));
            sum                        += (true == isChecksumField) ? static_cast<uint32_t>(' ') : static_cast<uint32_t>(m_block[i]);
        }

        if ((false == parseOctal(&m_block[148U], 8U, checksum)) || (checksum != sum))
        {
            isOk = false;
        }
        else if (0 != memcmp(&m_block[257U], "ustar", 5U))
        {
            isOk = false;
        }
        else if (false == parseOctal(&m_block[124U], 12U, size))
        {
            isOk = false;
        }
        else
        {
            const uint8_t typeflag = m_block[156U];
            const size_t  nameLen  = fieldLength(&m_block[0U], 100U);
            const size_t  preLen   = fieldLength(&m_block[345U], 155U);
            std::string   path;

            if (0U < preLen)
            {
                path.assign(reinterpret_cast<const char*>(&m_block[345U]), preLen);
                path += '/';
            }
            path.append(reinterpret_cast<const char*>(&m_block[0U]), nameLen);

            if (('5' == typeflag) || ('0' == typeflag) || (0U == typeflag))
            {
                const bool isDir = ('5' == typeflag);

                if (true == isDir)
                {
                    while ((false == path.empty()) && ('/' == path[path.size() - 1U]))
                    {
                        path.erase(path.size() - 1U);
                    }
                }

                if (false == isPathValid(path))
                {
                    isOk = false;
                }
                else if (true == isDir)
                {
                    isOk = m_sink->onDirectory(path);
                }
                else if (false == m_sink->onFileBegin(path, size))
                {
                    isOk = false;
                }
                else
                {
                    m_remaining = size;
                    m_padding   = (BLOCK_SIZE - (static_cast<size_t>(size) % BLOCK_SIZE)) % BLOCK_SIZE;

                    if (0U == size)
                    {
                        isOk = m_sink->onFileEnd();
                    }
                    else
                    {
                        m_state = STATE_DATA;
                    }
                }
            }
            else
            {
                isOk = false;
            }
        }
    }

    if (false == isOk)
    {
        isOk = fail();
    }

    return isOk;
}

bool TarReader::fail()
{
    m_state = STATE_FAILED;
    return false;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Parse an octal field, terminated by NUL or space, with optional leading spaces.
 *
 * @param[in]  field    Field
 * @param[in]  length   Field length
 * @param[out] value    Value
 *
 * @return If valid, it returns true otherwise false.
 */
static bool parseOctal(const uint8_t* field, size_t length, uint32_t& value)
{
    bool     isOk   = true;
    size_t   idx    = 0U;
    size_t   digits = 0U;
    uint64_t result = 0U;

    while ((idx < length) && (' ' == field[idx]))
    {
        ++idx;
    }

    while ((idx < length) && ('0' <= field[idx]) && ('7' >= field[idx]))
    {
        result = (result << 3U) | static_cast<uint64_t>(field[idx] - '0');
        ++digits;
        ++idx;

        if (0xFFFFFFFFULL < result)
        {
            isOk = false;
            break;
        }
    }

    if ((true == isOk) && (0U < digits))
    {
        /* Only terminators may follow. */
        while (idx < length)
        {
            if ((0U != field[idx]) && (' ' != field[idx]))
            {
                isOk = false;
                break;
            }
            ++idx;
        }
    }
    else
    {
        isOk = false;
    }

    if (true == isOk)
    {
        value = static_cast<uint32_t>(result);
    }

    return isOk;
}

/**
 * Length of a NUL terminated field.
 *
 * @param[in] field     Field
 * @param[in] maxLength Field size
 *
 * @return Length without the terminator
 */
static size_t fieldLength(const uint8_t* field, size_t maxLength)
{
    size_t len = 0U;

    while ((len < maxLength) && (0U != field[len]))
    {
        ++len;
    }

    return len;
}

/**
 * Is the path allowed?
 *
 * @param[in] path  Path
 *
 * @return If allowed, it returns true otherwise false.
 */
static bool isPathValid(const std::string& path)
{
    bool isValid = true;

    if ((true == path.empty()) || (MAX_PATH_LENGTH < path.size()) || ('/' == path[0U]) || (std::string::npos != path.find('\\')))
    {
        isValid = false;
    }
    else if (("data.manifest" != path) && ("data" != path) && (0U != path.compare(0U, 5U, "data/")))
    {
        isValid = false;
    }
    else
    {
        size_t start = 0U;

        while (start <= path.size())
        {
            size_t end = path.find('/', start);

            if (std::string::npos == end)
            {
                end = path.size();
            }

            if ((2U == (end - start)) && ('.' == path[start]) && ('.' == path[start + 1U]))
            {
                isValid = false;
                break;
            }

            start = end + 1U;
        }
    }

    return isValid;
}
