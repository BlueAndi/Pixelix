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
 * @brief  Steps of the device jobs: read, check, build, push and flash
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
#include <map>
#include <string>
#include <JobSequence.h>
#include <JobStatus.h>
#include <ResRules.h>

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
        m_mtdBlock(),
        m_resEntries(),
        m_cfgText(),
        m_resInfo(),
        m_isImageIdentical(false),
        m_savedAttempts(-1),
        m_isCounterReset(false)
    {
    }

    /**
     * Destroys the steps.
     */
    ~JobSteps();

    /**
     * Check the inputs and the device: update checks the package; backup,
     * install and restore read the MAC of wlan0, check the pushed tools and
     * find the MTD devices of res.
     *
     * @return If successful, it returns true otherwise false.
     */
    bool checkInput();

    /**
     * Stop the services (install also the build services, restore the
     * restore services) and remove the program copy of the run script.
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
     * pristine in the status and write the side file. The listing,
     * EasyUI.cfg and the superblock are kept for the image build.
     *
     * @return If successful, it returns true otherwise false.
     */
    bool checkBackup();

    /**
     * Remove the backup and its side file from the job directory.
     */
    void removeBackup();

    /**
     * Build the new res image (install).
     *
     * @return If successful, it returns true otherwise false.
     */
    bool buildImage();

    /**
     * Check the new res image and decide, whether it is identical to res
     * (install). A dry run writes the listing into the job log.
     *
     * @return If the image is fine, it returns true otherwise false.
     */
    bool checkImage();

    /**
     * Put program, supervisor and data archive of the package into the work
     * directory, remove the web update state and reset the boot counter.
     *
     * @return If successful, it returns true otherwise false.
     */
    bool pushPixelix();

    /**
     * Check memory and space in the RAM disk for the backup of a restore.
     *
     * @return If enough, it returns true otherwise false.
     */
    bool checkMemory();

    /**
     * Check the pushed backup of a restore: checksum (never overridable),
     * superblock and size, MAC and pristine state (overridable by --force).
     *
     * @return If it may be restored, it returns true otherwise false.
     */
    bool checkRestore();

    /**
     * Write res: the new image (install) or the backup (restore). The write
     * erases, writes, reads back and compares. SIGTERM, SIGINT, SIGQUIT and
     * SIGHUP are blocked meanwhile, a running flash is never interrupted.
     * The caller marks the flash as started before.
     *
     * @return If res is written and verified, it returns true otherwise false.
     */
    bool flash();

    /**
     * Remove the work directory of Pixelix (restore --wipe-data).
     *
     * @return If successful, it returns true otherwise false.
     */
    bool wipeData();

    /**
     * Start the stopped services again.
     *
     * @return If successful, it returns true otherwise false.
     */
    bool startServices();

    /**
     * Write the boot attempt counter back as one less than before the job,
     * at least 0, unless the job reset it itself. The bootstrap adds one when
     * the services start again, so the counter ends at its value from before
     * the job (at 1 if it was 0, reset by the healthy mark). The restart of the services is no boot attempt, so
     * every path which starts them again after a job calls this before. A
     * failure is logged only.
     */
    void restoreBootAttempts();

    /**
     * Is the new image identical to res? Valid after checkImage().
     *
     * @return If identical, it returns true otherwise false.
     */
    bool isImageIdentical() const
    {
        return m_isImageIdentical;
    }

    /**
     * Remove the working files of the job (backup, listing, package, staged
     * files, new image).
     */
    void removeWorkFiles() const
    {
        removeWorkFiles(m_request.jobDir);
    }

    /**
     * Remove the working files of a job, also the leftovers of a killed one.
     * The pushed tools stay.
     *
     * @param[in] jobDir    Job directory
     */
    static void removeWorkFiles(const std::string& jobDir);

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

    const JobRequest&                   m_request;          /**< Job request */
    JobStatus&                          m_status;           /**< Status of the job */
    std::string                         m_mtdChar;          /**< MTD character device of res */
    std::string                         m_mtdBlock;         /**< MTD block device of res */
    std::map<std::string, ListingEntry> m_resEntries;       /**< Listing of the current res */
    std::string                         m_cfgText;          /**< EasyUI.cfg of the current res */
    SquashfsInfo                        m_resInfo;          /**< Superblock of the current res */
    bool                                m_isImageIdentical; /**< Is the new image identical to res? */
    int32_t                             m_savedAttempts;    /**< Boot attempt counter from before the job, negative if unknown */
    bool                                m_isCounterReset;   /**< Did the job reset the boot attempt counter? */

    /**
     * Remember the boot attempt counter before the services stop.
     */
    void saveBootAttempts();

    /**
     * Check the tools and files, which the client pushed before the start.
     *
     * @return If complete, it returns true otherwise false.
     */
    bool checkTools();

    /**
     * Check, that the package is complete (update).
     *
     * @return If complete, it returns true otherwise false.
     */
    bool checkPackage();

    /**
     * Compute the SHA-256 of the backup into the status and read its superblock.
     *
     * @param[out] isSquashfs   Does the backup hold a squashfs?
     * @param[out] size         Size of the backup in byte
     *
     * @return If the backup could be read, it returns true otherwise false.
     */
    bool hashBackup(bool& isSquashfs, uint64_t& size);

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
     * Write the version files of the installed supervisor and program. Both
     * come from the package of the running supervisor, therefore they get its
     * version. If it has none or the write fails, the files are removed and
     * the versions stay unknown; this is logged only.
     */
    void writeVersions();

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
