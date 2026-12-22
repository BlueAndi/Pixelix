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
 * @file   SupervisorLog.h
 * @brief  Size-limited log of the supervisor
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef SUPERVISOR_LOG_H
#define SUPERVISOR_LOG_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <sys/types.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Log of the supervisor. Every line is prefixed with the uptime and written to
 * stderr and, after open(), to the log file. The log file is truncated, when it
 * exceeds MAX_SIZE. It is used by a single thread only.
 */
class SupervisorLog
{
public:

    /** Size in byte, above which a log file is truncated. */
    static constexpr off_t MAX_SIZE = 256 * 1024;

    /**
     * Open the log file (append, created if missing).
     *
     * @param[in] path  Path of the log file
     *
     * @return If successful, it returns true otherwise false.
     */
    static bool open(const char* path);

    /**
     * Close the log file. Afterwards it logs to stderr only.
     */
    static void close();

    /**
     * Write a log line (printf like format, the line feed is appended).
     *
     * @param[in] format    Format string
     * @param[in] ...       Arguments
     */
    static void write(const char* format, ...) __attribute__((format(printf, 1, 2)));

    /**
     * Truncate a log file, if it exceeds MAX_SIZE. The writers must use O_APPEND,
     * so they continue at the new end of the file.
     *
     * @param[in] fd    File descriptor of the log file, a negative one is ignored
     */
    static void limitSize(int fd);

private:

    SupervisorLog();
    ~SupervisorLog();
    SupervisorLog(const SupervisorLog& log);
    SupervisorLog& operator=(const SupervisorLog& log);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* SUPERVISOR_LOG_H */

/** @} */
