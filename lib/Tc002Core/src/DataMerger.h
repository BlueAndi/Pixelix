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
 * @file   DataMerger.h
 * @brief  Merges an uploaded filesystem archive into the work directory
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef DATA_MERGER_H
#define DATA_MERGER_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <stddef.h>
#include <string>
#include <vector>
#include "TarReader.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * File operations needed by the data merger.
 */
class IFileOps
{
public:

    /**
     * Destroys the file operations.
     */
    virtual ~IFileOps()
    {
    }

    /**
     * Create a directory and all missing parents. An existing directory is fine.
     *
     * @param[in] path  Directory path
     *
     * @return If successful, it returns true otherwise false.
     */
    virtual bool makeDirs(const std::string& path)                      = 0;

    /**
     * Open a file for writing (truncate).
     *
     * @param[in] path  File path
     *
     * @return If successful, it returns true otherwise false.
     */
    virtual bool openWrite(const std::string& path)                     = 0;

    /**
     * Write to the open file.
     *
     * @param[in] data  Data
     * @param[in] size  Number of bytes
     *
     * @return If successful, it returns true otherwise false.
     */
    virtual bool write(const uint8_t* data, size_t size)                = 0;

    /**
     * Flush, sync and close the open file.
     *
     * @return If successful, it returns true otherwise false.
     */
    virtual bool closeWrite()                                           = 0;

    /**
     * Rename a file and replace an existing target.
     *
     * @param[in] from  Source path
     * @param[in] to    Target path
     *
     * @return If successful, it returns true otherwise false.
     */
    virtual bool rename(const std::string& from, const std::string& to) = 0;

    /**
     * Remove a file. A missing file is not an error.
     *
     * @param[in] path  File path
     *
     * @return If successful, it returns true otherwise false.
     */
    virtual bool remove(const std::string& path)                        = 0;

    /**
     * Read a whole text file.
     *
     * @param[in]  path File path
     * @param[out] text Content
     *
     * @return If successful, it returns true otherwise false (e.g. missing).
     */
    virtual bool readText(const std::string& path, std::string& text)   = 0;

protected:

    /**
     * Constructs the file operations.
     */
    IFileOps()
    {
    }
};

/**
 * Applies the entries of a filesystem archive to the work directory.
 * Files are written as ".tmp" and renamed, the new manifest is put in place last.
 * Files which are listed in the old manifest but not in the new one are removed.
 */
class DataMerger : public ITarSink
{
public:

    /** Maximum size of the new manifest in byte. */
    static constexpr size_t MAX_MANIFEST_SIZE = 256U * 1024U;

    /**
     * Constructs the merger.
     *
     * @param[in] ops       File operations
     * @param[in] workDir   Work directory without trailing slash
     */
    DataMerger(IFileOps& ops, const std::string& workDir);

    /**
     * Destroys the merger.
     */
    ~DataMerger()
    {
    }

    /**
     * Read the keys of the old manifest and remove the old manifest.
     *
     * @return If successful, it returns true otherwise false.
     */
    bool begin();

    /**
     * Finish the update after the archive was read completely: remove stale files
     * and write the new manifest. It fails and changes nothing while a file is open.
     *
     * @return If successful, it returns true otherwise false.
     */
    bool finish();

    /**
     * Abort a failed merge: close the open file and remove its temporary file.
     * The caller must call it whenever the reader or a sink call failed.
     * Note: begin() removed the old manifest, so after a failed merge the stale
     * information of the previous manifest is lost. Stale files may remain,
     * which is harmless. Files which were completed before are already replaced.
     */
    void abort();

    /**
     * Create a directory.
     *
     * @param[in] path  Path without trailing slash
     *
     * @return If successful, it returns true otherwise false.
     */
    bool onDirectory(const std::string& path) final;

    /**
     * Start a file.
     *
     * @param[in] path  Path
     * @param[in] size  File size in byte
     *
     * @return If successful, it returns true otherwise false.
     */
    bool onFileBegin(const std::string& path, uint32_t size) final;

    /**
     * File content.
     *
     * @param[in] data  Data
     * @param[in] size  Number of bytes
     *
     * @return If successful, it returns true otherwise false.
     */
    bool onFileData(const uint8_t* data, size_t size) final;

    /**
     * End of the file.
     *
     * @return If successful, it returns true otherwise false.
     */
    bool onFileEnd() final;

private:

    IFileOps&                m_ops;            /**< File operations */
    std::string              m_workDir;        /**< Work directory */
    std::vector<std::string> m_oldKeys;        /**< Keys of the old manifest */
    std::string              m_manifest;       /**< Buffered new manifest */
    bool                     m_hasManifest;    /**< Was a new manifest received? */
    bool                     m_isManifestOpen; /**< Is the current entry the manifest? */
    bool                     m_isFileOpen;     /**< Is a temporary file open? */
    std::string              m_tmpPath;        /**< Temporary path of the current file */
    std::string              m_finalPath;      /**< Final path of the current file */

    /**
     * Write a file the safe way: temporary file, sync, rename.
     *
     * @param[in] path  Final path
     * @param[in] data  Content
     * @param[in] size  Number of bytes
     *
     * @return If successful, it returns true otherwise false.
     */
    bool writeFile(const std::string& path, const uint8_t* data, size_t size);

    /**
     * Is a manifest key safe to be used as relative path?
     *
     * @param[in] key   Key
     *
     * @return If safe, it returns true otherwise false.
     */
    static bool isValidKey(const std::string& key);

    DataMerger();
    DataMerger(const DataMerger& merger);
    DataMerger& operator=(const DataMerger& merger);
};

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* DATA_MERGER_H */

/** @} */
