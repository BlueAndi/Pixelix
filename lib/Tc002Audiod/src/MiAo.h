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
 * @file   MiAo.h
 * @brief  Audio output of the SigmaStar SSD210 through the vendor library libmi_ao.so
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * There are no public headers of the MI_AO API. The call sequence and the
 * layouts of the attribute and the frame structure were taken from the
 * vendor's media::SoundDevice in /lib/libzkmedia.so of the device, see
 * doc/superpowers/specs/2026-12-22-ulanzi-tc002-speaker-design.md.
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef MI_AO_H
#define MI_AO_H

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
 * Mono 16 bit audio output of device 0, channel 0. The libraries are loaded at runtime.
 */
class MiAo
{
public:

    /** Number of samples per frame, about 5.3 ms at 48 kHz. */
    static constexpr uint32_t FRAME_POINTS     = 256U;

    /**
     * Maximum number of queued bytes before a frame is sent, 100 ms at 48 kHz
     * mono 16 bit. The driver itself accepts 64 KiB (about 0.68 s) before
     * MI_AO_SendFrame() blocks, which would delay every tone by that time.
     */
    static constexpr uint32_t MAX_QUEUED_BYTES = 9600U;

    /**
     * Constructs the closed audio output.
     */
    MiAo();

    /**
     * Destroys the audio output and closes it.
     */
    ~MiAo();

    /**
     * Load the libraries and enable the audio output with the sample rate and
     * the volume of AudiodProtocol.
     *
     * @return If successful, it returns true otherwise false. On failure it is closed again.
     */
    bool open();

    /**
     * Wait until the queued samples were played, disable the audio output and
     * unload the libraries.
     */
    void close();

    /**
     * Send one frame of samples. Waits until at most MAX_QUEUED_BYTES are
     * queued, which paces the caller and keeps the delay to the speaker short.
     *
     * @param[in] samples   Samples
     * @param[in] count     Number of samples, at most FRAME_POINTS
     *
     * @return If successful, it returns true otherwise false.
     */
    bool sendFrame(const int16_t* samples, size_t count);

private:

    /** int32_t fn(void) */
    typedef int32_t (*FnVoid)(void);

    /** int32_t fn(dev) */
    typedef int32_t (*FnDev)(int32_t);

    /** int32_t fn(dev, attr) */
    typedef int32_t (*FnDevPtr)(int32_t, void*);

    /** int32_t fn(dev, chn) */
    typedef int32_t (*FnDevChn)(int32_t, int32_t);

    /** int32_t fn(dev, chn, mute) */
    typedef int32_t (*FnMute)(int32_t, int32_t, int32_t);

    /** int32_t fn(dev, chn, volume dB, fading) */
    typedef int32_t (*FnVolume)(int32_t, int32_t, int32_t, int32_t);

    /** int32_t fn(dev, chn, frame, timeout ms) */
    typedef int32_t (*FnSendFrame)(int32_t, int32_t, void*, int32_t);

    /** int32_t fn(dev, chn, state) */
    typedef int32_t (*FnQueryState)(int32_t, int32_t, void*);

    void*        m_libCam;     /**< Handle of libcam_os_wrapper.so. */
    void*        m_libSys;     /**< Handle of libmi_sys.so. */
    void*        m_libAo;      /**< Handle of libmi_ao.so. */
    FnDev        m_disable;    /**< MI_AO_Disable */
    FnDevChn     m_disableChn; /**< MI_AO_DisableChn */
    FnSendFrame  m_sendFrame;  /**< MI_AO_SendFrame */
    FnQueryState m_queryState; /**< MI_AO_QueryChnStat */
    bool         m_isEnabled;  /**< Is the audio output enabled? */

    MiAo(const MiAo& ao);
    MiAo& operator=(const MiAo& ao);

    /**
     * Load the libraries and resolve the symbols, then initialize and enable the audio output.
     *
     * @return If successful, it returns true otherwise false.
     */
    bool loadAndEnable();

    /**
     * Get the number of queued bytes.
     *
     * @return Queued bytes, or 0 if unknown.
     */
    uint32_t queuedBytes() const;

    /**
     * Wait until at most the given number of bytes are queued, or the waiting limit is reached.
     *
     * @param[in] maxBytes  Maximum number of queued bytes
     */
    void waitQueued(uint32_t maxBytes) const;

    /**
     * Resolve a symbol and report a missing one.
     *
     * @param[in] lib   Library handle
     * @param[in] name  Symbol name
     *
     * @return Address, or nullptr if missing.
     */
    static void* resolve(void* lib, const char* name);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* MI_AO_H */

/** @} */
