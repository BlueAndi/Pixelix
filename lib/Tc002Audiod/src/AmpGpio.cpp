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
 * @file   AmpGpio.cpp
 * @brief  Amplifier enable of the Ulanzi TC002 speaker
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "AmpGpio.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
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

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Linux GPIO number of the amplifier enable. */
static const char GPIO_NUMBER[]    = "9";

/** Directory of the exported GPIO. */
static const char GPIO_DIR[]       = "/sys/class/gpio/gpio9";

/** sysfs export file. */
static const char EXPORT_PATH[]    = "/sys/class/gpio/export";

/** sysfs unexport file. */
static const char UNEXPORT_PATH[]  = "/sys/class/gpio/unexport";

/** sysfs direction file of the GPIO. */
static const char DIRECTION_PATH[] = "/sys/class/gpio/gpio9/direction";

/** sysfs value file of the GPIO. */
static const char VALUE_PATH[]     = "/sys/class/gpio/gpio9/value";

/******************************************************************************
 * Public Methods
 *****************************************************************************/

AmpGpio::AmpGpio() :
    m_isOpen(false),
    m_isOn(false)
{
}

AmpGpio::~AmpGpio()
{
    close();
}

bool AmpGpio::open()
{
    struct stat info;
    const bool  isExported = (0 == stat(GPIO_DIR, &info));

    if (true == m_isOpen)
    {
        /* Already open. */
    }
    else if ((false == isExported) && (false == writeFile(EXPORT_PATH, GPIO_NUMBER)))
    {
        /* Guard path: reported by writeFile(). */
    }
    else if (false == writeFile(DIRECTION_PATH, "out"))
    {
        /* Guard path: reported by writeFile(). */
    }
    else if (false == writeFile(VALUE_PATH, "0"))
    {
        /* Guard path: reported by writeFile(). */
    }
    else
    {
        m_isOpen = true;
        m_isOn   = false;
    }

    return m_isOpen;
}

void AmpGpio::close()
{
    if (true == m_isOpen)
    {
        set(false);
        (void)writeFile(UNEXPORT_PATH, GPIO_NUMBER);
        m_isOpen = false;
    }
}

void AmpGpio::set(bool isOn)
{
    if ((true == m_isOpen) && (isOn != m_isOn))
    {
        if (true == writeFile(VALUE_PATH, (true == isOn) ? "1" : "0"))
        {
            m_isOn = isOn;
        }
    }
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool AmpGpio::writeFile(const char* path, const char* text)
{
    bool      isSuccessful = false;
    const int fd           = ::open(path, O_WRONLY | O_CLOEXEC);

    if (0 > fd)
    {
        fprintf(stderr, "audiod: Failed to open %s: %s\n", path, strerror(errno));
    }
    else
    {
        const size_t  len     = strlen(text);
        const ssize_t written = write(fd, text, len);

        if (static_cast<ssize_t>(len) != written)
        {
            fprintf(stderr, "audiod: Failed to write %s: %s\n", path, strerror(errno));
        }
        else
        {
            isSuccessful = true;
        }

        (void)::close(fd);
    }

    return isSuccessful;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
