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
 * @file   TarReader.h
 * @brief  Streaming reader of the ustar filesystem archive
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef TAR_READER_H
#define TAR_READER_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <stddef.h>
#include <string>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Receiver of the entries of a tar archive. If a method returns false,
 * the reader aborts.
 */
class ITarSink
{
public:

    /**
     * Destroys the sink.
     */
    virtual ~ITarSink()
    {
    }

    /**
     * A directory was found.
     *
     * @param[in] path  Path without trailing slash
     *
     * @return If successful, it returns true otherwise false.
     */
    virtual bool onDirectory(const std::string& path)                = 0;

    /**
     * A file starts.
     *
     * @param[in] path  Path
     * @param[in] size  File size in byte
     *
     * @return If successful, it returns true otherwise false.
     */
    virtual bool onFileBegin(const std::string& path, uint32_t size) = 0;

    /**
     * File content.
     *
     * @param[in] data  Data
     * @param[in] size  Number of bytes
     *
     * @return If successful, it returns true otherwise false.
     */
    virtual bool onFileData(const uint8_t* data, size_t size)        = 0;

    /**
     * The file ended.
     *
     * @return If successful, it returns true otherwise false.
     */
    virtual bool onFileEnd()                                         = 0;

protected:

    /**
     * Constructs the sink.
     */
    ITarSink()
    {
    }
};

/**
 * Streaming tar reader. It accepts only regular files and directories below
 * "data" and the file "data.manifest". The data can be fed in chunks of any size.
 */
class TarReader
{
public:

    /**
     * Constructs the reader.
     */
    TarReader();

    /**
     * Destroys the reader.
     */
    ~TarReader()
    {
    }

    /**
     * Start reading an archive.
     *
     * @param[in] sink  Receiver of the entries. It must exist until the end.
     */
    void begin(ITarSink& sink);

    /**
     * Feed archive bytes.
     *
     * @param[in] data  Data
     * @param[in] size  Number of bytes
     *
     * @return If the data is valid, it returns true otherwise false. After the first
     *         error it stays false.
     */
    bool feed(const uint8_t* data, size_t size);

    /**
     * Was the end of the archive (two zero blocks) reached?
     *
     * @return If complete, it returns true otherwise false.
     */
    bool isComplete() const
    {
        return (STATE_DONE == m_state);
    }

private:

    /** Size of a tar block in byte. */
    static constexpr size_t BLOCK_SIZE = 512U;

    /** Reader states. */
    enum State
    {
        STATE_HEADER = 0, /**< Collect a header block. */
        STATE_DATA,       /**< Deliver file content. */
        STATE_PADDING,    /**< Skip the padding after the file content. */
        STATE_DONE,       /**< End of archive. */
        STATE_FAILED      /**< Error */
    };

    ITarSink* m_sink;              /**< Receiver */
    State     m_state;             /**< Current state */
    uint8_t   m_block[BLOCK_SIZE]; /**< Header buffer */
    size_t    m_blockFill;         /**< Number of bytes in the header buffer */
    uint32_t  m_remaining;         /**< Remaining file content in byte */
    size_t    m_padding;           /**< Remaining padding in byte */
    uint8_t   m_zeroBlocks;        /**< Number of consecutive zero blocks */

    /**
     * Process a complete header block.
     *
     * @return If valid, it returns true otherwise false.
     */
    bool processHeader();

    /**
     * Set the failed state.
     *
     * @return Always false
     */
    bool fail();

    TarReader(const TarReader& reader);
    TarReader& operator=(const TarReader& reader);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* TAR_READER_H */

/** @} */
