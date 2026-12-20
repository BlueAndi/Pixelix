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
 * @file   Supervisor.h
 * @brief  Supervisor of Pixelix on the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef SUPERVISOR_H
#define SUPERVISOR_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <string>
#include <SupervisorPolicy.h>

#include "ChildProcess.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Starts Pixelix (bin/program in the work directory) as child process,
 * restarts it, applies staged updates, rolls back a firmware update which
 * never became healthy, and starts the stock Ulanzi application if no
 * program can be executed. The decisions are taken by the SupervisorPolicy.
 */
class Supervisor
{
public:

    /**
     * Constructs the supervisor.
     *
     * @param[in] workDir   Work directory of Pixelix without trailing slash
     */
    explicit Supervisor(const std::string& workDir);

    /**
     * Destroys the supervisor.
     */
    ~Supervisor();

    /**
     * Run the supervisor. It returns only after SIGTERM or SIGINT, after
     * Pixelix was stopped.
     */
    void run();

    /**
     * Merge a filesystem archive into the work directory. The archive is
     * validated in a complete pass first and merged only if it is valid.
     *
     * @param[in] tarPath   Path of the archive
     * @param[in] workDir   Work directory without trailing slash
     *
     * @return If the archive was merged, it returns true otherwise false.
     */
    static bool applyDataArchive(const std::string& tarPath, const std::string& workDir);

private:

    /** States of the run loop. */
    enum State
    {
        STATE_RUNNING = 0, /**< Pixelix runs. */
        STATE_WAITING      /**< Waiting for the restart. */
    };

    /** Period of the run loop in ms. */
    static constexpr uint32_t TICK_MS                       = 100U;

    /** Number of USB host checks after the supervisor start. */
    static constexpr size_t USB_CHECK_COUNT                 = 3U;

    /** Times of the USB host checks after the supervisor start in ms. */
    static constexpr uint32_t USB_CHECK_MS[USB_CHECK_COUNT] = { 5000U, 15000U, 30000U };

    /** Time in ms, after which the USB reconnect child is killed. */
    static constexpr uint32_t USB_RECONNECT_TIMEOUT_MS      = 2000U;

    /** Time in ms, which Pixelix gets to terminate before it is killed. */
    static constexpr uint32_t STOP_GRACE_MS                 = 5000U;

    /** Retry period in ms, if no process can be created. */
    static constexpr uint32_t FORK_RETRY_MS                 = 1000U;

    /** Retry period in ms, if not even the Ulanzi application can be started. */
    static constexpr uint32_t FALLBACK_RETRY_MS             = 30000U;

    std::string               m_workDir;          /**< Work directory */
    std::string               m_binDir;           /**< Directory of the programs */
    std::string               m_stateDir;         /**< Directory of the state files */
    SupervisorPolicy          m_policy;           /**< Restart and rollback decisions */
    ChildProcess              m_child;            /**< Pixelix process */
    int                       m_programLogFd;     /**< Log of Pixelix, negative if not open */
    State                     m_state;            /**< State of the run loop */
    uint32_t                  m_restartAtMs;      /**< Time of the next start in STATE_WAITING */
    uint32_t                  m_startMs;          /**< Uptime at the supervisor start in ms */
    size_t                    m_usbCheckIdx;      /**< Index of the next USB host check */
    int                       m_usbChildPid;      /**< USB reconnect child, negative if none */
    uint32_t                  m_usbChildStartMs;  /**< Start time of the USB reconnect child in ms */
    bool                      m_isUsbChildKilled; /**< Was SIGKILL sent to the USB reconnect child? */

    /**
     * Create the directories, open the logs and remove part files of
     * interrupted uploads.
     */
    void setup();

    /**
     * Process one tick of the run loop.
     *
     * @param[in] nowMs Uptime in ms
     */
    void process(uint32_t nowMs);

    /**
     * Check at the USB check times, whether the host lost the USB gadget, and
     * reconnect it in a detached child only then. The child is polled without
     * blocking and killed, if it does not finish in time.
     *
     * @param[in] nowMs Uptime in ms
     */
    void processUsb(uint32_t nowMs);

    /**
     * Apply a staged firmware and a staged filesystem update.
     *
     * @return If a firmware update was put in place, it returns true otherwise false.
     */
    bool applyStagedUpdates();

    /**
     * Put a staged firmware in place: copy, rotate program and program.prev,
     * mark the update as pending. The staged file is deleted in any case.
     *
     * @return If the firmware was put in place, it returns true otherwise false.
     */
    bool applyStagedFirmware();

    /**
     * Rotate a copied firmware in: keep the current program as previous one
     * (unless the current one is a pending update), mark the update as pending
     * and put the new program in place. If the marker cannot be written, the
     * rotation is undone and the update is rejected.
     *
     * @param[in] newPath   Path of the copied new program (bin/program.new)
     *
     * @return If the new program is in place, it returns true otherwise false.
     */
    bool rotateFirmware(const std::string& newPath);

    /**
     * Is a staged firmware acceptable (ARM executable, room on /data)?
     *
     * @param[in] stagedPath    Path of the staged firmware
     *
     * @return If acceptable, it returns true otherwise false.
     */
    bool isStagedFirmwareValid(const std::string& stagedPath) const;

    /**
     * Merge a staged filesystem archive and delete it. It is not merged, if
     * the work directory has not the archive size plus
     * Tc002UpdatePaths::ARCHIVE_DATA_RESERVE free.
     */
    void applyStagedData();

    /**
     * Initialize the policy from the state files.
     */
    void beginPolicy();

    /**
     * Start Pixelix. If it cannot be executed, the previous program is tried and
     * finally the stock Ulanzi application.
     */
    void startProgram();

    /**
     * Start a program file as Pixelix.
     *
     * @param[in] path  Path of the program
     *
     * @return Start result
     */
    ChildProcess::StartResult startFile(const std::string& path);

    /**
     * Handle the end of Pixelix.
     *
     * @param[in] isExitCodeZero    Did Pixelix exit with code 0?
     * @param[in] nowMs             Uptime in ms
     */
    void handleExit(bool isExitCodeZero, uint32_t nowMs);

    /**
     * Pixelix became healthy: reset the boot counter, clear the pending update
     * and signal the running application (again).
     */
    void onHealthy();

    /**
     * Set the property sys.zkapp.state to running (ruling R23). The stock
     * daemon zkdaemon reflashes the res partition and reboots, if the property
     * is not set early in the boot. It is called at the start and at the
     * healthy mark.
     */
    void reportAppRunning();

    /**
     * Roll back to the previous program.
     */
    void rollback();

    /**
     * Wait before the next start.
     *
     * @param[in] nowMs     Uptime in ms
     * @param[in] delayMs   Delay in ms
     */
    void waitForRestart(uint32_t nowMs, uint32_t delayMs);

    /**
     * Get the path of a program file.
     *
     * @param[in] name  File name, e.g. "program"
     *
     * @return Path
     */
    std::string binPath(const char* name) const
    {
        return m_binDir + "/" + name;
    }

    /**
     * Get the path of a state file.
     *
     * @param[in] name  File name, e.g. "boot-attempts"
     *
     * @return Path
     */
    std::string statePath(const char* name) const
    {
        return m_stateDir + "/" + name;
    }

    Supervisor();
    Supervisor(const Supervisor& supervisor);
    Supervisor& operator=(const Supervisor& supervisor);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* SUPERVISOR_H */

/** @} */
