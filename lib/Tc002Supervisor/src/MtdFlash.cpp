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
 * @file   MtdFlash.cpp
 * @brief  Read, write and verify of a MTD flash partition
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "MtdFlash.h"
#include "LinuxFileOps.h"
#include "SupervisorLog.h"

#include <errno.h>
#include <fcntl.h>
#include <mtd/mtd-user.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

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

static int  openDevice(const char* device, int flags, mtd_info_user& info);
static int  openImage(const char* image, uint32_t& size);
static bool eraseBlocks(int fd, const char* device, const mtd_info_user& info, uint32_t size);
static bool copyData(int fdIn, int fdOut, uint32_t size);
static bool compareData(int fdImage, int fdDevice, uint32_t size);
static bool readExact(int fd, uint8_t* buffer, size_t size);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Size of a transfer buffer in byte. */
static const size_t BUFFER_SIZE = 16U * 1024U;

/** Buffer for the image data, the supervisor is single threaded. */
static uint8_t gImageBuffer[BUFFER_SIZE];

/** Buffer for the flash data, the supervisor is single threaded. */
static uint8_t gFlashBuffer[BUFFER_SIZE];

/******************************************************************************
 * Public Methods
 *****************************************************************************/

bool MtdFlash::read(const char* device, const char* outFile)
{
    bool          isSuccessful = false;
    mtd_info_user info;
    const int     fdDevice = openDevice(device, O_RDONLY, info);

    if ((0 <= fdDevice) && (nullptr != outFile))
    {
        const int fdOut = open(outFile, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);

        if (0 > fdOut)
        {
            SupervisorLog::write("Failed to create %s: %s", outFile, strerror(errno));
        }
        else
        {
            bool isOk = copyData(fdDevice, fdOut, info.size);

            if (0 != fsync(fdOut))
            {
                isOk = false;
            }

            if (0 != close(fdOut))
            {
                isOk = false;
            }

            if (false == isOk)
            {
                SupervisorLog::write("Failed to read %s into %s: %s", device, outFile, strerror(errno));
            }
            else
            {
                SupervisorLog::write("Read %u bytes from %s into %s.", static_cast<unsigned int>(info.size), device, outFile);
                isSuccessful = true;
            }
        }
    }

    if (0 <= fdDevice)
    {
        (void)close(fdDevice);
    }

    return isSuccessful;
}

bool MtdFlash::write(const char* image, const char* device)
{
    bool          isSuccessful = false;
    uint32_t      imageSize    = 0U;
    mtd_info_user info;
    const int     fdImage  = openImage(image, imageSize);
    const int     fdDevice = (0 <= fdImage) ? openDevice(device, O_RDWR, info) : -1;

    if ((0 > fdImage) || (0 > fdDevice))
    {
        /* Error already logged. */
    }
    else if (info.size < imageSize)
    {
        SupervisorLog::write("Image %s (%u bytes) is larger than %s (%u bytes).", image, static_cast<unsigned int>(imageSize), device, static_cast<unsigned int>(info.size));
    }
    else if (false == eraseBlocks(fdDevice, device, info, imageSize))
    {
        /* Error already logged. */
    }
    else if ((0 != lseek(fdImage, 0, SEEK_SET)) || (0 != lseek(fdDevice, 0, SEEK_SET)) || (false == copyData(fdImage, fdDevice, imageSize)))
    {
        SupervisorLog::write("Failed to write %s to %s: %s", image, device, strerror(errno));
    }
    else if (false == compareData(fdImage, fdDevice, imageSize))
    {
        SupervisorLog::write("Verification of %s failed.", device);
    }
    else
    {
        SupervisorLog::write("Wrote %u bytes of %s to %s, verified.", static_cast<unsigned int>(imageSize), image, device);
        isSuccessful = true;
    }

    if (0 <= fdDevice)
    {
        (void)close(fdDevice);
    }

    if (0 <= fdImage)
    {
        (void)close(fdImage);
    }

    return isSuccessful;
}

bool MtdFlash::verify(const char* image, const char* device)
{
    bool          isSuccessful = false;
    uint32_t      imageSize    = 0U;
    mtd_info_user info;
    const int     fdImage  = openImage(image, imageSize);
    const int     fdDevice = (0 <= fdImage) ? openDevice(device, O_RDONLY, info) : -1;

    if ((0 > fdImage) || (0 > fdDevice))
    {
        /* Error already logged. */
    }
    else if (info.size < imageSize)
    {
        SupervisorLog::write("Image %s is larger than %s.", image, device);
    }
    else if (false == compareData(fdImage, fdDevice, imageSize))
    {
        SupervisorLog::write("%s differs from %s.", device, image);
    }
    else
    {
        SupervisorLog::write("%s is identical to %s (%u bytes).", device, image, static_cast<unsigned int>(imageSize));
        isSuccessful = true;
    }

    if (0 <= fdDevice)
    {
        (void)close(fdDevice);
    }

    if (0 <= fdImage)
    {
        (void)close(fdImage);
    }

    return isSuccessful;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Open a MTD character device and get its geometry.
 *
 * @param[in]  device   MTD character device
 * @param[in]  flags    Open flags
 * @param[out] info     MTD information
 *
 * @return File descriptor, negative on error.
 */
static int openDevice(const char* device, int flags, mtd_info_user& info)
{
    int fd = -1;

    (void)memset(&info, 0, sizeof(info));

    if (nullptr != device)
    {
        fd = open(device, flags | O_CLOEXEC);
    }

    if (0 > fd)
    {
        SupervisorLog::write("Failed to open %s: %s", (nullptr != device) ? device : "-", strerror(errno));
    }
    else if (0 != ioctl(fd, MEMGETINFO, &info))
    {
        SupervisorLog::write("%s is no MTD device: %s", device, strerror(errno));
        (void)close(fd);
        fd = -1;
    }
    else if ((0U == info.size) || (0U == info.erasesize))
    {
        SupervisorLog::write("%s has an invalid geometry.", device);
        (void)close(fd);
        fd = -1;
    }
    else
    {
        SupervisorLog::write("%s: size %u, erase size %u.", device, static_cast<unsigned int>(info.size), static_cast<unsigned int>(info.erasesize));
    }

    return fd;
}

/**
 * Open an image file and get its size.
 *
 * @param[in]  image    Image file
 * @param[out] size     Size in byte
 *
 * @return File descriptor, negative on error (also for an empty or too large file).
 */
static int openImage(const char* image, uint32_t& size)
{
    int         fd = -1;
    struct stat info;

    if (nullptr != image)
    {
        fd = open(image, O_RDONLY | O_CLOEXEC);
    }

    if (0 > fd)
    {
        SupervisorLog::write("Failed to open %s: %s", (nullptr != image) ? image : "-", strerror(errno));
    }
    else if ((0 != fstat(fd, &info)) || (0 >= info.st_size) || (static_cast<off_t>(UINT32_MAX) < info.st_size))
    {
        SupervisorLog::write("Image %s is empty or invalid.", image);
        (void)close(fd);
        fd = -1;
    }
    else
    {
        size = static_cast<uint32_t>(info.st_size);
    }

    return fd;
}

/**
 * Erase every erase block, which the given size covers, from the beginning of the partition.
 *
 * @param[in] fd        File descriptor of the MTD device
 * @param[in] device    MTD device, for the log
 * @param[in] info      MTD information
 * @param[in] size      Number of bytes, which shall be erased (rounded up to erase blocks)
 *
 * @return If successful, it returns true otherwise false.
 */
static bool eraseBlocks(int fd, const char* device, const mtd_info_user& info, uint32_t size)
{
    bool     isSuccessful = true;
    uint32_t start        = 0U;

    /* The image size is at most the partition size, which is a multiple of the erase size. */
    while ((true == isSuccessful) && (start < size))
    {
        erase_info_user erase;

        erase.start  = start;
        erase.length = info.erasesize;

        if (0 != ioctl(fd, MEMERASE, &erase))
        {
            SupervisorLog::write("Failed to erase %s at 0x%08x: %s", device, static_cast<unsigned int>(start), strerror(errno));
            isSuccessful = false;
        }
        else
        {
            start += info.erasesize;
        }
    }

    if (true == isSuccessful)
    {
        SupervisorLog::write("Erased %u bytes of %s.", static_cast<unsigned int>(start), device);
    }

    return isSuccessful;
}

/**
 * Copy data from the current position of one file to another.
 *
 * @param[in] fdIn  Source
 * @param[in] fdOut Target
 * @param[in] size  Number of bytes
 *
 * @return If all bytes were copied, it returns true otherwise false.
 */
static bool copyData(int fdIn, int fdOut, uint32_t size)
{
    bool     isSuccessful = true;
    uint32_t pos          = 0U;

    while ((true == isSuccessful) && (pos < size))
    {
        size_t chunk = BUFFER_SIZE;

        if ((size - pos) < chunk)
        {
            chunk = size - pos;
        }

        if ((false == readExact(fdIn, gImageBuffer, chunk)) || (false == LinuxFileOps::writeAll(fdOut, gImageBuffer, chunk)))
        {
            isSuccessful = false;
        }
        else
        {
            pos += static_cast<uint32_t>(chunk);
        }
    }

    return isSuccessful;
}

/**
 * Compare the image with the beginning of the partition.
 *
 * @param[in] fdImage   Image file
 * @param[in] fdDevice  MTD device
 * @param[in] size      Number of bytes
 *
 * @return If identical, it returns true otherwise false.
 */
static bool compareData(int fdImage, int fdDevice, uint32_t size)
{
    bool     isIdentical = ((0 == lseek(fdImage, 0, SEEK_SET)) && (0 == lseek(fdDevice, 0, SEEK_SET)));
    uint32_t pos         = 0U;

    while ((true == isIdentical) && (pos < size))
    {
        size_t chunk = BUFFER_SIZE;

        if ((size - pos) < chunk)
        {
            chunk = size - pos;
        }

        if ((false == readExact(fdImage, gImageBuffer, chunk)) || (false == readExact(fdDevice, gFlashBuffer, chunk)))
        {
            isIdentical = false;
        }
        else if (0 != memcmp(gImageBuffer, gFlashBuffer, chunk))
        {
            SupervisorLog::write("Difference in the block at offset 0x%08x.", static_cast<unsigned int>(pos));
            isIdentical = false;
        }
        else
        {
            pos += static_cast<uint32_t>(chunk);
        }
    }

    return isIdentical;
}

/**
 * Read exactly the given number of bytes.
 *
 * @param[in]  fd       File descriptor
 * @param[out] buffer   Buffer
 * @param[in]  size     Number of bytes
 *
 * @return If all bytes were read, it returns true otherwise false.
 */
static bool readExact(int fd, uint8_t* buffer, size_t size)
{
    size_t pos    = 0U;
    bool   isDone = false;

    while ((false == isDone) && (pos < size))
    {
        const ssize_t count = LinuxFileOps::readSome(fd, &buffer[pos], size - pos);

        if (0 < count)
        {
            pos += static_cast<size_t>(count);
        }
        else
        {
            isDone = true;
        }
    }

    return (size == pos);
}
