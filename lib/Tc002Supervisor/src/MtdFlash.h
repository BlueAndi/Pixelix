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
 * @file   MtdFlash.h
 * @brief  Read, write and verify of a MTD flash partition
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef MTD_FLASH_H
#define MTD_FLASH_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Accesses a MTD partition through its character device (e.g. /dev/mtd/mtd3)
 * with the MTD ioctls. Size and erase block size are taken from MEMGETINFO.
 * Errors are logged.
 */
class MtdFlash
{
public:

    /**
     * Read the whole partition into a file.
     *
     * @param[in] device    MTD character device
     * @param[in] outFile   Output file, it is created or truncated
     *
     * @return If the whole partition was written to the file, it returns true otherwise false.
     */
    static bool read(const char* device, const char* outFile);

    /**
     * Write an image to the beginning of the partition: erase every erase block,
     * which the image covers, write the image, read it back and compare.
     * An image larger than the partition is rejected before anything is erased.
     *
     * @param[in] image     Image file
     * @param[in] device    MTD character device
     *
     * @return If the partition content is identical to the image, it returns true otherwise false.
     */
    static bool write(const char* image, const char* device);

    /**
     * Compare the beginning of the partition with an image.
     *
     * @param[in] image     Image file
     * @param[in] device    MTD character device
     *
     * @return If identical, it returns true otherwise false.
     */
    static bool verify(const char* image, const char* device);

private:

    MtdFlash();
    ~MtdFlash();
    MtdFlash(const MtdFlash& flash);
    MtdFlash& operator=(const MtdFlash& flash);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* MTD_FLASH_H */

/** @} */
