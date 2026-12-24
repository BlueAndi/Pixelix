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
 * @file   ProtectedPath.cpp
 * @brief  Detection of filesystem paths, which must not be accessed remotely
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "ProtectedPath.h"

#include <stddef.h>
#include <string.h>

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

static bool isSeparator(char character);
static bool isProtectedDirectory(const char* component, size_t length);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Name of the protected directory in the root of the filesystem. */
static const char PROTECTED_DIRECTORY[] = "tls";

/******************************************************************************
 * Public Methods
 *****************************************************************************/

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

bool ProtectedPath::isProtected(const char* path)
{
    bool   isProtectedPath = false;
    bool   isDone          = (nullptr == path);
    bool   isFirst         = true;
    size_t idx             = 0U;
    size_t componentBegin  = 0U;

    while (false == isDone)
    {
        const char character = path[idx];

        if (('\0' == character) ||
            (true == isSeparator(character)))
        {
            const char*  component = &path[componentBegin];
            const size_t length    = idx - componentBegin;

            if ((2U == length) &&
                (0 == strncmp(component, "..", length)))
            {
                /* The parent directory can't be resolved reliable. */
                isProtectedPath = true;
            }
            else if ((0U == length) ||
                     ((1U == length) && ('.' == component[0U])))
            {
                /* Double separator or current directory, ignored. */
            }
            else if (true == isFirst)
            {
                isProtectedPath = isProtectedDirectory(component, length);
                isFirst         = false;
            }
            else
            {
                /* Below the first directory, only the parent directory matters. */
            }

            componentBegin = idx + 1U;
            isDone         = ('\0' == character) || (true == isProtectedPath);
        }

        ++idx;
    }

    return isProtectedPath;
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Is the character a path separator? A Windows host accepts a backslash too.
 *
 * @param[in] character Character to check.
 *
 * @return If separator, it will return true otherwise false.
 */
static bool isSeparator(char character)
{
    return ('/' == character) || ('\\' == character);
}

/**
 * Is the path component the protected directory? It is compared
 * case-insensitive and without trailing dots and spaces.
 *
 * @param[in] component Begin of the component, not terminated.
 * @param[in] length    Length of the component.
 *
 * @return If it is the protected directory, it will return true otherwise false.
 */
static bool isProtectedDirectory(const char* component, size_t length)
{
    const size_t PROTECTED_LENGTH = sizeof(PROTECTED_DIRECTORY) - 1U;
    size_t       nameLength       = length;
    bool         isMatch          = false;

    while ((0U < nameLength) &&
           (('.' == component[nameLength - 1U]) || (' ' == component[nameLength - 1U])))
    {
        --nameLength;
    }

    if (PROTECTED_LENGTH == nameLength)
    {
        size_t idx = 0U;

        isMatch    = true;

        while ((true == isMatch) && (PROTECTED_LENGTH > idx))
        {
            char character = component[idx];

            if (('A' <= character) && ('Z' >= character))
            {
                character = static_cast<char>(character - 'A' + 'a');
            }

            if (PROTECTED_DIRECTORY[idx] != character)
            {
                isMatch = false;
            }

            ++idx;
        }
    }

    return isMatch;
}
