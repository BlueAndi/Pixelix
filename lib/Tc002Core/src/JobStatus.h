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
 * @file   JobStatus.h
 * @brief  Status file of a device job
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef JOB_STATUS_H
#define JOB_STATUS_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <string>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Status of a device job. It is stored as text with one "key=value" line per
 * key: job, state (running|done|failed), step, wait, progress, error, message,
 * flash (none|started|written), sha256, mac, pristine (0|1) and size.
 * A value contains no line feed, serialize() replaces it by a space.
 */
struct JobStatus
{
    std::string job;      /**< Name of the job */
    std::string state;    /**< running, done or failed */
    std::string step;     /**< Current step */
    std::string wait;     /**< Ack token the job waits for, empty if none */
    std::string error;    /**< Error code, empty if none */
    std::string message;  /**< Human readable message, may contain spaces */
    std::string flash;    /**< none, started or written */
    std::string sha256;   /**< SHA-256 of the backup */
    std::string mac;      /**< MAC address of the device */
    int         progress; /**< Progress in percent */
    bool        pristine; /**< Is the device in the delivery state? */
    uint32_t    size;     /**< Size in bytes */

    /**
     * Constructs the status with empty strings, progress 0, not pristine and size 0.
     */
    JobStatus() :
        job(),
        state(),
        step(),
        wait(),
        error(),
        message(),
        flash(),
        sha256(),
        mac(),
        progress(0),
        pristine(false),
        size(0U)
    {
    }

    /**
     * Create the text of the status file.
     *
     * @return Text with one "key=value" line per key
     */
    std::string serialize() const;

    /**
     * Parse the text of a status file. Unknown keys and malformed lines are
     * ignored, missing keys keep their default, a trailing CR is tolerated.
     *
     * @param[in]  text Text of the status file
     * @param[out] out  Parsed status, reset to the defaults first
     *
     * @return If the text was processed, it returns true otherwise false.
     */
    static bool parse(const std::string& text, JobStatus& out);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* JOB_STATUS_H */

/** @} */
