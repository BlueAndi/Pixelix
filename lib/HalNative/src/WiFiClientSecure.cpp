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
 * @file   WiFiClientSecure.cpp
 * @brief  TCP client with TLS for the native environment
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
/* The socket headers must come first, see AsyncTCP.cpp. */
#include "SocketCompat.hpp"

#include "WiFiClientSecure.h"

#include <Logging.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/error.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>
#include <atomic>
#include <chrono>
#include <new>
#include <string.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/** The socket, which is used by the mbedTLS BIO callbacks. */
struct SocketBio
{
    SocketCompat::Socket sock; /**< The connected, non-blocking socket. */
};

/** The mbedTLS objects of a connection. */
struct WiFiClientSecure::TlsState
{
    SocketBio                bio;          /**< Socket of the BIO callbacks. */
    mbedtls_ssl_context      ssl;          /**< TLS session. */
    mbedtls_ssl_config       conf;         /**< TLS configuration. */
    mbedtls_entropy_context  entropy;      /**< Entropy source. */
    mbedtls_ctr_drbg_context drbg;         /**< Random generator. */
    mbedtls_x509_crt         caChain;      /**< Certificate authority. */
    mbedtls_x509_crt         ownCert;      /**< Client certificate. */
    mbedtls_pk_context       ownKey;       /**< Client private key. */
    std::atomic<bool>        isHandshaken; /**< Is the handshake done? Atomic, because it is read by other tasks. */

    /**
     * Constructs the state with initialized mbedTLS objects.
     *
     * @param[in] sock  The connected socket.
     */
    explicit TlsState(SocketCompat::Socket sock) :
        bio(),
        ssl(),
        conf(),
        entropy(),
        drbg(),
        caChain(),
        ownCert(),
        ownKey(),
        isHandshaken(false)
    {
        bio.sock = sock;

        mbedtls_ssl_init(&ssl);
        mbedtls_ssl_config_init(&conf);
        mbedtls_entropy_init(&entropy);
        mbedtls_ctr_drbg_init(&drbg);
        mbedtls_x509_crt_init(&caChain);
        mbedtls_x509_crt_init(&ownCert);
        mbedtls_pk_init(&ownKey);
    }

    /**
     * Destroys the state and frees the mbedTLS objects.
     */
    ~TlsState()
    {
        mbedtls_ssl_free(&ssl);
        mbedtls_ssl_config_free(&conf);
        mbedtls_x509_crt_free(&caChain);
        mbedtls_x509_crt_free(&ownCert);
        mbedtls_pk_free(&ownKey);
        mbedtls_ctr_drbg_free(&drbg);
        mbedtls_entropy_free(&entropy);
    }
};

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static int      sendCallback(void* ctx, const unsigned char* buf, size_t len);
static int      receiveCallback(void* ctx, unsigned char* buf, size_t len);
static uint32_t remaining(const std::chrono::steady_clock::time_point& deadline);
static void     logFailure(const char* host, uint16_t port, int ret, uint32_t verifyFlags);
static int      setupTls(WiFiClientSecure::TlsState& tls, const char* host, bool isInsecure, const std::string& caCert, const std::string& clientCert, const std::string& clientKey);
static void     clearString(std::string& str);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Personalization string for the random generator. */
static const char* PERSONALIZATION = "pixelix-tls-client";

/******************************************************************************
 * Public Methods
 *****************************************************************************/

WiFiClientSecure::WiFiClientSecure() :
    WiFiClient(),
    m_tls(nullptr),
    m_handshakeTimeout(DEFAULT_HANDSHAKE_TIMEOUT),
    m_isInsecure(false),
    m_caCert(),
    m_clientCert(),
    m_clientKey()
{
}

WiFiClientSecure::~WiFiClientSecure()
{
    WiFiClientSecure::stop();
    clearString(m_clientKey);
}

int WiFiClientSecure::connect(const char* host, uint16_t port)
{
    int result = 0;

    if (1 == WiFiClient::connect(host, port))
    {
        if (true == handshake(host, port))
        {
            result = 1;
        }
        else
        {
            /* The reason is already logged. */
            stop();
        }
    }
    else
    {
        LOG_WARNING("TLS connection to %s:%u failed, no TCP connection.", (nullptr == host) ? "?" : host, port);
    }

    return result;
}

uint8_t WiFiClientSecure::connected()
{
    uint8_t isConnected = 0U;

    /* The isHandshaken checks in connected(), available(), read(), write() and probe() are a
     * defense in depth against the use of a session by another task, while the handshake is
     * still in progress. The callers must serialize the access to a client, e.g. the MqttService
     * applies changed settings in its own process() cycle and never from the task, which sets them.
     */
    if ((nullptr != m_tls) &&
        (true == m_tls->isHandshaken))
    {
        /* Detects a closed connection. Decrypted data, which is not read yet,
         * belongs to the connection.
         */
        probe();

        if (nullptr != m_tls)
        {
            isConnected = 1U;
        }
    }

    return isConnected;
}

void WiFiClientSecure::stop()
{
    if (nullptr != m_tls)
    {
        if (true == m_tls->isHandshaken)
        {
            /* Best effort, it never blocks. */
            (void)mbedtls_ssl_close_notify(&m_tls->ssl);
        }

        release();
    }

    WiFiClient::stop();
}

int WiFiClientSecure::available()
{
    int available = 0;

    if ((nullptr != m_tls) &&
        (true == m_tls->isHandshaken))
    {
        probe();

        if (nullptr != m_tls)
        {
            available = static_cast<int>(mbedtls_ssl_get_bytes_avail(&m_tls->ssl));

            if (-1 != m_peeked)
            {
                ++available;
            }
        }
    }

    return available;
}

int WiFiClientSecure::read(uint8_t* buffer, size_t size)
{
    int received = -1;

    if ((nullptr == buffer) ||
        (0U == size))
    {
        /* Guard: nothing to read. */
    }
    else if ((nullptr == m_tls) ||
             (false == m_tls->isHandshaken))
    {
        /* Guard: not connected, or the handshake is still in progress. */
    }
    else
    {
        size_t offset = 0U;

        /* A peeked byte is returned first, it was already taken from the
         * TLS layer.
         */
        if (-1 != m_peeked)
        {
            buffer[0U] = static_cast<uint8_t>(m_peeked);
            m_peeked   = -1;
            offset     = 1U;
        }

        /* Without any data, the result is 0 (timeout) or -1 (error). */
        received = static_cast<int>(offset);

        if (size > offset)
        {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(m_timeout);
            bool       isDone   = false;

            while (false == isDone)
            {
                const int ret = mbedtls_ssl_read(&m_tls->ssl, &buffer[offset], size - offset);

                if (0 < ret)
                {
                    received = static_cast<int>(offset) + ret;
                    isDone   = true;
                }
                else if (MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET == ret)
                {
                    /* Not application data, continue. */
                }
                else if ((MBEDTLS_ERR_SSL_WANT_READ == ret) ||
                         (MBEDTLS_ERR_SSL_WANT_WRITE == ret))
                {
                    const bool forWriting = (MBEDTLS_ERR_SSL_WANT_WRITE == ret);

                    if (false == SocketCompat::waitFor(m_tls->bio.sock, remaining(deadline), forWriting))
                    {
                        /* Timeout. */
                        isDone = true;
                    }
                }
                else if ((0 == ret) ||
                         (MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY == ret) ||
                         (MBEDTLS_ERR_SSL_CONN_EOF == ret))
                {
                    /* The peer closed the connection. */
                    stop();
                    isDone = true;
                }
                else
                {
                    stop();
                    received = (0U < offset) ? static_cast<int>(offset) : -1;
                    isDone   = true;
                }
            }
        }
    }

    return received;
}

size_t WiFiClientSecure::write(const uint8_t* buffer, size_t size)
{
    size_t written = 0U;

    if ((nullptr != buffer) &&
        (nullptr != m_tls) &&
        (true == m_tls->isHandshaken))
    {
        const auto deadline  = std::chrono::steady_clock::now() + std::chrono::milliseconds(m_timeout);
        bool       isAborted = false;

        while ((size > written) &&
               (false == isAborted))
        {
            const int ret = mbedtls_ssl_write(&m_tls->ssl, &buffer[written], size - written);

            if (0 < ret)
            {
                written += static_cast<size_t>(ret);
            }
            else if ((MBEDTLS_ERR_SSL_WANT_READ == ret) ||
                     (MBEDTLS_ERR_SSL_WANT_WRITE == ret))
            {
                /* The same arguments are used again, like mbedTLS requires. */
                const bool forWriting = (MBEDTLS_ERR_SSL_WANT_WRITE == ret);

                if (false == SocketCompat::waitFor(m_tls->bio.sock, remaining(deadline), forWriting))
                {
                    isAborted = true;
                }
            }
            else
            {
                stop();
                isAborted = true;
            }
        }
    }

    return written;
}

void WiFiClientSecure::setInsecure()
{
    m_isInsecure = true;
    m_caCert.clear();
}

void WiFiClientSecure::setCACert(const char* rootCA)
{
    m_caCert.clear();

    if (nullptr != rootCA)
    {
        m_caCert     = rootCA;
        m_isInsecure = false;
    }
}

void WiFiClientSecure::setCertificate(const char* clientCa)
{
    m_clientCert.clear();

    if (nullptr != clientCa)
    {
        m_clientCert = clientCa;
    }
}

void WiFiClientSecure::setPrivateKey(const char* privateKey)
{
    clearString(m_clientKey);

    if (nullptr != privateKey)
    {
        m_clientKey = privateKey;
    }
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool WiFiClientSecure::handshake(const char* host, uint16_t port)
{
    bool isSuccessful = false;

    if ((nullptr != host) &&
        (-1 != m_socket))
    {
        m_tls = new (std::nothrow) TlsState(static_cast<SocketCompat::Socket>(m_socket));

        if (nullptr != m_tls)
        {
            int ret = setupTls(*m_tls, host, m_isInsecure, m_caCert, m_clientCert, m_clientKey);

            if (0 == ret)
            {
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(m_handshakeTimeout);
                bool       isDone   = false;

                while (false == isDone)
                {
                    ret = mbedtls_ssl_handshake(&m_tls->ssl);

                    if ((MBEDTLS_ERR_SSL_WANT_READ == ret) ||
                        (MBEDTLS_ERR_SSL_WANT_WRITE == ret))
                    {
                        const bool forWriting = (MBEDTLS_ERR_SSL_WANT_WRITE == ret);

                        if (false == SocketCompat::waitFor(m_tls->bio.sock, remaining(deadline), forWriting))
                        {
                            /* Timeout. */
                            ret    = MBEDTLS_ERR_SSL_TIMEOUT;
                            isDone = true;
                        }
                    }
                    else
                    {
                        isDone = true;
                    }
                }
            }

            if (0 == ret)
            {
                m_tls->isHandshaken = true;
                isSuccessful        = true;
            }
            else
            {
                const uint32_t verifyFlags = (MBEDTLS_ERR_X509_CERT_VERIFY_FAILED == ret) ? mbedtls_ssl_get_verify_result(&m_tls->ssl) : 0U;

                logFailure(host, port, ret, verifyFlags);
            }
        }
    }

    return isSuccessful;
}

void WiFiClientSecure::release()
{
    delete m_tls;
    m_tls = nullptr;
}

void WiFiClientSecure::probe()
{
    if ((nullptr != m_tls) &&
        (true == m_tls->isHandshaken) &&
        (-1 == m_peeked) &&
        (0U == mbedtls_ssl_get_bytes_avail(&m_tls->ssl)))
    {
        uint8_t   byte = 0U;
        const int ret  = mbedtls_ssl_read(&m_tls->ssl, &byte, sizeof(byte));

        if (1 == ret)
        {
            m_peeked = static_cast<int>(byte);
        }
        else if ((MBEDTLS_ERR_SSL_WANT_READ == ret) ||
                 (MBEDTLS_ERR_SSL_WANT_WRITE == ret) ||
                 (MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET == ret))
        {
            /* Nothing available yet. */
        }
        else
        {
            /* The peer closed the connection or there is an error. */
            stop();
        }
    }
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Non-blocking send callback for mbedTLS.
 *
 * @param[in] ctx   The socket BIO.
 * @param[in] buf   Data to send.
 * @param[in] len   Number of bytes.
 *
 * @return Number of sent bytes or an mbedTLS error code.
 */
static int sendCallback(void* ctx, const unsigned char* buf, size_t len)
{
    const SocketBio* bio = static_cast<const SocketBio*>(ctx);
    int              ret = SocketCompat::sendData(bio->sock, reinterpret_cast<const char*>(buf), len);

    if (0 > ret)
    {
        ret = (true == SocketCompat::wouldBlock()) ? MBEDTLS_ERR_SSL_WANT_WRITE : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    }

    return ret;
}

/**
 * Non-blocking receive callback for mbedTLS.
 *
 * @param[in]  ctx  The socket BIO.
 * @param[out] buf  Receive buffer.
 * @param[in]  len  Buffer size in byte.
 *
 * @return Number of received bytes, 0 on end of stream or an mbedTLS error code.
 */
static int receiveCallback(void* ctx, unsigned char* buf, size_t len)
{
    const SocketBio* bio = static_cast<const SocketBio*>(ctx);
    int              ret = SocketCompat::receiveData(bio->sock, reinterpret_cast<char*>(buf), len);

    if (0 > ret)
    {
        ret = (true == SocketCompat::wouldBlock()) ? MBEDTLS_ERR_SSL_WANT_READ : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    }

    return ret;
}

/**
 * Get the time until the deadline.
 *
 * @param[in] deadline  The deadline.
 *
 * @return Remaining time in ms, 0 if the deadline is over.
 */
static uint32_t remaining(const std::chrono::steady_clock::time_point& deadline)
{
    const auto now      = std::chrono::steady_clock::now();
    uint32_t   timeLeft = 0U;

    if (now < deadline)
    {
        timeLeft = static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());
    }

    return timeLeft;
}

/**
 * Log why a TLS connection could not be established.
 *
 * @param[in] host          Host name.
 * @param[in] port          Port of the host.
 * @param[in] ret           The mbedTLS error code.
 * @param[in] verifyFlags   Verification result of the server certificate, if it failed.
 */
static void logFailure(const char* host, uint16_t port, int ret, uint32_t verifyFlags)
{
    char errorText[100U] = { 0 };

    mbedtls_strerror(ret, errorText, sizeof(errorText));

    LOG_WARNING("TLS handshake with %s:%u failed: -0x%04X (%s)", host, port, static_cast<unsigned int>(-ret), errorText);

    if (0U != verifyFlags)
    {
        char info[256U] = { 0 };

        (void)mbedtls_x509_crt_verify_info(info, sizeof(info), "", verifyFlags);

        LOG_WARNING("Server certificate rejected: %s", info);
    }
}

/**
 * Setup the TLS objects of a connection.
 *
 * @param[in,out] tls           The TLS state.
 * @param[in]     host          Host name, used as server name indication.
 * @param[in]     isInsecure    Don't verify the server certificate.
 * @param[in]     caCert        Certificate authority in PEM format, may be empty.
 * @param[in]     clientCert    Client certificate in PEM format, may be empty.
 * @param[in]     clientKey     Client private key in PEM format, may be empty.
 *
 * @return 0 or an mbedTLS error code.
 */
static int setupTls(WiFiClientSecure::TlsState& tls, const char* host, bool isInsecure, const std::string& caCert, const std::string& clientCert, const std::string& clientKey)
{
    /* The PSA crypto subsystem is required by the TLS 1.3 and the PK module. The call is idempotent. */
    int ret = (PSA_SUCCESS == psa_crypto_init()) ? 0 : MBEDTLS_ERR_SSL_INTERNAL_ERROR;

    if (0 == ret)
    {
        ret = mbedtls_ctr_drbg_seed(&tls.drbg, mbedtls_entropy_func, &tls.entropy, reinterpret_cast<const unsigned char*>(PERSONALIZATION), strlen(PERSONALIZATION));
    }

    if (0 == ret)
    {
        ret = mbedtls_ssl_config_defaults(&tls.conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    }

    if (0 == ret)
    {
        mbedtls_ssl_conf_rng(&tls.conf, mbedtls_ctr_drbg_random, &tls.drbg);
        mbedtls_ssl_conf_min_tls_version(&tls.conf, MBEDTLS_SSL_VERSION_TLS1_2);
        mbedtls_ssl_conf_max_tls_version(&tls.conf, MBEDTLS_SSL_VERSION_TLS1_3);

        if (true == isInsecure)
        {
            mbedtls_ssl_conf_authmode(&tls.conf, MBEDTLS_SSL_VERIFY_NONE);
        }
        else
        {
            mbedtls_ssl_conf_authmode(&tls.conf, MBEDTLS_SSL_VERIFY_REQUIRED);

            if (false == caCert.empty())
            {
                /* The length of a PEM string includes the terminating zero (mbedTLS rule). */
                ret = mbedtls_x509_crt_parse(&tls.caChain, reinterpret_cast<const unsigned char*>(caCert.c_str()), caCert.size() + 1U);

                if (0 == ret)
                {
                    mbedtls_ssl_conf_ca_chain(&tls.conf, &tls.caChain, nullptr);
                }
            }
        }
    }

    if ((0 == ret) &&
        (false == clientCert.empty()) &&
        (false == clientKey.empty()))
    {
        ret = mbedtls_x509_crt_parse(&tls.ownCert, reinterpret_cast<const unsigned char*>(clientCert.c_str()), clientCert.size() + 1U);

        if (0 == ret)
        {
            ret = mbedtls_pk_parse_key(&tls.ownKey, reinterpret_cast<const unsigned char*>(clientKey.c_str()), clientKey.size() + 1U, nullptr, 0U, mbedtls_ctr_drbg_random, &tls.drbg);
        }

        if (0 == ret)
        {
            ret = mbedtls_ssl_conf_own_cert(&tls.conf, &tls.ownCert, &tls.ownKey);
        }
    }

    if (0 == ret)
    {
        ret = mbedtls_ssl_setup(&tls.ssl, &tls.conf);
    }

    if (0 == ret)
    {
        /* Server name indication and, if the certificate is verified, the expected name. */
        ret = mbedtls_ssl_set_hostname(&tls.ssl, host);
    }

    if (0 == ret)
    {
        mbedtls_ssl_set_bio(&tls.ssl, &tls.bio, sendCallback, receiveCallback, nullptr);
    }

    return ret;
}

/**
 * Overwrite a string with zeros and clear it. Used for the private key.
 *
 * @param[in,out] str   The string.
 */
static void clearString(std::string& str)
{
    if (false == str.empty())
    {
        mbedtls_platform_zeroize(&str[0U], str.size());
    }

    str.clear();
}
