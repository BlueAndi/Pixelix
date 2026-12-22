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
 * @file   LinuxFileOps.h
 * @brief  File operations on Linux, used by the supervisor and by Pixelix on the TC002
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef LINUX_FILE_OPS_H
#define LINUX_FILE_OPS_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <stddef.h>
#include <string>
#include <sys/types.h>
#include <DataMerger.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * File operations with POSIX calls. The instance methods implement the
 * interface of the data merger (one open file at a time), the static methods
 * are helpers of the supervisor.
 *
 * It needs only the C++ standard library and POSIX, because the supervisor
 * compiles it without Arduino. Failures are reported through the log
 * function, see setLogFunc().
 *
 * Note: copyFile() and readText() share one copy buffer and must not run
 * concurrently in different threads.
 */
class LinuxFileOps : public IFileOps
{
public:

    /**
     * Log function, which receives one formatted log line without line feed.
     */
    typedef void (*LogFunc)(const char* line);

    /**
     * Constructs the file operations.
     */
    LinuxFileOps();

    /**
     * Destroys the file operations and closes an open file.
     */
    ~LinuxFileOps() override;

    /**
     * Create a directory and all missing parents. An existing directory is fine.
     *
     * @param[in] path  Directory path
     *
     * @return If successful, it returns true otherwise false.
     */
    bool makeDirs(const std::string& path) final;

    /**
     * Open a file for writing (truncate). An already open file is closed without sync.
     *
     * @param[in] path  File path
     *
     * @return If successful, it returns true otherwise false.
     */
    bool openWrite(const std::string& path) final;

    /**
     * Write to the open file.
     *
     * @param[in] data  Data
     * @param[in] size  Number of bytes
     *
     * @return If successful, it returns true otherwise false.
     */
    bool write(const uint8_t* data, size_t size) final;

    /**
     * Flush, sync and close the open file.
     *
     * @return If successful, it returns true otherwise false.
     */
    bool closeWrite() final;

    /**
     * Rename a file and replace an existing target.
     *
     * @param[in] from  Source path
     * @param[in] to    Target path
     *
     * @return If successful, it returns true otherwise false.
     */
    bool rename(const std::string& from, const std::string& to) final;

    /**
     * Remove a file. A missing file is not an error.
     *
     * @param[in] path  File path
     *
     * @return If successful, it returns true otherwise false.
     */
    bool remove(const std::string& path) final;

    /**
     * Read a whole text file (at most MAX_TEXT_SIZE bytes).
     *
     * @param[in]  path File path
     * @param[out] text Content
     *
     * @return If successful, it returns true otherwise false (e.g. missing or too large).
     */
    bool readText(const std::string& path, std::string& text) final;

    /**
     * Does a file or directory exist?
     *
     * @param[in] path  Path
     *
     * @return If it exists, it returns true otherwise false.
     */
    static bool exists(const std::string& path);

    /**
     * Create a directory and all missing parents. An existing directory is fine.
     *
     * @param[in] path  Directory path
     *
     * @return If successful, it returns true otherwise false.
     */
    static bool makeDirectories(const std::string& path);

    /**
     * Remove a file. A missing file is not an error.
     *
     * @param[in] path  File path
     *
     * @return If successful, it returns true otherwise false.
     */
    static bool removeFile(const std::string& path);

    /**
     * Rename a file and log a failure.
     *
     * @param[in] from  Source path
     * @param[in] to    Target path
     *
     * @return If successful, it returns true otherwise false.
     */
    static bool renameFile(const std::string& from, const std::string& to);

    /**
     * Copy a file. The target is written, synced and closed. A failed copy removes the target.
     *
     * @param[in] from  Source path
     * @param[in] to    Target path
     * @param[in] mode  Access mode of the target
     *
     * @return If successful, it returns true otherwise false.
     */
    static bool copyFile(const std::string& from, const std::string& to, mode_t mode);

    /**
     * Write a small file the safe way: temporary file, sync, rename.
     *
     * @param[in] path  File path
     * @param[in] text  Content, may be nullptr if size is 0
     * @param[in] size  Number of bytes
     *
     * @return If successful, it returns true otherwise false.
     */
    static bool writeFileSafe(const std::string& path, const char* text, size_t size);

    /**
     * Read the first bytes of a file.
     *
     * @param[in]  path     File path
     * @param[out] buffer   Buffer
     * @param[in]  size     Number of bytes to read
     *
     * @return If exactly size bytes were read, it returns true otherwise false.
     */
    static bool readHeader(const std::string& path, uint8_t* buffer, size_t size);

    /**
     * Get the size of a file.
     *
     * @param[in]  path File path
     * @param[out] size File size in byte
     *
     * @return If successful, it returns true otherwise false.
     */
    static bool getFileSize(const std::string& path, uint64_t& size);

    /**
     * Get the space, which is available for unprivileged writers, of a filesystem.
     *
     * @param[in]  path     Path in the filesystem
     * @param[out] bytes    Available space in byte
     *
     * @return If successful, it returns true otherwise false.
     */
    static bool getFreeSpace(const std::string& path, uint64_t& bytes);

    /**
     * Sync a directory, so renames and new entries are persistent.
     *
     * @param[in] path  Directory path
     */
    static void syncDirectory(const std::string& path);

    /**
     * Write all bytes to a file descriptor (partial writes and EINTR are handled).
     *
     * @param[in] fd    File descriptor
     * @param[in] data  Data
     * @param[in] size  Number of bytes
     *
     * @return If successful, it returns true otherwise false.
     */
    static bool writeAll(int fd, const uint8_t* data, size_t size);

    /**
     * Read up to size bytes from a file descriptor (EINTR is handled).
     *
     * @param[in]  fd       File descriptor
     * @param[out] buffer   Buffer
     * @param[in]  size     Buffer size in byte
     *
     * @return Number of bytes read, 0 at the end of the file, negative on error.
     */
    static ssize_t readSome(int fd, uint8_t* buffer, size_t size);

    /**
     * Set the log function, which receives the failures. Without one, failures
     * are not logged. Set it once at startup, before any file operation.
     *
     * @param[in] logFunc   Log function, may be nullptr
     */
    static void setLogFunc(LogFunc logFunc);

private:

    /** Maximum length of a log line in byte, including the string termination. */
    static constexpr size_t MAX_LOG_LINE_SIZE = 256U;

    /** Maximum size of a text file, which readText() accepts in byte. */
    static constexpr size_t MAX_TEXT_SIZE     = 1024U * 1024U;

    int                     m_fd;   /**< File descriptor of the open file, negative if none */
    std::string             m_path; /**< Path of the open file */

    /**
     * Log a failure (printf like format) through the log function.
     *
     * @param[in] format    Format string
     * @param[in] ...       Arguments
     */
    static void logFailure(const char* format, ...) __attribute__((format(printf, 1, 2)));

    LinuxFileOps(const LinuxFileOps& ops);
    LinuxFileOps& operator=(const LinuxFileOps& ops);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* LINUX_FILE_OPS_H */

/** @} */
