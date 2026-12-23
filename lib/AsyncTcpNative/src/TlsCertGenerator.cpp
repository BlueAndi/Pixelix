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
 * @file   TlsCertGenerator.cpp
 * @brief  Generator for a self-signed TLS certificate
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "TlsCertGenerator.h"

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/ecp.h>
#include <mbedtls/entropy.h>
#include <mbedtls/pk.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>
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

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static bool isValidHostname(const char* hostname);
static int  createCertificate(const char* hostname, mbedtls_ctr_drbg_context& drbg, mbedtls_pk_context& key, String& certPem, String& keyPem);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Personalization string for the random generator. */
static const char* PERSONALIZATION   = "pixelix-tls-cert";

/** Start of the validity. It is fixed, because the clock may not be set yet. */
static const char* VALID_FROM        = "20250101000000";

/** End of the validity. */
static const char* VALID_TO          = "20491231235959";

/** Number of serial number bytes. */
static const size_t SERIAL_SIZE      = 16U;

/** Size of the buffer for a PEM string in byte. */
static const size_t PEM_BUFFER_SIZE  = 2048U;

/** Maximum length of a hostname in byte. */
static const size_t HOSTNAME_MAX_LEN = 63U;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

bool TlsCertGenerator::generate(const char* hostname, String& certPem, String& keyPem)
{
    bool isSuccessful = false;

    certPem           = "";
    keyPem            = "";

    if (true == isValidHostname(hostname))
    {
        mbedtls_entropy_context  entropy;
        mbedtls_ctr_drbg_context drbg;
        mbedtls_pk_context       key;
        int                      ret = 0;

        mbedtls_entropy_init(&entropy);
        mbedtls_ctr_drbg_init(&drbg);
        mbedtls_pk_init(&key);

        /* The PSA crypto subsystem is required by the PK module. The call is idempotent. */
        if (PSA_SUCCESS != psa_crypto_init())
        {
            ret = -1;
        }
        else
        {
            ret = mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, reinterpret_cast<const unsigned char*>(PERSONALIZATION), strlen(PERSONALIZATION));
        }

        if (0 == ret)
        {
            ret = createCertificate(hostname, drbg, key, certPem, keyPem);
        }

        if (0 == ret)
        {
            isSuccessful = true;
        }
        else
        {
            certPem = "";
            keyPem  = "";
        }

        mbedtls_pk_free(&key);
        mbedtls_ctr_drbg_free(&drbg);
        mbedtls_entropy_free(&entropy);
    }

    return isSuccessful;
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Check the hostname. It is used as common name and as DNS name, therefore only
 * the characters of a hostname are accepted. This also prevents the injection of
 * further attributes in the distinguished name string.
 *
 * @param[in] hostname  The hostname.
 *
 * @return If the hostname is valid, it returns true. Otherwise false.
 */
static bool isValidHostname(const char* hostname)
{
    bool   isValid = false;
    size_t length  = 0U;

    if (nullptr != hostname)
    {
        length  = strlen(hostname);
        isValid = ((0U < length) && (HOSTNAME_MAX_LEN >= length));

        for (size_t idx = 0U; (idx < length) && (true == isValid); ++idx)
        {
            const char c = hostname[idx];

            isValid      = ((('a' <= c) && ('z' >= c)) || (('A' <= c) && ('Z' >= c)) || (('0' <= c) && ('9' >= c)) || ('-' == c) || ('_' == c) || ('.' == c));
        }
    }

    return isValid;
}

/**
 * Create the key and the self-signed certificate.
 *
 * @param[in]     hostname  The hostname.
 * @param[in,out] drbg      Seeded random generator.
 * @param[in,out] key       Initialized key context, which receives the new key.
 * @param[out]    certPem   The certificate in PEM format.
 * @param[out]    keyPem    The private key in PEM format.
 *
 * @return mbedTLS result code. 0 on success.
 */
static int createCertificate(const char* hostname, mbedtls_ctr_drbg_context& drbg, mbedtls_pk_context& key, String& certPem, String& keyPem)
{
    int                      ret         = 0;
    const String             subject     = String("CN=") + hostname;
    const String             hostnameLoc = String(hostname) + ".local";
    mbedtls_x509write_cert   crt;
    mbedtls_x509_san_list    sanLocal;
    mbedtls_x509_san_list    sanHost;
    unsigned char            serial[SERIAL_SIZE];
    unsigned char            pemBuffer[PEM_BUFFER_SIZE];
    const mbedtls_pk_info_t* pkInfo = mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY);

    mbedtls_x509write_crt_init(&crt);

    memset(&sanHost, 0, sizeof(sanHost));
    memset(&sanLocal, 0, sizeof(sanLocal));

    sanHost.node.type                       = MBEDTLS_X509_SAN_DNS_NAME;
    sanHost.node.san.unstructured_name.tag  = MBEDTLS_ASN1_IA5_STRING;
    sanHost.node.san.unstructured_name.p    = reinterpret_cast<unsigned char*>(const_cast<char*>(hostname));
    sanHost.node.san.unstructured_name.len  = strlen(hostname);
    sanHost.next                            = &sanLocal;
    sanLocal.node.type                      = MBEDTLS_X509_SAN_DNS_NAME;
    sanLocal.node.san.unstructured_name.tag = MBEDTLS_ASN1_IA5_STRING;
    sanLocal.node.san.unstructured_name.p   = reinterpret_cast<unsigned char*>(const_cast<char*>(hostnameLoc.c_str()));
    sanLocal.node.san.unstructured_name.len = hostnameLoc.length();
    sanLocal.next                           = nullptr;

    /* Key */
    if (nullptr == pkInfo)
    {
        ret = MBEDTLS_ERR_PK_BAD_INPUT_DATA;
    }
    else
    {
        ret = mbedtls_pk_setup(&key, pkInfo);
    }

    if (0 == ret)
    {
        ret = mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(key), mbedtls_ctr_drbg_random, &drbg);
    }

    /* Serial number: random, positive and without a leading zero byte. */
    if (0 == ret)
    {
        ret = mbedtls_ctr_drbg_random(&drbg, serial, sizeof(serial));
    }

    if (0 == ret)
    {
        serial[0U] = static_cast<unsigned char>((serial[0U] & 0x7FU) | 0x40U);
        ret        = mbedtls_x509write_crt_set_serial_raw(&crt, serial, sizeof(serial));
    }

    /* Certificate, self-signed: subject equals issuer. */
    if (0 == ret)
    {
        mbedtls_x509write_crt_set_version(&crt, MBEDTLS_X509_CRT_VERSION_3);
        mbedtls_x509write_crt_set_md_alg(&crt, MBEDTLS_MD_SHA256);
        mbedtls_x509write_crt_set_subject_key(&crt, &key);
        mbedtls_x509write_crt_set_issuer_key(&crt, &key);

        ret = mbedtls_x509write_crt_set_subject_name(&crt, subject.c_str());
    }

    if (0 == ret)
    {
        ret = mbedtls_x509write_crt_set_issuer_name(&crt, subject.c_str());
    }

    if (0 == ret)
    {
        ret = mbedtls_x509write_crt_set_validity(&crt, VALID_FROM, VALID_TO);
    }

    if (0 == ret)
    {
        ret = mbedtls_x509write_crt_set_subject_alternative_name(&crt, &sanHost);
    }

    if (0 == ret)
    {
        ret = mbedtls_x509write_crt_set_basic_constraints(&crt, 0, -1);
    }

    if (0 == ret)
    {
        ret = mbedtls_x509write_crt_set_key_usage(&crt, MBEDTLS_X509_KU_DIGITAL_SIGNATURE);
    }

    /* PEM output */
    if (0 == ret)
    {
        memset(pemBuffer, 0, sizeof(pemBuffer));
        ret = mbedtls_x509write_crt_pem(&crt, pemBuffer, sizeof(pemBuffer), mbedtls_ctr_drbg_random, &drbg);

        if (0 == ret)
        {
            certPem = reinterpret_cast<const char*>(pemBuffer);
        }
    }

    if (0 == ret)
    {
        memset(pemBuffer, 0, sizeof(pemBuffer));
        ret = mbedtls_pk_write_key_pem(&key, pemBuffer, sizeof(pemBuffer));

        if (0 == ret)
        {
            keyPem = reinterpret_cast<const char*>(pemBuffer);
        }
    }

    /* Do not leave the private key in the stack buffer. */
    mbedtls_platform_zeroize(pemBuffer, sizeof(pemBuffer));
    mbedtls_x509write_crt_free(&crt);

    return ret;
}
