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
 * @file   WsCmdGetDisp.cpp
 * @brief  Websocket command get display content
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "WsCmdGetDisp.h"
#include "DisplayMgr.h"
#include "SlotList.h"

#include <Logging.h>
#include <Util.h>
#include <Display.h>
#include <MemUtil.h>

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

/**
 * Minimum size of the largest allocatable internal heap block, which is required
 * to serve a GETDISP request. Below this limit the request is rejected, so the
 * client can retry later instead of risking an out-of-memory situation on boards
 * without PSRAM. The largest free block is used, because it predicts whether the
 * next allocation succeeds on the fragmented heap.
 */
static const size_t MIN_FREE_BLOCK_FOR_GETDISP = 8U * 1024U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

void WsCmdGetDisp::execute(AsyncWebSocket* server, uint32_t clientId)
{
    if (nullptr == server)
    {
        return;
    }

    /* Any error happended? */
    if (true == m_isError)
    {
        sendNegativeResponse(server, clientId, "\"Parameter invalid.\"");
    }
    else if (MIN_FREE_BLOCK_FOR_GETDISP > MemUtil::getLargestFreeBlockSize())
    {
        /* Reject under low memory, so the client can retry later. */
        LOG_WARNING("Websocket GETDISP rejected: low memory, largest free heap block: %u byte.", MemUtil::getLargestFreeBlockSize());
        sendNegativeResponse(server, clientId, "\"Low memory, please retry.\"");
    }
    else if (false == ensureFramebuffer())
    {
        LOG_WARNING("Websocket GETDISP failed: framebuffer allocation failed.");
        sendNegativeResponse(server, clientId, "\"Internal error.\"");
    }
    else
    {
        String         msg;
        uint8_t        slotId = SlotList::SLOT_ID_INVALID;
        uint32_t       lastColor;          /* The color of the current sequence.          */
        uint32_t       repeat     = 0U;    /* Number of pixels following the first one.   */
        size_t         index      = 1U;    /* Next value from framebuffer to be used.     */
        const uint32_t REPEAT_MAX = 0xFFU; /* Maximum repeat color counter value.         */

        DisplayMgr::getInstance().getFBCopy(m_framebuffer, FRAMEBUFFER_LENGTH, &slotId);

        preparePositiveResponse(msg);
        msg       += slotId;

        /* RGB data is send in a "compressed" format using a repeat counter in
         * the upper 8 bits. The send values are <rep>:<r>:<g>:<b>.
         * The repeat counter indicates how often the same color shall be used
         * in subsequent pixels, therefore one value covers <rep> + 1 pixels.
         *
         * Example:
         * A black only 32x8 framebuffer would be send as a single 0xFF000000 value.
         *
         */
        lastColor  = m_framebuffer[0];

        while (FRAMEBUFFER_LENGTH > index)
        {
            const uint32_t color = m_framebuffer[index];

            if ((color == lastColor) && (REPEAT_MAX > repeat))
            {
                ++repeat;
            }
            else
            {
                /* Color changed or repeat counter maximum reached, send the
                 * current sequence and start a new one with this pixel.
                 */
                appendColorSequence(msg, lastColor, repeat);

                lastColor = color;
                repeat    = 0U;
            }

            ++index;
        }

        /* Send the last sequence, which contains at least the last pixel. */
        appendColorSequence(msg, lastColor, repeat);

        sendResponse(server, clientId, msg);
    }

    m_isError = false;
}

void WsCmdGetDisp::setPar(const char* par)
{
    UTIL_NOT_USED(par);

    m_isError = true;
}

bool WsCmdGetDisp::ensureFramebuffer()
{
    bool isAvailable = false;

    if (nullptr != m_framebuffer)
    {
        isAvailable = true;
    }
    else
    {
        m_framebuffer = new (std::nothrow) uint32_t[FRAMEBUFFER_LENGTH];

        if (nullptr != m_framebuffer)
        {
            isAvailable = true;
        }
    }

    return isAvailable;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

void WsCmdGetDisp::appendColorSequence(String& msg, uint32_t color, uint32_t repeat)
{
    msg += DELIMITER;

    /* Lower 24 bits is RGB, upper 8 bits repeat count. */
    msg += Util::uint32ToHex((color & 0x00FFFFFFU) | (repeat << 24U));
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
