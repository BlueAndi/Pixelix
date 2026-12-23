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
 * @file   ProtectedPath.h
 * @brief  Detection of filesystem paths, which must not be accessed remotely
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup UTILITIES
 *
 * @{
 */

#ifndef PROTECTED_PATH_H
#define PROTECTED_PATH_H

/******************************************************************************
 * Includes
 *****************************************************************************/

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

/** Protected filesystem paths */
namespace ProtectedPath
{

/**
 * Is the path protected against a remote access (REST API, upload, filesystem
 * update)? Protected is the TLS directory "/tls" with the private key of the
 * web server and everything below.
 *
 * The path is normalized before: double separators and the current directory
 * are ignored, a backslash is a separator too. The directory name is compared
 * case-insensitive and without trailing dots and spaces, because a Windows host
 * resolves such names to the same directory. A path with a parent directory
 * component is always protected, because it can't be checked reliable.
 *
 * Only C string functions are used, therefore it is usable everywhere.
 *
 * @param[in] path  Absolute or relative path. May be nullptr.
 *
 * @return If protected, it will return true otherwise false.
 */
extern bool isProtected(const char* path);

} /* namespace ProtectedPath */

#endif /* PROTECTED_PATH_H */

/** @} */
