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
 * @file   UpdateTestHelper.h
 * @brief  Shared helpers of the update tests: in-memory file operations and a tar entry builder
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup TEST
 *
 * @{
 */

#ifndef UPDATE_TEST_HELPER_H
#define UPDATE_TEST_HELPER_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <map>
#include <string>
#include <vector>
#include <DataMerger.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/** In-memory file operations which record the operations. */
class FakeFileOps : public IFileOps
{
public:

    /**
     * Constructs the fake file operations without files.
     */
    FakeFileOps() :
        IFileOps(),
        files(),
        dirs(),
        renames(),
        removes(),
        writing(),
        isWriting(false)
    {
    }

    /**
     * Record the directory.
     *
     * @param[in] path  Directory path
     *
     * @return Always true
     */
    bool makeDirs(const std::string& path) final
    {
        dirs.push_back(path);
        return true;
    }

    /**
     * Open (truncate) a file.
     *
     * @param[in] path  File path
     *
     * @return Always true
     */
    bool openWrite(const std::string& path) final
    {
        writing   = path;
        isWriting = true;
        files[path].clear();
        return true;
    }

    /**
     * Append to the open file.
     *
     * @param[in] data  Data
     * @param[in] size  Number of bytes
     *
     * @return If a file is open, it returns true otherwise false.
     */
    bool write(const uint8_t* data, size_t size) final
    {
        files[writing].append(reinterpret_cast<const char*>(data), size);
        return isWriting;
    }

    /**
     * Close the open file.
     *
     * @return Always true
     */
    bool closeWrite() final
    {
        isWriting = false;
        return true;
    }

    /**
     * Rename a file.
     *
     * @param[in] from  Source path
     * @param[in] to    Target path
     *
     * @return If the source exists, it returns true otherwise false.
     */
    bool rename(const std::string& from, const std::string& to) final
    {
        bool isOk = (files.end() != files.find(from));

        if (true == isOk)
        {
            files[to] = files[from];
            files.erase(from);
            renames.push_back(to);
        }

        return isOk;
    }

    /**
     * Remove a file.
     *
     * @param[in] path  File path
     *
     * @return Always true
     */
    bool remove(const std::string& path) final
    {
        removes.push_back(path);
        files.erase(path);
        return true;
    }

    /**
     * Read a file.
     *
     * @param[in]  path File path
     * @param[out] text Content
     *
     * @return If the file exists, it returns true otherwise false.
     */
    bool readText(const std::string& path, std::string& text) final
    {
        std::map<std::string, std::string>::const_iterator it   = files.find(path);
        bool                                               isOk = (files.end() != it);

        if (true == isOk)
        {
            text = it->second;
        }

        return isOk;
    }

    std::map<std::string, std::string> files;     /**< Path to content */
    std::vector<std::string>           dirs;      /**< Created directories */
    std::vector<std::string>           renames;   /**< Rename targets in order */
    std::vector<std::string>           removes;   /**< Removed paths */
    std::string                        writing;   /**< File being written */
    bool                               isWriting; /**< Is a file open? */
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

/**
 * Build a ustar file entry (header and padded content).
 *
 * @param[in] name      Name
 * @param[in] content   Content
 *
 * @return Entry bytes
 */
inline std::string makeTarEntry(const std::string& name, const std::string& content)
{
    std::string h(512U, '\0');
    char        buf[16];

    memcpy(&h[0], name.c_str(), name.size());
    memcpy(&h[100], "0000644", 7U);
    snprintf(buf, sizeof(buf), "%011o", static_cast<unsigned int>(content.size()));
    memcpy(&h[124], buf, 11U);
    memcpy(&h[136], "00000000000", 11U);
    memset(&h[148], ' ', 8U);
    h[156] = '0';
    memcpy(&h[257], "ustar", 5U);
    memcpy(&h[263], "00", 2U);

    unsigned int sum = 0U;
    for (size_t i = 0U; i < h.size(); ++i)
    {
        sum += static_cast<uint8_t>(h[i]);
    }
    snprintf(buf, sizeof(buf), "%06o", sum);
    memcpy(&h[148], buf, 6U);
    h[154]  = '\0';
    h[155]  = ' ';

    h      += content;
    h.append((512U - (content.size() % 512U)) % 512U, '\0');

    return h;
}

#endif /* UPDATE_TEST_HELPER_H */

/** @} */
