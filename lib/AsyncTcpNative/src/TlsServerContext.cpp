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
 * @file   TlsServerContext.cpp
 * @brief  TLS server context, shared by all TLS server sessions
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "TlsServerContext.h"

#include <mbedtls/platform_util.h>
#include <psa/crypto.h>
#include <string.h>
#include <vector>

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

static void copyPem(const uint8_t* pem, size_t length, std::vector<uint8_t>& buffer);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Personalization string for the random generator. */
static const char* PERSONALIZATION = "pixelix-tls-server";

/**
 * Cipher suites, which the server accepts, ordered by preference. Only AEAD
 * suites with forward secrecy and the ECDSA key of the generated certificate,
 * no CBC. The list must be terminated by 0 and live as long as the
 * configuration, which references it.
 */
static const int CIPHER_SUITES[]   = {
    /* TLS 1.3 */
    MBEDTLS_TLS1_3_AES_128_GCM_SHA256,
    MBEDTLS_TLS1_3_AES_256_GCM_SHA384,
    MBEDTLS_TLS1_3_CHACHA20_POLY1305_SHA256,
    /* TLS 1.2 */
    MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,
    MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,
    MBEDTLS_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
    0
};

/******************************************************************************
 * Public Methods
 *****************************************************************************/

TlsServerContext::TlsServerContext() :
    m_config(),
    m_cert(),
    m_key(),
    m_entropy(),
    m_drbg(),
    m_isReady(false),
    m_sessionCount(0U)
{
    mbedtls_ssl_config_init(&m_config);
    mbedtls_x509_crt_init(&m_cert);
    mbedtls_pk_init(&m_key);
    mbedtls_entropy_init(&m_entropy);
    mbedtls_ctr_drbg_init(&m_drbg);
}

TlsServerContext::~TlsServerContext()
{
    release();
}

bool TlsServerContext::init(const uint8_t* certPem, size_t certLen, const uint8_t* keyPem, size_t keyLen, const char* password)
{
    bool isSuccessful = false;

    release();

    if ((nullptr != certPem) && (0U < certLen) && (nullptr != keyPem) && (0U < keyLen))
    {
        std::vector<uint8_t> cert;
        std::vector<uint8_t> key;

        copyPem(certPem, certLen, cert);
        copyPem(keyPem, keyLen, key);

        if (0 == setup(cert.data(), cert.size(), key.data(), key.size(), password))
        {
            m_isReady    = true;
            isSuccessful = true;
        }
        else
        {
            release();
        }

        /* Do not leave the private key in the heap. */
        mbedtls_platform_zeroize(key.data(), key.size());
    }

    return isSuccessful;
}

void TlsServerContext::attachSession() const
{
    ++m_sessionCount;
}

void TlsServerContext::detachSession() const
{
    if (0U < m_sessionCount)
    {
        --m_sessionCount;
    }
}

uint32_t TlsServerContext::getSessionCount() const
{
    return m_sessionCount;
}

const mbedtls_ssl_config* TlsServerContext::getConfig() const
{
    const mbedtls_ssl_config* config = nullptr;

    if (true == m_isReady)
    {
        config = &m_config;
    }

    return config;
}

bool TlsServerContext::isReady() const
{
    return m_isReady;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

int TlsServerContext::setup(const uint8_t* cert, size_t certLen, const uint8_t* key, size_t keyLen, const char* password)
{
    int ret = 0;

    /* The PSA crypto subsystem is required by the TLS 1.3 and the PK module. The call is idempotent. */
    if (PSA_SUCCESS != psa_crypto_init())
    {
        ret = MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    }
    else
    {
        ret = mbedtls_ctr_drbg_seed(&m_drbg, mbedtls_entropy_func, &m_entropy, reinterpret_cast<const unsigned char*>(PERSONALIZATION), strlen(PERSONALIZATION));
    }

    if (0 == ret)
    {
        ret = mbedtls_x509_crt_parse(&m_cert, cert, certLen);
    }

    if (0 == ret)
    {
        const size_t passwordLen = (nullptr != password) ? strlen(password) : 0U;

        ret                      = mbedtls_pk_parse_key(&m_key, key, keyLen, reinterpret_cast<const unsigned char*>(password), passwordLen, mbedtls_ctr_drbg_random, &m_drbg);
    }

    /* A certificate of another key would let every handshake fail. */
    if (0 == ret)
    {
        ret = mbedtls_pk_check_pair(&m_cert.pk, &m_key, mbedtls_ctr_drbg_random, &m_drbg);
    }

    if (0 == ret)
    {
        ret = mbedtls_ssl_config_defaults(&m_config, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    }

    if (0 == ret)
    {
        mbedtls_ssl_conf_rng(&m_config, mbedtls_ctr_drbg_random, &m_drbg);
        mbedtls_ssl_conf_min_tls_version(&m_config, MBEDTLS_SSL_VERSION_TLS1_2);
        mbedtls_ssl_conf_max_tls_version(&m_config, MBEDTLS_SSL_VERSION_TLS1_3);
        mbedtls_ssl_conf_ciphersuites(&m_config, CIPHER_SUITES);

        ret = mbedtls_ssl_conf_own_cert(&m_config, &m_cert, &m_key);
    }

    return ret;
}

void TlsServerContext::release()
{
    m_isReady = false;

    mbedtls_ssl_config_free(&m_config);
    mbedtls_x509_crt_free(&m_cert);
    mbedtls_pk_free(&m_key);
    mbedtls_ctr_drbg_free(&m_drbg);
    mbedtls_entropy_free(&m_entropy);

    /* Back to the initial state, so the context can be initialized again. */
    mbedtls_ssl_config_init(&m_config);
    mbedtls_x509_crt_init(&m_cert);
    mbedtls_pk_init(&m_key);
    mbedtls_entropy_init(&m_entropy);
    mbedtls_ctr_drbg_init(&m_drbg);
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Copy a PEM string and ensure that it is terminated by a zero, which is part
 * of the length (mbedTLS rule).
 *
 * @param[in]  pem      The PEM string.
 * @param[in]  length   Length of the PEM string in byte.
 * @param[out] buffer   The copy, including the terminating zero.
 */
static void copyPem(const uint8_t* pem, size_t length, std::vector<uint8_t>& buffer)
{
    /* Reserve first, so no unzeroized copy of the key is left after a reallocation. */
    buffer.reserve(length + 1U);
    buffer.assign(pem, pem + length);

    if (0U != buffer.back())
    {
        buffer.push_back(0U);
    }
}
