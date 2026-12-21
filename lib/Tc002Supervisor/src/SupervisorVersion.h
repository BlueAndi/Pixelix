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
 * @file   SupervisorVersion.h
 * @brief  Pixelix version, which the supervisor was built with
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef SUPERVISOR_VERSION_H
#define SUPERVISOR_VERSION_H

/******************************************************************************
 * Includes
 *****************************************************************************/

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/**
 * Pixelix version as string literal, e.g. "v9.0.0". The TC002 build
 * (scripts/build_tc002_extras.py) passes the version of the program, which
 * the supervisor is built with. Other builds, e.g. the tests, leave it empty.
 */
#ifndef PIXELIX_VERSION
#define PIXELIX_VERSION ""
#endif /* PIXELIX_VERSION */

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/******************************************************************************
 * Variables
 *****************************************************************************/

/** Pixelix version of the supervisor and of the program of the same build, empty if unknown. */
static constexpr const char* SUPERVISOR_PIXELIX_VERSION = PIXELIX_VERSION;

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* SUPERVISOR_VERSION_H */

/** @} */
