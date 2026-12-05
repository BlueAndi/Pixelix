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
 * @file   SerialPort.h
 * @brief  Linux serial port to the pixel MCU
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef SERIAL_PORT_H
#define SERIAL_PORT_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <stddef.h>
#include <Tc002Io.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Raw serial port to the pixel MCU: /dev/ttyS1, 1 500 000 baud, 8N1,
 * no flow control.
 */
class SerialPort : public ISerialPort
{
public:

    /** Serial device node. */
    static constexpr const char* DEVICE_PATH = "/dev/ttyS1";

    /**
     * Constructs the serial port. No device is accessed yet.
     */
    SerialPort();

    /**
     * Destroys the serial port and closes the device.
     */
    ~SerialPort();

    /**
     * Open and configure the serial port. Pending data is discarded.
     * Calling it again is a no-op.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool open();

    /**
     * Write data to the serial port. Blocks until all bytes are queued.
     *
     * @param[in] data  Data to write
     * @param[in] size  Number of bytes
     *
     * @return If all bytes were written, it returns true otherwise false.
     */
    bool write(const uint8_t* data, size_t size) final;

    /**
     * Read data from the serial port. It waits until at least one byte is
     * available or the timeout elapsed.
     *
     * @param[out] data         Read buffer
     * @param[in]  size         Buffer size in bytes
     * @param[in]  timeoutMs    Maximum wait time in milliseconds
     *
     * @return Number of read bytes, 0 on timeout or error.
     */
    size_t read(uint8_t* data, size_t size, uint32_t timeoutMs) final;

private:

    int m_fd; /**< File descriptor of the serial device, -1 if closed. */

    SerialPort(const SerialPort& port);
    SerialPort& operator=(const SerialPort& port);

    /**
     * Configure the opened device: raw mode, 1 500 000 baud, 8N1, no flow
     * control and a blocking write.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool configure() const;
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* SERIAL_PORT_H */

/** @} */
