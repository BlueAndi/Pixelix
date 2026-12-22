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
 * @file   MiAo.cpp
 * @brief  Audio output of the SigmaStar SSD210 through the vendor library libmi_ao.so
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "MiAo.h"

#include <AudiodProtocol.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/******************************************************************************
 * Prototypes
 *****************************************************************************/

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Audio device id. */
static const int32_t AO_DEV                 = 0;

/** Audio channel id. */
static const int32_t AO_CHN                 = 0;

/** Return value of MI_AO_SendFrame(), if the buffer is full. */
static const int32_t ERR_BUF_FULL           = static_cast<int32_t>(0xA005200DU);

/** Maximum number of retries of a frame, which met a full buffer. */
static const uint32_t SEND_RETRIES          = 1000U;

/** Delay between two retries of a frame in us. */
static const useconds_t SEND_RETRY_DELAY_US = 1000U;

/** Number of 32 bit words of MI_AUDIO_Attr_t. */
static const size_t ATTR_WORDS              = 13U;

/** Index of the sample rate in MI_AUDIO_Attr_t. */
static const size_t ATTR_SAMPLE_RATE        = 0U;

/** Index of the frame count in MI_AUDIO_Attr_t. */
static const size_t ATTR_FRAME_NUM          = 4U;

/** Index of the points per frame in MI_AUDIO_Attr_t. */
static const size_t ATTR_POINTS_PER_FRAME   = 5U;

/** Index of the channel count in MI_AUDIO_Attr_t. */
static const size_t ATTR_CHANNEL_COUNT      = 7U;

/** Number of buffered frames. */
static const uint32_t FRAME_NUM             = 4U;

/** Size of MI_AUDIO_Frame_t in bytes. */
static const size_t FRAME_SIZE              = 0x120U;

/** Offset of the first buffer pointer in MI_AUDIO_Frame_t. */
static const size_t FRAME_BUFFER_OFFSET     = 0x08U;

/** Number of 32 bit words of MI_AO_ChnState_t: total, free and busy bytes. */
static const size_t STATE_WORDS             = 3U;

/** Index of the busy (queued) bytes in MI_AO_ChnState_t. */
static const size_t STATE_BUSY              = 2U;

/** Polling period of the queue in us. */
static const useconds_t QUEUE_POLL_US       = 2000U;

/** Maximum number of queue polls, 1 s in total. Bounds the wait if the output stalls. */
static const uint32_t QUEUE_POLLS           = 500U;

/** Offset of the first buffer length in MI_AUDIO_Frame_t. */
static const size_t FRAME_LENGTH_OFFSET     = 0x54U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

MiAo::MiAo() :
    m_libCam(nullptr),
    m_libSys(nullptr),
    m_libAo(nullptr),
    m_disable(nullptr),
    m_disableChn(nullptr),
    m_sendFrame(nullptr),
    m_queryState(nullptr),
    m_isEnabled(false)
{
}

MiAo::~MiAo()
{
    close();
}

bool MiAo::open()
{
    bool isSuccessful = false;

    if (true == m_isEnabled)
    {
        isSuccessful = true;
    }
    else if (false == loadAndEnable())
    {
        close();
    }
    else
    {
        isSuccessful = true;
    }

    return isSuccessful;
}

void MiAo::close()
{
    if (true == m_isEnabled)
    {
        /* Disabling discards the queued samples, so the last tone would be cut. */
        waitQueued(0U);
        (void)m_disableChn(AO_DEV, AO_CHN);
        (void)m_disable(AO_DEV);
        m_isEnabled = false;
    }

    m_disable    = nullptr;
    m_disableChn = nullptr;
    m_sendFrame  = nullptr;
    m_queryState = nullptr;

    /* Unload in the reverse order of loading. */
    if (nullptr != m_libAo)
    {
        (void)dlclose(m_libAo);
        m_libAo = nullptr;
    }

    if (nullptr != m_libSys)
    {
        (void)dlclose(m_libSys);
        m_libSys = nullptr;
    }

    if (nullptr != m_libCam)
    {
        (void)dlclose(m_libCam);
        m_libCam = nullptr;
    }
}

bool MiAo::sendFrame(const int16_t* samples, size_t count)
{
    bool isSuccessful = false;

    if ((false == m_isEnabled) || (nullptr == samples) || (FRAME_POINTS < count))
    {
        /* Guard path: nothing to send. */
    }
    else
    {
        alignas(8) uint8_t frame[FRAME_SIZE];
        const void*        buffer = samples;
        const uint32_t     length = static_cast<uint32_t>(count * sizeof(int16_t));
        int32_t            ret    = ERR_BUF_FULL;
        uint32_t           tries  = 0U;

        (void)memset(frame, 0, sizeof(frame));
        (void)memcpy(&frame[FRAME_BUFFER_OFFSET], &buffer, sizeof(buffer));
        (void)memcpy(&frame[FRAME_LENGTH_OFFSET], &length, sizeof(length));

        waitQueued(MAX_QUEUED_BYTES);

        while ((ERR_BUF_FULL == ret) && (SEND_RETRIES > tries))
        {
            /* A timeout of -1 blocks until the audio output accepted the frame. */
            ret = m_sendFrame(AO_DEV, AO_CHN, frame, -1);

            if (ERR_BUF_FULL == ret)
            {
                (void)usleep(SEND_RETRY_DELAY_US);
            }

            ++tries;
        }

        if (0 == ret)
        {
            isSuccessful = true;
        }
        else
        {
            fprintf(stderr, "audiod: MI_AO_SendFrame failed: 0x%08X\n", static_cast<unsigned int>(ret));
        }
    }

    return isSuccessful;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool MiAo::loadAndEnable()
{
    bool isSuccessful = false;

    /* libmi_ao.so does not list its dependencies, therefore they are loaded
     * global before it.
     */
    m_libCam          = dlopen("libcam_os_wrapper.so", RTLD_NOW | RTLD_GLOBAL);
    m_libSys          = (nullptr == m_libCam) ? nullptr : dlopen("libmi_sys.so", RTLD_NOW | RTLD_GLOBAL);
    m_libAo           = (nullptr == m_libSys) ? nullptr : dlopen("libmi_ao.so", RTLD_NOW | RTLD_GLOBAL);

    if (nullptr == m_libAo)
    {
        fprintf(stderr, "audiod: Failed to load the audio libraries: %s\n", dlerror());
    }
    else
    {
        FnVoid   sysInit      = reinterpret_cast<FnVoid>(resolve(m_libSys, "MI_SYS_Init"));
        FnDevPtr setAttr      = reinterpret_cast<FnDevPtr>(resolve(m_libAo, "MI_AO_SetPubAttr"));
        FnDev    enable       = reinterpret_cast<FnDev>(resolve(m_libAo, "MI_AO_Enable"));
        FnDevChn enableChn    = reinterpret_cast<FnDevChn>(resolve(m_libAo, "MI_AO_EnableChn"));
        FnMute   setMute      = reinterpret_cast<FnMute>(resolve(m_libAo, "MI_AO_SetMute"));
        FnVolume setVolume    = reinterpret_cast<FnVolume>(resolve(m_libAo, "MI_AO_SetVolume"));
        m_disable             = reinterpret_cast<FnDev>(resolve(m_libAo, "MI_AO_Disable"));
        m_disableChn          = reinterpret_cast<FnDevChn>(resolve(m_libAo, "MI_AO_DisableChn"));
        m_sendFrame           = reinterpret_cast<FnSendFrame>(resolve(m_libAo, "MI_AO_SendFrame"));
        m_queryState          = reinterpret_cast<FnQueryState>(resolve(m_libAo, "MI_AO_QueryChnStat"));

        const bool isResolved = (nullptr != sysInit) && (nullptr != setAttr) && (nullptr != enable) && (nullptr != enableChn) &&
                                (nullptr != setMute) && (nullptr != setVolume) && (nullptr != m_disable) && (nullptr != m_disableChn) &&
                                (nullptr != m_sendFrame) && (nullptr != m_queryState);

        if (false == isResolved)
        {
            /* Guard path: every missing symbol was reported. */
        }
        else
        {
            uint32_t attr[ATTR_WORDS];

            (void)memset(attr, 0, sizeof(attr));
            attr[ATTR_SAMPLE_RATE]      = AudiodProtocol::SAMPLE_RATE; /* 16 bit, master mode, mono are 0. */
            attr[ATTR_FRAME_NUM]        = FRAME_NUM;
            attr[ATTR_POINTS_PER_FRAME] = FRAME_POINTS;
            attr[ATTR_CHANNEL_COUNT]    = 1U;

            const int32_t retSys        = sysInit();
            const int32_t retAttr       = setAttr(AO_DEV, attr);
            const int32_t retEnable     = (0 == retAttr) ? enable(AO_DEV) : retAttr;
            const int32_t retChn        = (0 == retEnable) ? enableChn(AO_DEV, AO_CHN) : retEnable;

            if (0 != retChn)
            {
                fprintf(stderr, "audiod: Failed to enable the audio output: sys 0x%08X, result 0x%08X\n", static_cast<unsigned int>(retSys), static_cast<unsigned int>(retChn));

                /* A failed MI_AO_EnableChn may leave the device enabled. */
                if (0 == retEnable)
                {
                    (void)m_disable(AO_DEV);
                }
            }
            else
            {
                m_isEnabled = true;

                (void)setMute(AO_DEV, AO_CHN, 0);
                (void)setVolume(AO_DEV, AO_CHN, AudiodProtocol::VOLUME_DB, 0);

                isSuccessful = true;
            }
        }
    }

    return isSuccessful;
}

uint32_t MiAo::queuedBytes() const
{
    uint32_t state[STATE_WORDS];
    uint32_t queued = 0U;

    (void)memset(state, 0, sizeof(state));

    if (0 == m_queryState(AO_DEV, AO_CHN, state))
    {
        queued = state[STATE_BUSY];
    }

    return queued;
}

void MiAo::waitQueued(uint32_t maxBytes) const
{
    uint32_t polls = 0U;

    while ((maxBytes < queuedBytes()) && (QUEUE_POLLS > polls))
    {
        (void)usleep(QUEUE_POLL_US);
        ++polls;
    }
}

void* MiAo::resolve(void* lib, const char* name)
{
    void* addr = dlsym(lib, name);

    if (nullptr == addr)
    {
        fprintf(stderr, "audiod: Missing symbol %s.\n", name);
    }

    return addr;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
