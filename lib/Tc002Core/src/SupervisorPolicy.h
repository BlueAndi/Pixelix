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
 * @file   SupervisorPolicy.h
 * @brief  Restart and rollback policy of the supervisor
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef SUPERVISOR_POLICY_H
#define SUPERVISOR_POLICY_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Decides how the supervisor handles the end of the Pixelix process. It contains no
 * I/O and no clock, the caller provides the time in milliseconds (wrap-safe unsigned).
 *
 * A pending update which never gets healthy within HEALTHY_MS and fails
 * MAX_FAILED_STARTS times is rolled back, if a previous version exists.
 * A failed start is a crash (exit code not 0 or a signal) or, while the update
 * is pending, an exit with code 0 within PENDING_QUICK_EXIT_MS after the start.
 * Independent of a pending update, an exit with code 0 within QUICK_EXIT_MS
 * after the start is restarted after QUICK_EXIT_BACKOFF_MS instead of at once,
 * so a program which exits at once does not loop without a pause. Neither
 * changes the crash back-off sequence.
 */
class SupervisorPolicy
{
public:

    /** Uptime after which a start is considered healthy in milliseconds. */
    static constexpr uint32_t HEALTHY_MS            = 60000U;

    /** Number of failed starts of a pending update until the rollback. */
    static constexpr uint32_t MAX_FAILED_STARTS     = 3U;

    /** Maximum restart back-off in milliseconds. */
    static constexpr uint32_t BACKOFF_MAX_MS        = 30000U;

    /** Uptime in milliseconds, below which an exit with code 0 of a pending update counts as failed start. */
    static constexpr uint32_t PENDING_QUICK_EXIT_MS = 10000U;

    /** Uptime in milliseconds, below which an exit with code 0 is restarted after a back-off. */
    static constexpr uint32_t QUICK_EXIT_MS         = 1000U;

    /** Back-off in milliseconds after an exit with code 0 within QUICK_EXIT_MS. */
    static constexpr uint32_t QUICK_EXIT_BACKOFF_MS = 1000U;

    /** Decision after the process ended. */
    enum Decision
    {
        DECISION_RESTART_NOW = 0,       /**< Restart immediately. */
        DECISION_RESTART_AFTER_BACKOFF, /**< Restart after the returned back-off. */
        DECISION_ROLLBACK               /**< Roll back to the previous version and restart. */
    };

    /**
     * Constructs the policy without a pending update.
     */
    SupervisorPolicy();

    /**
     * Destroys the policy.
     */
    ~SupervisorPolicy()
    {
    }

    /**
     * Initialize the policy.
     *
     * @param[in] isUpdatePending   Is there an update which was not yet healthy?
     * @param[in] hasPrevious       Is there a previous version to roll back to?
     */
    void begin(bool isUpdatePending, bool hasPrevious);

    /**
     * The process was started.
     *
     * @param[in] nowMs Current time in milliseconds
     */
    void onStarted(uint32_t nowMs);

    /**
     * Check whether the running process reached the healthy uptime. It returns true
     * exactly once per start. Then the pending update is cleared and the failed
     * count and the back-off are reset. It is only true while the process runs
     * (between onStarted() and onExit()). The caller must poll it regularly while the
     * program runs.
     *
     * @param[in] nowMs Current time in milliseconds
     *
     * @return If it just became healthy, it returns true otherwise false.
     */
    bool checkHealthy(uint32_t nowMs);

    /**
     * The process ended. A crash is restarted after the crash back-off (or rolled
     * back, see the class description). An exit with code 0 is restarted at once,
     * unless it happened within QUICK_EXIT_MS after the start (back-off of
     * QUICK_EXIT_BACKOFF_MS); while an update is pending, an exit with code 0
     * within PENDING_QUICK_EXIT_MS counts as failed start and may lead to the rollback.
     *
     * @param[in]  isExitCodeZero   Did the process exit with code 0 (regular restart)?
     * @param[in]  nowMs            Current time in milliseconds
     * @param[out] backoffMs        Delay before the restart, only set for DECISION_RESTART_AFTER_BACKOFF
     *
     * @return Decision
     */
    Decision onExit(bool isExitCodeZero, uint32_t nowMs, uint32_t& backoffMs);

    /**
     * The rollback was done. The pending state and the failed count are cleared.
     */
    void onRolledBack();

    /**
     * Is there an update which was not yet healthy?
     *
     * @return If pending, it returns true otherwise false.
     */
    bool isUpdatePending() const
    {
        return m_isUpdatePending;
    }

private:

    /** Initial back-off in milliseconds. */
    static constexpr uint32_t BACKOFF_INITIAL_MS = 1000U;

    bool                      m_isUpdatePending; /**< Is there an update which was not yet healthy? */
    bool                      m_hasPrevious;     /**< Is there a previous version? */
    bool                      m_isRunning;       /**< Is the process running? */
    bool                      m_isHealthy;       /**< Was the current start already reported healthy? */
    uint32_t                  m_failedStarts;    /**< Number of failed starts of the pending update */
    uint32_t                  m_backoffMs;       /**< Back-off of the next crash */
    uint32_t                  m_startMs;         /**< Time of the last start */

    /**
     * Count a failed start of a pending update and check for the rollback.
     *
     * @return If the rollback is due, it returns true otherwise false.
     */
    bool countFailedStart();

    SupervisorPolicy(const SupervisorPolicy& policy);
    SupervisorPolicy& operator=(const SupervisorPolicy& policy);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* SUPERVISOR_POLICY_H */

/** @} */
