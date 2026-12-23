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
 * @file   test_TlsCertGenerator.cpp
 * @brief  Test the generator for self-signed TLS certificates.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <Util.h>
#include <TlsCertGenerator.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/oid.h>
#include <mbedtls/pk.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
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

static void testGenerateParses(void);
static void testSubjectAndSan(void);
static void testGeneratedCertValidity(void);
static void testTwoCallsDiffer(void);
static void testEmptyHostnameFails(void);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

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

/**
 * Main entry point
 *
 * @param[in] argc  Number of command line arguments
 * @param[in] argv  Command line arguments
 */
extern int main(int argc, char** argv)
{
    UTIL_NOT_USED(argc);
    UTIL_NOT_USED(argv);

    UNITY_BEGIN();

    RUN_TEST(testGenerateParses);
    RUN_TEST(testSubjectAndSan);
    RUN_TEST(testGeneratedCertValidity);
    RUN_TEST(testTwoCallsDiffer);
    RUN_TEST(testEmptyHostnameFails);

    return UNITY_END();
}

/**
 * Setup a test. This function will be called before every test by unity.
 */
extern void setUp(void)
{
    /* Not used. */
}

/**
 * Clean up test. This function will be called after every test by unity.
 */
extern void tearDown(void)
{
    /* Not used. */
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Parse a PEM string as certificate.
 *
 * @param[in,out] crt The certificate context, which receives the result.
 * @param[in]     pem The PEM string.
 *
 * @return mbedTLS result code
 */
static int parseCert(mbedtls_x509_crt& crt, const String& pem)
{
    /* The length must include the terminating zero. */
    return mbedtls_x509_crt_parse(&crt, reinterpret_cast<const unsigned char*>(pem.c_str()), pem.length() + 1U);
}

/**
 * Compare a mbedTLS buffer with a string.
 *
 * @param[in] buf The buffer.
 * @param[in] str The zero terminated string.
 *
 * @return If equal, it returns true. Otherwise false.
 */
static bool isEqual(const mbedtls_x509_buf& buf, const char* str)
{
    return (strlen(str) == buf.len) && (0 == memcmp(buf.p, str, buf.len));
}

/**
 * Test that the generated PEMs parse and that the key belongs to the certificate.
 */
static void testGenerateParses(void)
{
    String                   certPem;
    String                   keyPem;
    mbedtls_x509_crt         crt;
    mbedtls_pk_context       pk;
    mbedtls_entropy_context  entropy;
    mbedtls_ctr_drbg_context drbg;

    mbedtls_x509_crt_init(&crt);
    mbedtls_pk_init(&pk);
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&drbg);

    TEST_ASSERT_EQUAL(PSA_SUCCESS, psa_crypto_init());
    TEST_ASSERT_TRUE(TlsCertGenerator::generate("pixelix-abc", certPem, keyPem));
    TEST_ASSERT_EQUAL(0, parseCert(crt, certPem));
    TEST_ASSERT_EQUAL(0, mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, nullptr, 0U));
    TEST_ASSERT_EQUAL(0, mbedtls_pk_parse_key(&pk, reinterpret_cast<const unsigned char*>(keyPem.c_str()), keyPem.length() + 1U, nullptr, 0U, mbedtls_ctr_drbg_random, &drbg));
    TEST_ASSERT_EQUAL(0, mbedtls_pk_check_pair(&crt.pk, &pk, mbedtls_ctr_drbg_random, &drbg));

    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);
    mbedtls_pk_free(&pk);
    mbedtls_x509_crt_free(&crt);
}

/**
 * Test the common name and the subject alternative names.
 */
static void testSubjectAndSan(void)
{
    String                       certPem;
    String                       keyPem;
    mbedtls_x509_crt             crt;
    const mbedtls_x509_name*     name       = nullptr;
    const mbedtls_x509_sequence* san        = nullptr;
    bool                         foundCn    = false;
    bool                         foundHost  = false;
    bool                         foundLocal = false;

    mbedtls_x509_crt_init(&crt);

    TEST_ASSERT_TRUE(TlsCertGenerator::generate("pixelix-abc", certPem, keyPem));
    TEST_ASSERT_EQUAL(0, parseCert(crt, certPem));

    for (name = &crt.subject; nullptr != name; name = name->next)
    {
        if ((MBEDTLS_OID_SIZE(MBEDTLS_OID_AT_CN) == name->oid.len) && (0 == memcmp(name->oid.p, MBEDTLS_OID_AT_CN, name->oid.len)))
        {
            foundCn = isEqual(name->val, "pixelix-abc");
        }
    }

    for (san = &crt.subject_alt_names; nullptr != san; san = san->next)
    {
        mbedtls_x509_subject_alternative_name subAltName;

        if ((nullptr != san->buf.p) && (0 == mbedtls_x509_parse_subject_alt_name(&san->buf, &subAltName)))
        {
            if (MBEDTLS_X509_SAN_DNS_NAME == subAltName.type)
            {
                if (true == isEqual(subAltName.san.unstructured_name, "pixelix-abc"))
                {
                    foundHost = true;
                }
                else if (true == isEqual(subAltName.san.unstructured_name, "pixelix-abc.local"))
                {
                    foundLocal = true;
                }
            }

            mbedtls_x509_free_subject_alt_name(&subAltName);
        }
    }

    TEST_ASSERT_TRUE(foundCn);
    TEST_ASSERT_TRUE(foundHost);
    TEST_ASSERT_TRUE(foundLocal);

    mbedtls_x509_crt_free(&crt);
}

/**
 * Test the fixed validity, which does not depend on the system clock.
 */
static void testGeneratedCertValidity(void)
{
    String           certPem;
    String           keyPem;
    mbedtls_x509_crt crt;

    mbedtls_x509_crt_init(&crt);

    TEST_ASSERT_TRUE(TlsCertGenerator::generate("pixelix-abc", certPem, keyPem));
    TEST_ASSERT_EQUAL(0, parseCert(crt, certPem));

    TEST_ASSERT_EQUAL(2025, crt.valid_from.year);
    TEST_ASSERT_EQUAL(1, crt.valid_from.mon);
    TEST_ASSERT_EQUAL(1, crt.valid_from.day);
    TEST_ASSERT_EQUAL(0, crt.valid_from.hour);
    TEST_ASSERT_EQUAL(0, crt.valid_from.min);
    TEST_ASSERT_EQUAL(0, crt.valid_from.sec);

    TEST_ASSERT_EQUAL(2049, crt.valid_to.year);
    TEST_ASSERT_EQUAL(12, crt.valid_to.mon);
    TEST_ASSERT_EQUAL(31, crt.valid_to.day);
    TEST_ASSERT_EQUAL(23, crt.valid_to.hour);
    TEST_ASSERT_EQUAL(59, crt.valid_to.min);
    TEST_ASSERT_EQUAL(59, crt.valid_to.sec);

    mbedtls_x509_crt_free(&crt);
}

/**
 * Test that every call creates a new key and a new serial number.
 */
static void testTwoCallsDiffer(void)
{
    String           certPem1;
    String           keyPem1;
    String           certPem2;
    String           keyPem2;
    mbedtls_x509_crt crt1;
    mbedtls_x509_crt crt2;

    mbedtls_x509_crt_init(&crt1);
    mbedtls_x509_crt_init(&crt2);

    TEST_ASSERT_TRUE(TlsCertGenerator::generate("pixelix-abc", certPem1, keyPem1));
    TEST_ASSERT_TRUE(TlsCertGenerator::generate("pixelix-abc", certPem2, keyPem2));
    TEST_ASSERT_EQUAL(0, parseCert(crt1, certPem1));
    TEST_ASSERT_EQUAL(0, parseCert(crt2, certPem2));

    TEST_ASSERT_TRUE(keyPem1 != keyPem2);
    TEST_ASSERT_TRUE(crt1.serial.len > 0U);
    TEST_ASSERT_TRUE((crt1.serial.len != crt2.serial.len) || (0 != memcmp(crt1.serial.p, crt2.serial.p, crt1.serial.len)));

    mbedtls_x509_crt_free(&crt2);
    mbedtls_x509_crt_free(&crt1);
}

/**
 * Test that an invalid hostname is rejected and the outputs are empty.
 */
static void testEmptyHostnameFails(void)
{
    String certPem("dummy");
    String keyPem("dummy");

    TEST_ASSERT_FALSE(TlsCertGenerator::generate("", certPem, keyPem));
    TEST_ASSERT_TRUE(0U == certPem.length());
    TEST_ASSERT_TRUE(0U == keyPem.length());

    certPem = "dummy";
    keyPem  = "dummy";

    TEST_ASSERT_FALSE(TlsCertGenerator::generate(nullptr, certPem, keyPem));
    TEST_ASSERT_TRUE(0U == certPem.length());
    TEST_ASSERT_TRUE(0U == keyPem.length());
}
