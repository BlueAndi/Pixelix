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
 * @file   TlsCertGenerator.h
 * @brief  Generator for a self-signed TLS certificate
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup AsyncTcpNative
 *
 * @{
 */

#ifndef TLS_CERT_GENERATOR_H
#define TLS_CERT_GENERATOR_H

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <WString.h>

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
 * Functions
 *****************************************************************************/

namespace TlsCertGenerator
{

/**
 * Generate an EC P-256 key and a self-signed certificate for the given hostname.
 *
 * The subject and issuer are CN=hostname, the subject alternative names are DNS:hostname
 * and DNS:hostname.local. The validity is fixed (2025-01-01 until 2049-12-31), because the
 * clock may not be set when the certificate is generated.
 *
 * @param[in]  hostname The hostname, used as common name. Must not be nullptr or empty.
 * @param[out] certPem  The certificate in PEM format. Empty on failure.
 * @param[out] keyPem   The private key in PEM format. Empty on failure.
 *
 * @return If successful, it returns true. Otherwise false.
 */
bool generate(const char* hostname, String& certPem, String& keyPem);

} /* namespace TlsCertGenerator */

#endif /* TLS_CERT_GENERATOR_H */
/** @} */
