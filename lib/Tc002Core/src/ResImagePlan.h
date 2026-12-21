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
 * @file   ResImagePlan.h
 * @brief  Plan and check of the rebuilt res image: pseudo files and mksquashfs arguments
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef RES_IMAGE_PLAN_H
#define RES_IMAGE_PLAN_H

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

#include "ResRules.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/** Paths of an image build on the device. */
struct ImagePaths
{
    std::string stageDir;    /**< Folder of the staged files, which the image adds */
    std::string bootLibPath; /**< Bootstrap library, pushed by the client */
    std::string imagePath;   /**< New image, written by mksquashfs */

    /**
     * Constructs empty paths.
     */
    ImagePaths() :
        stageDir(),
        bootLibPath(),
        imagePath()
    {
    }
};

/** A file, which is written into the stage folder before the build. */
struct StagedFile
{
    std::string path;    /**< Path on the device */
    std::string content; /**< Content */

    /**
     * Constructs an empty staged file.
     */
    StagedFile() :
        path(),
        content()
    {
    }
};

/** Plan of an image build. */
struct ImagePlan
{
    InstallKind              kind;   /**< Kind of the install */
    std::vector<StagedFile>  staged; /**< Files to write before the build */
    std::vector<std::string> args;   /**< Arguments of mksquashfs (without the program) */

    /**
     * Constructs an empty plan.
     */
    ImagePlan() :
        kind(InstallKind::Unknown),
        staged(),
        args()
    {
    }
};

/**
 * Plan of the rebuilt res image and its check. The new image is built by
 * mksquashfs from the mounted /res: EasyUI.cfg (and on a reinstall the old
 * bootstrap library) is excluded and added again as pseudo file with the
 * owner and permissions of the stock file; on a fresh install the stock
 * EasyUI.cfg becomes EasyUI-ulanzi.cfg. It contains no I/O. C++ twin of
 * build_image, _stage_files and _pseudo_file of scripts/tc002_install.py.
 */
class ResImagePlan
{
public:

    /** Source folder of the image: the mounted res. */
    static constexpr const char* SOURCE_DIR = "/res";

    /**
     * Create the pseudo definition (argument of the mksquashfs option -p),
     * which adds a staged file with the permissions and owner of a stock file:
     * "\<entry\> f \<octal mode\> \<uid\> \<gid\> cat \<staged\>".
     *
     * @param[in]  entry    Path in res
     * @param[in]  stock    Listing entry of the stock file
     * @param[in]  staged   File on the device with the content
     * @param[out] out      Definition, only written on success
     *
     * @return If the permissions and owner of the stock file are known, it returns true otherwise false.
     */
    static bool pseudoFile(const std::string& entry, const ListingEntry& stock, const std::string& staged, std::string& out);

    /**
     * Plan the build: the files to stage and the mksquashfs arguments
     * "/res \<image\> \<options\> -p ... [-mkfs-time \<t\>] -e \<excludes\>".
     * The exclude option is the last one, because mksquashfs takes all
     * following arguments as excluded paths. A reinstall keeps the creation
     * time of the current image, so an unchanged installation gives an
     * identical image.
     *
     * @param[in]  entries  Listing of the current res
     * @param[in]  cfgText  Content of EasyUI.cfg of the current res
     * @param[in]  mkfsTime Creation time of the current image
     * @param[in]  paths    Paths of the build
     * @param[out] out      Plan, only complete on success
     *
     * @return nullptr on success, otherwise JobSequence::ERROR_UNKNOWN_RES
     */
    static const char* plan(const std::map<std::string, ListingEntry>& entries, const std::string& cfgText, uint32_t mkfsTime, const ImagePaths& paths, ImagePlan& out);

    /**
     * Check the new image: it fits into res, lists the stock library, the
     * bootstrap library and the fallback configuration and keeps every entry
     * of the current res (ResRules::compareListings).
     *
     * @param[in]  oldEntries   Listing of the current res
     * @param[in]  newEntries   Listing of the new image
     * @param[in]  size         Size of the new image in byte
     * @param[out] message      One English line, if the image is not fine
     *
     * @return nullptr if fine, otherwise JobSequence::ERROR_IMAGE_TOO_LARGE or JobSequence::ERROR_IMAGE_CHECK
     */
    static const char* checkImage(const std::map<std::string, ListingEntry>& oldEntries, const std::map<std::string, ListingEntry>& newEntries, uint64_t size, std::string& message);

private:

    ResImagePlan();
    ~ResImagePlan();
    ResImagePlan(const ResImagePlan& plan);
    ResImagePlan& operator=(const ResImagePlan& plan);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* RES_IMAGE_PLAN_H */

/** @} */
