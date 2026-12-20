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
 * @file   Tc002Update.h
 * @brief  REST API endpoints for the firmware and filesystem update of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup WEB
 *
 * @{
 */

#ifndef TC002_UPDATE_H
#define TC002_UPDATE_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "WebConfig.h"

#if (0 != CONFIG_TC002_UPDATE)

#include <stdint.h>
#include <stddef.h>
#include <ESPAsyncWebServer.h>

/**
 * Firmware and filesystem update of the Ulanzi TC002. An upload is validated
 * while it is received and staged in /tmp/pixelix/update/. After a successful
 * upload a restart is requested; the supervisor applies the staged file before
 * Pixelix starts again. Only one upload is processed at a time.
 */
namespace Tc002Update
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
 * Initialize the update with the web login credentials. They are checked at
 * the begin of an upload, because the web server authenticates a request only
 * after its body was received.
 *
 * @param[in] user      Web login user
 * @param[in] password  Web login password
 */
void init(const String& user, const String& password);

/**
 * Handle the end of an update request: respond with the result of the upload
 * and request a restart, if the file was staged.
 *
 * POST \c "/api/v1/update/firmware" and \c "/api/v1/update/filesystem"
 *
 * @param[in] request   HTTP request
 */
void handleRequest(AsyncWebServerRequest* request);

/**
 * Upload handler of the firmware (the program).
 *
 * @param[in] request   HTTP request
 * @param[in] filename  Name of the uploaded file
 * @param[in] index     Offset of the data in the file
 * @param[in] data      Data
 * @param[in] len       Data size in byte
 * @param[in] final     Is it the last data of the file?
 */
void uploadFirmware(AsyncWebServerRequest* request, const String& filename, size_t index, uint8_t* data, size_t len, bool final);

/**
 * Upload handler of the filesystem archive (tar of data/).
 *
 * @param[in] request   HTTP request
 * @param[in] filename  Name of the uploaded file
 * @param[in] index     Offset of the data in the file
 * @param[in] data      Data
 * @param[in] len       Data size in byte
 * @param[in] final     Is it the last data of the file?
 */
void uploadFilesystem(AsyncWebServerRequest* request, const String& filename, size_t index, uint8_t* data, size_t len, bool final);

} /* namespace Tc002Update */

#endif /* (0 != CONFIG_TC002_UPDATE) */

#endif /* TC002_UPDATE_H */

/** @} */
