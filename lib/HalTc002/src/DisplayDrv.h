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
 * The LED matrix of the Ulanzi TC002 is driven by a pixel MCU. The frames are
 * sent via SPI and latched with a GPIO, the MCU itself is initialized via the
 * serial port.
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
#include <condition_variable>
#include <mutex>
#include <thread>
#include <IDisplayDrv.h>
#include <YAGfxBitmap.h>
#include <FrameEncoder.h>
#include <FrameTransmitter.h>
#include <McuSession.h>
#include "SerialPort.h"
#include "SpiDev.h"
#include "SysfsGpio.h"
#include "SystemDelay.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Display driver for the Ulanzi TC002.
 *
 * show() only copies the bitmap into a back buffer. A worker thread encodes
 * the newest one and transmits it, because a transmission blocks up to the
 * minimum frame interval. Frames, which are shown meanwhile, replace the
 * pending one.
 */
class DisplayDrv : public IDisplayDrv
{
public:

    /**
     * Constructs the display driver. No device is accessed yet.
     */
    DisplayDrv();

    /**
     * Destroys the display driver. The worker thread is stopped and the
     * latch is left high.
     */
    virtual ~DisplayDrv();

    /**
     * Initialize the display driver: open the devices, initialize the pixel
     * MCU and start the worker thread. Blocks up to 1.5 s, if the pixel MCU
     * doesn't reply. Calling it again only retries the pixel MCU
     * initialization, if it failed before.
     *
     * A silent pixel MCU is only logged, the driver keeps running, so the
     * application and its web interface stay available.
     *
     * @return If the frame transport (SPI and latch GPIO) is available, it
     *         will return true otherwise false.
     */
    bool begin() final;

    /**
     * Show the framebuffer on the display. It is copied and transmitted
     * asynchronously. Ignored while the display is off.
     *
     * @param[in] bitmap    Framebuffer to show.
     */
    void show(const YAGfxBitmap& bitmap) final;

    /**
     * The display is ready for the next show(). A pending frame is replaced
     * by the next one, therefore it is always ready.
     *
     * @return Always true.
     */
    bool isReady() const final
    {
        return true;
    }

    /**
     * Set the brightness, which is used for the next transmitted frame.
     *
     * @param[in] brightness    Brightness value [0; 255].
     */
    void setBrightness(uint8_t brightness) final;

    /**
     * Clear the display.
     */
    void clear() final;

    /**
     * Power the display off. A black frame is sent and further frames are
     * suppressed until on().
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

    /** Back buffer type. */
    using BackBuffer                            = YAGfxStaticBitmap<Tc002Frame::WIDTH, Tc002Frame::HEIGHT>;

    /**
     * Number of transmissions of a black frame, after the display is powered
     * off. The panel shows a frame only when the next one arrives.
     */
    static const uint8_t    BLACK_FRAME_REPEATS = 2U;

    SysfsGpio               m_latch;                         /**< Latch GPIO. */
    SpiDev                  m_spi;                           /**< SPI to the pixel MCU. */
    SerialPort              m_serialPort;                    /**< Serial port to the pixel MCU. */
    SystemDelay             m_delay;                         /**< Time source. */
    FrameTransmitter        m_transmitter;                   /**< Frame transmitter, used by the worker only. */
    McuSession              m_mcuSession;                    /**< Pixel MCU session. */
    bool                    m_isMcuReady;                    /**< Is the pixel MCU initialized? */
    mutable std::mutex      m_mutex;                         /**< Protects the members below. */
    std::condition_variable m_condition;                     /**< Signals the worker. */
    BackBuffer              m_backBuffer;                    /**< Newest frame, protected by mutex. */
    uint8_t                 m_brightness;                    /**< Brightness, protected by mutex. */
    bool                    m_isOn;                          /**< Is the display powered on? Protected by mutex. */
    bool                    m_isFramePending;                /**< Shall the back buffer be transmitted? Protected by mutex. */
    bool                    m_isBlackPending;                /**< Shall a black frame be transmitted? Protected by mutex. */
    bool                    m_isRunning;                     /**< Shall the worker run? Protected by mutex. */
    std::thread             m_worker;                        /**< Worker thread, which transmits the frames. */
    uint8_t                 m_frame[Tc002Frame::FRAME_SIZE]; /**< Encoded frame, used by the worker only. */

    DisplayDrv(const DisplayDrv& drv);
    DisplayDrv& operator=(const DisplayDrv& drv);

    /**
     * Open the devices for the frame transmission.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool openFrameDevices();

    /**
     * Initialize the pixel MCU via the serial port.
     *
     * @return If successful, it will return true otherwise false.
     */
    bool initMcu();

    /**
     * Stop the worker thread and leave the latch high.
     */
    void stop();

    /**
     * Worker thread, which encodes and transmits the frames.
     */
    void run();
};

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* DISPLAY_DRV_H */

/** @} */
