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
 * @file   ResImage.h
 * @brief  Build and check of the new res image on the device
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef RES_IMAGE_H
#define RES_IMAGE_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <map>
#include <string>
#include <vector>
#include <ResRules.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Builds the new res image on the device and checks it. Nothing of res is
 * extracted: mksquashfs reads the mounted /res, the changed files are staged
 * in the job directory (RAM disk) and the image is written to
 * /data/pixelix/install (flash). mksquashfs runs under the memory watch.
 * The rules come from ResImagePlan; failures are logged and returned as error
 * code of JobSequence with one English line.
 */
class ResImage
{
public:

    /**
     * Stage the changed files and build the new image with mksquashfs under
     * the memory watch. The build needs free space on /data and enough
     * MemAvailable before its start.
     *
     * @param[in]  jobDir   Job directory with mksquashfs and the bootstrap library
     * @param[in]  entries  Listing of the current res
     * @param[in]  cfgText  Content of EasyUI.cfg of the current res
     * @param[in]  mkfsTime Creation time of the current image
     * @param[out] message  One English line on failure
     *
     * @return nullptr on success, otherwise the error code
     */
    static const char* build(const std::string& jobDir, const std::map<std::string, ListingEntry>& entries, const std::string& cfgText, uint32_t mkfsTime, std::string& message);

    /**
     * Check the new image: size, listing, comparison with the current res
     * and whether it is identical to res (MtdFlash::verify).
     *
     * @param[in]  jobDir       Job directory with unsquashfs
     * @param[in]  oldEntries   Listing of the current res
     * @param[in]  oldImageSize Image size of the current res in byte
     * @param[in]  mtdChar      MTD character device of res
     * @param[out] isIdentical  Is the new image identical to res?
     * @param[out] listing      Listing of the new image
     * @param[out] message      One English line on failure
     *
     * @return nullptr if the image is fine, otherwise the error code
     */
    static const char* check(const std::string& jobDir, const std::map<std::string, ListingEntry>& oldEntries, uint64_t oldImageSize, const std::string& mtdChar, bool& isIdentical, std::string& listing, std::string& message);

    /**
     * List a squashfs image or block device with "unsquashfs -lln".
     *
     * @param[in]  unsquashfs   Path of unsquashfs
     * @param[in]  source       Image file or block device
     * @param[in]  listingPath  Temporary file for the output, removed afterwards
     * @param[out] listing      Output of unsquashfs
     *
     * @return If successful, it returns true otherwise false.
     */
    static bool list(const std::string& unsquashfs, const std::string& source, const std::string& listingPath, std::string& listing);

    /**
     * Remove the staged files and the new image with its folder.
     *
     * @param[in] jobDir    Job directory
     */
    static void remove(const std::string& jobDir);

private:

    /** Maximum run time of a listing in ms. */
    static constexpr uint32_t LISTING_TIMEOUT_MS = 120000U;

    /** Free space in KiB, which /data needs for the new image (4 MiB plus 512 KiB). */
    static constexpr uint64_t IMAGE_SPACE_KIB    = 4096U + 512U;

    /** The build is not started below this MemAvailable in KiB. */
    static constexpr uint64_t BUILD_MIN_MEM_KIB  = 12288U;

    /** The memory watch kills mksquashfs, if MemAvailable drops below this value in KiB. */
    static constexpr uint64_t MEMWATCH_LIMIT_KIB = 4096U;

    /**
     * Run mksquashfs under the memory watch.
     *
     * @param[in]  tool     Path of mksquashfs
     * @param[in]  args     Arguments of mksquashfs (without the program)
     * @param[out] message  One English line on failure
     *
     * @return nullptr on success, otherwise the error code
     */
    static const char* runMksquashfs(const std::string& tool, const std::vector<std::string>& args, std::string& message);

    ResImage();
    ~ResImage();
    ResImage(const ResImage& image);
    ResImage& operator=(const ResImage& image);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* RES_IMAGE_H */

/** @} */
