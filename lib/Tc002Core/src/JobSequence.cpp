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
 * @file   JobSequence.cpp
 * @brief  Step sequences of the device jobs and the status they report
 * @author Andreas Merkle <web@blue-andi.de>
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include "JobSequence.h"
#include "JobPolicy.h"

#include <stddef.h>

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

static bool jobSequenceFindKind(const std::string& name, JobKind& kind);
static bool jobSequenceApplyOption(const std::string& option, JobRequest& request);
static void jobSequenceGetSteps(JobKind kind, const JobStep*& steps, size_t& count);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Steps of the backup job. */
static const JobStep BACKUP_STEPS[] = {
    JobStep::CheckInput,
    JobStep::StopServices,
    JobStep::ReadRes,
    JobStep::CheckBackup,
    JobStep::WaitBackupPulled,
    JobStep::RemoveBackup,
    JobStep::StartServices
};

/** Steps of the update job: the package is pushed while the services still run. */
static const JobStep UPDATE_STEPS[] = {
    JobStep::WaitPackagePushed,
    JobStep::CheckInput,
    JobStep::StopServices,
    JobStep::PushPixelix,
    JobStep::StartServices
};

/** Names of the steps, index is the step (see JobStep). */
static const char* const STEP_NAMES[] = {
    "check-input",
    "stop-services",
    "read-res",
    "check-backup",
    JobSequence::STEP_WAIT_CLIENT,
    "remove-backup",
    JobSequence::STEP_WAIT_CLIENT,
    "push-pixelix",
    "start-services",
    "done"
};

/** Number of steps. */
static const size_t STEP_COUNT       = sizeof(STEP_NAMES) / sizeof(STEP_NAMES[0U]);

/** Names of the jobs, index is the job kind. */
static const char* const JOB_NAMES[] = { "backup", "install", "restore", "update" };

/** Number of job kinds. */
static const size_t JOB_COUNT        = sizeof(JOB_NAMES) / sizeof(JOB_NAMES[0U]);

/******************************************************************************
 * Public Methods
 *****************************************************************************/

bool JobSequence::parseRequest(const std::vector<std::string>& args, JobRequest& out)
{
    const size_t MIN_ARGS = 2U;
    bool         isValid  = false;
    JobRequest   request;

    if (MIN_ARGS > args.size())
    {
        /* Name or job directory missing. */
    }
    else if (false == jobSequenceFindKind(args[0U], request.kind))
    {
        /* Unknown job. */
    }
    else
    {
        request.jobDir = args[1U];

        while ((1U < request.jobDir.size()) && ('/' == request.jobDir[request.jobDir.size() - 1U]))
        {
            request.jobDir.pop_back();
        }

        isValid = ((1U < request.jobDir.size()) && ('/' == request.jobDir[0U]));

        for (size_t idx = MIN_ARGS; (idx < args.size()) && (true == isValid); ++idx)
        {
            isValid = jobSequenceApplyOption(args[idx], request);
        }
    }

    if (true == isValid)
    {
        out = request;
    }

    return isValid;
}

const char* JobSequence::jobName(JobKind kind)
{
    const size_t index = static_cast<size_t>(kind);

    return (JOB_COUNT > index) ? JOB_NAMES[index] : "";
}

bool JobSequence::isSupported(JobKind kind)
{
    return ((JobKind::Backup == kind) || (JobKind::Update == kind));
}

JobStep JobSequence::firstStep(const JobRequest& request)
{
    const JobStep* steps = nullptr;
    size_t         count = 0U;

    jobSequenceGetSteps(request.kind, steps, count);

    return (0U < count) ? steps[0U] : JobStep::Done;
}

JobStep JobSequence::nextStep(const JobRequest& request, JobStep current)
{
    const JobStep* steps = nullptr;
    size_t         count = 0U;
    JobStep        next  = JobStep::Done;
    bool           found = false;

    jobSequenceGetSteps(request.kind, steps, count);

    for (size_t idx = 0U; (idx < count) && (false == found); ++idx)
    {
        if (current == steps[idx])
        {
            found = true;

            if ((idx + 1U) < count)
            {
                next = steps[idx + 1U];
            }
        }
    }

    return next;
}

const char* JobSequence::stepName(JobStep step)
{
    const size_t index = static_cast<size_t>(step);

    return (STEP_COUNT > index) ? STEP_NAMES[index] : "";
}

const char* JobSequence::waitToken(JobStep step)
{
    const char* token = nullptr;

    if (JobStep::WaitBackupPulled == step)
    {
        token = JobPolicy::ACK_BACKUP_PULLED;
    }
    else if (JobStep::WaitPackagePushed == step)
    {
        token = JobPolicy::ACK_PACKAGE_PUSHED;
    }
    else
    {
        /* The step waits for nothing. */
    }

    return token;
}

JobStatus JobSequence::startStatus(const JobRequest& request)
{
    JobStatus status;

    status.job   = jobName(request.kind);
    status.state = STATE_RUNNING;
    status.flash = FLASH_NONE;
    enterStep(status, firstStep(request));

    return status;
}

void JobSequence::enterStep(JobStatus& status, JobStep step)
{
    const char* token = waitToken(step);

    status.step       = stepName(step);
    status.wait       = (nullptr != token) ? token : "";
    status.progress   = 0;
}

void JobSequence::fail(JobStatus& status, const char* error, const std::string& message)
{
    status.state   = STATE_FAILED;
    status.wait    = "";
    status.error   = (nullptr != error) ? error : ERROR_INTERNAL;
    status.message = message;
}

void JobSequence::finish(JobStatus& status)
{
    enterStep(status, JobStep::Done);
    status.state = STATE_DONE;
    status.error = "";
}

void JobSequence::markEnded(JobStatus& status, bool isJobAlive)
{
    if ((STATE_RUNNING == status.state) && (false == isJobAlive))
    {
        fail(status, ERROR_INTERNAL, "The job ended unexpectedly, see job.log.");
    }
}

bool JobSequence::isServiceRestartAllowed(const JobStatus& status)
{
    return ((true == status.flash.empty()) || (FLASH_NONE == status.flash));
}

ClientAction JobSequence::clientAction(const JobStatus& status)
{
    ClientAction action = ClientAction::Poll;

    if (STATE_DONE == status.state)
    {
        action = ClientAction::Done;
    }
    else if (STATE_FAILED == status.state)
    {
        action = ClientAction::Failed;
    }
    else if (STATE_RUNNING != status.state)
    {
        /* No status yet or an unknown state, poll again. */
    }
    else if (JobPolicy::ACK_BACKUP_PULLED == status.wait)
    {
        action = ClientAction::PullBackup;
    }
    else if (JobPolicy::ACK_PACKAGE_PUSHED == status.wait)
    {
        action = ClientAction::PushPackage;
    }
    else if (JobPolicy::ACK_BACKUP_PUSHED == status.wait)
    {
        action = ClientAction::PushBackup;
    }
    else
    {
        /* The job works or waits for something unknown, poll again. */
    }

    return action;
}

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Find the kind of a job by its name.
 *
 * @param[in]  name Name of the job
 * @param[out] kind Kind of the job, only written if found
 *
 * @return If found, it returns true otherwise false.
 */
static bool jobSequenceFindKind(const std::string& name, JobKind& kind)
{
    bool isFound = false;

    for (size_t idx = 0U; (idx < JOB_COUNT) && (false == isFound); ++idx)
    {
        if (name == JOB_NAMES[idx])
        {
            kind    = static_cast<JobKind>(idx);
            isFound = true;
        }
    }

    return isFound;
}

/**
 * Apply an option of the command line, if the job takes it.
 *
 * @param[in]      option   Option
 * @param[in, out] request  Request with the kind of the job
 *
 * @return If the job takes the option, it returns true otherwise false.
 */
static bool jobSequenceApplyOption(const std::string& option, JobRequest& request)
{
    bool isValid = false;

    if (JobKind::Install == request.kind)
    {
        if ("--dry-run" == option)
        {
            request.isDryRun = true;
            isValid          = true;
        }
    }
    else if (JobKind::Restore == request.kind)
    {
        if ("--force" == option)
        {
            request.isForce = true;
            isValid         = true;
        }
        else if ("--wipe-data" == option)
        {
            request.isWipeData = true;
            isValid            = true;
        }
        else
        {
            /* Unknown option. */
        }
    }
    else
    {
        /* backup and update take no option. */
    }

    return isValid;
}

/**
 * Get the step table of a job.
 *
 * @param[in]  kind     Kind of the job
 * @param[out] steps    Steps, nullptr if the job is not supported
 * @param[out] count    Number of steps
 */
static void jobSequenceGetSteps(JobKind kind, const JobStep*& steps, size_t& count)
{
    if (JobKind::Backup == kind)
    {
        steps = BACKUP_STEPS;
        count = sizeof(BACKUP_STEPS) / sizeof(BACKUP_STEPS[0U]);
    }
    else if (JobKind::Update == kind)
    {
        steps = UPDATE_STEPS;
        count = sizeof(UPDATE_STEPS) / sizeof(UPDATE_STEPS[0U]);
    }
    else
    {
        steps = nullptr;
        count = 0U;
    }
}
