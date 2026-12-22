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
 * @file   JobPolicy.h
 * @brief  Decisions of the device jobs: lock and acknowledge
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef JOB_POLICY_H
#define JOB_POLICY_H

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

/** Decision about the job lock. */
enum class LockDecision
{
    Take,         /**< No lock exists, take it. */
    Busy,         /**< A running job holds the lock. */
    TakeOverStale /**< The holder is gone, take the lock over. */
};

/**
 * Decisions of the device jobs. It contains no I/O.
 */
class JobPolicy
{
public:

    /** Ack token: the owner pulled the backup, the content is the SHA-256 of it. */
    static constexpr const char* ACK_BACKUP_PULLED  = "backup-pulled";

    /** Ack token: the owner pushed the package. */
    static constexpr const char* ACK_PACKAGE_PUSHED = "package-pushed";

    /** Ack token: the owner pushed the backup. */
    static constexpr const char* ACK_BACKUP_PUSHED  = "backup-pushed";

    /** Time in milliseconds, a job waits for an ack. */
    static constexpr uint32_t ACK_TIMEOUT_MS        = 600000U;

    /**
     * Decide, what to do with the job lock.
     *
     * @param[in] lockExists    Does the lock file exist?
     * @param[in] pid           Process id stored in the lock file
     * @param[in] pidAlive      Does the process with this pid run?
     *
     * @return Decision
     */
    static LockDecision decideLock(bool lockExists, int32_t pid, bool pidAlive);

    /**
     * Is an ack valid? Only the token backup-pulled carries a content, the
     * SHA-256 of the backup, which is compared trimmed and case insensitive.
     *
     * @param[in] token             Token (name of the ack file)
     * @param[in] content           Content of the ack file
     * @param[in] expectedSha256    SHA-256 expected for backup-pulled
     *
     * @return If valid, it returns true otherwise false.
     */
    static bool isAckValid(const std::string& token, const std::string& content, const std::string& expectedSha256);

    /**
     * Did the wait for an ack time out? Safe against the wrap of the millisecond counter.
     *
     * @param[in] waitStartMs   Start of the wait in milliseconds
     * @param[in] nowMs         Current time in milliseconds
     *
     * @return If timed out, it returns true otherwise false.
     */
    static bool isAckTimedOut(uint32_t waitStartMs, uint32_t nowMs);

    /**
     * Free space in byte, which the push of Pixelix into /data needs. The
     * steps run one after the other and each replaces existing content, so
     * the largest step with its reserve decides: program and supervisor with
     * PROGRAM_DATA_RESERVE, the data archive with ARCHIVE_DATA_RESERVE.
     *
     * @param[in] programBytes      Size of the program in byte
     * @param[in] supervisorBytes   Size of the supervisor in byte
     * @param[in] archiveBytes      Size of the data archive in byte
     *
     * @return Needed free space in byte
     */
    static uint64_t pushNeededBytes(uint64_t programBytes, uint64_t supervisorBytes, uint64_t archiveBytes);

    /**
     * Which boot attempt counter shall a job write back before it starts the
     * services again? The restart of the services is no boot attempt. The
     * bootstrap adds 1 when zkswe starts, so one less than before the job,
     * at least 0, is written. After the start the counter ends at its value
     * from before the job (at 1 if it was 0, reset by the healthy mark).
     * Nothing is written, if the job reset the counter itself.
     *
     * @param[in] savedAttempts     Counter read before the services stopped, negative if there was none or it was invalid
     * @param[in] isResetByJob      Did the job reset the counter itself?
     *
     * @return Counter to write back, or -1 if nothing shall be written
     */
    static int32_t attemptsToRestore(int32_t savedAttempts, bool isResetByJob);

private:

    JobPolicy();
    ~JobPolicy();
    JobPolicy(const JobPolicy& policy);
    JobPolicy& operator=(const JobPolicy& policy);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* JOB_POLICY_H */

/** @} */
