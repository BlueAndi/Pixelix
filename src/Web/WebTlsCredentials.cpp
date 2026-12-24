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
 * @file   WebTlsCredentials.cpp
 * @brief  TLS credentials of the HTTPS web server
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "WebTlsCredentials.h"

#if (0 != CONFIG_WEB_HTTPS)

#include <stdlib.h>
#include <Logging.h>
#include <FileSystem.h>
#include <FileUtil.h>
#include <SettingsService.h>
#include <TlsCertGenerator.h>
#include <TlsServerContext.h>
#include <mbedtls/platform_util.h>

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

static bool   areCredentialsUsable();
static String readHostname();
static bool   generate(const String& hostname);
static bool   writeFile(const char* path, const String& content, bool isPrivate);
static bool   install(const String& certPem, const String& keyPem);
static void   releaseBuffer(uint8_t* buffer, size_t size);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Max. size of a TLS file in byte. A PEM certificate or key is much smaller. */
static const size_t MAX_TLS_FILE_SIZE = 16U * 1024U;

/** Suffix of the temporary file, which is renamed after it is written completely. */
static const char TMP_SUFFIX[]        = ".tmp";

/** Hostname, which is used if the certificate can't be generated for the configured one. */
static const char FALLBACK_HOSTNAME[] = "pixelix";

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

bool WebTlsCredentials::ensure()
{
    bool isUsable = areCredentialsUsable();

    if (false == isUsable)
    {
        String hostname = readHostname();

        LOG_WARNING("No usable TLS credentials, generate a self-signed certificate.");

        /* The generator supports only a subset of the characters, which the
         * hostname setting allows. The certificate is self-signed and causes a
         * browser warning anyway, therefore the fallback hostname is acceptable.
         */
        if (false == generate(hostname))
        {
            LOG_WARNING("Certificate generation for hostname \"%s\" failed, using \"%s\".", hostname.c_str(), FALLBACK_HOSTNAME);

            (void)generate(FALLBACK_HOSTNAME);
        }

        isUsable = areCredentialsUsable();

        if (false == isUsable)
        {
            LOG_ERROR("Failed to provide TLS credentials.");
        }
    }

    return isUsable;
}

int WebTlsCredentials::loadFile(void* arg, const char* filename, uint8_t** buf)
{
    int size = 0;

    (void)arg;

    if ((nullptr == filename) ||
        (nullptr == buf))
    {
        LOG_ERROR("Invalid parameter.");
    }
    else
    {
        File file = FILESYSTEM.open(filename, "r");

        *buf      = nullptr;

        if (false == file)
        {
            LOG_WARNING("Failed to open %s.", filename);
        }
        else
        {
            size_t fileSize = file.size();

            if ((0U == fileSize) ||
                (MAX_TLS_FILE_SIZE < fileSize))
            {
                LOG_WARNING("Invalid size of %s: %u byte.", filename, static_cast<unsigned int>(fileSize));
            }
            else
            {
                uint8_t* buffer = static_cast<uint8_t*>(malloc(fileSize));

                if (nullptr == buffer)
                {
                    LOG_ERROR("Out of memory.");
                }
                else if (fileSize != file.read(buffer, fileSize))
                {
                    LOG_WARNING("Failed to read %s.", filename);
                    releaseBuffer(buffer, fileSize);
                }
                else
                {
                    *buf = buffer;
                    size = static_cast<int>(fileSize);
                }
            }

            file.close();
        }
    }

    return size;
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Are the TLS credentials in the filesystem usable?
 * Both files are loaded and a TLS server context is set up with them.
 *
 * @return If usable, it will return true otherwise false.
 */
static bool areCredentialsUsable()
{
    bool     isUsable   = false;
    uint8_t* certBuffer = nullptr;
    uint8_t* keyBuffer  = nullptr;
    int      certSize   = WebTlsCredentials::loadFile(nullptr, WebConfig::TLS_CERT_FILE, &certBuffer);
    int      keySize    = WebTlsCredentials::loadFile(nullptr, WebConfig::TLS_KEY_FILE, &keyBuffer);

    if ((0 < certSize) &&
        (0 < keySize))
    {
        TlsServerContext context;

        isUsable = context.init(certBuffer, static_cast<size_t>(certSize), keyBuffer, static_cast<size_t>(keySize), nullptr);
    }

    releaseBuffer(certBuffer, static_cast<size_t>(certSize));
    releaseBuffer(keyBuffer, static_cast<size_t>(keySize));

    return isUsable;
}

/**
 * Read the configured hostname from the persistent settings. The credentials
 * are ensured before the services start, therefore the RAM mirror of the
 * settings may still contain the default value.
 *
 * @return Hostname
 */
static String readHostname()
{
    SettingsService& settings = SettingsService::getInstance();
    String           hostname;

    if (true == settings.open(true))
    {
        hostname = settings.getHostname().getValue();
        settings.close();
    }
    else
    {
        hostname = settings.getHostname().getValueFromRam();
    }

    return hostname;
}

/**
 * Generate a self-signed certificate and its private key for the hostname and
 * write them to the filesystem.
 *
 * @param[in] hostname  Hostname, used as common name.
 *
 * @return If successful, it will return true otherwise false.
 */
static bool generate(const String& hostname)
{
    bool   isSuccessful = false;
    String certPem;
    String keyPem;

    if (false == TlsCertGenerator::generate(hostname.c_str(), certPem, keyPem))
    {
        LOG_WARNING("Failed to generate a certificate for \"%s\".", hostname.c_str());
    }
    else if (false == install(certPem, keyPem))
    {
        LOG_ERROR("Failed to store the TLS credentials.");
    }
    else
    {
        LOG_INFO("Self-signed certificate generated for \"%s\".", hostname.c_str());
        isSuccessful = true;
    }

    return isSuccessful;
}

/**
 * Write the content to the temporary file of the given path.
 *
 * A private file is restricted to its owner (POSIX host), before its content
 * is written. The rename keeps the file mode.
 *
 * @param[in] path      Path of the file, the suffix of the temporary file is appended.
 * @param[in] content   File content.
 * @param[in] isPrivate Restrict the access to the owner, e.g. for a private key.
 *
 * @return If successful, it will return true otherwise false.
 */
static bool writeFile(const char* path, const String& content, bool isPrivate)
{
    bool   isSuccessful = false;
    String tmpPath      = String(path) + TMP_SUFFIX;
    File   file         = FILESYSTEM.open(tmpPath, "w");

    if (false == file)
    {
        LOG_ERROR("Failed to create %s.", tmpPath.c_str());
    }
    else if ((true == isPrivate) &&
             (false == FILESYSTEM.restrictToOwner(tmpPath)))
    {
        LOG_ERROR("Failed to restrict the access to %s.", tmpPath.c_str());
        file.close();
        (void)FILESYSTEM.remove(tmpPath);
    }
    else
    {
        size_t written = file.write(reinterpret_cast<const uint8_t*>(content.c_str()), content.length());

        file.close();

        if (content.length() != written)
        {
            LOG_ERROR("Failed to write %s.", tmpPath.c_str());
            (void)FILESYSTEM.remove(tmpPath);
        }
        else
        {
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

/**
 * Store the certificate and the private key in the filesystem. Both are
 * written to temporary files first, which replace the old files afterwards.
 * A process which is interrupted at any time leaves at most an unusable pair,
 * which is detected and replaced at the next start.
 *
 * @param[in] certPem   Certificate in PEM format.
 * @param[in] keyPem    Private key in PEM format.
 *
 * @return If successful, it will return true otherwise false.
 */
static bool install(const String& certPem, const String& keyPem)
{
    bool   isSuccessful = false;
    String certTmpPath  = String(WebConfig::TLS_CERT_FILE) + TMP_SUFFIX;
    String keyTmpPath   = String(WebConfig::TLS_KEY_FILE) + TMP_SUFFIX;

    if (false == FileUtil::createDirectories(WebConfig::TLS_CERT_FILE))
    {
        LOG_ERROR("Failed to create the directory of %s.", WebConfig::TLS_CERT_FILE);
    }
    else if ((false == writeFile(WebConfig::TLS_KEY_FILE, keyPem, true)) ||
             (false == writeFile(WebConfig::TLS_CERT_FILE, certPem, false)))
    {
        (void)FILESYSTEM.remove(keyTmpPath);
        (void)FILESYSTEM.remove(certTmpPath);
    }
    else
    {
        /* The rename doesn't replace an existing file on every host. */
        (void)FILESYSTEM.remove(WebConfig::TLS_KEY_FILE);
        (void)FILESYSTEM.remove(WebConfig::TLS_CERT_FILE);

        if ((false == FILESYSTEM.rename(keyTmpPath, WebConfig::TLS_KEY_FILE)) ||
            (false == FILESYSTEM.rename(certTmpPath, WebConfig::TLS_CERT_FILE)))
        {
            LOG_ERROR("Failed to rename the TLS files.");
        }
        else
        {
            isSuccessful = true;
        }
    }

    return isSuccessful;
}

/**
 * Release a buffer, which was allocated by WebTlsCredentials::loadFile().
 * Its content is cleared before, because it may contain a private key.
 *
 * @param[in] buffer    Buffer, may be nullptr.
 * @param[in] size      Size of the buffer in byte.
 */
static void releaseBuffer(uint8_t* buffer, size_t size)
{
    if (nullptr != buffer)
    {
        mbedtls_platform_zeroize(buffer, size);
        free(buffer);
    }
}

#endif /* (0 != CONFIG_WEB_HTTPS) */
