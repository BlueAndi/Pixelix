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
 * @brief  Test the step sequences of the device jobs and the client view of a status.
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <unity.h>
#include <string>
#include <vector>
#include <JobSequence.h>
#include <JobPolicy.h>
#include <JobStatus.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and classes
 *****************************************************************************/

/******************************************************************************
 * Prototypes
 *****************************************************************************/

static std::vector<std::string> walkSteps(const JobRequest& request, bool isImageIdentical = false);
static JobRequest               makeRequest(JobKind kind);

static void                     testBackupSteps();
static void                     testUpdateSteps();
static void                     testStatusSurvivesClientRestart();
static void                     testClientActionPerToken();
static void                     testDeadJobBecomesFailed();
static void                     testStatusHelpers();
static void                     testServiceRestartOnlyBeforeFlash();
static void                     testParseRequest();
static void                     testParseRequestRejects();
static void                     testInstallSteps();
static void                     testInstallDryRunStopsAfterCheck();
static void                     testInstallIdenticalSkipsFlash();
static void                     testRestoreSteps();
static void                     testFailureAfterFlashStartKeepsServicesStopped();

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Upper bound of the steps of a job, protects the walk against a loop. */
static const size_t MAX_STEPS = 32U;

/******************************************************************************
 * External Functions
 *****************************************************************************/

/**
 * Run all job sequence tests (called by the shared test runner).
 */
void runJobSequenceTests()
{
    RUN_TEST(testBackupSteps);
    RUN_TEST(testUpdateSteps);
    RUN_TEST(testStatusSurvivesClientRestart);
    RUN_TEST(testClientActionPerToken);
    RUN_TEST(testDeadJobBecomesFailed);
    RUN_TEST(testStatusHelpers);
    RUN_TEST(testServiceRestartOnlyBeforeFlash);
    RUN_TEST(testParseRequest);
    RUN_TEST(testParseRequestRejects);
    RUN_TEST(testInstallSteps);
    RUN_TEST(testInstallDryRunStopsAfterCheck);
    RUN_TEST(testInstallIdenticalSkipsFlash);
    RUN_TEST(testRestoreSteps);
    RUN_TEST(testFailureAfterFlashStartKeepsServicesStopped);
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Walk the steps of a job from the first one until done.
 *
 * @param[in] request           Job request
 * @param[in] isImageIdentical  Is the rebuilt image identical to res?
 *
 * @return Step names, a waiting step as "wait-client:\<token\>"
 */
static std::vector<std::string> walkSteps(const JobRequest& request, bool isImageIdentical)
{
    std::vector<std::string> names;
    JobStep                  step = JobSequence::firstStep(request);

    while ((JobStep::Done != step) && (MAX_STEPS > names.size()))
    {
        std::string name  = JobSequence::stepName(step);
        const char* token = JobSequence::waitToken(step);

        if (nullptr != token)
        {
            name += ":";
            name += token;
        }

        names.push_back(name);
        step = JobSequence::nextStep(request, step, isImageIdentical);
    }

    return names;
}

/**
 * Create a request without options.
 *
 * @param[in] kind  Kind of the job
 *
 * @return Request
 */
static JobRequest makeRequest(JobKind kind)
{
    JobRequest request;

    request.kind   = kind;
    request.jobDir = "/tmp/pixelix-job";

    return request;
}

/**
 * The backup job reads and checks res, waits until the client pulled the
 * backup, removes it and starts the services again.
 */
static void testBackupSteps()
{
    const std::vector<std::string> steps = walkSteps(makeRequest(JobKind::Backup));

    TEST_ASSERT_EQUAL_UINT32(7U, steps.size());
    TEST_ASSERT_EQUAL_STRING("check-input", steps[0U].c_str());
    TEST_ASSERT_EQUAL_STRING("stop-services", steps[1U].c_str());
    TEST_ASSERT_EQUAL_STRING("read-res", steps[2U].c_str());
    TEST_ASSERT_EQUAL_STRING("check-backup", steps[3U].c_str());
    TEST_ASSERT_EQUAL_STRING("wait-client:backup-pulled", steps[4U].c_str());
    TEST_ASSERT_EQUAL_STRING("remove-backup", steps[5U].c_str());
    TEST_ASSERT_EQUAL_STRING("start-services", steps[6U].c_str());
}

/**
 * The update job waits for the package first, then pushes Pixelix with the
 * services stopped and starts them again.
 */
static void testUpdateSteps()
{
    const std::vector<std::string> steps = walkSteps(makeRequest(JobKind::Update));

    TEST_ASSERT_EQUAL_UINT32(5U, steps.size());
    TEST_ASSERT_EQUAL_STRING("wait-client:package-pushed", steps[0U].c_str());
    TEST_ASSERT_EQUAL_STRING("check-input", steps[1U].c_str());
    TEST_ASSERT_EQUAL_STRING("stop-services", steps[2U].c_str());
    TEST_ASSERT_EQUAL_STRING("push-pixelix", steps[3U].c_str());
    TEST_ASSERT_EQUAL_STRING("start-services", steps[4U].c_str());
}

/**
 * A client, which restarts while the job waits for the backup acknowledge,
 * finds from the status file alone what to do next: pull the backup and
 * acknowledge it with the checksum of the status.
 */
static void testStatusSurvivesClientRestart()
{
    JobStatus  written = JobSequence::startStatus(makeRequest(JobKind::Backup));
    JobStatus  parsed;
    JobRequest request = makeRequest(JobKind::Backup);

    JobSequence::enterStep(written, JobStep::CheckBackup);
    written.sha256   = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    written.mac      = "cc:c4:b2:44:26:41";
    written.pristine = true;
    written.size     = 8388608U;
    JobSequence::enterStep(written, JobStep::WaitBackupPulled);

    /* The client is gone, a new one reads the file. */
    TEST_ASSERT_TRUE(JobStatus::parse(written.serialize(), parsed));
    TEST_ASSERT_EQUAL_STRING("backup", parsed.job.c_str());
    TEST_ASSERT_EQUAL_STRING("running", parsed.state.c_str());
    TEST_ASSERT_EQUAL_STRING("wait-client", parsed.step.c_str());
    TEST_ASSERT_EQUAL_STRING("backup-pulled", parsed.wait.c_str());
    TEST_ASSERT_EQUAL(ClientAction::PullBackup, JobSequence::clientAction(parsed));
    TEST_ASSERT_TRUE(JobPolicy::isAckValid(parsed.wait, parsed.sha256, written.sha256));
    TEST_ASSERT_TRUE(parsed.pristine);
    TEST_ASSERT_EQUAL_UINT32(8388608U, parsed.size);

    /* After the acknowledge the job continues, the client only polls. */
    JobSequence::enterStep(written, JobSequence::nextStep(request, JobStep::WaitBackupPulled));
    TEST_ASSERT_TRUE(JobStatus::parse(written.serialize(), parsed));
    TEST_ASSERT_EQUAL_STRING("", parsed.wait.c_str());
    TEST_ASSERT_EQUAL(ClientAction::Poll, JobSequence::clientAction(parsed));

    /* A client, which comes back after the end, sees the end state. */
    JobSequence::finish(written);
    TEST_ASSERT_TRUE(JobStatus::parse(written.serialize(), parsed));
    TEST_ASSERT_EQUAL(ClientAction::Done, JobSequence::clientAction(parsed));
}

/**
 * Every ack token maps to its transfer, an unknown token and a status
 * without a state only let the client poll.
 */
static void testClientActionPerToken()
{
    JobStatus status = JobSequence::startStatus(makeRequest(JobKind::Update));

    TEST_ASSERT_EQUAL(ClientAction::PushPackage, JobSequence::clientAction(status));

    status.wait = JobPolicy::ACK_BACKUP_PUSHED;
    TEST_ASSERT_EQUAL(ClientAction::PushBackup, JobSequence::clientAction(status));

    status.wait = "something-new";
    TEST_ASSERT_EQUAL(ClientAction::Poll, JobSequence::clientAction(status));

    JobSequence::fail(status, JobSequence::ERROR_ACK_TIMEOUT, "No acknowledge.");
    TEST_ASSERT_EQUAL(ClientAction::Failed, JobSequence::clientAction(status));

    status = JobStatus();
    TEST_ASSERT_EQUAL(ClientAction::Poll, JobSequence::clientAction(status));
}

/**
 * A status, which still says running, but whose job process is gone, is
 * reported as failed with error internal; a finished status stays as it is.
 */
static void testDeadJobBecomesFailed()
{
    JobStatus status = JobSequence::startStatus(makeRequest(JobKind::Backup));

    JobSequence::enterStep(status, JobStep::ReadRes);

    JobSequence::markEnded(status, true);
    TEST_ASSERT_EQUAL_STRING("running", status.state.c_str());

    JobSequence::markEnded(status, false);
    TEST_ASSERT_EQUAL_STRING("failed", status.state.c_str());
    TEST_ASSERT_EQUAL_STRING("internal", status.error.c_str());
    TEST_ASSERT_EQUAL_STRING("read-res", status.step.c_str());
    TEST_ASSERT_FALSE(status.message.empty());

    JobSequence::finish(status);
    status.error = "";
    JobSequence::markEnded(status, false);
    TEST_ASSERT_EQUAL_STRING("done", status.state.c_str());
    TEST_ASSERT_EQUAL_STRING("", status.error.c_str());
}

/**
 * The status helpers set the keys of the status file.
 */
static void testStatusHelpers()
{
    JobStatus status = JobSequence::startStatus(makeRequest(JobKind::Backup));

    TEST_ASSERT_EQUAL_STRING("backup", status.job.c_str());
    TEST_ASSERT_EQUAL_STRING("running", status.state.c_str());
    TEST_ASSERT_EQUAL_STRING("check-input", status.step.c_str());
    TEST_ASSERT_EQUAL_STRING("", status.wait.c_str());
    TEST_ASSERT_EQUAL_STRING("none", status.flash.c_str());

    status.progress = 50;
    JobSequence::enterStep(status, JobStep::WaitBackupPulled);
    TEST_ASSERT_EQUAL_STRING("wait-client", status.step.c_str());
    TEST_ASSERT_EQUAL_STRING("backup-pulled", status.wait.c_str());
    TEST_ASSERT_EQUAL_INT(0, status.progress);

    JobSequence::fail(status, JobSequence::ERROR_ACK_MISMATCH, "Checksum differs.");
    TEST_ASSERT_EQUAL_STRING("failed", status.state.c_str());
    TEST_ASSERT_EQUAL_STRING("ack-mismatch", status.error.c_str());
    TEST_ASSERT_EQUAL_STRING("Checksum differs.", status.message.c_str());
    TEST_ASSERT_EQUAL_STRING("", status.wait.c_str());

    status = JobSequence::startStatus(makeRequest(JobKind::Update));
    JobSequence::finish(status);
    TEST_ASSERT_EQUAL_STRING("update", status.job.c_str());
    TEST_ASSERT_EQUAL_STRING("done", status.state.c_str());
    TEST_ASSERT_EQUAL_STRING("done", status.step.c_str());
    TEST_ASSERT_EQUAL_STRING("", status.wait.c_str());
}

/**
 * The services are started again after a failure only if res was not touched.
 */
static void testServiceRestartOnlyBeforeFlash()
{
    JobStatus status = JobSequence::startStatus(makeRequest(JobKind::Update));

    TEST_ASSERT_TRUE(JobSequence::isServiceRestartAllowed(status));

    status.flash = JobSequence::FLASH_STARTED;
    TEST_ASSERT_FALSE(JobSequence::isServiceRestartAllowed(status));

    status.flash = JobSequence::FLASH_WRITTEN;
    TEST_ASSERT_FALSE(JobSequence::isServiceRestartAllowed(status));
}

/**
 * The command line of a job: name, job directory and the options of the job.
 */
static void testParseRequest()
{
    JobRequest request;

    TEST_ASSERT_TRUE(JobSequence::parseRequest({ "backup", "/tmp/pixelix-job" }, request));
    TEST_ASSERT_EQUAL(JobKind::Backup, request.kind);
    TEST_ASSERT_EQUAL_STRING("/tmp/pixelix-job", request.jobDir.c_str());
    TEST_ASSERT_FALSE(request.isDryRun);
    TEST_ASSERT_FALSE(request.isForce);
    TEST_ASSERT_FALSE(request.isWipeData);

    TEST_ASSERT_TRUE(JobSequence::parseRequest({ "update", "/tmp/pixelix-job/" }, request));
    TEST_ASSERT_EQUAL(JobKind::Update, request.kind);
    TEST_ASSERT_EQUAL_STRING("/tmp/pixelix-job", request.jobDir.c_str());

    TEST_ASSERT_TRUE(JobSequence::parseRequest({ "install", "/tmp/pixelix-job", "--dry-run" }, request));
    TEST_ASSERT_EQUAL(JobKind::Install, request.kind);
    TEST_ASSERT_TRUE(request.isDryRun);

    TEST_ASSERT_TRUE(JobSequence::parseRequest({ "restore", "/tmp/pixelix-job", "--force", "--wipe-data" }, request));
    TEST_ASSERT_EQUAL(JobKind::Restore, request.kind);
    TEST_ASSERT_TRUE(request.isForce);
    TEST_ASSERT_TRUE(request.isWipeData);
    TEST_ASSERT_FALSE(request.isDryRun);

    TEST_ASSERT_EQUAL_STRING("restore", JobSequence::jobName(JobKind::Restore));
}

/**
 * Unknown jobs, options of another job, a relative or missing job directory
 * are refused.
 */
static void testParseRequestRejects()
{
    JobRequest request;

    TEST_ASSERT_FALSE(JobSequence::parseRequest({}, request));
    TEST_ASSERT_FALSE(JobSequence::parseRequest({ "backup" }, request));
    TEST_ASSERT_FALSE(JobSequence::parseRequest({ "flash", "/tmp/pixelix-job" }, request));
    TEST_ASSERT_FALSE(JobSequence::parseRequest({ "backup", "pixelix-job" }, request));
    TEST_ASSERT_FALSE(JobSequence::parseRequest({ "backup", "/" }, request));
    TEST_ASSERT_FALSE(JobSequence::parseRequest({ "backup", "/tmp/pixelix-job", "--force" }, request));
    TEST_ASSERT_FALSE(JobSequence::parseRequest({ "update", "/tmp/pixelix-job", "--dry-run" }, request));
    TEST_ASSERT_FALSE(JobSequence::parseRequest({ "install", "/tmp/pixelix-job", "--wipe-data" }, request));
    TEST_ASSERT_FALSE(JobSequence::parseRequest({ "restore", "/tmp/pixelix-job", "--unknown" }, request));
}

/**
 * The install job backs res up first, builds and checks the image, waits for
 * the package, pushes Pixelix, flashes res and reboots (order of the spec).
 */
static void testInstallSteps()
{
    const std::vector<std::string> steps = walkSteps(makeRequest(JobKind::Install));

    TEST_ASSERT_EQUAL_UINT32(12U, steps.size());
    TEST_ASSERT_EQUAL_STRING("check-input", steps[0U].c_str());
    TEST_ASSERT_EQUAL_STRING("stop-services", steps[1U].c_str());
    TEST_ASSERT_EQUAL_STRING("read-res", steps[2U].c_str());
    TEST_ASSERT_EQUAL_STRING("check-backup", steps[3U].c_str());
    TEST_ASSERT_EQUAL_STRING("wait-client:backup-pulled", steps[4U].c_str());
    TEST_ASSERT_EQUAL_STRING("remove-backup", steps[5U].c_str());
    TEST_ASSERT_EQUAL_STRING("build-image", steps[6U].c_str());
    TEST_ASSERT_EQUAL_STRING("check-image", steps[7U].c_str());
    TEST_ASSERT_EQUAL_STRING("wait-client:package-pushed", steps[8U].c_str());
    TEST_ASSERT_EQUAL_STRING("push-pixelix", steps[9U].c_str());
    TEST_ASSERT_EQUAL_STRING("flash", steps[10U].c_str());
    TEST_ASSERT_EQUAL_STRING("reboot", steps[11U].c_str());
}

/**
 * A dry run ends after the image check: no package, no push, no flash, no
 * reboot; the services are started again.
 */
static void testInstallDryRunStopsAfterCheck()
{
    JobRequest               request = makeRequest(JobKind::Install);
    std::vector<std::string> steps;

    request.isDryRun = true;
    steps            = walkSteps(request);

    TEST_ASSERT_EQUAL_UINT32(9U, steps.size());
    TEST_ASSERT_EQUAL_STRING("wait-client:backup-pulled", steps[4U].c_str());
    TEST_ASSERT_EQUAL_STRING("remove-backup", steps[5U].c_str());
    TEST_ASSERT_EQUAL_STRING("build-image", steps[6U].c_str());
    TEST_ASSERT_EQUAL_STRING("check-image", steps[7U].c_str());
    TEST_ASSERT_EQUAL_STRING("start-services", steps[8U].c_str());

    /* The identical decision does not change a dry run. */
    TEST_ASSERT_EQUAL_UINT32(9U, walkSteps(request, true).size());
}

/**
 * An image identical to res is not flashed: Pixelix is pushed and the device
 * reboots.
 */
static void testInstallIdenticalSkipsFlash()
{
    const JobRequest               request = makeRequest(JobKind::Install);
    const std::vector<std::string> steps   = walkSteps(request, true);

    TEST_ASSERT_EQUAL_UINT32(11U, steps.size());
    TEST_ASSERT_EQUAL_STRING("check-image", steps[7U].c_str());
    TEST_ASSERT_EQUAL_STRING("wait-client:package-pushed", steps[8U].c_str());
    TEST_ASSERT_EQUAL_STRING("push-pixelix", steps[9U].c_str());
    TEST_ASSERT_EQUAL_STRING("reboot", steps[10U].c_str());
    TEST_ASSERT_EQUAL(JobStep::Reboot, JobSequence::nextStep(request, JobStep::PushPixelix, true));
    TEST_ASSERT_EQUAL(JobStep::Flash, JobSequence::nextStep(request, JobStep::PushPixelix, false));
}

/**
 * The restore job stops the services, checks the memory, waits for the
 * backup, checks it, flashes and reboots; --wipe-data removes the work
 * directory after the verified flash.
 */
static void testRestoreSteps()
{
    JobRequest               request = makeRequest(JobKind::Restore);
    std::vector<std::string> steps   = walkSteps(request);
    JobStatus                status;

    TEST_ASSERT_EQUAL_UINT32(7U, steps.size());
    TEST_ASSERT_EQUAL_STRING("check-input", steps[0U].c_str());
    TEST_ASSERT_EQUAL_STRING("stop-services", steps[1U].c_str());
    TEST_ASSERT_EQUAL_STRING("check-memory", steps[2U].c_str());
    TEST_ASSERT_EQUAL_STRING("wait-client:backup-pushed", steps[3U].c_str());
    TEST_ASSERT_EQUAL_STRING("check-restore", steps[4U].c_str());
    TEST_ASSERT_EQUAL_STRING("flash", steps[5U].c_str());
    TEST_ASSERT_EQUAL_STRING("reboot", steps[6U].c_str());

    request.isWipeData = true;
    steps              = walkSteps(request);
    TEST_ASSERT_EQUAL_UINT32(8U, steps.size());
    TEST_ASSERT_EQUAL_STRING("flash", steps[5U].c_str());
    TEST_ASSERT_EQUAL_STRING("wipe-data", steps[6U].c_str());
    TEST_ASSERT_EQUAL_STRING("reboot", steps[7U].c_str());

    /* A restore never skips its flash. */
    TEST_ASSERT_EQUAL(JobStep::Flash, JobSequence::nextStep(request, JobStep::CheckRestore, true));

    /* The client pushes the backup at the waiting step. */
    status = JobSequence::startStatus(request);
    JobSequence::enterStep(status, JobStep::WaitBackupPushed);
    TEST_ASSERT_EQUAL(ClientAction::PushBackup, JobSequence::clientAction(status));
}

/**
 * Once the flash started, a failure keeps the flash state: the services stay
 * stopped and the client offers the restore. After the verified write the
 * state is written. Only install and restore reboot, a dry run never.
 */
static void testFailureAfterFlashStartKeepsServicesStopped()
{
    JobStatus  status = JobSequence::startStatus(makeRequest(JobKind::Install));
    JobStatus  parsed;
    JobRequest dryRun = makeRequest(JobKind::Install);

    JobSequence::enterStep(status, JobStep::Flash);
    TEST_ASSERT_EQUAL_STRING("none", status.flash.c_str());
    TEST_ASSERT_TRUE(JobSequence::isServiceRestartAllowed(status));

    JobSequence::markFlashStarted(status);
    JobSequence::fail(status, JobSequence::ERROR_FLASH_FAILED, "Writing res failed.");
    TEST_ASSERT_TRUE(JobStatus::parse(status.serialize(), parsed));
    TEST_ASSERT_EQUAL_STRING("started", parsed.flash.c_str());
    TEST_ASSERT_EQUAL_STRING("flash", parsed.step.c_str());
    TEST_ASSERT_EQUAL_STRING("flash-failed", parsed.error.c_str());
    TEST_ASSERT_FALSE(JobSequence::isServiceRestartAllowed(parsed));
    TEST_ASSERT_EQUAL(ClientAction::Failed, JobSequence::clientAction(parsed));

    status = JobSequence::startStatus(makeRequest(JobKind::Restore));
    JobSequence::markFlashStarted(status);
    JobSequence::markFlashWritten(status);
    TEST_ASSERT_EQUAL_STRING("written", status.flash.c_str());
    TEST_ASSERT_FALSE(JobSequence::isServiceRestartAllowed(status));

    TEST_ASSERT_TRUE(JobSequence::isRebootRequired(makeRequest(JobKind::Restore)));
    TEST_ASSERT_TRUE(JobSequence::isRebootRequired(makeRequest(JobKind::Install)));
    TEST_ASSERT_FALSE(JobSequence::isRebootRequired(makeRequest(JobKind::Backup)));
    TEST_ASSERT_FALSE(JobSequence::isRebootRequired(makeRequest(JobKind::Update)));

    dryRun.isDryRun = true;
    TEST_ASSERT_FALSE(JobSequence::isRebootRequired(dryRun));
}
