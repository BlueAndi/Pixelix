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
 * @file   Sha256.h
 * @brief  SHA-256 (FIPS 180-4)
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef SHA256_H
#define SHA256_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stddef.h>
#include <stdint.h>
#include <string>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * SHA-256 (FIPS 180-4) over data fed in pieces of any size. The supervisor
 * computes the checksum of the res backup with it, the device has no tool for it.
 */
class Sha256
{
public:

    /** Size of a digest in byte. */
    static constexpr size_t DIGEST_SIZE = 32U;

    /**
     * Constructs the hash in its initial state.
     */
    Sha256();

    /**
     * Destroys the hash.
     */
    ~Sha256()
    {
    }

    /**
     * Add data.
     *
     * @param[in] data  Data, may be nullptr if size is 0
     * @param[in] size  Number of bytes
     */
    void update(const uint8_t* data, size_t size);

    /**
     * Finish the hash and start a new one.
     *
     * @return Digest as 64 hex digits in lower case
     */
    std::string finishHex();

private:

    /** Size of a block in byte. */
    static constexpr size_t BLOCK_SIZE = 64U;

    /** Number of state words. */
    static constexpr size_t STATE_SIZE = 8U;

    uint32_t                m_state[STATE_SIZE]; /**< Hash state */
    uint8_t                 m_block[BLOCK_SIZE]; /**< Block, which is not complete yet */
    size_t                  m_blockUsed;         /**< Number of bytes in the block */
    uint64_t                m_length;            /**< Number of bytes added */

    /**
     * Set the initial state.
     */
    void reset();

    /**
     * Process the complete block.
     */
    void processBlock();

    Sha256(const Sha256& sha);
    Sha256& operator=(const Sha256& sha);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* SHA256_H */

/** @} */
