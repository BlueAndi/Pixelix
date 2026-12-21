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
 * @file   Sha256.cpp
 * @brief  SHA-256 (FIPS 180-4)
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "Sha256.h"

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

static uint32_t sha256RotateRight(uint32_t value, uint32_t count);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Round constants. */
static const uint32_t ROUND_CONSTANTS[64U] = {
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U, 0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U, 0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU, 0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U, 0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U, 0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U, 0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U, 0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U
};

/** Initial hash state. */
static const uint32_t INITIAL_STATE[8U] = {
    0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU, 0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U
};

/******************************************************************************
 * Public Methods
 *****************************************************************************/

Sha256::Sha256() :
    m_state(),
    m_block(),
    m_blockUsed(0U),
    m_length(0U)
{
    reset();
}

void Sha256::update(const uint8_t* data, size_t size)
{
    if (nullptr != data)
    {
        for (size_t idx = 0U; idx < size; ++idx)
        {
            m_block[m_blockUsed] = data[idx];
            ++m_blockUsed;

            if (BLOCK_SIZE == m_blockUsed)
            {
                processBlock();
                m_blockUsed = 0U;
            }
        }

        m_length += static_cast<uint64_t>(size);
    }
}

std::string Sha256::finishHex()
{
    const size_t   LENGTH_OFFSET = BLOCK_SIZE - 8U;
    const char*    HEX_DIGITS    = "0123456789abcdef";
    const uint64_t bitLength     = m_length * 8U;
    std::string    hex;

    m_block[m_blockUsed] = 0x80U;
    ++m_blockUsed;

    if (LENGTH_OFFSET < m_blockUsed)
    {
        while (BLOCK_SIZE > m_blockUsed)
        {
            m_block[m_blockUsed] = 0U;
            ++m_blockUsed;
        }

        processBlock();
        m_blockUsed = 0U;
    }

    while (LENGTH_OFFSET > m_blockUsed)
    {
        m_block[m_blockUsed] = 0U;
        ++m_blockUsed;
    }

    for (size_t idx = 0U; idx < 8U; ++idx)
    {
        m_block[LENGTH_OFFSET + idx] = static_cast<uint8_t>(bitLength >> (56U - (8U * idx)));
    }

    processBlock();

    for (size_t idx = 0U; idx < DIGEST_SIZE; ++idx)
    {
        const uint8_t value  = static_cast<uint8_t>(m_state[idx / 4U] >> (24U - (8U * (idx % 4U))));

        hex                 += HEX_DIGITS[value >> 4U];
        hex                 += HEX_DIGITS[value & 0x0FU];
    }

    reset();

    return hex;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

void Sha256::reset()
{
    for (size_t idx = 0U; idx < STATE_SIZE; ++idx)
    {
        m_state[idx] = INITIAL_STATE[idx];
    }

    m_blockUsed = 0U;
    m_length    = 0U;
}

void Sha256::processBlock()
{
    const size_t SCHEDULE_SIZE = 64U;
    uint32_t     schedule[SCHEDULE_SIZE];
    uint32_t     work[STATE_SIZE];

    for (size_t idx = 0U; idx < 16U; ++idx)
    {
        schedule[idx] = (static_cast<uint32_t>(m_block[4U * idx]) << 24U) | (static_cast<uint32_t>(m_block[(4U * idx) + 1U]) << 16U) |
                        (static_cast<uint32_t>(m_block[(4U * idx) + 2U]) << 8U) | static_cast<uint32_t>(m_block[(4U * idx) + 3U]);
    }

    for (size_t idx = 16U; idx < SCHEDULE_SIZE; ++idx)
    {
        const uint32_t w15 = schedule[idx - 15U];
        const uint32_t w2  = schedule[idx - 2U];
        const uint32_t s0  = sha256RotateRight(w15, 7U) ^ sha256RotateRight(w15, 18U) ^ (w15 >> 3U);
        const uint32_t s1  = sha256RotateRight(w2, 17U) ^ sha256RotateRight(w2, 19U) ^ (w2 >> 10U);

        schedule[idx]      = schedule[idx - 16U] + s0 + schedule[idx - 7U] + s1;
    }

    for (size_t idx = 0U; idx < STATE_SIZE; ++idx)
    {
        work[idx] = m_state[idx];
    }

    for (size_t idx = 0U; idx < SCHEDULE_SIZE; ++idx)
    {
        const uint32_t e      = work[4U];
        const uint32_t a      = work[0U];
        const uint32_t sum1   = sha256RotateRight(e, 6U) ^ sha256RotateRight(e, 11U) ^ sha256RotateRight(e, 25U);
        const uint32_t choice = (e & work[5U]) ^ ((~e) & work[6U]);
        const uint32_t temp1  = work[7U] + sum1 + choice + ROUND_CONSTANTS[idx] + schedule[idx];
        const uint32_t sum0   = sha256RotateRight(a, 2U) ^ sha256RotateRight(a, 13U) ^ sha256RotateRight(a, 22U);
        const uint32_t major  = (a & work[1U]) ^ (a & work[2U]) ^ (work[1U] & work[2U]);
        const uint32_t temp2  = sum0 + major;

        work[7U]              = work[6U];
        work[6U]              = work[5U];
        work[5U]              = work[4U];
        work[4U]              = work[3U] + temp1;
        work[3U]              = work[2U];
        work[2U]              = work[1U];
        work[1U]              = work[0U];
        work[0U]              = temp1 + temp2;
    }

    for (size_t idx = 0U; idx < STATE_SIZE; ++idx)
    {
        m_state[idx] += work[idx];
    }
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Rotate a word to the right.
 *
 * @param[in] value Word
 * @param[in] count Number of bits, 1 to 31
 *
 * @return Rotated word
 */
static uint32_t sha256RotateRight(uint32_t value, uint32_t count)
{
    return (value >> count) | (value << (32U - count));
}
