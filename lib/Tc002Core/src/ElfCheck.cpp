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
 * @file   ElfCheck.cpp
 * @brief  Check of an ELF header for an ARM executable
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "ElfCheck.h"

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

bool ElfCheck::isArmExecutable(const uint8_t* header, size_t size)
{
    bool isArm = false;

    if ((nullptr != header) && (HEADER_SIZE <= size))
    {
        const uint16_t type    = static_cast<uint16_t>(static_cast<uint16_t>(header[16U]) | (static_cast<uint16_t>(header[17U]) << 8U));
        const uint16_t machine = static_cast<uint16_t>(static_cast<uint16_t>(header[18U]) | (static_cast<uint16_t>(header[19U]) << 8U));

        isArm                  = ((0x7FU == header[0U]) && ('E' == header[1U]) && ('L' == header[2U]) && ('F' == header[3U]) && (1U == header[4U]) && /* 32 bit */
                                  (1U == header[5U]) &&                                                                                               /* little endian */
                                  ((2U == type) || (3U == type)) &&                                                                                   /* executable or PIE */
                                  (40U == machine));                                                                                                  /* ARM */
    }

    return isArm;
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/
