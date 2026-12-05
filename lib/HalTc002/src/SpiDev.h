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
 * @file   SpiDev.h
 * @brief  Linux spidev SPI output
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef SPI_DEV_H
#define SPI_DEV_H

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
 * SPI output via the Linux spidev interface. It is used for the pixel data
 * of the LED matrix: /dev/spidev0.0, mode 0, 8 bit, 10 MHz.
 */
class SpiDev : public ISpiOut
{
public:

    /** SPI device node. */
    static constexpr const char* DEVICE_PATH = "/dev/spidev0.0";

    /** SPI mode. */
    static const uint8_t MODE                = 0U;

    /** Bits per word. */
    static const uint8_t BITS_PER_WORD       = 8U;

    /** Max. SPI clock in Hz. */
    static const uint32_t SPEED_HZ           = 10000000U;

    /**
     * Constructs the SPI output. No device is accessed yet.
     */
    SpiDev();

    /**
     * Destroys the SPI output and closes the device.
     */
    ~SpiDev();

    /**
     * Open and configure the SPI device. Calling it again is a no-op.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool open();

    /**
     * Write data to the SPI bus. Blocks until the transfer is finished.
     *
     * @param[in] data  Data to write
     * @param[in] size  Number of bytes
     *
     * @return If all bytes were written, it returns true otherwise false.
     */
    bool write(const uint8_t* data, size_t size) final;

private:

    int m_fd; /**< File descriptor of the SPI device, -1 if closed. */

    SpiDev(const SpiDev& spi);
    SpiDev& operator=(const SpiDev& spi);

    /**
     * Configure mode, word size and clock of the opened device.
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

#endif /* SPI_DEV_H */

/** @} */
