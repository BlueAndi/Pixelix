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
 * @file   ManifestKeys.h
 * @brief  Parser of the keys of the filesystem manifest
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef MANIFEST_KEYS_H
#define MANIFEST_KEYS_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stddef.h>
#include <string>
#include <vector>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Parser of the manifest, written by scripts/tc002_run.py:
 * a JSON object of the form {"path": [size, "sha1"], ...}.
 */
class ManifestKeys
{
public:

    /**
     * Parse the manifest and return its keys (paths) as UTF-8 in document order.
     * Any other shape than {string: [non-negative integer, string], ...} is rejected.
     *
     * @param[in]  text Manifest text
     * @param[in]  size Number of bytes
     * @param[out] keys Keys, empty if the parsing failed
     *
     * @return If successful, it returns true otherwise false.
     */
    static bool parse(const char* text, size_t size, std::vector<std::string>& keys);

private:

    ManifestKeys();
    ~ManifestKeys();
    ManifestKeys(const ManifestKeys& keys);
    ManifestKeys& operator=(const ManifestKeys& keys);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* MANIFEST_KEYS_H */

/** @} */
