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
 * @file   JobRunner.h
 * @brief  Detached device jobs: lock, status file and acknowledges
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef JOB_RUNNER_H
#define JOB_RUNNER_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stddef.h>
#include <stdint.h>
#include <string>
#include <JobSequence.h>
#include <JobStatus.h>

#include "JobSteps.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * Runs a device job detached from the adb shell, which started it. The job
 * holds the lock file \<job-dir\>/lock (its PID), reports its progress in
 * \<job-dir\>/status (written atomically), logs to \<job-dir\>/job.log and
 * waits at the hand-over points for the file \<job-dir\>/ack-\<token\> of
 * the client. The steps themselves are in JobSteps. After a failure it
 * removes its working files and starts the services again, unless res was
 * touched.
 */
class JobRunner
{
public:

    /** Exit code: the job started, the status was printed. */
    static constexpr int EXIT_OK         = 0;

    /** Exit code: the job could not be started, there is no status. */
    static constexpr int EXIT_FAILED     = 1;

    /** Exit code: invalid command line. */
    static constexpr int EXIT_USAGE      = 2;

    /** Exit code: another job runs. */
    static constexpr int EXIT_BUSY       = 3;

    /** Job directory of the clients. */
    static constexpr const char* JOB_DIR = "/tmp/pixelix-job";

    /**
     * Start a job detached (fork, setsid, fork). It returns after the job
     * process wrote the lock and its first status.
     *
     * @param[in] request   Job request
     *
     * @return EXIT_OK, EXIT_BUSY or EXIT_FAILED
     */
    static int start(const JobRequest& request);

    /**
     * Read the status of the last job. A status, which says running, but
     * whose job process is gone, is reported as failed.
     *
     * @param[in]  jobDir   Job directory
     * @param[out] status   Status
     *
     * @return If there is a status file, it returns true otherwise false.
     */
    static bool readStatus(const std::string& jobDir, JobStatus& status);

    /**
     * Print the status of the last job to stdout.
     *
     * @param[in] jobDir    Job directory
     *
     * @return EXIT_OK or EXIT_FAILED, if there is no status
     */
    static int printStatus(const std::string& jobDir);

private:

    /** Time in ms, which the starter waits for the first status of the job. */
    static constexpr uint32_t START_TIMEOUT_MS  = 10000U;

    /** Poll period of an acknowledge in ms. */
    static constexpr uint32_t ACK_POLL_MS       = 500U;

    /** Upper bound of the steps of a job. */
    static constexpr size_t MAX_STEPS           = 32U;

    /** Maximum run time of the reboot command in ms. */
    static constexpr uint32_t REBOOT_TIMEOUT_MS = 10000U;

    /**
     * Time in ms between the final status and the reboot. The clients poll the status once per second and must read it,
     * because the reboot loses the status file in /tmp.
     */
    static constexpr uint32_t REBOOT_DELAY_MS   = 3000U;

    JobRequest                m_request;     /**< Job request */
    JobStatus                 m_status;      /**< Status of the job */
    JobSteps                  m_steps;       /**< Steps, they use request and status */
    bool                      m_isRebootDue; /**< Reboot after the final status? */

    /**
     * Constructs the runner of a job.
     *
     * @param[in] request   Job request
     */
    explicit JobRunner(const JobRequest& request);

    /**
     * Destroys the runner.
     */
    ~JobRunner();

    /**
     * Run the job in the detached process.
     *
     * @param[in] readyFd   Pipe to the starter, it gets one byte after the first status
     */
    void run(int readyFd);

    /**
     * Run one step.
     *
     * @param[in] step  Step
     *
     * @return If the step succeeded, it returns true otherwise false (the status says why).
     */
    bool executeStep(JobStep step);

    /**
     * Wait for the acknowledge of a waiting step.
     *
     * @param[in] step  Waiting step
     *
     * @return If a valid acknowledge arrived in time, it returns true otherwise false.
     */
    bool waitAck(JobStep step);

    /**
     * Write res: mark the flash as started and write the status before the
     * first erase, then write and verify res and mark it as written.
     *
     * @return If res is written and verified, it returns true otherwise false.
     */
    bool flash();

    /**
     * Reboot the device with the reboot command, after the final status was
     * written. If the command fails, the status message asks for a power-cycle.
     */
    void reboot();

    /**
     * Mark the job as failed in the status (written at the end of the job).
     *
     * @param[in] error     Error code
     * @param[in] message   One English line
     */
    void fail(const char* error, const std::string& message);

    /**
     * Write the status file atomically.
     *
     * @return If successful, it returns true otherwise false.
     */
    bool writeStatus();

    /**
     * Get the path of a file in the job directory.
     *
     * @param[in] name  File name
     *
     * @return Path
     */
    std::string jobPath(const std::string& name) const
    {
        return m_request.jobDir + "/" + name;
    }

    /**
     * Take the lock for the starter process.
     *
     * @param[in]  jobDir   Job directory
     * @param[out] exitCode EXIT_BUSY or EXIT_FAILED, if the lock was not taken
     *
     * @return If taken, it returns true otherwise false.
     */
    static bool takeLock(const std::string& jobDir, int& exitCode);

    /**
     * Read the PID of the lock file.
     *
     * @param[in]  jobDir   Job directory
     * @param[out] pid      PID, 0 if the content is invalid
     *
     * @return If the lock file exists, it returns true otherwise false.
     */
    static bool readLockPid(const std::string& jobDir, int32_t& pid);

    /**
     * Does a process run?
     *
     * @param[in] pid   PID
     *
     * @return If it runs, it returns true otherwise false.
     */
    static bool isProcessAlive(int32_t pid);

    /**
     * Remove the status, the acknowledges and the working files of a finished
     * or killed job.
     *
     * @param[in] jobDir    Job directory
     */
    static void removeOldFiles(const std::string& jobDir);

    /**
     * Fork twice, run the job in the grandchild and wait for its first status.
     *
     * @param[in] request   Job request
     *
     * @return EXIT_OK or EXIT_FAILED
     */
    static int detach(const JobRequest& request);

    /**
     * Detach the standard file descriptors and the working directory of the
     * job process: stdin from /dev/null, stdout and stderr to job.log, every
     * other descriptor closed.
     *
     * @param[in] jobDir    Job directory
     * @param[in] keepFd    Descriptor, which stays open
     */
    static void detachIo(const std::string& jobDir, int keepFd);

    JobRunner();
    JobRunner(const JobRunner& runner);
    JobRunner& operator=(const JobRunner& runner);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* JOB_RUNNER_H */

/** @} */
