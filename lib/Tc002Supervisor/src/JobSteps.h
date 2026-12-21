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
 * @file   JobSteps.h
 * @brief  Steps of the device jobs: read, check and push
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef JOB_STEPS_H
#define JOB_STEPS_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <string>
#include <JobSequence.h>
#include <JobStatus.h>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * The steps of the device jobs, which read, check and change the device.
 * A failing step marks the status as failed with an error code and message;
 * JobRunner writes the status and runs the failure path.
 */
class JobSteps
{
public:

    /**
     * Constructs the steps of a job.
     *
     * @param[in]      request  Job request, must outlive the steps
     * @param[in, out] status   Status of the job, must outlive the steps
     */
    JobSteps(const JobRequest& request, JobStatus& status) :
        m_request(request),
        m_status(status),
        m_mtdChar(),
        m_mtdBlock()
    {
    }

    /**
     * Destroys the steps.
     */
    ~JobSteps();

    /**
     * Check the inputs and the device.
     *
     * @return If successful, it returns true otherwise false.
     */
    bool checkInput();

    /**
     * Stop the services and remove the program copy of the run script.
     *
     * @return If successful, it returns true otherwise false.
     */
    bool stopServices();

    /**
     * Read res into the job directory (two reads compared).
     *
     * @return If successful, it returns true otherwise false.
     */
    bool readRes();

    /**
     * Check the backup (squashfs, listing, EasyUI.cfg), set checksum and
     * pristine in the status and write the side file.
     *
     * @return If successful, it returns true otherwise false.
     */
    bool checkBackup();

    /**
     * Remove the backup and its side file from the job directory.
     */
    void removeBackup();

    /**
     * Put program, supervisor and data archive of the package into the work
     * directory, remove the web update state and reset the boot counter.
     *
     * @return If successful, it returns true otherwise false.
     */
    bool pushPixelix();

    /**
     * Start the stopped services again.
     *
     * @return If successful, it returns true otherwise false.
     */
    bool startServices();

    /**
     * Remove the working files of the job (backup, listing, package).
     */
    void removeWorkFiles();

    /**
     * Mark the job as failed in the status (written at the end of the job).
     *
     * @param[in] error     Error code
     * @param[in] message   One English line
     */
    void fail(const char* error, const std::string& message);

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

private:

    /** Maximum run time of the listing of res in ms. */
    static constexpr uint32_t LISTING_TIMEOUT_MS = 120000U;

    const JobRequest&         m_request;  /**< Job request */
    JobStatus&                m_status;   /**< Status of the job */
    std::string               m_mtdChar;  /**< MTD character device of res */
    std::string               m_mtdBlock; /**< MTD block device of res */

    /**
     * Compute the SHA-256 of the backup and check its superblock.
     *
     * @param[out] isSquashfs   Does the backup hold a squashfs?
     *
     * @return If the backup could be read, it returns true otherwise false.
     */
    bool hashBackup(bool& isSquashfs);

    /**
     * List res with unsquashfs.
     *
     * @param[out] listing  Output of unsquashfs -lln
     *
     * @return If successful, it returns true otherwise false.
     */
    bool listRes(std::string& listing);

    /**
     * Copy a file of the package into bin/ of the work directory (copy to
     * \<name\>.new, rename).
     *
     * @param[in] name  File name
     *
     * @return If successful, it returns true otherwise false.
     */
    bool installFile(const char* name);

    /**
     * Get the path of a file of the package.
     *
     * @param[in] name  File name
     *
     * @return Path
     */
    std::string packagePath(const char* name) const;

    JobSteps();
    JobSteps(const JobSteps& steps);
    JobSteps& operator=(const JobSteps& steps);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* JOB_STEPS_H */

/** @} */
