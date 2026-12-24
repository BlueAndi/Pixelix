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
 * @file   TlsServerContext.h
 * @brief  TLS server context, shared by all TLS server sessions
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup AsyncTcpNative
 *
 * @{
 */

#ifndef TLS_SERVER_CONTEXT_H
#define TLS_SERVER_CONTEXT_H

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stddef.h>
#include <stdint.h>
#include <atomic>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/pk.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/**
 * The TLS server context owns the configuration of the TLS server side, which is
 * the certificate, the private key and the random generator. It is shared by all
 * sessions, which are created from it.
 *
 * The context must outlive all sessions, which were initialized with it. The
 * sessions register themselves, see getSessionCount().
 *
 * TLS 1.2 is the minimum and TLS 1.3 the maximum protocol version.
 */
class TlsServerContext
{
public:

    /**
     * Constructs a not initialized context.
     */
    TlsServerContext();

    /**
     * Destroys the context and releases all resources.
     */
    ~TlsServerContext();

    /**
     * Initialize the context with a certificate and its private key.
     * If the context was already initialized, it is initialized again.
     * The certificate must belong to the private key, otherwise it fails.
     *
     * The PEM strings need a terminating zero, which is part of the length
     * (mbedTLS rule). If it is missing, it is appended.
     *
     * @param[in] certPem   The certificate in PEM format.
     * @param[in] certLen   Length of the certificate in byte.
     * @param[in] keyPem    The private key in PEM format.
     * @param[in] keyLen    Length of the private key in byte.
     * @param[in] password  Password of the private key or nullptr, if it is not encrypted.
     *
     * @return If successful, it returns true. Otherwise false.
     */
    bool init(const uint8_t* certPem, size_t certLen, const uint8_t* keyPem, size_t keyLen, const char* password);

    /**
     * Get the TLS configuration, which is used to setup a session.
     *
     * @return The configuration or nullptr, if the context is not ready.
     */
    const mbedtls_ssl_config* getConfig() const;

    /**
     * Is the context ready to setup sessions?
     *
     * @return If ready, it returns true. Otherwise false.
     */
    bool isReady() const;

    /**
     * Register a session, which uses the context. Called by the session only.
     */
    void attachSession() const;

    /**
     * Unregister a session, which used the context. Called by the session only.
     */
    void detachSession() const;

    /**
     * Get the number of sessions, which use the context. As long as it is not
     * zero, the context must neither be initialized again nor destroyed.
     *
     * @return Number of sessions.
     */
    uint32_t getSessionCount() const;

private:

    mbedtls_ssl_config       m_config;  /**< TLS configuration. */
    mbedtls_x509_crt         m_cert;    /**< Server certificate. */
    mbedtls_pk_context       m_key;     /**< Private key of the server certificate. */
    mbedtls_entropy_context  m_entropy; /**< Entropy source. */
    mbedtls_ctr_drbg_context m_drbg;    /**< Random generator. */
    bool                     m_isReady; /**< Is the context ready? */

    /** Number of sessions, which use the context. Changed by the sessions, which are created in other threads. */
    mutable std::atomic<uint32_t> m_sessionCount;

    /**
     * Initialize the mbedTLS structures from the PEM data.
     *
     * @param[in] cert      The certificate in PEM format, including the terminating zero.
     * @param[in] certLen   Length of the certificate including the terminating zero.
     * @param[in] key       The private key in PEM format, including the terminating zero.
     * @param[in] keyLen    Length of the private key including the terminating zero.
     * @param[in] password  Password of the private key or nullptr.
     *
     * @return mbedTLS result code. 0 on success.
     */
    int setup(const uint8_t* cert, size_t certLen, const uint8_t* key, size_t keyLen, const char* password);

    /**
     * Release all resources and reset the structures to the initial state.
     */
    void release();

    /**
     * Copy construction is not allowed, because the structures reference each other.
     */
    TlsServerContext(const TlsServerContext&);

    /**
     * Assignment is not allowed, because the structures reference each other.
     */
    TlsServerContext& operator=(const TlsServerContext&);
};

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* TLS_SERVER_CONTEXT_H */

/** @} */
