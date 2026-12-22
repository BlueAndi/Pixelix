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
 * @file   MemWatchPolicy.h
 * @brief  Decisions of the memory watch of the supervisor
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef MEM_WATCH_POLICY_H
#define MEM_WATCH_POLICY_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stddef.h>
#include <stdint.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Decides, whether the memory watch ("supervisor memwatch <limit-KiB> -- <command>")
 * kills its child, and creates its summary line and its exit code. It contains
 * no I/O, the caller samples MemAvailable every SAMPLE_PERIOD_MS while the child
 * runs and kills the child, if onSample() asks for it.
 *
 * The summary line is "memwatch: min-available-kib=\<n\> killed=\<0|1\> exit=\<r\>",
 * \<n\> is the lowest MemAvailable in KiB (-1 if no sample could be read), \<r\> the
 * result of the child: its exit code or the negative number of the signal, which
 * ended it.
 *
 * Exit codes of the watch: the exit code of the child, if it was not killed by
 * the watch (128 + signal number, if a signal ended it); EXIT_CODE_KILLED, if the
 * watch killed it; EXIT_CODE_FORK_FAILED or EXIT_CODE_EXEC_FAILED, if it could not
 * be started. Only the summary line tells reliably, whether the watch killed the
 * child, because the child may use these exit codes too.
 */
class MemWatchPolicy
{
public:

    /** Distance of the memory samples in milliseconds. */
    static constexpr uint32_t SAMPLE_PERIOD_MS = 500U;

    /** Exit code: the watch killed the child. */
    static constexpr int EXIT_CODE_KILLED      = 125;

    /** Exit code: the child could not be created (e.g. out of memory). */
    static constexpr int EXIT_CODE_FORK_FAILED = 126;

    /** Exit code: the command could not be executed (e.g. missing or invalid). */
    static constexpr int EXIT_CODE_EXEC_FAILED = 127;

    /** Highest accepted limit in KiB (1 GiB). */
    static constexpr uint64_t MAX_LIMIT_KIB    = 1048576U;

    /** Size of a buffer, which takes every summary line including line feed and string termination. */
    static constexpr size_t SUMMARY_SIZE       = 96U;

    /**
     * Constructs the policy.
     *
     * @param[in] limitKib  Lowest allowed MemAvailable in KiB
     */
    explicit MemWatchPolicy(uint64_t limitKib);

    /**
     * Destroys the policy.
     */
    ~MemWatchPolicy()
    {
    }

    /**
     * Process one sample of MemAvailable. A sample, which could not be read,
     * or a value below the limit requests the kill of the child.
     *
     * @param[in] isValid       Could MemAvailable be read?
     * @param[in] availableKib  MemAvailable in KiB, only used if valid
     *
     * @return If the child shall be killed now, it returns true otherwise false.
     */
    bool onSample(bool isValid, uint64_t availableKib);

    /**
     * Did the policy request the kill of the child?
     *
     * @return If killed, it returns true otherwise false.
     */
    bool isKilled() const
    {
        return m_isKilled;
    }

    /**
     * Was at least one sample valid?
     *
     * @return If a sample was valid, it returns true otherwise false.
     */
    bool hasMinAvailable() const
    {
        return m_hasMin;
    }

    /**
     * Get the lowest valid MemAvailable.
     *
     * @return Lowest MemAvailable in KiB, 0 if no sample was valid.
     */
    uint64_t getMinAvailableKib() const
    {
        return m_minKib;
    }

    /**
     * Get the exit code of the watch.
     *
     * @param[in] childResult   Exit code of the child (>= 0) or the negative signal number, which ended it
     *
     * @return Exit code (0 - 255)
     */
    int getExitCode(int childResult) const;

    /**
     * Write the summary line (with line feed) into a buffer.
     *
     * @param[out] buffer       Buffer, at least SUMMARY_SIZE bytes for every line to fit
     * @param[in]  size         Size of the buffer in bytes
     * @param[in]  childResult  Exit code of the child (>= 0) or the negative signal number, which ended it
     *
     * @return Length of the line without string termination, 0 if the buffer is missing or too small.
     */
    size_t formatSummary(char* buffer, size_t size, int childResult) const;

    /**
     * Parse the limit argument: decimal digits only, 1 to MAX_LIMIT_KIB.
     *
     * @param[in]  text     Zero terminated argument, may be nullptr
     * @param[out] limitKib Limit in KiB, only written on success
     *
     * @return If the argument is valid, it returns true otherwise false.
     */
    static bool parseLimitKib(const char* text, uint64_t& limitKib);

private:

    /** Exit code, which a shell reports for the end by a signal, is this base plus the signal number. */
    static constexpr int EXIT_CODE_SIGNAL_BASE = 128;

    /** Highest exit code. */
    static constexpr int EXIT_CODE_MAX         = 255;

    uint64_t             m_limitKib; /**< Lowest allowed MemAvailable in KiB */
    uint64_t             m_minKib;   /**< Lowest valid MemAvailable in KiB */
    bool                 m_hasMin;   /**< Was at least one sample valid? */
    bool                 m_isKilled; /**< Did the policy request the kill? */

    MemWatchPolicy(const MemWatchPolicy& policy);
    MemWatchPolicy& operator=(const MemWatchPolicy& policy);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* MEM_WATCH_POLICY_H */

/** @} */
