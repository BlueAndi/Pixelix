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
 * @file   DataMerger.cpp
 * @brief  Merges an uploaded filesystem archive into the work directory
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "DataMerger.h"
#include "ManifestKeys.h"

#include <string.h>
#include <ProtectedPath.h>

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

/** Name of the manifest entry in the archive. */
static const char* const MANIFEST_NAME = "data.manifest";

/** Suffix of temporary files. */
static const char* const TMP_SUFFIX    = ".tmp";

/** Prefix of the filesystem content entries in the archive. */
static const char* const DATA_PREFIX   = "data/";

/******************************************************************************
 * Public Methods
 *****************************************************************************/

DataMerger::DataMerger(IFileOps& ops, const std::string& workDir) :
    ITarSink(),
    m_ops(ops),
    m_workDir(workDir),
    m_oldKeys(),
    m_manifest(),
    m_hasManifest(false),
    m_isManifestOpen(false),
    m_isFileOpen(false),
    m_tmpPath(),
    m_finalPath()
{
}

bool DataMerger::begin()
{
    std::string       text;
    const std::string manifestPath = m_workDir + "/" + MANIFEST_NAME;

    m_oldKeys.clear();
    m_manifest.clear();
    m_hasManifest    = false;
    m_isManifestOpen = false;
    m_isFileOpen     = false;

    /* A missing or invalid manifest means there are no old keys. */
    if (true == m_ops.readText(manifestPath, text))
    {
        if (false == ManifestKeys::parse(text.c_str(), text.size(), m_oldKeys))
        {
            m_oldKeys.clear();
        }
    }

    return m_ops.remove(manifestPath);
}

bool DataMerger::finish()
{
    bool                     isOk = ((true == m_hasManifest) && (false == m_isFileOpen) && (false == m_isManifestOpen));
    std::vector<std::string> newKeys;

    if ((true == isOk) && (false == ManifestKeys::parse(m_manifest.c_str(), m_manifest.size(), newKeys)))
    {
        isOk = false;
    }

    for (size_t idx = 0U; (true == isOk) && (idx < m_oldKeys.size()); ++idx)
    {
        const std::string& key     = m_oldKeys[idx];
        bool               isStale = true;

        for (size_t n = 0U; (true == isStale) && (n < newKeys.size()); ++n)
        {
            if (key == newKeys[n])
            {
                isStale = false;
            }
        }

        /* Keys are untrusted, an invalid one is skipped. */
        if ((true == isStale) && (true == isValidKey(key)))
        {
            isOk = m_ops.remove(m_workDir + "/data/" + key);
        }
    }

    if (true == isOk)
    {
        isOk = writeFile(m_workDir + "/" + MANIFEST_NAME, reinterpret_cast<const uint8_t*>(m_manifest.data()), m_manifest.size());
    }

    return isOk;
}

bool DataMerger::onDirectory(const std::string& path)
{
    return m_ops.makeDirs(m_workDir + "/" + path);
}

bool DataMerger::onFileBegin(const std::string& path, uint32_t size)
{
    bool isOk        = true;

    m_isManifestOpen = (MANIFEST_NAME == path);

    if (true == m_isManifestOpen)
    {
        m_manifest.clear();
        m_hasManifest = false;

        if (size > MAX_MANIFEST_SIZE)
        {
            isOk = false;
        }
    }
    /* The TLS credentials are generated on the device, an archive must never replace them. */
    else if ((0U == path.compare(0U, strlen(DATA_PREFIX), DATA_PREFIX)) &&
             (true == ProtectedPath::isProtected(path.c_str() + strlen(DATA_PREFIX))))
    {
        isOk = false;
    }
    else
    {
        const size_t slash = path.rfind('/');

        m_finalPath        = m_workDir + "/" + path;
        m_tmpPath          = m_finalPath + TMP_SUFFIX;

        if (std::string::npos != slash)
        {
            isOk = m_ops.makeDirs(m_workDir + "/" + path.substr(0U, slash));
        }

        if (true == isOk)
        {
            isOk = m_ops.openWrite(m_tmpPath);
        }

        if (true == isOk)
        {
            m_isFileOpen = true;
        }
    }

    return isOk;
}

bool DataMerger::onFileData(const uint8_t* data, size_t size)
{
    bool isOk = true;

    if (true == m_isManifestOpen)
    {
        if ((m_manifest.size() + size) > MAX_MANIFEST_SIZE)
        {
            isOk = false;
        }
        else
        {
            m_manifest.append(reinterpret_cast<const char*>(data), size);
        }
    }
    else if (0U < size)
    {
        isOk = m_ops.write(data, size);
    }
    else
    {
        /* Nothing to write. */
    }

    return isOk;
}

bool DataMerger::onFileEnd()
{
    bool isOk = true;

    if (true == m_isManifestOpen)
    {
        m_hasManifest    = true;
        m_isManifestOpen = false;
    }
    else
    {
        m_isFileOpen = false;
        isOk         = m_ops.closeWrite();

        if (true == isOk)
        {
            isOk = m_ops.rename(m_tmpPath, m_finalPath);
        }
    }

    return isOk;
}

void DataMerger::abort()
{
    if (true == m_isFileOpen)
    {
        m_isFileOpen = false;
        (void)m_ops.closeWrite();
        (void)m_ops.remove(m_tmpPath);
    }

    m_isManifestOpen = false;
    m_hasManifest    = false;
    m_manifest.clear();
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

bool DataMerger::writeFile(const std::string& path, const uint8_t* data, size_t size)
{
    const std::string tmpPath = path + TMP_SUFFIX;
    bool              isOk    = m_ops.openWrite(tmpPath);

    if ((true == isOk) && (0U < size))
    {
        isOk = m_ops.write(data, size);
    }

    if (true == isOk)
    {
        isOk = m_ops.closeWrite();
    }

    if (true == isOk)
    {
        isOk = m_ops.rename(tmpPath, path);
    }

    return isOk;
}

bool DataMerger::isValidKey(const std::string& key)
{
    bool   isValid   = ((false == key.empty()) && ('/' != key[0U]));
    size_t compStart = 0U;

    for (size_t pos = 0U; (true == isValid) && (pos <= key.size()); ++pos)
    {
        const bool isEnd = (key.size() == pos);

        if ((false == isEnd) && ((0x20U > static_cast<uint8_t>(key[pos])) || ('\\' == key[pos])))
        {
            isValid = false;
        }
        else if ((true == isEnd) || ('/' == key[pos]))
        {
            const std::string comp = key.substr(compStart, pos - compStart);

            if ((true == comp.empty()) || ("." == comp) || (".." == comp))
            {
                isValid = false;
            }

            compStart = pos + 1U;
        }
        else
        {
            /* Regular character. */
        }
    }

    /* The TLS credentials are not part of any archive, they are never removed. */
    if ((true == isValid) &&
        (true == ProtectedPath::isProtected(key.c_str())))
    {
        isValid = false;
    }

    return isValid;
}

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/
