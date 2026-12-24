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
 * @file   RestApiTopicHandler.cpp
 * @brief  REST API topic handler
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "RestApiTopicHandler.h"
#include "FileSystem.h"
#include "MyWebServer.h"
#include "HttpStatus.h"
#include "RestApi.h"
#include "RestUtil.h"

#include <Logging.h>
#include <Util.h>
#include <ProtectedPath.h>
#include <SettingsService.h>
#include <PsramJsonDocument.hpp>
#include <Json.hpp>
#include <new>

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

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/******************************************************************************
 * Public Methods
 *****************************************************************************/

void RestApiTopicHandler::registerTopic(const String& deviceId, const String& entityId, const String& topic, JsonObjectConst& extra, GetTopicFunc getTopicFunc, SetTopicFunc setTopicFunc, UploadReqFunc uploadReqFunc)
{
    /* A REST API URI is unique by its entity id and topic. */
    UTIL_NOT_USED(deviceId);

    /* Extra info not supported. */
    UTIL_NOT_USED(extra);

    if (false == topic.isEmpty())
    {
        TopicMetaData* topicMetaData = new (std::nothrow) TopicMetaData();

        if (nullptr != topicMetaData)
        {
            ArRequestHandlerFunction onRequest =
                [this, topicMetaData](AsyncWebServerRequest* request) {
                    this->webReqHandler(request, topicMetaData);
                };
            ArUploadHandlerFunction onUpload =
                [this, topicMetaData](AsyncWebServerRequest* request, const String& filename, size_t index, uint8_t* data, size_t len, bool final) {
                    this->uploadHandler(request, filename, index, data, len, final, topicMetaData);
                };
            ArBodyHandlerFunction onBody =
                [this, topicMetaData](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
                    this->bodyHandler(request, data, len, index, total, topicMetaData);
                };

            topicMetaData->entityId         = entityId;
            topicMetaData->topic            = topic;
            topicMetaData->getTopicFunc     = getTopicFunc;
            topicMetaData->setTopicFunc     = setTopicFunc;
            topicMetaData->uploadReqFunc    = uploadReqFunc;
            topicMetaData->uri              = getUri(entityId, topic);
            topicMetaData->webHandler       = &MyWebServer::getInstance().on(topicMetaData->uri.c_str(), HTTP_ANY, onRequest, onUpload, onBody);

            /* Enable basic authentication. The credentials are kept, because the
             * upload handler must check them with the same values.
             */
            SettingsService& settings       = SettingsService::getInstance();
            topicMetaData->webLoginUser     = settings.getWebLoginUser().getValueFromRam();
            topicMetaData->webLoginPassword = settings.getWebLoginPassword().getValueFromRam();
            topicMetaData->webHandler->setAuthentication(
                topicMetaData->webLoginUser.c_str(),
                topicMetaData->webLoginPassword.c_str());

            LOG_INFO("Register: %s", topicMetaData->uri.c_str());

            m_listOfTopicMetaData.push_back(topicMetaData);
        }
    }
}

void RestApiTopicHandler::unregisterTopic(const String& deviceId, const String& entityId, const String& topic, bool purge)
{
    UTIL_NOT_USED(deviceId);
    UTIL_NOT_USED(purge);

    if (false == topic.isEmpty())
    {
        ListOfTopicMetaData::iterator topicMetaDataIt = m_listOfTopicMetaData.begin();

        while (m_listOfTopicMetaData.end() != topicMetaDataIt)
        {
            TopicMetaData* topicMetaData = *topicMetaDataIt;

            if ((nullptr != topicMetaData) &&
                (entityId == topicMetaData->entityId) &&
                (topic == topicMetaData->topic))
            {
                if (false == MyWebServer::getInstance().removeHandler(topicMetaData->webHandler))
                {
                    LOG_WARNING("Failed to unregister: %s", topicMetaData->uri.c_str());
                }
                else
                {
                    LOG_INFO("Unregister: %s", topicMetaData->uri.c_str());
                }

                topicMetaDataIt = m_listOfTopicMetaData.erase(topicMetaDataIt);

                delete topicMetaData;
                topicMetaData = nullptr;
            }
            else
            {
                ++topicMetaDataIt;
            }
        }
    }
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

String RestApiTopicHandler::getUri(const String& entityId, const String& topic) const
{
    String restUri = RestApi::BASE_URI;

    if (false == entityId.isEmpty())
    {
        restUri += "/";
        restUri += entityId;
    }

    restUri += "/";
    restUri += topic;

    return restUri;
}

void RestApiTopicHandler::webReqHandler(AsyncWebServerRequest* request, TopicMetaData* topicMetaData)
{
    String            content;
    const size_t      JSON_DOC_SIZE          = Json::getJsonSize(9216U);
    const size_t      JSON_GET_PAR_DOC_SIZE  = Json::getJsonSize(512U);
    const size_t      JSON_POST_PAR_DOC_SIZE = Json::getJsonSize(8192U);
    PsramJsonDocument jsonDoc(JSON_DOC_SIZE);
    JsonObject        dataObj        = jsonDoc.createNestedObject("data");
    uint32_t          httpStatusCode = HttpStatus::STATUS_CODE_OK;
    char*             body           = nullptr;
    UploadState*      uploadState    = nullptr;
    bool              isFileConsumed = false;

    if ((nullptr == request) ||
        (nullptr == topicMetaData))
    {
        return;
    }

    /* The temporary object is the upload state of a multipart request,
     * otherwise the body buffer. See UploadState.
     */
    if (true == request->multipart())
    {
        uploadState = getUploadState(request);
    }
    else
    {
        body = static_cast<char*>(request->_tempObject);
    }

    if ((HTTP_GET == request->method()) &&
        (nullptr != topicMetaData->getTopicFunc))
    {
        /* passing params with get requests for advanced web config uses */
        DynamicJsonDocument jsonDocPar(JSON_GET_PAR_DOC_SIZE);
        par2Json(jsonDocPar, request);
        dataObj["pars"] = jsonDocPar.as<JsonObject>();

        /* Topic data will be transported in the HTTP body as JSON. */
        if (false == topicMetaData->getTopicFunc(topicMetaData->topic, dataObj))
        {
            LOG_WARNING("Topic \"%s\" not supported by %s.", topicMetaData->topic.c_str(), topicMetaData->entityId.c_str());

            RestUtil::prepareRspError(jsonDoc, "Requested topic not supported.");

            jsonDoc.remove("data");

            httpStatusCode = HttpStatus::STATUS_CODE_NOT_FOUND;
        }
        else
        {
            jsonDoc["status"] = "ok";
        }
    }
    /* Check for content length. */
    else if (MAX_CONTENT_LENGTH < request->contentLength())
    {
        LOG_WARNING("Content length exceeds maximum allowed.");

        RestUtil::prepareRspError(jsonDoc, "Content length exceeds maximum allowed.");

        jsonDoc.remove("data");

        httpStatusCode = HttpStatus::STATUS_CODE_PAYLOAD_TOO_LARGE;
    }
    /* Check for body length indirectly if the content type is JSON.
     * In this case the bodyHandler() method was called before and if the body length
     * exceeds the maximum allowed or is unknown (chunked transfer), the
     * temporary object will be nullptr.
     */
    else if ((true == request->contentType().startsWith("application/json")) &&
             (nullptr == body))
    {
        LOG_WARNING("Body length exceeds maximum allowed.");

        RestUtil::prepareRspError(jsonDoc, "Body length exceeds maximum allowed.");

        jsonDoc.remove("data");

        httpStatusCode = HttpStatus::STATUS_CODE_PAYLOAD_TOO_LARGE;
    }
    else if ((HTTP_POST == request->method()) &&
             (nullptr != topicMetaData->setTopicFunc))
    {
        /* The JSON body is parsed in place, therefore the parameter document
         * holds only the structure and the body buffer must live until the
         * topic function consumed the values.
         */
        PsramJsonDocument jsonDocPar(JSON_POST_PAR_DOC_SIZE);
        JsonObjectConst   jsonValue;
        bool              isPayloadValid    = true;
        bool              isPayloadTooLarge = false;

        /* JSON in the body has higher priority than the HTTP parameters! */
        if (nullptr == body)
        {
            /* Topic data is in the HTTP parameters and needs to be converted to JSON. */
            par2Json(jsonDocPar, request);
        }
        else
        {
            DeserializationError error = deserializeJson(jsonDocPar, body);

            if (DeserializationError::NoMemory == error)
            {
                isPayloadTooLarge = true;
            }
            else if (DeserializationError::Ok != error)
            {
                isPayloadValid = false;
            }
            else
            {
                /* Payload successful parsed. */
                ;
            }

            if (0U < request->args())
            {
                LOG_WARNING("Ignore HTTP parameters, because JSON is in the body.");
            }
        }

        /* Add uploaded file */
        if ((nullptr != uploadState) &&
            (false == uploadState->isUploadError) &&
            ('\0' != uploadState->fullPath[0]))
        {
            /* A file which is still open was not received completely,
             * because the upload handler closes it with the final part.
             */
            if (true == request->_tempFile)
            {
                LOG_WARNING("Upload of %s incomplete, discarded.", uploadState->fullPath);
                discardUpload(request);
            }
            else
            {
                jsonDocPar["fullPath"] = static_cast<const char*>(uploadState->fullPath);
            }
        }

        if (true == jsonDocPar.overflowed())
        {
            isPayloadTooLarge = true;
        }

        /* A truncated payload must not reach the topic function, otherwise a
         * partial configuration would be applied silently.
         */
        if (true == isPayloadTooLarge)
        {
            LOG_WARNING("Payload exceeds the parameter document size.");

            RestUtil::prepareRspError(jsonDoc, "Payload too large.");

            jsonDoc.remove("data");

            httpStatusCode = HttpStatus::STATUS_CODE_PAYLOAD_TOO_LARGE;
        }
        else if (false == isPayloadValid)
        {
            LOG_WARNING("Received invalid payload.");

            RestUtil::prepareRspError(jsonDoc, "Invalid payload.");

            jsonDoc.remove("data");

            httpStatusCode = HttpStatus::STATUS_CODE_BAD_REQUEST;
        }
        else
        {
            jsonValue = jsonDocPar.as<JsonObjectConst>(); /* Assign after par2Json conversion! Otherwise there will be a empty object. */
            if (false == topicMetaData->setTopicFunc(topicMetaData->topic, jsonValue))
            {
                LOG_WARNING("Topic \"%s\" not supported by %s or invalid data.", topicMetaData->topic.c_str(), topicMetaData->entityId.c_str());

                RestUtil::prepareRspError(jsonDoc, "Requested topic not supported or invalid data.");

                jsonDoc.remove("data");

                httpStatusCode = HttpStatus::STATUS_CODE_NOT_FOUND;
            }
            else
            {
                jsonDoc["status"] = "ok";
                httpStatusCode    = HttpStatus::STATUS_CODE_OK;
                isFileConsumed    = true;
            }
        }
    }
    else
    {
        RestUtil::prepareRspErrorHttpMethodNotSupported(jsonDoc);

        jsonDoc.remove("data");

        httpStatusCode = HttpStatus::STATUS_CODE_NOT_FOUND;
    }

    /* An uploaded file, which the topic didn't consume, is removed. This covers
     * a failed request as well as a request, which is no POST.
     */
    if (false == isFileConsumed)
    {
        discardUpload(request);
    }

    /* The body buffer or the upload state is released on every path, otherwise
     * it would leak for a request which is rejected before the body is parsed.
     * It is allocated with malloc(), because the web server releases it with
     * free() if this handler is not called.
     */
    free(request->_tempObject);
    request->_tempObject = nullptr;

    RestUtil::sendJsonRsp(request, jsonDoc, httpStatusCode);
}

void RestApiTopicHandler::uploadHandler(AsyncWebServerRequest* request, const String& filename, size_t index, uint8_t* data, size_t len, bool final, TopicMetaData* topicMetaData)
{
    UploadState* uploadState = nullptr;

    if ((nullptr == request) ||
        (nullptr == topicMetaData))
    {
        return;
    }

    /* Begin of upload? */
    if (0U == index)
    {
        /* The web server calls the upload handler while it parses the request
         * body, which is before the authentication middleware of the route runs.
         * Therefore the credentials must be checked here, otherwise an
         * unauthenticated client could write files. An unauthorized upload
         * neither creates an upload state nor opens a file. Its further chunks
         * are ignored, because no file is open for this request. The
         * authentication middleware responds after the body.
         */
        if (false == RestUtil::isAuthorized(request, topicMetaData->webLoginUser, topicMetaData->webLoginPassword))
        {
            LOG_WARNING("Upload of %s rejected, not authorized.", filename.c_str());
        }
        /* Only one file per request is supported. */
        else if (nullptr != request->_tempObject)
        {
            LOG_WARNING("Upload of %s rejected, only one file per request.", filename.c_str());
        }
        else
        {
            /* Allocated with malloc(), because the web server releases the
             * temporary object with free(), if the request handler is not called.
             * The upload state is trivially destructible, therefore free() is
             * sufficient to release it.
             */
            void* mem = malloc(sizeof(UploadState));

            if (nullptr == mem)
            {
                LOG_ERROR("Upload of %s aborted. Out of memory.", filename.c_str());
            }
            else
            {
                /* Value initialization: No error and an empty path. */
                uploadState          = new (mem) UploadState{};
                request->_tempObject = uploadState;

                /* If the client disconnects before the request handler runs,
                 * the partial file is removed. After the request handler the
                 * upload state is gone and the callback does nothing.
                 */
                request->onDisconnect(
                    [request]() {
                        discardUpload(request);
                    });

                startUpload(request, filename, topicMetaData, *uploadState);
            }
        }
    }

    uploadState = getUploadState(request);

    /* Only a file, which was opened for an authorized request, is written. */
    if ((nullptr != uploadState) &&
        (false == uploadState->isUploadError) &&
        (true == request->_tempFile))
    {
        if (len != request->_tempFile.write(data, len))
        {
            LOG_ERROR("Less data written, upload aborted.");

            /* The partial file is useless, it is closed and removed. */
            discardUpload(request);
        }
        /* Upload finished? */
        else if (true == final)
        {
            LOG_INFO("Upload of %s finished.", filename.c_str());

            request->_tempFile.close();
        }
        else
        {
            /* More data follows. */
            ;
        }
    }
}

void RestApiTopicHandler::startUpload(AsyncWebServerRequest* request, const String& filename, TopicMetaData* topicMetaData, UploadState& uploadState)
{
    const AsyncWebHeader* headerXFileSize = request->getHeader("X-File-Size");
    size_t                fileSize        = request->contentLength();
    size_t                fileSystemSpace = FILESYSTEM.totalBytes() - FILESYSTEM.usedBytes();
    String                fullPath;

    /* File size available? */
    if (nullptr != headerXFileSize)
    {
        uint32_t u32FileSize = 0U;

        if (true == Util::strToUInt32(headerXFileSize->value(), u32FileSize))
        {
            fileSize = u32FileSize;
        }
    }

    uploadState.isUploadError = true;
    uploadState.fullPath[0]   = '\0';

    if (fileSystemSpace <= fileSize)
    {
        LOG_WARNING("Upload of %s aborted. Not enough space.", filename.c_str());
    }
    else
    {
        LOG_INFO("Upload of %s (%d bytes) starts.", filename.c_str(), fileSize);

        /* Ask plugin, whether the upload is allowed or not. */
        if ((nullptr == topicMetaData->uploadReqFunc) ||
            (false == topicMetaData->uploadReqFunc(topicMetaData->topic, filename, fullPath)))
        {
            LOG_WARNING("Upload not supported by %s.", topicMetaData->entityId.c_str());
        }
        else if (UPLOAD_FULL_PATH_SIZE <= fullPath.length())
        {
            LOG_WARNING("Upload of %s aborted. Path too long.", filename.c_str());
        }
#ifdef NATIVE
        /* The plugin derives the path from the client filename, it must never reach a protected path.
         * Only the native builds (host, TC002) store the TLS credentials of the HTTPS web server.
         */
        else if (true == ProtectedPath::isProtected(fullPath.c_str()))
        {
            LOG_WARNING("Upload of %s aborted. Protected path.", filename.c_str());
        }
#endif /* NATIVE */
        else
        {
            /* Create a new file and overwrite a existing one. */
            request->_tempFile = FILESYSTEM.open(fullPath, "w");

            if (false == request->_tempFile)
            {
                LOG_ERROR("Couldn't create file: %s", fullPath.c_str());
            }
            else
            {
                /* The length was checked before, therefore the path fits including the termination. */
                (void)memcpy(uploadState.fullPath, fullPath.c_str(), fullPath.length() + 1U);
                uploadState.isUploadError = false;
            }
        }
    }
}

RestApiTopicHandler::UploadState* RestApiTopicHandler::getUploadState(AsyncWebServerRequest* request)
{
    UploadState* uploadState = nullptr;

    /* Only a multipart request carries an upload state, see UploadState. */
    if ((nullptr != request) &&
        (true == request->multipart()))
    {
        uploadState = static_cast<UploadState*>(request->_tempObject);
    }

    return uploadState;
}

void RestApiTopicHandler::discardUpload(AsyncWebServerRequest* request)
{
    UploadState* uploadState = getUploadState(request);

    if (nullptr != uploadState)
    {
        /* An open file can't be removed on every filesystem. */
        if (true == request->_tempFile)
        {
            request->_tempFile.close();
        }

        if ('\0' != uploadState->fullPath[0])
        {
            if (false == FILESYSTEM.remove(uploadState->fullPath))
            {
                LOG_WARNING("Couldn't remove file: %s", uploadState->fullPath);
            }

            uploadState->fullPath[0] = '\0';
        }

        uploadState->isUploadError = true;
    }
}

void RestApiTopicHandler::bodyHandler(AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total, TopicMetaData* topicMetaData)
{
    /* The body is ignored, if
     * - it is a multipart request: Its temporary object is the upload state,
     *   see UploadState. The web server calls the body handler for a chunked
     *   multipart request too, therefore this check is required.
     * - the total body length is unknown: A chunked request has no content
     *   length and the web server reports a total of 0.
     * - it exceeds the maximum body length.
     * - the data part doesn't fit into the total body length.
     * The body buffer is allocated with the total length, therefore any other
     * case would write beyond it. This runs before the authentication.
     */
    if ((nullptr == request) ||
        (nullptr == topicMetaData) ||
        (true == request->multipart()) ||
        (0U == total) ||
        (MAX_BODY_LENGTH < total) ||
        (total < index) ||
        ((total - index) < len))
    {
        return;
    }

    if (0U == index)
    {
        if (nullptr != request->_tempObject)
        {
            LOG_ERROR("Temporary object already allocated.");
            request->abort();
        }
        else
        {
            /* Allocated with malloc(), because the web server releases the temporary
             * object with free(), if the request handler is not called.
             */
            request->_tempObject = malloc(total + 1U); /* null-terminated string */

            if (nullptr == request->_tempObject)
            {
                LOG_ERROR("Failed to allocate temporary object of %d bytes.", total + 1U);
                request->abort();
            }
            else
            {
                /* The body is parsed as string, therefore it must be terminated. */
                static_cast<uint8_t*>(request->_tempObject)[total] = 0U;
            }
        }
    }

    if (nullptr != request->_tempObject)
    {
        uint8_t* buffer = static_cast<uint8_t*>(request->_tempObject);
        memcpy(&buffer[index], data, len);
    }
}

void RestApiTopicHandler::par2Json(JsonDocument& jsonDocPar, AsyncWebServerRequest* request)
{
    const int32_t ARRAY_IDX_MAX = 10;
    size_t        idx           = 0U;

    /* Add arguments:
     * - key=value              --> { "key": "value" }
     * - key.subKey=value       --> { "key": { "subKey": "value "} }
     * - key._0_=value          --> { "key": [ "value" ] }
     * - key._0_.subKey=value   --> { "key": [ "subKey": "value" ] }
     *
     * Note: Only the patterns above are supported, but not a higher
     *       nesting level.
     */
    for (idx = 0U; idx < request->args(); ++idx)
    {
        const String& keyPattern = request->argName(idx);
        const String& value      = request->arg(idx);
        int           dotIdx     = keyPattern.indexOf(".");

        /* No "."  in the key pattern means: key=value */
        if (0 > dotIdx)
        {
            jsonDocPar[keyPattern] = value;
        }
        /* No "_" after the "." means: key.subKey=value */
        else if ('_' != keyPattern[dotIdx + 1U])
        {
            String key              = keyPattern.substring(0, dotIdx);
            String subKey           = keyPattern.substring(dotIdx + 1U);

            jsonDocPar[key][subKey] = value;
        }
        /* Its an array. */
        else
        {
            String key     = keyPattern.substring(0, dotIdx);
            int    dot2Idx = keyPattern.lastIndexOf(".");

            /* No additional "." means: key._0_=value */
            if (dotIdx == dot2Idx)
            {
                String  strArrayIdx = keyPattern.substring(dotIdx + 1U);
                int32_t arrayIdx    = -1;

                /* Remove "_" at the front and the end. */
                strArrayIdx.remove(0U, 1U);
                strArrayIdx.remove(strArrayIdx.length() - 1U);

                arrayIdx = strArrayIdx.toInt();

                if ((0 > arrayIdx) ||
                    (ARRAY_IDX_MAX <= arrayIdx))
                {
                    LOG_WARNING("Array index %d out of range.", arrayIdx);
                }
                else
                {
                    jsonDocPar[key][arrayIdx] = value;
                }
            }
            /* Additional "." means: key._0_.subKey=value */
            else
            {
                String  strArrayIdx = keyPattern.substring(dotIdx + 1U);
                String  subKey      = keyPattern.substring(dot2Idx + 1U);
                int32_t arrayIdx    = -1;

                /* Remove "_" at the front and the end. */
                strArrayIdx.remove(0U, 1U);
                strArrayIdx.remove(strArrayIdx.length() - 1U);

                arrayIdx = strArrayIdx.toInt();

                if ((0 > arrayIdx) ||
                    (ARRAY_IDX_MAX <= arrayIdx))
                {
                    LOG_WARNING("Array index %d out of range.", arrayIdx);
                }
                else
                {
                    jsonDocPar[key][arrayIdx][subKey] = value;
                }
            }
        }
    }
}

void RestApiTopicHandler::clearPluginTopics()
{
    ListOfTopicMetaData::iterator topicMetaDataIt = m_listOfTopicMetaData.begin();

    while (m_listOfTopicMetaData.end() != topicMetaDataIt)
    {
        TopicMetaData* topicMetaData = *topicMetaDataIt;

        if (nullptr != topicMetaData)
        {
            (void)MyWebServer::getInstance().removeHandler(topicMetaData->webHandler);

            topicMetaDataIt = m_listOfTopicMetaData.erase(topicMetaDataIt);

            delete topicMetaData;
            topicMetaData = nullptr;
        }
        else
        {
            ++topicMetaDataIt;
        }
    }
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
