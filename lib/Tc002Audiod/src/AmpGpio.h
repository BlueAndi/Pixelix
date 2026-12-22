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
 * @file   AmpGpio.h
 * @brief  Amplifier enable of the Ulanzi TC002 speaker
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * The device tree names GPIO 9 as amp-gpio, active high, but the audio
 * driver does not switch it reliably. It is driven through sysfs instead.
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef AMP_GPIO_H
#define AMP_GPIO_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Amplifier enable GPIO.
 */
class AmpGpio
{
public:

    /**
     * Constructs the closed GPIO.
     */
    AmpGpio();

    /**
     * Destroys the GPIO and closes it.
     */
    ~AmpGpio();

    /**
     * Export the GPIO, configure it as output and switch the amplifier off.
     *
     * @return If successful, it returns true otherwise false.
     */
    bool open();

    /**
     * Switch the amplifier off and unexport the GPIO.
     */
    void close();

    /**
     * Switch the amplifier on or off. Writes only on a change.
     *
     * @param[in] isOn  On (true) or off (false)
     */
    void set(bool isOn);

    /**
     * Is the amplifier on?
     *
     * @return If on, it returns true otherwise false.
     */
    bool isOn() const
    {
        return m_isOn;
    }

private:

    bool m_isOpen; /**< Is the GPIO exported and configured? */
    bool m_isOn;   /**< Is the amplifier on? */

    AmpGpio(const AmpGpio& gpio);
    AmpGpio& operator=(const AmpGpio& gpio);

    /**
     * Write a text into a sysfs file.
     *
     * @param[in] path  File path
     * @param[in] text  Text
     *
     * @return If successful, it returns true otherwise false.
     */
    static bool writeFile(const char* path, const char* text);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* AMP_GPIO_H */

/** @} */
