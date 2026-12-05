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
 * @file   DisplayDrv.h
 * @brief  Display driver for the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * The LED matrix of the Ulanzi TC002 is driven by a pixel MCU. This driver is
 * a skeleton yet, which drops every frame. Only the power state is kept.
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef DISPLAY_DRV_H
#define DISPLAY_DRV_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <IDisplayDrv.h>
#include <YAGfxBitmap.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Display driver for the Ulanzi TC002.
 *
 * It behaves like a LED matrix of CONFIG_LED_MATRIX_WIDTH x
 * CONFIG_LED_MATRIX_HEIGHT pixels, but without any physical output yet.
 */
class DisplayDrv : public IDisplayDrv
{
public:

    /**
     * Constructs the display driver.
     */
    DisplayDrv();

    /**
     * Destroys the display driver.
     */
    virtual ~DisplayDrv();

    /**
     * Initialize the display driver.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool begin() final;

    /**
     * Show the framebuffer on the display.
     *
     * @param[in] bitmap    Framebuffer to show. Unused.
     */
    void show(const YAGfxBitmap& bitmap) final;

    /**
     * The display is ready, when the last pixel update is finished.
     *
     * @return Always true, because no frame is transferred yet.
     */
    bool isReady() const final
    {
        return true;
    }

    /**
     * Set the brightness.
     *
     * @param[in] brightness    Brightness value [0; 255]. Unused.
     */
    void setBrightness(uint8_t brightness) final;

    /**
     * Clear the display.
     */
    void clear() final;

    /**
     * Power the display off.
     */
    void off() final;

    /**
     * Power the display on.
     */
    void on() final;

    /**
     * Is the display powered on?
     *
     * @return If the display is powered on, it will return true otherwise false.
     */
    bool isOn() const final;

private:

    bool m_isOn; /**< Is the display powered on? */

    DisplayDrv(const DisplayDrv& drv);
    DisplayDrv& operator=(const DisplayDrv& drv);
};

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* DISPLAY_DRV_H */

/** @} */
