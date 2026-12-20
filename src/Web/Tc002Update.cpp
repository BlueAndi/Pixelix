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
 * @file   Tc002Update.cpp
 * @brief  REST API endpoints for the firmware and filesystem update of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "Tc002Update.h"

#if (0 != CONFIG_TC002_UPDATE)

#include "HttpStatus.h"
#include "RestUtil.h"
#include "RestartMgr.h"

#include <stdio.h>
#include <stdlib.h>
#include <mutex>
#include <optional>
#include <string>
#include <Logging.h>
#include <PsramJsonDocument.hpp>
#include <Json.hpp>
#include <LinuxFileOps.h>
#include <Tc002UpdatePaths.h>
#include <UploadStager.h>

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
 * Result of the upload of a request. It is stored in the temporary object of
 * the request, which the web server releases with free() together with the
 * request. Therefore it must be a plain structure.
 */
typedef struct
{
    UploadStager::Kind kind;        /**< Kind of the upload */
    bool               isStaged;    /**< Was the file staged successfully? */
    bool               isResponded; /**< Was the request handler called (response sent)? */
    const char*        error;       /**< Error message with static lifetime or nullptr */

} UploadResult;

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void          upload(AsyncWebServerRequest* request, UploadStager::Kind kind, size_t index, const uint8_t* data, size_t len, bool final);
static UploadResult* startUpload(AsyncWebServerRequest* request, UploadStager::Kind kind);
static void          releaseSession(const AsyncWebServerRequest* request);
static void          onRequestDisconnect(const AsyncWebServerRequest* request);
static bool          isFileField(const AsyncWebServerRequest* request);
static bool          isAuthorized(const AsyncWebServerRequest* request);
static const char*   getStagingPath(UploadStager::Kind kind);
static uint64_t      getMaxUploadSize(UploadStager::Kind kind);
static uint64_t      getFilesystemFree(const char* path);
static uint64_t      getMemAvailable();
static void          logFileOps(const char* line);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Name of the multipart form field, which contains the file. */
static const char* FORM_FIELD_FILE      = "file";

/**
 * Name of the parameter, which the web server provides during the upload of a
 * file part with the name of its form field. The parameter named after the
 * form field itself is added only after the last chunk.
 */
static const char* PARAM_FIELD_NAME     = "name";

/** Path of the memory information of the kernel. */
static const char* MEMINFO_PATH         = "/proc/meminfo";

/** Size of the read buffer of the memory information in byte, MemAvailable is in its 3rd line. */
static const size_t MEMINFO_BUFFER_SIZE = 512U;

/** Restart delay in ms, the same as for the partition change. */
static const uint32_t RESTART_DELAY     = 100U;

/** Error: no file was uploaded. */
static const char* ERR_NO_UPLOAD        = "No file was uploaded.";

/** Error: the upload is incomplete. */
static const char* ERR_INCOMPLETE       = "The upload is incomplete.";

/** Error: another update is in progress. */
static const char* ERR_BUSY             = "Another update is in progress.";

/** Error: the request is not authorized. */
static const char* ERR_UNAUTHORIZED     = "Unauthorized.";

/** Error: the file is not in the expected form field. */
static const char* ERR_FORM_FIELD       = "The file must be sent in the form field \"file\".";

/** Error: more than one file was sent. */
static const char* ERR_MULTIPLE_FILES   = "Only one file is accepted.";

/** Protects the upload session against concurrent requests. */
static std::mutex gMutex;

/** File operations of the upload session. */
static LinuxFileOps gFileOps;

/** Stager of the upload session, empty if no upload is in progress. */
static std::optional<UploadStager> gStager;

/**
 * Request, which owns the upload session, or nullptr. The pointer is only
 * compared, never dereferenced. The session is released at the end of the
 * file, on an error, in the request handler and by the disconnect callback of
 * the request. Note: if the web server destroyed a request without calling its
 * disconnect callback while it owns the session, all further uploads would be
 * rejected as busy until the next restart. The web server calls the callback
 * whenever the client connection ends, which is the only way a request ends.
 */
static const AsyncWebServerRequest* gOwner = nullptr;

/** Kind of the upload of the session owner. */
static UploadStager::Kind gOwnerKind       = UploadStager::KIND_FIRMWARE;

/** Web login user. */
static String gUser;

/** Web login password. */
static String gPassword;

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

void Tc002Update::init(const String& user, const String& password)
{
    std::lock_guard<std::mutex> guard(gMutex);

    gUser     = user;
    gPassword = password;

    LinuxFileOps::setLogFunc(logFileOps);
}

void Tc002Update::handleRequest(AsyncWebServerRequest* request)
{
    uint32_t          httpStatusCode = HttpStatus::STATUS_CODE_OK;
    const size_t      JSON_DOC_SIZE  = Json::getJsonSize(512U);
    PsramJsonDocument jsonDoc(JSON_DOC_SIZE);

    if (nullptr == request)
    {
        /* Guard path: nothing to respond to. */
    }
    else if (HTTP_POST != request->method())
    {
        RestUtil::prepareRspErrorHttpMethodNotSupported(jsonDoc);
        RestUtil::sendJsonRsp(request, jsonDoc, HttpStatus::STATUS_CODE_NOT_FOUND);
    }
    else
    {
        const char*        error    = nullptr;
        bool               isStaged = false;
        UploadStager::Kind kind     = UploadStager::KIND_FIRMWARE;

        {
            std::lock_guard<std::mutex> guard(gMutex);
            UploadResult*               result = static_cast<UploadResult*>(request->_tempObject);

            if (nullptr != result)
            {
                result->isResponded = true;
                kind                = result->kind;
            }

            if (gOwner == request)
            {
                /* The body ended without the end of the file. */
                releaseSession(request);
                error = ERR_INCOMPLETE;
            }
            else if (nullptr == result)
            {
                error = ERR_NO_UPLOAD;
            }
            else if (nullptr != result->error)
            {
                error = result->error;
            }
            else if (false == result->isStaged)
            {
                error = ERR_INCOMPLETE;
            }
            else
            {
                isStaged = true;
            }
        }

        if (false == isStaged)
        {
            LOG_WARNING("Update rejected: %s", error);
            RestUtil::prepareRspError(jsonDoc, error);
            httpStatusCode = HttpStatus::STATUS_CODE_BAD_REQUEST;
        }
        else if (RestartMgr::RESTART_REQ_STATUS_OK != RestartMgr::getInstance().reqRestart(RESTART_DELAY, false))
        {
            std::lock_guard<std::mutex> guard(gMutex);

            /* Do not apply the file by a later restart, the user was told it failed. */
            (void)gFileOps.remove(getStagingPath(kind));

            RestUtil::prepareRspError(jsonDoc, "Restart failed.");
            httpStatusCode = HttpStatus::STATUS_CODE_INTERNAL_SERVER_ERROR;
        }
        else
        {
            LOG_INFO("Update staged, restart requested.");
            (void)RestUtil::prepareRspSuccess(jsonDoc);
        }

        RestUtil::sendJsonRsp(request, jsonDoc, httpStatusCode);
    }
}

void Tc002Update::uploadFirmware(AsyncWebServerRequest* request, const String& filename, size_t index, uint8_t* data, size_t len, bool final)
{
    (void)filename;
    upload(request, UploadStager::KIND_FIRMWARE, index, data, len, final);
}

void Tc002Update::uploadFilesystem(AsyncWebServerRequest* request, const String& filename, size_t index, uint8_t* data, size_t len, bool final)
{
    (void)filename;
    upload(request, UploadStager::KIND_FILESYSTEM, index, data, len, final);
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Process a part of an uploaded file. The first part starts the upload session,
 * which is owned by the request until the end of the file, an error or the
 * disconnect of the client.
 *
 * @param[in] request   HTTP request
 * @param[in] kind      Kind of the upload
 * @param[in] index     Offset of the data in the file
 * @param[in] data      Data
 * @param[in] len       Data size in byte
 * @param[in] final     Is it the last data of the file?
 */
static void upload(AsyncWebServerRequest* request, UploadStager::Kind kind, size_t index, const uint8_t* data, size_t len, bool final)
{
    std::lock_guard<std::mutex> guard(gMutex);
    UploadResult*               result = nullptr;

    if (nullptr == request)
    {
        /* Guard path: nothing to do. */
    }
    else if (0U != index)
    {
        result = static_cast<UploadResult*>(request->_tempObject);
    }
    else if (nullptr == request->_tempObject)
    {
        result = startUpload(request, kind);
    }
    else
    {
        /* A further file in the same request: reject the whole request. */
        result = static_cast<UploadResult*>(request->_tempObject);

        if (true == result->isStaged)
        {
            /* Do not apply the first file without a successful response. */
            (void)gFileOps.remove(getStagingPath(kind));
            result->isStaged = false;
        }

        if (nullptr == result->error)
        {
            result->error = ERR_MULTIPLE_FILES;
        }

        releaseSession(request);
    }

    if ((nullptr == result) || (nullptr != result->error) || (gOwner != request) || (false == gStager.has_value()))
    {
        /* Guard path: the upload was rejected or failed already. */
    }
    else if (false == gStager->onChunk(index, data, len))
    {
        result->error = gStager->getError();
        releaseSession(request);
    }
    else if (true == final)
    {
        if (true == gStager->onFinal())
        {
            LOG_INFO("Update file received (%u bytes).", static_cast<uint32_t>(index + len));
            result->isStaged = true;
        }
        else
        {
            result->error = gStager->getError();
        }

        releaseSession(request);
    }
    else
    {
        /* More data follows. */
    }
}

/**
 * Start an upload: create the result of the request and, if the upload is
 * allowed, the upload session. The caller must hold the mutex.
 *
 * @param[in] request   HTTP request
 * @param[in] kind      Kind of the upload
 *
 * @return Result of the request or nullptr, if it can not be created.
 */
static UploadResult* startUpload(AsyncWebServerRequest* request, UploadStager::Kind kind)
{
    /* Allocated, because the web server releases the temporary object of the request with free(). */
    UploadResult* result = static_cast<UploadResult*>(malloc(sizeof(UploadResult)));

    if (nullptr == result)
    {
        LOG_ERROR("Out of memory for the update.");
    }
    else
    {
        result->kind         = kind;
        result->isStaged     = false;
        result->isResponded  = false;
        result->error        = nullptr;
        request->_tempObject = result;

        if (false == isAuthorized(request))
        {
            result->error = ERR_UNAUTHORIZED;
        }
        else if (nullptr != gOwner)
        {
            result->error = ERR_BUSY;
        }
        else if (false == isFileField(request))
        {
            result->error = ERR_FORM_FIELD;
        }
        else
        {
            const char* path = getStagingPath(kind);

            (void)gStager.emplace(gFileOps, path, kind, getMaxUploadSize(kind));
            gOwner     = request;
            gOwnerKind = kind;

            /* An interrupted upload is aborted, when the client disconnects. */
            request->onDisconnect([request]() {
                onRequestDisconnect(request);
            });

            LOG_INFO("Receiving update file %s.", path);
        }
    }

    return result;
}

/**
 * Release the upload session, if the request owns it. An unfinished upload is
 * aborted and its part file removed. The caller must hold the mutex.
 *
 * @param[in] request   HTTP request
 */
static void releaseSession(const AsyncWebServerRequest* request)
{
    if ((nullptr != request) && (gOwner == request))
    {
        gStager.reset();
        gOwner = nullptr;
    }
}

/**
 * Handle the disconnect of a request, which started an upload session: abort an
 * unfinished upload and remove a staged file, for which no response was sent
 * (the request handler was not called), so a later restart does not apply it.
 *
 * @param[in] request   HTTP request
 */
static void onRequestDisconnect(const AsyncWebServerRequest* request)
{
    std::lock_guard<std::mutex> guard(gMutex);
    UploadResult*               result = static_cast<UploadResult*>(request->_tempObject);

    releaseSession(request);

    if ((nullptr == result) || (false == result->isStaged) || (true == result->isResponded))
    {
        /* Nothing staged or the response was sent. */
    }
    else if ((nullptr != gOwner) && (gOwnerKind == result->kind))
    {
        /* Another upload of the same kind replaces the staged file anyway. */
    }
    else
    {
        LOG_WARNING("Client disconnected before the response, staged update removed.");
        (void)gFileOps.remove(getStagingPath(result->kind));
        result->isStaged = false;
    }
}

/**
 * Is the file part of the upload sent in the expected form field? During the
 * upload the web server provides the name of the form field as parameter.
 *
 * @param[in] request   HTTP request
 *
 * @return If it is the expected form field, it returns true otherwise false.
 */
static bool isFileField(const AsyncWebServerRequest* request)
{
    const AsyncWebParameter* param = request->getParam(PARAM_FIELD_NAME, true, true);

    return ((nullptr != param) && (param->value() == FORM_FIELD_FILE));
}

/**
 * Check the credentials of a request like the authentication of the route
 * does: if user and password are configured, they are required.
 *
 * @param[in] request   HTTP request
 *
 * @return If authorized, it returns true otherwise false.
 */
static bool isAuthorized(const AsyncWebServerRequest* request)
{
    bool isOk = true;

    if ((0U < gUser.length()) && (0U < gPassword.length()))
    {
        isOk = request->authenticate(gUser.c_str(), gPassword.c_str());
    }

    return isOk;
}

/**
 * Get the staging path of an upload.
 *
 * @param[in] kind  Kind of the upload
 *
 * @return Staging path
 */
static const char* getStagingPath(UploadStager::Kind kind)
{
    return (UploadStager::KIND_FIRMWARE == kind) ? Tc002UpdatePaths::STAGED_PROGRAM_PATH : Tc002UpdatePaths::STAGED_DATA_PATH;
}

/**
 * Get the maximum size of an upload, see UploadStager::getMaxUploadSize().
 * The staging directory is in a RAM disk, so the staged file reduces the
 * available memory until the restart. The program filesystem must keep the
 * reserve of the supervisor after the update is applied.
 *
 * @param[in] kind  Kind of the upload
 *
 * @return Maximum upload size in byte, 0 if a value is unknown.
 */
static uint64_t getMaxUploadSize(UploadStager::Kind kind)
{
    const uint64_t tmpFree      = getFilesystemFree(Tc002UpdatePaths::STAGING_FILESYSTEM);
    const uint64_t memAvailable = getMemAvailable();
    const uint64_t dataFree     = getFilesystemFree(Tc002UpdatePaths::PROGRAM_FILESYSTEM);

    return UploadStager::getMaxUploadSize(kind, tmpFree, memAvailable, dataFree);
}

/**
 * Get the free space of a filesystem.
 *
 * @param[in] path  Path in the filesystem
 *
 * @return Free space in byte, 0 if unknown.
 */
static uint64_t getFilesystemFree(const char* path)
{
    uint64_t freeSpace = 0U;

    if (false == LinuxFileOps::getFreeSpace(path, freeSpace))
    {
        freeSpace = 0U;
    }

    return freeSpace;
}

/**
 * Get the available memory (MemAvailable) of the system.
 *
 * @return Available memory in byte, 0 if unknown.
 */
static uint64_t getMemAvailable()
{
    uint64_t bytes = 0U;
    FILE*    file  = fopen(MEMINFO_PATH, "r");

    if (nullptr == file)
    {
        LOG_WARNING("Failed to open %s.", MEMINFO_PATH);
    }
    else
    {
        char         buffer[MEMINFO_BUFFER_SIZE];
        const size_t count = fread(buffer, 1U, sizeof(buffer) - 1U, file);

        (void)fclose(file);
        buffer[count] = '\0';

        if (false == UploadStager::parseMemAvailable(buffer, bytes))
        {
            LOG_WARNING("MemAvailable not found in %s.", MEMINFO_PATH);
            bytes = 0U;
        }
    }

    return bytes;
}

/**
 * Log a failure of the file operations.
 *
 * @param[in] line  Log line
 */
static void logFileOps(const char* line)
{
    LOG_WARNING("%s", line);
}

#endif /* (0 != CONFIG_TC002_UPDATE) */
