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
 * @file   McuFrameParser.h
 * @brief  Byte-wise frame parser of the pixel MCU protocol
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef MCU_FRAME_PARSER_H
#define MCU_FRAME_PARSER_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stddef.h>
#include <stdint.h>
#include "McuProtocol.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Parses frames of the pixel MCU protocol byte by byte. It resynchronises on
 * the FF 55 header and drops frames with invalid length or checksum. The bytes
 * after the header of a dropped frame are scanned again, because they may
 * contain the header of the next frame, e.g. if a frame was truncated.
 */
class McuFrameParser
{
public:

    /**
     * Constructs the parser.
     */
    McuFrameParser();

    /**
     * Destroys the parser.
     */
    ~McuFrameParser()
    {
    }

    /**
     * Push the next received byte.
     *
     * @param[in] byte  Received byte
     *
     * @return If a complete frame with valid checksum was received, it returns true otherwise false.
     */
    bool push(uint8_t byte);

    /**
     * Get the command of the last complete frame.
     *
     * @return Command
     */
    uint8_t getCmd() const
    {
        return m_cmd;
    }

    /**
     * Get the payload of the last complete frame.
     *
     * @return Payload
     */
    const uint8_t* getPayload() const
    {
        return m_payload;
    }

    /**
     * Get the payload length of the last complete frame.
     *
     * @return Payload length in bytes
     */
    uint8_t getPayloadLen() const
    {
        return m_payloadLen;
    }

    /**
     * Drop any partially received frame.
     */
    void reset();

private:

    /** Parser state. */
    enum State
    {
        STATE_HEADER_1 = 0, /**< Wait for 0xFF. */
        STATE_HEADER_2,     /**< Wait for 0x55. */
        STATE_CMD,          /**< Wait for the command. */
        STATE_LEN,          /**< Wait for the payload length. */
        STATE_PAYLOAD,      /**< Receive the payload. */
        STATE_SUM_HI,       /**< Wait for the checksum high byte. */
        STATE_SUM_LO        /**< Wait for the checksum low byte. */
    };

    /** Result of a single parser step. */
    enum StepResult
    {
        STEP_RESULT_CONTINUE = 0, /**< Byte consumed, no frame finished. */
        STEP_RESULT_COMPLETE,     /**< Frame with valid checksum completed. */
        STEP_RESULT_DROPPED       /**< Frame dropped, its bytes after the header must be scanned again. */
    };

    /** Max. frame size in bytes: header, cmd, length, payload and checksum. */
    static constexpr size_t MAX_FRAME_SIZE = McuProtocol::FRAME_OVERHEAD + McuProtocol::MAX_PAYLOAD;

    /** Header size in bytes. */
    static constexpr size_t HEADER_SIZE    = 2U;

    /**
     * Max. number of bytes, which wait to be parsed. These are the bytes of a
     * dropped frame after its header plus the bytes, which are left after a
     * frame completed while scanning them again, plus the next pushed byte.
     */
    static constexpr size_t MAX_PENDING    = MAX_FRAME_SIZE + 1U;

    State                   m_state;                             /**< Current state. */
    uint8_t                 m_cmd;                               /**< Command. */
    uint8_t                 m_payload[McuProtocol::MAX_PAYLOAD]; /**< Payload. */
    uint8_t                 m_payloadLen;                        /**< Payload length in bytes. */
    uint8_t                 m_received;                          /**< Number of received payload bytes. */
    uint16_t                m_sum;                               /**< Running checksum. */
    uint8_t                 m_sumHi;                             /**< Received checksum high byte. */
    uint8_t                 m_frame[MAX_FRAME_SIZE];             /**< Bytes of the current frame, starting with its header. */
    size_t                  m_frameLen;                          /**< Number of bytes of the current frame. */
    uint8_t                 m_pending[MAX_PENDING];              /**< Bytes, which wait to be parsed. */
    size_t                  m_pendingLen;                        /**< Number of bytes, which wait to be parsed. */

    McuFrameParser(const McuFrameParser& parser);
    McuFrameParser& operator=(const McuFrameParser& parser);

    /**
     * Parse a single byte.
     *
     * @param[in] byte  Byte
     *
     * @return Step result
     */
    StepResult step(uint8_t byte);

    /**
     * Put the bytes of the dropped frame after its header in front of the
     * pending bytes, which are not parsed yet.
     *
     * @param[in] parsedCnt Number of pending bytes, which are already parsed.
     */
    void replayDroppedFrame(size_t parsedCnt);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* MCU_FRAME_PARSER_H */

/** @} */
