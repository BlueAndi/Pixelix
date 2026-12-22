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
 * @file   JobStatus.cpp
 * @brief  Status file of a device job
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "JobStatus.h"

#include <stddef.h>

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

static std::string jobStatusLine(const char* key, const std::string& value);
static uint32_t    jobStatusParseNumber(const std::string& value);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/******************************************************************************
 * Public Methods
 *****************************************************************************/

std::string JobStatus::serialize() const
{
    std::string text;

    text += jobStatusLine("job", job);
    text += jobStatusLine("state", state);
    text += jobStatusLine("step", step);
    text += jobStatusLine("wait", wait);
    text += jobStatusLine("progress", std::to_string(progress));
    text += jobStatusLine("error", error);
    text += jobStatusLine("message", message);
    text += jobStatusLine("flash", flash);
    text += jobStatusLine("sha256", sha256);
    text += jobStatusLine("mac", mac);
    text += jobStatusLine("pristine", (true == pristine) ? "1" : "0");
    text += jobStatusLine("size", std::to_string(size));

    return text;
}

bool JobStatus::parse(const std::string& text, JobStatus& out)
{
    size_t pos = 0U;

    out        = JobStatus();

    while (text.size() > pos)
    {
        size_t      end  = text.find('\n', pos);
        std::string line = text.substr(pos, (std::string::npos == end) ? std::string::npos : (end - pos));
        size_t      sep  = line.find('=');

        pos              = (std::string::npos == end) ? text.size() : (end + 1U);

        if ((false == line.empty()) && ('\r' == line[line.size() - 1U]))
        {
            line.erase(line.size() - 1U);
            sep = line.find('=');
        }

        if ((std::string::npos != sep) && (0U < sep))
        {
            const std::string key   = line.substr(0U, sep);
            const std::string value = line.substr(sep + 1U);

            if ("job" == key)
            {
                out.job = value;
            }
            else if ("state" == key)
            {
                out.state = value;
            }
            else if ("step" == key)
            {
                out.step = value;
            }
            else if ("wait" == key)
            {
                out.wait = value;
            }
            else if ("error" == key)
            {
                out.error = value;
            }
            else if ("message" == key)
            {
                out.message = value;
            }
            else if ("flash" == key)
            {
                out.flash = value;
            }
            else if ("sha256" == key)
            {
                out.sha256 = value;
            }
            else if ("mac" == key)
            {
                out.mac = value;
            }
            else if ("progress" == key)
            {
                out.progress = static_cast<int>(jobStatusParseNumber(value));
            }
            else if ("pristine" == key)
            {
                out.pristine = ("1" == value);
            }
            else if ("size" == key)
            {
                out.size = jobStatusParseNumber(value);
            }
            else
            {
                /* Unknown key, ignored. */
            }
        }
    }

    return true;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Create one status line, line feeds and carriage returns of the value become spaces.
 *
 * @param[in] key   Key
 * @param[in] value Value
 *
 * @return Line with line feed
 */
static std::string jobStatusLine(const char* key, const std::string& value)
{
    std::string line(key);

    line += '=';

    for (size_t idx = 0U; idx < value.size(); ++idx)
    {
        const char ch  = value[idx];

        line          += (('\n' == ch) || ('\r' == ch)) ? ' ' : ch;
    }

    line += '\n';

    return line;
}

/**
 * Parse an unsigned decimal number, an empty text, anything else than digits or a
 * number above UINT32_MAX gives 0.
 *
 * @param[in] value Text
 *
 * @return Number
 */
static uint32_t jobStatusParseNumber(const std::string& value)
{
    uint64_t number  = 0U;
    bool     isValid = (false == value.empty());

    for (size_t idx = 0U; (idx < value.size()) && (true == isValid); ++idx)
    {
        const char ch = value[idx];

        if (('0' <= ch) && ('9' >= ch))
        {
            number = (number * 10U) + static_cast<uint64_t>(ch - '0');

            if (UINT32_MAX < number)
            {
                isValid = false;
            }
        }
        else
        {
            isValid = false;
        }
    }

    return (true == isValid) ? static_cast<uint32_t>(number) : 0U;
}
