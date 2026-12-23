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
 * @file   test_MbedTls.cpp
 * @brief  Test the vendored mbedTLS library and its Pixelix configuration.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <Util.h>
#include <mbedtls/build_info.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/x509_csr.h>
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

static void testPsaInit(void);
static void testDrbgSeeds(void);
static void testConfigHasTls13(void);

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

    RUN_TEST(testPsaInit);
    RUN_TEST(testDrbgSeeds);
    RUN_TEST(testConfigHasTls13);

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
 * Test that the PSA crypto subsystem initializes.
 */
static void testPsaInit(void)
{
    TEST_ASSERT_EQUAL(PSA_SUCCESS, psa_crypto_init());
}

/**
 * Test that the entropy source works and the random generator seeds.
 */
static void testDrbgSeeds(void)
{
    mbedtls_entropy_context  entropy;
    mbedtls_ctr_drbg_context drbg;
    const char*              pers = "pixelix-test";
    uint8_t                  buf1[32U];
    uint8_t                  buf2[32U];

    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&drbg);

    TEST_ASSERT_EQUAL(0, mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, reinterpret_cast<const unsigned char*>(pers), strlen(pers)));
    TEST_ASSERT_EQUAL(0, mbedtls_ctr_drbg_random(&drbg, buf1, sizeof(buf1)));
    TEST_ASSERT_EQUAL(0, mbedtls_ctr_drbg_random(&drbg, buf2, sizeof(buf2)));
    TEST_ASSERT_NOT_EQUAL(0, memcmp(buf1, buf2, sizeof(buf1)));

    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);
}

/**
 * Test that the Pixelix configuration enables the features, which the TLS server and client rely on.
 */
static void testConfigHasTls13(void)
{
#if !defined(MBEDTLS_SSL_PROTO_TLS1_3)
    TEST_FAIL_MESSAGE("MBEDTLS_SSL_PROTO_TLS1_3 missing");
#endif
#if !defined(MBEDTLS_SSL_SRV_C)
    TEST_FAIL_MESSAGE("MBEDTLS_SSL_SRV_C missing");
#endif
#if !defined(MBEDTLS_SSL_CLI_C)
    TEST_FAIL_MESSAGE("MBEDTLS_SSL_CLI_C missing");
#endif
#if !defined(MBEDTLS_X509_CRT_WRITE_C)
    TEST_FAIL_MESSAGE("MBEDTLS_X509_CRT_WRITE_C missing");
#endif
#if !defined(MBEDTLS_THREADING_PTHREAD)
    TEST_FAIL_MESSAGE("MBEDTLS_THREADING_PTHREAD missing");
#endif
}
