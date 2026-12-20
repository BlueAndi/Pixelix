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

#include <stdlib.h>
#include <mutex>
#include <optional>
#include <string>
#include <Logging.h>
#include <PsramJsonDocument.hpp>
#include <Json.hpp>
#include <LinuxFileOps.h>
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
    bool        isStaged; /**< Was the file staged successfully? */
    const char* error;    /**< Error message with static lifetime or nullptr */

} UploadResult;

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static void          upload(AsyncWebServerRequest* request, UploadStager::Kind kind, size_t index, const uint8_t* data, size_t len, bool final);
static UploadResult* startUpload(AsyncWebServerRequest* request, UploadStager::Kind kind);
static void          releaseSession(const AsyncWebServerRequest* request);
static bool          isAuthorized(const AsyncWebServerRequest* request);
static const char*   getStagingPath(UploadStager::Kind kind);
static uint64_t      getFreeSpace(UploadStager::Kind kind);
static void          logFileOps(const char* line);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Staging path of the firmware, the supervisor rotates it in. */
static const char* STAGED_PROGRAM_PATH  = "/tmp/pixelix/update/program";

/** Staging path of the filesystem archive, the supervisor merges it. */
static const char* STAGED_DATA_PATH     = "/tmp/pixelix/update/data.tar";

/** Filesystem of the staging directory. */
static const char* STAGING_FILESYSTEM   = "/tmp";

/** Filesystem of the installed program. */
static const char* PROGRAM_FILESYSTEM   = "/data";

/** Name of the multipart form field, which contains the file. */
static const char* FORM_FIELD_FILE      = "file";

/**
 * Free space in byte, which the supervisor keeps on the program filesystem,
 * when it rotates the program in (Supervisor::DATA_FREE_RESERVE).
 */
static const uint64_t DATA_FREE_RESERVE = 64U * 1024U;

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

/** Request, which owns the upload session, or nullptr. */
static const AsyncWebServerRequest* gOwner = nullptr;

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
        const char* error    = nullptr;
        bool        isStaged = false;

        {
            std::lock_guard<std::mutex> guard(gMutex);
            const UploadResult*         result = static_cast<const UploadResult*>(request->_tempObject);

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
        result->isStaged     = false;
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
        else if (false == request->hasParam(FORM_FIELD_FILE, true, true))
        {
            result->error = ERR_FORM_FIELD;
        }
        else
        {
            const char* path = getStagingPath(kind);

            (void)gStager.emplace(gFileOps, path, kind, getFreeSpace(kind));
            gOwner = request;

            /* An interrupted upload is aborted, when the client disconnects. */
            request->onDisconnect([request]() {
                std::lock_guard<std::mutex> disconnectGuard(gMutex);

                releaseSession(request);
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
    return (UploadStager::KIND_FIRMWARE == kind) ? STAGED_PROGRAM_PATH : STAGED_DATA_PATH;
}

/**
 * Get the space, which an upload may use. The staging directory is in a
 * tmpfs. A firmware must fit on the program filesystem too, where the
 * supervisor keeps a reserve; the smaller space counts.
 *
 * @param[in] kind  Kind of the upload
 *
 * @return Free space in byte, 0 if unknown.
 */
static uint64_t getFreeSpace(UploadStager::Kind kind)
{
    uint64_t freeSpace = 0U;

    if (false == LinuxFileOps::getFreeSpace(STAGING_FILESYSTEM, freeSpace))
    {
        freeSpace = 0U;
    }

    if (UploadStager::KIND_FIRMWARE == kind)
    {
        uint64_t dataFree = 0U;

        if (false == LinuxFileOps::getFreeSpace(PROGRAM_FILESYSTEM, dataFree))
        {
            freeSpace = 0U;
        }
        else if (DATA_FREE_RESERVE >= dataFree)
        {
            freeSpace = 0U;
        }
        else if ((dataFree - DATA_FREE_RESERVE) < freeSpace)
        {
            freeSpace = dataFree - DATA_FREE_RESERVE;
        }
        else
        {
            /* The staging space is the smaller one. */
        }
    }

    return freeSpace;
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
