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
 * @file   UploadStager.h
 * @brief  Validates an uploaded firmware or filesystem archive and stages it
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef UPLOAD_STAGER_H
#define UPLOAD_STAGER_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <stddef.h>
#include <string>
#include "DataMerger.h"
#include "ElfCheck.h"
#include "TarReader.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Receives an upload chunk by chunk, validates it while it is received and
 * writes it to "<path>.part". After a successful end it is renamed to "<path>",
 * where the supervisor picks it up before the next start. On any failure the
 * part file is removed and the first error is kept.
 *
 * The firmware must be a 32 bit little endian ARM executable of at least
 * MIN_FIRMWARE_SIZE bytes. The filesystem archive must be a complete ustar
 * archive with the paths which TarReader accepts.
 *
 * The stager is not thread safe, its user must serialize the calls.
 */
class UploadStager
{
public:

    /** Kind of the upload. */
    enum Kind
    {
        KIND_FIRMWARE = 0, /**< Program (ELF executable) */
        KIND_FILESYSTEM    /**< Filesystem archive (tar of data/) */
    };

    /** Minimum size of a firmware in byte. */
    static constexpr uint64_t MIN_FIRMWARE_SIZE = 102400U;

    /**
     * Get the maximum size of an upload. It is the smallest of
     * Tc002UpdatePaths::MAX_UPLOAD_SIZE, the free space of the RAM disk, the
     * available memory less Tc002UpdatePaths::MEMORY_RESERVE (the staged file
     * stays in the RAM disk until the restart) and the free space of the
     * program filesystem less the reserve of the kind, which the supervisor
     * keeps when it applies the update. An unknown value must be passed as 0.
     *
     * @param[in] kind          Kind of the upload
     * @param[in] tmpFree       Free space of the staging filesystem in byte
     * @param[in] memAvailable  Available memory (MemAvailable) in byte
     * @param[in] dataFree      Free space of the program filesystem in byte
     *
     * @return Maximum upload size in byte, 0 if nothing fits.
     */
    static uint64_t getMaxUploadSize(Kind kind, uint64_t tmpFree, uint64_t memAvailable, uint64_t dataFree);

    /**
     * Get the value of MemAvailable from the content of /proc/meminfo. The
     * key must start a line, the value is in KiB.
     *
     * @param[in]  text     Zero terminated content of /proc/meminfo, may be nullptr
     * @param[out] bytes    Available memory in byte, only written on success
     *
     * @return If the value was found, it returns true otherwise false.
     */
    static bool parseMemAvailable(const char* text, uint64_t& bytes);

    /**
     * Constructs the stager.
     *
     * @param[in] ops       File operations, which must exist as long as the stager
     * @param[in] path      Final path of the staged file
     * @param[in] kind      Kind of the upload
     * @param[in] freeBytes Maximum size of the upload in byte (free space)
     */
    UploadStager(IFileOps& ops, const std::string& path, Kind kind, uint64_t freeBytes);

    /**
     * Destroys the stager. An unfinished upload is aborted.
     */
    ~UploadStager();

    /**
     * Process the next chunk of the upload.
     *
     * @param[in] index Offset of the chunk in the upload, must continue the received data
     * @param[in] data  Chunk data, may be nullptr if size is 0
     * @param[in] size  Chunk size in byte
     *
     * @return If the chunk is valid and written, it returns true otherwise false.
     */
    bool onChunk(size_t index, const uint8_t* data, size_t size);

    /**
     * Finish the upload: check its completeness and put it in place.
     *
     * @return If the file is staged, it returns true otherwise false.
     */
    bool onFinal();

    /**
     * Abort an unfinished upload and remove the part file.
     */
    void abort();

    /**
     * Get the first error.
     *
     * @return Error message or nullptr, if there was no error.
     */
    const char* getError() const
    {
        return m_error;
    }

private:

    /**
     * Archive sink, which only lets the reader validate the structure.
     */
    class ValidationSink : public ITarSink
    {
    public:

        /**
         * Constructs the sink.
         */
        ValidationSink() :
            ITarSink()
        {
        }

        /**
         * Destroys the sink.
         */
        ~ValidationSink() override
        {
        }

        /**
         * Accept a directory.
         *
         * @param[in] path  Path without trailing slash
         *
         * @return Always true
         */
        bool onDirectory(const std::string& path) final
        {
            (void)path;
            return true;
        }

        /**
         * Accept the start of a file.
         *
         * @param[in] path  Path
         * @param[in] size  File size in byte
         *
         * @return Always true
         */
        bool onFileBegin(const std::string& path, uint32_t size) final
        {
            (void)path;
            (void)size;
            return true;
        }

        /**
         * Accept file content.
         *
         * @param[in] data  Data
         * @param[in] size  Number of bytes
         *
         * @return Always true
         */
        bool onFileData(const uint8_t* data, size_t size) final
        {
            (void)data;
            (void)size;
            return true;
        }

        /**
         * Accept the end of a file.
         *
         * @return Always true
         */
        bool onFileEnd() final
        {
            return true;
        }
    };

    IFileOps&      m_ops;                           /**< File operations */
    std::string    m_path;                          /**< Final path */
    std::string    m_partPath;                      /**< Path of the part file */
    Kind           m_kind;                          /**< Kind of the upload */
    uint64_t       m_freeBytes;                     /**< Maximum upload size in byte */
    uint64_t       m_received;                      /**< Number of received bytes */
    bool           m_isOpen;                        /**< Is the part file open? */
    bool           m_isFinished;                    /**< Was the upload finished or aborted? */
    const char*    m_error;                         /**< First error or nullptr */
    uint8_t        m_header[ElfCheck::HEADER_SIZE]; /**< Collected ELF header */
    size_t         m_headerFill;                    /**< Number of collected header bytes */
    ValidationSink m_sink;                          /**< Archive sink */
    TarReader      m_reader;                        /**< Archive reader */

    /**
     * Open the part file, if not open yet. The directory is created.
     *
     * @return If successful, it returns true otherwise false.
     */
    bool open();

    /**
     * Validate the content of a chunk.
     *
     * @param[in] data  Chunk data
     * @param[in] size  Chunk size in byte
     *
     * @return If valid, it returns true otherwise false (error is set).
     */
    bool validate(const uint8_t* data, size_t size);

    /**
     * Keep the first error, close and remove the part file.
     *
     * @param[in] error Error message
     */
    void fail(const char* error);

    UploadStager();
    UploadStager(const UploadStager& stager);
    UploadStager& operator=(const UploadStager& stager);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* UPLOAD_STAGER_H */

/** @} */
