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
 * @file   EvdevInput.h
 * @brief  Linux input event device reader
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef EVDEV_INPUT_H
#define EVDEV_INPUT_H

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
 * Reads the events of a Linux input device (evdev). The device node is
 * looked up by the device name in /proc/bus/input/devices, because the event
 * node numbers may change.
 */
class EvdevInput
{
public:

    /**
     * Constructs the reader. No device is accessed yet.
     */
    EvdevInput();

    /**
     * Destroys the reader and closes the device.
     */
    ~EvdevInput();

    /**
     * Open the input device with the given name. If it is not found, the
     * fallback device node is used. An already open device is closed first.
     *
     * @param[in] deviceName    Device name, like in /proc/bus/input/devices
     * @param[in] fallbackPath  Device node, used if the name is not found
     *
     * @return If successful, it will return true otherwise false.
     */
    bool open(const char* deviceName, const char* fallbackPath);

    /**
     * Read the next event.
     *
     * @param[out] type         Event type, e.g. EV_KEY
     * @param[out] code         Event code, e.g. the key code
     * @param[out] value        Event value
     * @param[in]  timeoutMs    Maximum wait time in ms, 0 to not wait at all
     *
     * @return If an event was read, it will return true otherwise false.
     */
    bool readEvent(uint16_t& type, uint16_t& code, int32_t& value, uint32_t timeoutMs);

    /**
     * Read the current state of all keys (EVIOCGKEY). The bit of a key code
     * is set, if the key is pressed: bits[code / 8] & (1 << (code % 8)).
     * The evdev events report only changes, the state is needed at start and
     * after the kernel dropped events.
     *
     * @param[out] bits Key state bit array, all bits are cleared first
     * @param[in]  size Size of the bit array in bytes
     *
     * @return If successful, it will return true otherwise false.
     */
    bool readKeyState(uint8_t* bits, size_t size);

    /**
     * Close the device.
     */
    void close();

    /**
     * Is the device open?
     *
     * @return If the device is open, it will return true otherwise false.
     */
    bool isOpen() const
    {
        return (0 <= m_fd);
    }

private:

    /** Max. length of a device node path, including the string termination. */
    static const size_t PATH_SIZE = 64U;

    int                 m_fd; /**< File descriptor of the input device, -1 if closed. */

    EvdevInput(const EvdevInput& input);
    EvdevInput& operator=(const EvdevInput& input);

    /**
     * Find the device node of an input device by its name.
     *
     * @param[in]  deviceName   Device name
     * @param[out] path         Device node path
     * @param[in]  pathSize     Size of the path buffer in bytes
     *
     * @return If the device was found, it will return true otherwise false.
     */
    static bool findDevice(const char* deviceName, char* path, size_t pathSize);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* EVDEV_INPUT_H */

/** @} */
