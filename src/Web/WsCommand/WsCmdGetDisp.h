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
 * @file   WsCmdGetDisp.h
 * @brief  Websocket command get display content
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup WEB
 *
 * @{
 */

#ifndef WSCMDGETDISP_H
#define WSCMDGETDISP_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "WsCmd.h"
#include <stddef.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Websocket command get display content
 */
class WsCmdGetDisp : public WsCmd
{
public:

    /**
     * Constructs a websocket get display command.
     */
    WsCmdGetDisp() :
        WsCmd("GETDISP"),
        m_isError(false),
        m_framebuffer(nullptr)
    {
    }

    /**
     * Destroys websocket command.
     */
    ~WsCmdGetDisp()
    {
        delete[] m_framebuffer;
        m_framebuffer = nullptr;
    }

    /**
     * Execute command.
     *
     * @param[in] server    Websocket server
     * @param[in] clientId  Websocket client ID
     */
    void execute(AsyncWebSocket* server, uint32_t clientId) final;

    /**
     * Set command parameter. Call this for each parameter, until executing it.
     *
     * @param[in] par   Parameter string
     */
    void setPar(const char* par) final;

private:

    bool      m_isError;     /**< Any error happened during parameter reception? */
    uint32_t* m_framebuffer; /**< Persistent framebuffer copy to avoid repeated heap allocations. */

    /**
     * Required framebuffer copy length.
     */
    static const size_t FRAMEBUFFER_LENGTH = CONFIG_LED_MATRIX_WIDTH * CONFIG_LED_MATRIX_HEIGHT;

    /**
     * Ensure the framebuffer copy buffer is available.
     *
     * @return If framebuffer copy buffer is available, it returns true otherwise false.
     */
    bool ensureFramebuffer();

    /**
     * Append a sequence of the same color to the response message.
     * The color is send in the lower 24 bits, the repeat counter in the
     * upper 8 bits. The sequence covers repeat + 1 pixels.
     *
     * @param[in,out]   msg     The response message.
     * @param[in]       color   The RGB color of the sequence.
     * @param[in]       repeat  Number of pixels following the first one [0; 255].
     */
    static void appendColorSequence(String& msg, uint32_t color, uint32_t repeat);

    WsCmdGetDisp(const WsCmdGetDisp& cmd);
    WsCmdGetDisp& operator=(const WsCmdGetDisp& cmd);
};

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* WSCMDGETDISP_H */

/** @} */