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
 * @file   AudiodProtocol.h
 * @brief  Protocol between Pixelix and the audio helper of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * Pixelix sends one command packet per tone change over a SOCK_SEQPACKET
 * socket pair. The helper answers once with a ready packet, after it
 * initialized the audio output. Both sides use this unit, therefore it
 * needs only the C++ standard library.
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef AUDIOD_PROTOCOL_H
#define AUDIOD_PROTOCOL_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <stddef.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/** Protocol of the audio helper. */
namespace AudiodProtocol
{
/** Size of a command packet in bytes: uint32 frequency, uint16 duty cycle, uint16 reserved, little endian. */
constexpr size_t COMMAND_SIZE          = 8U;

/** Size of the ready packet in bytes. */
constexpr size_t READY_SIZE            = 4U;

/** Duty cycle of the full volume in digits, see RTTTL::MAX_DUTY_CYCLE. Greater values are clipped. */
constexpr uint16_t MAX_DUTY_CYCLE      = 125U;

/** Sample amplitude of the full volume. Calibrated by ear on the device together with VOLUME_DB. */
constexpr int16_t FULL_SCALE_AMPLITUDE = 12000;

/** Volume of the audio output in dB. Calibrated by ear on the device together with FULL_SCALE_AMPLITUDE. */
constexpr int32_t VOLUME_DB            = -6;

/** Sample rate of the audio output in Hz. */
constexpr uint32_t SAMPLE_RATE         = 48000U;

/** A tone command. */
struct Command
{
    uint32_t frequency; /**< Frequency in Hz, 0 means silence. */
    uint16_t dutyCycle; /**< Duty cycle in digits [0; MAX_DUTY_CYCLE], 0 means silence. */
};

/**
 * Encode a command packet.
 *
 * @param[in]   cmd     Command
 * @param[out]  buffer  Destination buffer
 * @param[in]   size    Size of the destination buffer in bytes
 *
 * @return COMMAND_SIZE, or 0 if the buffer is missing or too small.
 */
size_t encodeCommand(const Command& cmd, uint8_t* buffer, size_t size);

/**
 * Decode a command packet.
 *
 * @param[in]   buffer  Packet
 * @param[in]   len     Length of the packet in bytes
 * @param[out]  cmd     Command, only written if the packet is valid
 *
 * @return If the packet has COMMAND_SIZE bytes and a zero reserved field, it returns true otherwise false.
 */
bool decodeCommand(const uint8_t* buffer, size_t len, Command& cmd);

/**
 * Decode the latest valid command of several queued packets.
 *
 * @param[in]   packets Packets in the order of their arrival
 * @param[in]   lengths Length of every packet in bytes
 * @param[in]   count   Number of packets
 * @param[out]  cmd     Command of the last valid packet, only written if there is one
 *
 * @return If at least one packet is valid, it returns true otherwise false.
 */
bool decodeLatest(const uint8_t* const* packets, const size_t* lengths, size_t count, Command& cmd);

/**
 * Encode the ready packet.
 *
 * @param[out]  buffer  Destination buffer
 * @param[in]   size    Size of the destination buffer in bytes
 *
 * @return READY_SIZE, or 0 if the buffer is missing or too small.
 */
size_t encodeReady(uint8_t* buffer, size_t size);

/**
 * Check whether a packet is the ready packet.
 *
 * @param[in]   buffer  Packet
 * @param[in]   len     Length of the packet in bytes
 *
 * @return If it is the ready packet, it returns true otherwise false.
 */
bool isReady(const uint8_t* buffer, size_t len);

/**
 * Get the sample amplitude of a duty cycle.
 *
 * @param[in]   dutyCycle   Duty cycle in digits, values above MAX_DUTY_CYCLE are clipped
 *
 * @return Amplitude [0; FULL_SCALE_AMPLITUDE]
 */
int16_t amplitude(uint16_t dutyCycle);

} // namespace AudiodProtocol

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* AUDIOD_PROTOCOL_H */

/** @} */
