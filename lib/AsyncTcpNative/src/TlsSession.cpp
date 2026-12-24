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
 * @file   TlsSession.cpp
 * @brief  Non-blocking TLS server session
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "TlsSession.h"
#include "TlsServerContext.h"

#include <SocketCompat.hpp>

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

/******************************************************************************
 * Public Methods
 *****************************************************************************/

TlsSession::TlsSession() :
    m_ssl(),
    m_context(nullptr),
    m_sock(-1),
    m_isInitialized(false),
    m_isHandshakeDone(false),
    m_wantsWrite(false)
{
}

TlsSession::~TlsSession()
{
    release();
}

bool TlsSession::init(const TlsServerContext& context, int sock)
{
    bool                      isSuccessful = false;
    const mbedtls_ssl_config* config       = context.getConfig();

    release();

    m_isHandshakeDone = false;
    m_wantsWrite      = false;
    m_sock            = sock;

    if ((nullptr != config) && (true == SocketCompat::setNonBlocking(static_cast<SocketCompat::Socket>(sock))))
    {
        mbedtls_ssl_init(&m_ssl);
        m_isInitialized = true;

        if (0 == mbedtls_ssl_setup(&m_ssl, config))
        {
            mbedtls_ssl_set_bio(&m_ssl, this, sendCallback, receiveCallback, nullptr);

            /* The session references the configuration of the context from now on. */
            m_context = &context;
            m_context->attachSession();
            isSuccessful = true;
        }
        else
        {
            mbedtls_ssl_free(&m_ssl);
            m_isInitialized = false;
        }
    }

    return isSuccessful;
}

TlsResult TlsSession::handshake()
{
    TlsResult result = TLS_RESULT_ERROR;

    if (true == m_isInitialized)
    {
        const int ret = mbedtls_ssl_handshake(&m_ssl);

        if (0 == ret)
        {
            m_isHandshakeDone = true;
            m_wantsWrite      = false;
            result            = TLS_RESULT_OK;
        }
        else
        {
            m_wantsWrite = false;
            result       = mapError(ret);
        }
    }

    return result;
}

TlsResult TlsSession::read(uint8_t* buffer, size_t size, size_t& received)
{
    TlsResult result = TLS_RESULT_ERROR;

    received         = 0U;

    if ((true == m_isHandshakeDone) && (nullptr != buffer))
    {
        if (0U == size)
        {
            result = TLS_RESULT_OK;
        }
        else
        {
            const int ret = mbedtls_ssl_read(&m_ssl, buffer, size);

            if (0 < ret)
            {
                /* A pending write is not affected by a read, therefore m_wantsWrite stays as it is. */
                received = static_cast<size_t>(ret);
                result   = TLS_RESULT_OK;
            }
            else if (0 == ret)
            {
                /* End of the stream. */
                result = TLS_RESULT_CLOSED;
            }
            else
            {
                result = mapError(ret);
            }
        }
    }

    return result;
}

TlsResult TlsSession::write(const uint8_t* buffer, size_t size, size_t& written)
{
    TlsResult result = TLS_RESULT_ERROR;

    written          = 0U;

    if ((true == m_isHandshakeDone) && (nullptr != buffer))
    {
        if (0U == size)
        {
            result = TLS_RESULT_OK;
        }
        else
        {
            const int ret = mbedtls_ssl_write(&m_ssl, buffer, size);

            if (0 < ret)
            {
                written      = static_cast<size_t>(ret);
                m_wantsWrite = false;
                result       = TLS_RESULT_OK;
            }
            else
            {
                m_wantsWrite = false;
                result       = mapError(ret);
            }
        }
    }

    return result;
}

TlsResult TlsSession::flush()
{
    TlsResult result = TLS_RESULT_ERROR;

    if (true == m_isHandshakeDone)
    {
        /* mbedTLS has no public flush. A zero length write sends the pending
         * output first and continues a post handshake step, see mbedtls_ssl_write().
         */
        static const uint8_t EMPTY = 0U;
        const int            ret   = mbedtls_ssl_write(&m_ssl, &EMPTY, 0U);

        m_wantsWrite               = false;

        if (0 <= ret)
        {
            result = TLS_RESULT_OK;
        }
        else
        {
            result = mapError(ret);
        }
    }

    return result;
}

void TlsSession::closeNotify()
{
    if (true == m_isHandshakeDone)
    {
        (void)mbedtls_ssl_close_notify(&m_ssl);
    }
}

bool TlsSession::isHandshakeDone() const
{
    return m_isHandshakeDone;
}

bool TlsSession::hasBufferedRxData() const
{
    bool hasData = false;

    if (true == m_isInitialized)
    {
        hasData = ((0 != mbedtls_ssl_check_pending(&m_ssl)) || (0U < mbedtls_ssl_get_bytes_avail(&m_ssl)));
    }

    return hasData;
}

bool TlsSession::wantsWrite() const
{
    return m_wantsWrite;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

void TlsSession::release()
{
    if (true == m_isInitialized)
    {
        mbedtls_ssl_free(&m_ssl);
        m_isInitialized = false;
    }

    if (nullptr != m_context)
    {
        m_context->detachSession();
        m_context = nullptr;
    }
}

int TlsSession::sendCallback(void* ctx, const unsigned char* buf, size_t len)
{
    const TlsSession* session = static_cast<const TlsSession*>(ctx);
    int               ret     = SocketCompat::sendData(static_cast<SocketCompat::Socket>(session->m_sock), reinterpret_cast<const char*>(buf), len);

    if (0 > ret)
    {
        if (true == SocketCompat::wouldBlock())
        {
            ret = MBEDTLS_ERR_SSL_WANT_WRITE;
        }
        else
        {
            ret = MBEDTLS_ERR_SSL_INTERNAL_ERROR;
        }
    }

    return ret;
}

int TlsSession::receiveCallback(void* ctx, unsigned char* buf, size_t len)
{
    const TlsSession* session = static_cast<const TlsSession*>(ctx);
    int               ret     = SocketCompat::receiveData(static_cast<SocketCompat::Socket>(session->m_sock), reinterpret_cast<char*>(buf), len);

    /* A zero is passed through, mbedTLS reports it as MBEDTLS_ERR_SSL_CONN_EOF. */
    if (0 > ret)
    {
        if (true == SocketCompat::wouldBlock())
        {
            ret = MBEDTLS_ERR_SSL_WANT_READ;
        }
        else
        {
            ret = MBEDTLS_ERR_SSL_INTERNAL_ERROR;
        }
    }

    return ret;
}

TlsResult TlsSession::mapError(int ret)
{
    TlsResult result = TLS_RESULT_ERROR;

    if (MBEDTLS_ERR_SSL_WANT_READ == ret)
    {
        result = TLS_RESULT_WANT_IO;
    }
    else if (MBEDTLS_ERR_SSL_WANT_WRITE == ret)
    {
        m_wantsWrite = true;
        result       = TLS_RESULT_WANT_IO;
    }
    else if (MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET == ret)
    {
        /* TLS 1.3 session ticket, no application data. Call again. */
        result = TLS_RESULT_WANT_IO;
    }
    else if ((MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY == ret) || (MBEDTLS_ERR_SSL_CONN_EOF == ret))
    {
        result = TLS_RESULT_CLOSED;
    }
    else
    {
        result = TLS_RESULT_ERROR;
    }

    return result;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
