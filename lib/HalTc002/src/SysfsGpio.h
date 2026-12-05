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
 * @file   SysfsGpio.h
 * @brief  Linux sysfs GPIO output
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef SYSFS_GPIO_H
#define SYSFS_GPIO_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <Tc002Io.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * GPIO output via the Linux sysfs interface (/sys/class/gpio).
 */
class SysfsGpio : public IGpioOut
{
public:

    /**
     * Constructs the GPIO output. No file is accessed yet.
     *
     * @param[in] gpioNo    Linux GPIO number
     */
    explicit SysfsGpio(uint8_t gpioNo);

    /**
     * Destroys the GPIO output. The GPIO keeps its level and stays exported.
     */
    ~SysfsGpio();

    /**
     * Open the GPIO. It is exported if necessary and configured as output
     * with the initial level high. Calling it again is a no-op.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool open();

    /**
     * Write the output level. Does nothing until open() succeeded.
     *
     * @param[in] level Output level (true: high, false: low)
     */
    void write(bool level) final;

private:

    /** Max. number of attempts to configure the direction after the export. */
    static const uint8_t DIRECTION_ATTEMPTS        = 10U;

    /** Time between two attempts to configure the direction in ms. */
    static const uint32_t DIRECTION_RETRY_DELAY_MS = 10U;

    uint8_t               m_gpioNo;       /**< Linux GPIO number. */
    int                   m_valueFd;      /**< File descriptor of the value file, -1 if closed. */
    bool                  m_isWriteError; /**< Last write failed (used to log only changes). */

    SysfsGpio();
    SysfsGpio(const SysfsGpio& gpio);
    SysfsGpio& operator=(const SysfsGpio& gpio);

    /**
     * Export the GPIO, if it is not exported yet.
     *
     * @return If the GPIO is exported, it will return true otherwise false.
     */
    bool exportGpio() const;

    /**
     * Configure the GPIO as output with the initial level high. Right after
     * the export the attribute files may not be accessible yet, therefore it
     * is retried a few times.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool configureOutput() const;
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* SYSFS_GPIO_H */

/** @} */
