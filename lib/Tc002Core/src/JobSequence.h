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
 * @file   JobSequence.h
 * @brief  Step sequences of the device jobs and the status they report
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef JOB_SEQUENCE_H
#define JOB_SEQUENCE_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <string>
#include <vector>

#include "JobStatus.h"

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/** Kind of a device job. */
enum class JobKind
{
    Backup,  /**< Read res and hand it to the client. */
    Install, /**< Back up res, push Pixelix, flash the rebuilt res. */
    Restore, /**< Write a backup back to res. */
    Update   /**< Push program, supervisor and data archive only. */
};

/** Step of a device job. The order is the one of the step names in JobSequence.cpp. */
enum class JobStep
{
    CheckInput,        /**< Check the inputs and the device. */
    StopServices,      /**< Stop the stock app (or Pixelix) and the Bluetooth attach. */
    ReadRes,           /**< Read res into the job directory. */
    CheckBackup,       /**< Check the read res and write its side file. */
    WaitBackupPulled,  /**< Wait until the client pulled the backup. */
    RemoveBackup,      /**< Remove the backup from the job directory. */
    WaitPackagePushed, /**< Wait until the client pushed the package. */
    PushPixelix,       /**< Put program, supervisor and data archive into the work directory. */
    StartServices,     /**< Start the stopped services again. */
    BuildImage,        /**< Build the new res image under the memory watch. */
    CheckImage,        /**< Check the new res image and compare it with res. */
    Flash,             /**< Write res and verify it (skipped for an identical image). */
    CheckMemory,       /**< Check memory and space for the backup of a restore. */
    WaitBackupPushed,  /**< Wait until the client pushed the backup to restore. */
    CheckRestore,      /**< Check checksum, MAC and pristine state of the backup. */
    WipeData,          /**< Remove the work directory of Pixelix (restore --wipe-data). */
    Reboot,            /**< Reboot after the final status was written. */
    Done               /**< The job is complete. */
};

/** What a client does next, decided from the status file alone. */
enum class ClientAction
{
    Poll,        /**< Poll the status again. */
    PullBackup,  /**< Pull the backup and acknowledge it with its SHA-256. */
    PushPackage, /**< Push the package and acknowledge it. */
    PushBackup,  /**< Push the backup and its side file and acknowledge them. */
    Done,        /**< The job is done. */
    Failed       /**< The job failed. */
};

/** Command line of a job. */
struct JobRequest
{
    JobKind     kind;       /**< Kind of the job */
    std::string jobDir;     /**< Job directory, absolute, without trailing slash */
    bool        isDryRun;   /**< install: stop after the image check */
    bool        isForce;    /**< restore: accept a foreign or non-pristine backup */
    bool        isWipeData; /**< restore: remove the work directory of Pixelix */

    /**
     * Constructs a backup request without job directory and options.
     */
    JobRequest() :
        kind(JobKind::Backup),
        jobDir(),
        isDryRun(false),
        isForce(false),
        isWipeData(false)
    {
    }
};

/**
 * Step sequences of the device jobs, the status they report and the view of
 * a client on that status. It contains no I/O.
 */
class JobSequence
{
public:

    /** State: the job runs. */
    static constexpr const char* STATE_RUNNING         = "running";

    /** State: the job is done. */
    static constexpr const char* STATE_DONE            = "done";

    /** State: the job failed. */
    static constexpr const char* STATE_FAILED          = "failed";

    /** Flash state: res was not touched. */
    static constexpr const char* FLASH_NONE            = "none";

    /** Flash state: the write of res started. */
    static constexpr const char* FLASH_STARTED         = "started";

    /** Flash state: res was written and verified. */
    static constexpr const char* FLASH_WRITTEN         = "written";

    /** Error: another job runs. */
    static constexpr const char* ERROR_BUSY            = "busy";

    /** Error: an input file is missing. */
    static constexpr const char* ERROR_INPUT_MISSING   = "input-missing";

    /** Error: not enough free memory. */
    static constexpr const char* ERROR_NO_MEMORY       = "no-memory";

    /** Error: not enough free space on a filesystem. */
    static constexpr const char* ERROR_NO_SPACE        = "no-space";

    /** Error: res holds no squashfs. */
    static constexpr const char* ERROR_NOT_SQUASHFS    = "not-squashfs";

    /** Error: res is neither stock nor a Pixelix installation. */
    static constexpr const char* ERROR_UNKNOWN_RES     = "unknown-res";

    /** Error: the client did not acknowledge in time. */
    static constexpr const char* ERROR_ACK_TIMEOUT     = "ack-timeout";

    /** Error: the acknowledge does not match. */
    static constexpr const char* ERROR_ACK_MISMATCH    = "ack-mismatch";

    /** Error: the image build failed. */
    static constexpr const char* ERROR_BUILD_FAILED    = "build-failed";

    /** Error: the image does not fit into res. */
    static constexpr const char* ERROR_IMAGE_TOO_LARGE = "image-too-large";

    /** Error: the image check failed. */
    static constexpr const char* ERROR_IMAGE_CHECK     = "image-check";

    /** Error: the write of res failed. */
    static constexpr const char* ERROR_FLASH_FAILED    = "flash-failed";

    /** Error: anything else. */
    static constexpr const char* ERROR_INTERNAL        = "internal";

    /** Step name of every waiting step. */
    static constexpr const char* STEP_WAIT_CLIENT      = "wait-client";

    /**
     * Parse the command line of a job: name, job directory, options.
     * backup and update take no option, install takes --dry-run, restore
     * takes --force and --wipe-data. The job directory must be absolute and
     * not the root directory, trailing slashes are removed.
     *
     * @param[in]  args Arguments after "job"
     * @param[out] out  Request, only complete on success
     *
     * @return If the command line is valid, it returns true otherwise false.
     */
    static bool parseRequest(const std::vector<std::string>& args, JobRequest& out);

    /**
     * Get the name of a job, as used on the command line and in the status.
     *
     * @param[in] kind  Kind of the job
     *
     * @return Name
     */
    static const char* jobName(JobKind kind);

    /**
     * Get the first step of a job.
     *
     * @param[in] request   Job request
     *
     * @return First step
     */
    static JobStep firstStep(const JobRequest& request);

    /**
     * Get the step after a successful step. install skips the flash, if the
     * new image is identical to res, a dry run ends after the image check;
     * restore removes the work directory only with --wipe-data.
     *
     * @param[in] request           Job request
     * @param[in] current           Step, which succeeded
     * @param[in] isImageIdentical  Is the new image identical to res? Only used by install.
     *
     * @return Next step, Done at the end
     */
    static JobStep nextStep(const JobRequest& request, JobStep current, bool isImageIdentical);

    /**
     * Get the step after a successful step of a job, whose image is not
     * identical to res (or which builds none).
     *
     * @param[in] request   Job request
     * @param[in] current   Step, which succeeded
     *
     * @return Next step, Done at the end
     */
    static JobStep nextStep(const JobRequest& request, JobStep current)
    {
        return nextStep(request, current, false);
    }

    /**
     * Does a successful job reboot the device after its final status? Only
     * install (not on a dry run) and restore do.
     *
     * @param[in] request   Job request
     *
     * @return If it reboots, it returns true otherwise false.
     */
    static bool isRebootRequired(const JobRequest& request);

    /**
     * Get the machine name of a step, as reported in the status.
     *
     * @param[in] step  Step
     *
     * @return Name, wait-client for every waiting step
     */
    static const char* stepName(JobStep step);

    /**
     * Get the ack token, which a waiting step waits for.
     *
     * @param[in] step  Step
     *
     * @return Token or nullptr, if the step waits for nothing
     */
    static const char* waitToken(JobStep step);

    /**
     * Create the first status of a job: running at its first step, res untouched.
     *
     * @param[in] request   Job request
     *
     * @return Status
     */
    static JobStatus startStatus(const JobRequest& request);

    /**
     * Enter a step: set step and wait token, reset the progress.
     *
     * @param[in, out] status   Status
     * @param[in]      step     Step
     */
    static void enterStep(JobStatus& status, JobStep step);

    /**
     * Mark the job as failed. Step and the results so far are kept.
     *
     * @param[in, out] status   Status
     * @param[in]      error    Error code
     * @param[in]      message  One English line
     */
    static void fail(JobStatus& status, const char* error, const std::string& message);

    /**
     * Mark the start of the write of res, just before the first erase. From
     * now on a failure leaves the services stopped.
     *
     * @param[in, out] status   Status
     */
    static void markFlashStarted(JobStatus& status);

    /**
     * Mark res as written and verified.
     *
     * @param[in, out] status   Status
     */
    static void markFlashWritten(JobStatus& status);

    /**
     * Mark the job as done.
     *
     * @param[in, out] status   Status
     */
    static void finish(JobStatus& status);

    /**
     * Mark a status as failed, which says running, but whose job process is gone.
     *
     * @param[in, out] status       Status read from the status file
     * @param[in]      isJobAlive   Does the job process run?
     */
    static void markEnded(JobStatus& status, bool isJobAlive);

    /**
     * May the services be started again after a failure? Only if res was not
     * touched: after a started flash the client offers the restore, after a
     * written one only the reboot is missing.
     *
     * @param[in] status    Status
     *
     * @return If allowed, it returns true otherwise false.
     */
    static bool isServiceRestartAllowed(const JobStatus& status);

    /**
     * Decide what a client does next. A client, which (re)starts in the middle
     * of a job, needs nothing else than the status file.
     *
     * @param[in] status    Status read from the status file
     *
     * @return Action of the client
     */
    static ClientAction clientAction(const JobStatus& status);

private:

    JobSequence();
    ~JobSequence();
    JobSequence(const JobSequence& sequence);
    JobSequence& operator=(const JobSequence& sequence);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* JOB_SEQUENCE_H */

/** @} */
