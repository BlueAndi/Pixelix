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
 * @file   Tc002Io.h
 * @brief  I/O abstractions used by the TC002 core
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef TC002_IO_H
#define TC002_IO_H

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

/**
 * Digital output abstraction.
 */
class IGpioOut
{
public:

    /**
     * Destroys the interface.
     */
    virtual ~IGpioOut()
    {
    }

    /**
     * Write the output level.
     *
     * @param[in] level Output level (true: high, false: low)
     */
    virtual void write(bool level) = 0;
};

/**
 * SPI output abstraction.
 */
class ISpiOut
{
public:

    /**
     * Destroys the interface.
     */
    virtual ~ISpiOut()
    {
    }

    /**
     * Write data to the SPI bus.
     *
     * @param[in] data  Data to write
     * @param[in] size  Number of bytes
     *
     * @return If all bytes were written, it returns true otherwise false.
     */
    virtual bool write(const uint8_t* data, size_t size) = 0;
};

/**
 * Time abstraction.
 */
class IDelay
{
public:

    /**
     * Destroys the interface.
     */
    virtual ~IDelay()
    {
    }

    /**
     * Wait for the given time.
     *
     * @param[in] ms    Time in milliseconds
     */
    virtual void delayMs(uint32_t ms) = 0;

    /**
     * Get the current time.
     *
     * @return Time in milliseconds, which may wrap around.
     */
    virtual uint32_t nowMs()          = 0;
};

/**
 * Serial port abstraction.
 */
class ISerialPort
{
public:

    /**
     * Destroys the interface.
     */
    virtual ~ISerialPort()
    {
    }

    /**
     * Write data to the serial port.
     *
     * @param[in] data  Data to write
     * @param[in] size  Number of bytes
     *
     * @return If all bytes were written, it returns true otherwise false.
     */
    virtual bool write(const uint8_t* data, size_t size)                = 0;

    /**
     * Read data from the serial port. It waits until at least one byte is
     * available or the timeout elapsed.
     *
     * @param[out] data         Read buffer
     * @param[in]  size         Buffer size in bytes
     * @param[in]  timeoutMs    Maximum wait time in milliseconds
     *
     * @return Number of read bytes, 0 on timeout.
     */
    virtual size_t read(uint8_t* data, size_t size, uint32_t timeoutMs) = 0;
};

/**
 * UDP port abstraction. IP addresses are in host byte order.
 */
class IUdpPort
{
public:

    /**
     * Destroys the interface.
     */
    virtual ~IUdpPort()
    {
    }

    /**
     * Send a datagram.
     *
     * @param[in] data      Data to send
     * @param[in] size      Number of bytes
     * @param[in] dstIp     Destination IP address in host byte order
     * @param[in] dstPort   Destination port
     *
     * @return If the datagram was sent, it returns true otherwise false.
     */
    virtual bool send(const uint8_t* data, size_t size, uint32_t dstIp, uint16_t dstPort)                      = 0;

    /**
     * Receive a datagram. It waits until a datagram is available or the timeout elapsed.
     *
     * @param[out] data         Receive buffer
     * @param[in]  size         Buffer size in bytes
     * @param[out] srcIp        Source IP address in host byte order
     * @param[out] srcPort      Source port
     * @param[in]  timeoutMs    Maximum wait time in milliseconds
     *
     * @return Number of received bytes, 0 on timeout.
     */
    virtual size_t receive(uint8_t* data, size_t size, uint32_t& srcIp, uint16_t& srcPort, uint32_t timeoutMs) = 0;
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* TC002_IO_H */

/** @} */
