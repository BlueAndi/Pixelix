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
 * @file   WebTlsCredentials.h
 * @brief  TLS credentials of the HTTPS web server
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup WEB
 *
 * @{
 */

#ifndef WEB_TLS_CREDENTIALS_H
#define WEB_TLS_CREDENTIALS_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "WebConfig.h"

#if (0 != CONFIG_WEB_HTTPS)

#include <stdint.h>

/**
 * TLS credentials of the HTTPS web server, which are the certificate and its
 * private key in the filesystem, see WebConfig::TLS_CERT_FILE and
 * WebConfig::TLS_KEY_FILE. If they are missing or unusable, a self-signed
 * certificate is generated for the hostname.
 */
namespace WebTlsCredentials
{

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

/**
 * Ensure that usable TLS credentials are available in the filesystem.
 * If the certificate or the private key is missing or can't be parsed, a new
 * self-signed certificate is generated for the hostname of the settings (or
 * for the fallback hostname, if the hostname is not supported) and written to
 * the filesystem.
 *
 * The filesystem must be mounted and the settings must be loaded before.
 * It blocks for the generation, which takes a moment.
 *
 * @return If usable credentials are available, it will return true otherwise false.
 */
bool ensure();

/**
 * Load a TLS file from the filesystem. It is the SSL file handler of the
 * HTTPS web server, see AsyncWebServer::onSslFileRequest().
 *
 * @param[in]  arg      User argument, not used.
 * @param[in]  filename Path of the file in the filesystem.
 * @param[out] buf      Buffer with the file content, allocated with malloc(). The caller releases it with free().
 *
 * @return Size of the file content in byte. 0 on failure.
 */
int loadFile(void* arg, const char* filename, uint8_t** buf);

} /* namespace WebTlsCredentials */

#endif /* (0 != CONFIG_WEB_HTTPS) */

#endif /* WEB_TLS_CREDENTIALS_H */

/** @} */
