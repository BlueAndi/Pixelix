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

/**
 * Client of the TC002 device jobs, the JavaScript twin of the transport part
 * of scripts/tc002_install.py.
 *
 * The procedure runs on the device: the supervisor executes it as a detached
 * job ("supervisor job <name> /tmp/pixelix-job"). This module only pushes the
 * inputs, starts the job, polls its status, does the hand-overs, which the job
 * asks for, and maps the states to owner texts. It does not touch the DOM; the
 * transport (adb over WebUSB or a test fake) and the owner interaction are
 * passed in.
 *
 * Transport interface:
 *   shell(command) -> Promise<{exitCode, output}>
 *   push(remotePath, bytes, onProgress?) -> Promise<void>
 *   pull(remotePath, onProgress?) -> Promise<Uint8Array>
 */

/** Job directory on the device (RAM disk). */
export const JOB_DIR = "/tmp/pixelix-job";

/** Supervisor in the job directory, which runs every job and reads its status. */
export const JOB_SUPERVISOR = `${JOB_DIR}/supervisor`;

/** Package folder in the job directory, filled at the package-pushed hand-over. */
export const PKG_DIR = `${JOB_DIR}/pkg`;

/** Log of the job on the device. */
export const JOB_LOG = `${JOB_DIR}/job.log`;

/** Model of the Ulanzi TC002 (ro.product.model). */
export const TC002_MODEL = "Zkswe_SSD21X_SPINOR";

/** Exit codes of "supervisor job". */
export const JOB_EXIT = Object.freeze({ STARTED: 0, USAGE: 2, BUSY: 3 });

/** Time in ms between two status polls. */
export const POLL_INTERVAL_MS = 1000;

/** Status polls in a row, which may fail, before the client gives up. */
export const LOST_POLLS = 30;

/** Content of a backup-pulled acknowledge, which never matches: it aborts the job before res is touched. */
export const NO_CHECKSUM = "none";

/** Content of the package-pushed and backup-pushed acknowledges. */
const ACK_DONE = "1";

/** Marker of the exit code, which is printed after a command (the adbd of the TC002 does not forward it). */
const RC_MARKER = "__RC__";

/** Exit code marker at the end of the output. */
const RC_PATTERN = /__RC__(\d+)\s*$/;

/** Exit code, if the marker is missing (the shell was lost). */
const RC_MISSING = 255;

/** Mount point of res. */
const RES_MOUNT = "/res";

/** MAC address of wlan0, as the device prints it. */
const MAC_PATTERN = /^[0-9a-f]{2}(:[0-9a-f]{2}){5}$/;

/** Acknowledge contents, which are safe to echo in a shell command. */
const ACK_CONTENT_PATTERN = /^[0-9a-z]+$/;

/** What the client has to do next. */
export const ClientAction = Object.freeze({
    NONE: "none",
    POLL: "poll",
    DONE: "done",
    FAILED: "failed",
    PULL_BACKUP: "pull-backup",
    PUSH_PACKAGE: "push-package",
    PUSH_BACKUP: "push-backup",
});

/** Hand-over tokens and the action of the client. */
const HAND_OVERS = Object.freeze({
    "backup-pulled": ClientAction.PULL_BACKUP,
    "package-pushed": ClientAction.PUSH_PACKAGE,
    "backup-pushed": ClientAction.PUSH_BACKUP,
});

/** Program files of the package, pushed into pkg/ at package-pushed. */
const PACKAGE_PROGRAMS = ["program", "supervisor"];

/** Data archive of the package, pushed into pkg/ at package-pushed. */
const PACKAGE_DATA = "data.tar";

/** Owner texts of the steps of a job. */
const STEP_TEXTS = Object.freeze({
    "check-input": "Checking the inputs",
    "stop-services": "Stopping the Ulanzi services",
    "read-res": "Reading res (the Ulanzi firmware partition)",
    "check-backup": "Checking the backup",
    "remove-backup": "Removing the backup from the device",
    "build-image": "Building the new res image (takes a few minutes)",
    "check-image": "Checking the new res image",
    "push-pixelix": "Installing Pixelix to /data/pixelix",
    "start-services": "Starting the services",
    "flash": "Flashing res (do not power off the device)",
    "check-memory": "Checking the memory",
    "check-restore": "Checking the backup",
    "wipe-data": "Removing /data/pixelix",
    "reboot": "Rebooting",
    "done": "",
});

/** Owner texts of the hand-overs of a job. */
const WAIT_TEXTS = Object.freeze({
    "backup-pulled": "Pulling the backup",
    "package-pushed": "Pushing the Pixelix package",
    "backup-pushed": "Pushing the backup",
});

/** Owner texts after a job is done. */
const DONE_TEXTS = Object.freeze({
    backup: "Backup done.",
    install: "Pixelix installed, the device reboots. Pixelix starts in about 30 s; connect to its Wi-Fi \"Pixelix-…\" to set it up.",
    restore: "The backup was restored, the device reboots into the Ulanzi app.",
    update: "Pixelix updated.",
});

/** Owner texts of the error codes of a job. */
const ERROR_TEXTS = Object.freeze({
    "busy": "Another job runs on the device.",
    "input-missing": "A file of the job is missing on the device, probably a transfer failed. Nothing was written; try again.",
    "no-memory": "The device has not enough free memory. Nothing was written; power-cycle the device and try again.",
    "no-space": "There is not enough free space in /data on the device. Nothing was written.",
    "not-squashfs": "The res partition or the backup is no squashfs image.",
    "unknown-res": "The res partition holds a firmware, which Pixelix does not know. Nothing was written.",
    "ack-timeout": "The page did not finish its part within 10 minutes. Nothing was written; try again.",
    "ack-mismatch": "The backup on this computer differs from the one on the device (transfer error). Nothing was written; try again.",
    "build-failed": "Building the new res image failed. Nothing was written.",
    "image-too-large": "The new res image is too large. Nothing was written.",
    "image-check": "The new res image failed its check. Nothing was written.",
    "flash-failed": "Writing res failed.",
    "restore-checksum": "The backup file is damaged: its checksum differs from its .json file.",
    "restore-mac": "The backup belongs to another device.",
    "restore-not-pristine": "The backup is not the original Ulanzi firmware (it was taken with Pixelix installed).",
    "internal": "The job ended unexpectedly.",
});

/** Errors of a restore, which the owner may override (--force). */
const RESTORE_OVERRIDABLE = ["restore-mac", "restore-not-pristine"];

/** Time in ms between two status polls while the backup offer is open. */
const OFFER_POLL_MS = POLL_INTERVAL_MS;

/** Boot attempts, from which on the bootstrap starts the Ulanzi app (see the TC002 README). */
const FALLBACK_BOOT_ATTEMPTS = 3;

/**
 * Rescue command, sent within the USB window of about 2.5 s after power-on.
 * In the background on the device it waits about 4 s (the stock busybox has
 * no sleep) and toggles the soft connect of the USB device controller, which
 * brings USB back for good. The leading trap makes the subshell ignore SIGHUP,
 * which the pty of the adb shell sends when the shell ends. Verified on the device.
 */
export const RESCUE_COMMAND = "trap '' HUP; ( ping -c 5 127.0.0.1 > /dev/null; echo disconnect > /sys/class/udc/soc:Sstar-udc/soft_connect; echo connect > /sys/class/udc/soc:Sstar-udc/soft_connect ) &";

/** Time in ms the rescue waits for the power-cycled device. */
export const RESCUE_WAIT_DEVICE_MS = 120000;

/** Time in ms the rescue waits for the device to drop USB after the command; a device, which keeps USB, is used at once. */
export const RESCUE_WAIT_GONE_MS = 10000;

/** Time in ms the rescue waits for the device to come back after the soft reconnect. */
export const RESCUE_WAIT_RETURN_MS = 30000;

/** Phases of one rescue attempt. */
export const RescuePhase = Object.freeze({
    IDLE: "idle",
    WAIT_DEVICE: "wait-device",
    SENDING: "sending",
    WAIT_RETURN: "wait-return",
    CONNECTING: "connecting",
    DONE: "done",
    FAILED: "failed",
});

/** Rescue phase transitions: event -> phases, in which it is accepted, and the next phase. */
const RESCUE_TRANSITIONS = Object.freeze({
    "device-seen": { from: [RescuePhase.WAIT_DEVICE], to: RescuePhase.SENDING },
    "sent": { from: [RescuePhase.SENDING], to: RescuePhase.WAIT_RETURN },
    "device-back": { from: [RescuePhase.WAIT_RETURN], to: RescuePhase.CONNECTING },
    "connected": { from: [RescuePhase.WAIT_RETURN, RescuePhase.CONNECTING], to: RescuePhase.DONE },
});

/** Owner reasons of a rescue timeout per phase. */
const RESCUE_TIMEOUT_REASONS = Object.freeze({
    [RescuePhase.WAIT_DEVICE]: "The TC002 did not show up. Check the cable and that the browser may use the device (Grant access).",
    [RescuePhase.SENDING]: "The TC002 did not take the command in time.",
    [RescuePhase.WAIT_RETURN]: "The TC002 did not come back after the command.",
    [RescuePhase.CONNECTING]: "The TC002 came back, but it could not be connected.",
});

/**
 * Parse the key=value lines of a job status (the format of JobStatus::parse on the device).
 * @param {string} text Output of "supervisor job-status" or "supervisor status"
 * @returns {Object<string, string>} Values by key; lines without a key are ignored
 */
export function parseJobStatus(text) {
    const status = {};

    for (const rawLine of text.split("\n")) {
        const line = rawLine.replace(/\r$/, "");
        const separator = line.indexOf("=");

        if (0 < separator) {
            status[line.slice(0, separator)] = line.slice(separator + 1);
        }
    }

    return status;
}

/**
 * Append the exit code marker to a shell command.
 * @param {string} command Shell command
 * @returns {string} Command, which prints its exit code at the end
 */
export function withExitCode(command) {
    return `${command}; echo ${RC_MARKER}$?`;
}

/**
 * Split the output of a command run with withExitCode() into exit code and output.
 * @param {string} rawOutput Output with the marker, carriage returns of the pty are removed
 * @returns {{exitCode: number, output: string}} Exit code (255 if the marker is missing) and output
 */
export function splitExitCode(rawOutput) {
    const text = rawOutput.replaceAll("\r", "");
    const match = RC_PATTERN.exec(text);
    let result = { exitCode: RC_MISSING, output: text };

    if (null !== match) {
        result = { exitCode: Number.parseInt(match[1], 10), output: text.slice(0, match.index) };
    }

    return result;
}

/**
 * Decide what the client has to do for a job status.
 * @param {Object<string, string>|null} status Parsed job status, null if there is none
 * @returns {string} One of ClientAction
 */
export function nextClientAction(status) {
    let action = ClientAction.POLL;

    if (null === status) {
        action = ClientAction.NONE;
    } else if ("done" === status.state) {
        action = ClientAction.DONE;
    } else if ("failed" === status.state) {
        action = ClientAction.FAILED;
    } else if (("running" === status.state) && ("wait-client" === status.step) && Object.hasOwn(HAND_OVERS, status.wait ?? "")) {
        action = HAND_OVERS[status.wait];
    } else {
        // The job works, waits for something unknown or has no state yet: poll again.
    }

    return action;
}

/**
 * Check that res is mounted as squashfs.
 * @param {string} mounts Content of /proc/mounts
 * @returns {boolean} True if /res is a squashfs
 */
export function resIsSquashfs(mounts) {
    return mounts.split("\n").some((line) => {
        const tokens = line.trim().split(/\s+/);

        return (2 < tokens.length) && (RES_MOUNT === tokens[1]) && ("squashfs" === tokens[2]);
    });
}

/**
 * Format a date as YYYYMMDD in local time.
 * @param {Date} date Date
 * @returns {string} Date text
 */
function formatDate(date) {
    const month = String(date.getMonth() + 1).padStart(2, "0");
    const day = String(date.getDate()).padStart(2, "0");

    return `${date.getFullYear()}${month}${day}`;
}

/**
 * Create the file names of a backup, the same as the Python client uses.
 * @param {string} mac MAC address of wlan0
 * @param {Date} date Date of the backup
 * @returns {{bin: string, json: string}} File names of the image and its side file
 */
export function backupFileNames(mac, date) {
    const base = `tc002-res-${mac.replaceAll(":", "").toLowerCase()}-${formatDate(date)}`;

    return { bin: `${base}.bin`, json: `${base}.json` };
}

/**
 * Compute the SHA-256 of bytes.
 * @param {Uint8Array} bytes Data
 * @returns {Promise<string>} Hex digest, lower case
 */
export async function sha256Hex(bytes) {
    const digest = await globalThis.crypto.subtle.digest("SHA-256", bytes);

    return Array.from(new Uint8Array(digest), (byte) => byte.toString(16).padStart(2, "0")).join("");
}

/**
 * Decide the backup-pulled acknowledge. A backup is offered for download only
 * if its checksum equals the one of the job; the acknowledge, which lets the
 * job continue to the flash, is only given after the download was triggered.
 * @param {{pulledSha256: string|null, deviceSha256: string, isDownloadTriggered: boolean}} pull
 *        Checksum computed in the browser (null if the pull failed), checksum of the job, download state
 * @returns {{ack: string|null, offerDownload: boolean}} Acknowledge content (null: not yet) and whether to offer the download
 */
export function ackDecision(pull) {
    const deviceSha256 = (pull.deviceSha256 ?? "").toLowerCase();
    let decision = { ack: NO_CHECKSUM, offerDownload: false };

    if ((null === pull.pulledSha256) || (undefined === pull.pulledSha256)) {
        // Failed pull: the job fails at once on the acknowledge, nothing was written.
    } else if (pull.pulledSha256 !== deviceSha256) {
        // Corrupted transfer: not offered; the own checksum makes the job fail with ack-mismatch.
        decision = { ack: pull.pulledSha256, offerDownload: false };
    } else if (true !== pull.isDownloadTriggered) {
        decision = { ack: null, offerDownload: true };
    } else {
        decision = { ack: pull.pulledSha256, offerDownload: true };
    }

    return decision;
}

/**
 * Get the owner text of the current step of a job.
 * @param {Object<string, string>} status Parsed job status
 * @returns {string} Step text, empty if the step needs none
 */
export function stepText(status) {
    const step = status.step ?? "";
    let text = STEP_TEXTS[step] ?? step;

    if ("wait-client" === step) {
        text = WAIT_TEXTS[status.wait ?? ""] ?? (status.wait ?? "");
    }

    return text;
}

/**
 * Get the owner text of an error code of a job.
 * @param {string} code Error code
 * @returns {string} Owner text
 */
export function errorText(code) {
    return ERROR_TEXTS[code] ?? `The job failed (${code}).`;
}

/**
 * Create the owner report of a job, which ended.
 * @param {Object<string, string>} status Parsed job status with state done or failed
 * @param {string} [previousStep] Step seen before the end; "start-services" before done marks a dry run
 * @returns {{isSuccess: boolean, title: string, lines: string[], offerRestore: boolean}} Report
 */
export function endReport(status, previousStep = "") {
    const lines = [];
    let report = { isSuccess: true, title: "", lines, offerRestore: false };

    if ("done" === status.state) {
        const isDryRun = ("install" === status.job) && ("start-services" === previousStep);

        report.title = isDryRun ? "Dry run done: nothing was flashed." : (DONE_TEXTS[status.job] ?? "Done.");
    } else {
        const flash = status.flash ?? "none";

        report = { isSuccess: false, title: errorText(status.error ?? ""), lines, offerRestore: "started" === flash };

        if (status.message) {
            lines.push(`Device: ${status.message}`);
        }

        if ("started" === flash) {
            lines.push("res may be half written. Do not power off or reboot the device and do not run Install again. Restore your backup now (step Restore).");
        } else if ("written" === flash) {
            lines.push("res was written and verified. Restart the device: power-cycle it.");
        } else if (!report.title.includes("Nothing was written")) {
            lines.push("Nothing was written to res.");
        }

        lines.push(`Details: ${JOB_LOG} on the device (button "Show job log").`);
    }

    return report;
}

/**
 * Check whether a failed restore may be repeated with the owner's confirmation (--force).
 * @param {Object<string, string>} status Parsed job status
 * @returns {boolean} True for a foreign or non-pristine backup
 */
export function restoreNeedsConfirmation(status) {
    return ("failed" === status.state) && RESTORE_OVERRIDABLE.includes(status.error ?? "");
}

/** Owner text of a backup selected without its info file. */
export const MISSING_INFO_TEXT = "The info file (.json) of this backup is missing, so the backup cannot be checked for the MAC and the original firmware. The checksum of the transfer and the image are still checked.";

/**
 * Pick the backup image and its side file from the files the owner selected.
 * A .bin without its .json is accepted only with the owner's confirmation.
 * @param {ArrayLike<{name: string}>} files Selected files
 * @param {boolean} [isForced] True after the owner confirmed a backup without info file ("Restore anyway")
 * @returns {{bin: object, json: object|null}} The .bin and the .json file, json null for a confirmed .bin alone
 * @throws {Error} If the selection does not fit; isMissingInfo is true for a .bin alone without confirmation
 */
export function pickBackupFiles(files, isForced = false) {
    const list = Array.from(files);
    const bins = list.filter((file) => file.name.toLowerCase().endsWith(".bin"));
    const jsons = list.filter((file) => file.name.toLowerCase().endsWith(".json"));
    const isPair = (1 === bins.length) && (1 === jsons.length) && (2 === list.length);
    const isLoneBin = (1 === bins.length) && (1 === list.length);
    let picked = null;

    if (isPair) {
        picked = { bin: bins[0], json: jsons[0] };
    } else if (isLoneBin && isForced) {
        picked = { bin: bins[0], json: null };
    } else if (isLoneBin) {
        const error = new Error(MISSING_INFO_TEXT);

        error.isMissingInfo = true;
        throw error;
    } else {
        throw new Error("Select exactly one .bin file and its .json file (tc002-res-<mac>-<date>.bin and .json).");
    }

    return picked;
}

/**
 * Create the side file of a backup in the format of the job (BackupMeta::serialize() on the device).
 * @param {string} mac MAC address of the device
 * @param {string} sha256 SHA-256 of the backup image (hex)
 * @param {boolean} isPristine True if the backup holds the original Ulanzi firmware
 * @returns {string} JSON text with the keys mac, sha256 and pristine
 */
export function backupMetaText(mac, sha256, isPristine) {
    return `${JSON.stringify({ mac: mac.toLowerCase(), sha256, pristine: isPristine }, null, 4)}\n`;
}

/**
 * Record the download of one file of the backup offer. Each file needs its
 * own click, because a browser may block a second download of one click.
 * @param {{bin: boolean, json: boolean}} downloaded Files downloaded so far
 * @param {string} kind File downloaded now: "bin" or "json"
 * @returns {{downloaded: {bin: boolean, json: boolean}, isComplete: boolean, nextKind: string|null}}
 *          New state, whether both files were downloaded and the file to offer next (null if none)
 */
export function recordBackupDownload(downloaded, kind) {
    const next = { bin: downloaded.bin || ("bin" === kind), json: downloaded.json || ("json" === kind) };
    let nextKind = null;

    if (!next.bin) {
        nextKind = "bin";
    } else if (!next.json) {
        nextKind = "json";
    } else {
        // Both files were downloaded.
    }

    return { downloaded: next, isComplete: next.bin && next.json, nextKind };
}

/**
 * Describe the installation of a device for the owner.
 * @param {Object<string, string>} state Parsed "supervisor status"
 * @param {boolean} hasInstalledSupervisor True if /data/pixelix/bin/supervisor exists
 * @returns {string} Owner text
 */
export function installationText(state, hasInstalledSupervisor) {
    const res = state.res ?? "";
    let text = `res is unknown ("${res}"): Pixelix cannot be installed on this firmware, a backup restore is still possible.`;

    if (("stock" === res) && !hasInstalledSupervisor) {
        text = "Stock device: the Ulanzi app runs, Pixelix is not installed.";
    } else if ("stock" === res) {
        text = "res holds the stock firmware (e.g. after a reflash by the device), but Pixelix files are in /data/pixelix. Install again to start Pixelix.";
    } else if (("pixelix" === res) && !hasInstalledSupervisor) {
        text = "res starts Pixelix, but /data/pixelix is missing (e.g. after a reset), so the Ulanzi app runs. Install again or restore your backup.";
    } else if (("pixelix" === res) && (FALLBACK_BOOT_ATTEMPTS <= Number.parseInt(state["boot-attempts"] ?? "0", 10))) {
        text = "Pixelix is installed, but it failed to start several times, so the Ulanzi fallback runs. Install again (resets the counter) or restore your backup.";
    } else if ("pixelix" === res) {
        text = "Pixelix is installed.";
    } else {
        // Unknown res, see above.
    }

    return text;
}

/**
 * Create the state of the rescue (no attempt yet).
 * @returns {{phase: string, attempt: number, reason: string}} Rescue state
 */
export function createRescue() {
    return { phase: RescuePhase.IDLE, attempt: 0, reason: "" };
}

/**
 * Check whether a rescue attempt runs.
 * @param {{phase: string}} rescue Rescue state
 * @returns {boolean} True while an attempt runs
 */
export function isRescueActive(rescue) {
    return ![RescuePhase.IDLE, RescuePhase.DONE, RescuePhase.FAILED].includes(rescue.phase);
}

/**
 * Advance the rescue by an event. Events, which do not fit the phase, are ignored.
 * @param {{phase: string, attempt: number, reason: string}} rescue Rescue state
 * @param {string} event start, device-seen, sent, device-back, connected, fail, timeout or cancel
 * @param {string} [reason] Owner text of a failure
 * @returns {{phase: string, attempt: number, reason: string}} New rescue state
 */
export function rescueStep(rescue, event, reason = "") {
    const isActive = isRescueActive(rescue);
    const transition = RESCUE_TRANSITIONS[event];
    let next = rescue;

    if (("start" === event) && !isActive) {
        next = { phase: RescuePhase.WAIT_DEVICE, attempt: rescue.attempt + 1, reason: "" };
    } else if ((undefined !== transition) && transition.from.includes(rescue.phase)) {
        next = { ...rescue, phase: transition.to };
    } else if (("fail" === event) && isActive) {
        next = { ...rescue, phase: RescuePhase.FAILED, reason };
    } else if (("timeout" === event) && isActive) {
        next = { ...rescue, phase: RescuePhase.FAILED, reason: RESCUE_TIMEOUT_REASONS[rescue.phase] ?? "Timeout." };
    } else if (("cancel" === event) && isActive) {
        next = { ...rescue, phase: RescuePhase.IDLE, reason: "" };
    } else {
        // Not accepted in this phase.
    }

    return next;
}

/**
 * Get the owner text of the rescue state.
 * @param {{phase: string, attempt: number, reason: string}} rescue Rescue state
 * @returns {string} Owner text
 */
export function rescueText(rescue) {
    const attempt = (1 < rescue.attempt) ? ` (attempt ${rescue.attempt})` : "";
    const texts = {
        [RescuePhase.IDLE]: "",
        [RescuePhase.WAIT_DEVICE]: `Waiting for the TC002${attempt}: switch it off and on again now, keep the USB cable connected.`,
        [RescuePhase.SENDING]: "The TC002 is there, sending the reconnect command…",
        [RescuePhase.WAIT_RETURN]: "Command sent. The TC002 drops USB and comes back in a few seconds…",
        [RescuePhase.CONNECTING]: "The TC002 is back, connecting…",
        [RescuePhase.DONE]: "Rescued: the TC002 stays connected over USB.",
        [RescuePhase.FAILED]: `${rescue.reason} Try again: start the rescue and power-cycle the device once more.`,
    };

    return (texts[rescue.phase] ?? "").trim();
}

/**
 * Get the package files, which a job needs in the job directory before it starts (besides the supervisor).
 * @param {string} name Name of the job
 * @returns {{tools: string[], extra: string[]}} Programs and further files
 */
export function jobInputs(name) {
    const tools = [];
    const extra = [];

    if (("backup" === name) || ("install" === name)) {
        tools.push("unsquashfs");
    }

    if ("install" === name) {
        tools.push("mksquashfs");
        extra.push("libpixelix-boot.so");
    }

    return { tools, extra };
}

/**
 * Run a command, which must succeed.
 * @param {object} transport Device transport
 * @param {string} command Shell command
 * @param {string} what Description of the step for the error message
 * @returns {Promise<string>} Output
 * @throws {Error} If the command failed
 */
async function check(transport, command, what) {
    const { exitCode, output } = await transport.shell(command);

    if (0 !== exitCode) {
        throw new Error(`${what} failed (exit code ${exitCode}): ${output.trim()}`);
    }

    return output;
}

/**
 * Push files to temporary names and rename them, so a file is either complete
 * or missing on the device. The rename also leaves a program, which a running
 * job executes, untouched.
 * @param {object} transport Device transport
 * @param {Array<{bytes: Uint8Array, remote: string}>} files Content and path on the device
 * @param {boolean} isExecutable Make the files executable
 * @param {(done: number, total: number) => void} [onProgress] Transfer progress in bytes
 * @returns {Promise<void>}
 * @throws {Error} If a push or the rename failed
 */
export async function pushFiles(transport, files, isExecutable, onProgress) {
    const total = files.reduce((sum, file) => sum + file.bytes.length, 0);
    let done = 0;

    for (const file of files) {
        const before = done;

        await transport.push(`${file.remote}.tmp`, file.bytes, (written) => onProgress?.(before + written, total));
        done += file.bytes.length;
    }

    const renames = files.map((file) => `mv -f ${file.remote}.tmp ${file.remote}`);

    if (isExecutable) {
        renames.unshift(`chmod 755 ${files.map((file) => `${file.remote}.tmp`).join(" ")}`);
    }

    await check(transport, renames.join(" && "), "Renaming the pushed files");
}

/**
 * Check that the device is a TC002 with a squashfs res and get its MAC.
 * @param {object} transport Device transport
 * @returns {Promise<string>} MAC address of wlan0, lower case
 * @throws {Error} If the device does not fit
 */
export async function checkDevice(transport) {
    const model = (await transport.shell("getprop ro.product.model")).output.trim();

    if (TC002_MODEL !== model) {
        throw new Error(`The device is no Ulanzi TC002 (model "${model}").`);
    }

    if (!resIsSquashfs((await transport.shell("cat /proc/mounts")).output)) {
        throw new Error(`${RES_MOUNT} is not mounted as squashfs, the device firmware is not supported.`);
    }

    const mac = (await transport.shell("cat /sys/class/net/wlan0/address")).output.trim().toLowerCase();

    if (!MAC_PATTERN.test(mac)) {
        throw new Error(`Could not read the MAC address of wlan0 ("${mac}").`);
    }

    return mac;
}

/**
 * Create the job directory and push the supervisor, which runs the jobs and
 * reads their status. Replacing it by rename leaves a running job untouched.
 * @param {object} transport Device transport
 * @param {Uint8Array} supervisor Supervisor of the package
 * @returns {Promise<void>}
 */
export async function pushSupervisor(transport, supervisor) {
    await check(transport, `mkdir -p ${PKG_DIR}`, "Creating the job directory");
    await pushFiles(transport, [{ bytes: supervisor, remote: JOB_SUPERVISOR }], true);
}

/**
 * Read the status of the last job on the device.
 * @param {object} transport Device transport
 * @returns {Promise<Object<string, string>|null>} Parsed status, null if there is none or the device did not answer
 */
export async function readJobStatus(transport) {
    let status = null;

    try {
        const { exitCode, output } = await transport.shell(`${JOB_SUPERVISOR} job-status ${JOB_DIR}`);

        if (0 === exitCode) {
            status = parseJobStatus(output);

            if (!Object.hasOwn(status, "state")) {
                status = null;
            }
        }
    } catch {
        // A lost device counts as no answer.
    }

    return status;
}

/**
 * Read the state of the device ("supervisor status").
 * @param {object} transport Device transport
 * @returns {Promise<Object<string, string>>} Parsed state
 */
export async function readDeviceState(transport) {
    return parseJobStatus(await check(transport, `${JOB_SUPERVISOR} status`, "Reading the device state"));
}

/**
 * Check whether Pixelix is installed in /data/pixelix (its supervisor exists).
 * @param {object} transport Device transport
 * @returns {Promise<boolean>} True if the installed supervisor exists
 */
export async function hasInstalledSupervisor(transport) {
    return 0 === (await transport.shell("[ -x /data/pixelix/bin/supervisor ]")).exitCode;
}

/**
 * Write a hand-over acknowledge atomically (tmp + rename).
 * @param {object} transport Device transport
 * @param {string} token Hand-over token
 * @param {string} content Acknowledge content
 * @returns {Promise<boolean>} True if it was written
 */
async function writeAck(transport, token, content) {
    const ack = `${JOB_DIR}/ack-${token}`;
    const safeContent = ACK_CONTENT_PATTERN.test(content) ? content : NO_CHECKSUM;
    let isWritten = false;

    try {
        isWritten = 0 === (await transport.shell(`echo ${safeContent} > ${ack}.tmp && mv -f ${ack}.tmp ${ack}`)).exitCode;
    } catch {
        // The device was lost; the hand-over is repeated after the next status.
    }

    return isWritten;
}

/**
 * Push the supervisor and the inputs of a job and start it. A running job is
 * never disturbed: if the status reports one, no input is pushed and no job
 * started (the job lock stays the final authority).
 * @param {object} transport Device transport
 * @param {{name: string, options: string[], getFile: (name: string) => Promise<Uint8Array>}} request
 *        Job name, its options and the package file source
 * @returns {Promise<{started: boolean, busy: boolean, mac: string, status: Object<string, string>|null, exitCode: number, output: string}>}
 *          Result of the start; status is the one of a running job
 * @throws {Error} If the device does not fit or an input could not be pushed
 */
export async function startJob(transport, request) {
    const mac = await checkDevice(transport);

    await pushSupervisor(transport, await request.getFile("supervisor"));

    const running = await readJobStatus(transport);
    let result = { started: false, busy: true, mac, status: running, exitCode: JOB_EXIT.BUSY, output: "" };

    if ((null === running) || ("running" !== running.state)) {
        const { tools, extra } = jobInputs(request.name);

        if (0 < tools.length) {
            await pushFiles(transport, await Promise.all(tools.map(async (name) => ({ bytes: await request.getFile(name), remote: `${JOB_DIR}/${name}` }))), true);
        }

        if (0 < extra.length) {
            await pushFiles(transport, await Promise.all(extra.map(async (name) => ({ bytes: await request.getFile(name), remote: `${JOB_DIR}/${name}` }))), false);
        }

        const command = [JOB_SUPERVISOR, "job", request.name, JOB_DIR, ...request.options].join(" ");
        const { exitCode, output } = await transport.shell(command);

        // The lock refused the job: a job started between the status check and the start, read it to follow it.
        const status = (JOB_EXIT.BUSY === exitCode) ? await readJobStatus(transport) : null;

        result = { started: JOB_EXIT.STARTED === exitCode, busy: JOB_EXIT.BUSY === exitCode, mac, status, exitCode, output };
    }

    return result;
}

/**
 * Wait some time.
 * @param {number} ms Time in ms
 * @returns {Promise<void>}
 */
function delay(ms) {
    return new Promise((resolve) => setTimeout(resolve, ms));
}

/**
 * Follows a job on the device: polls its status, reports the steps and does the hand-overs.
 */
export class JobFollower {
    /**
     * Create the follower.
     * @param {object} transport Device transport
     * @param {object} handlers Inputs and owner interaction
     * @param {(name: string) => Promise<Uint8Array>} handlers.getFile Package file source
     * @param {() => ({bin: Uint8Array, json: Uint8Array}|null)} [handlers.getRestoreBackup] Backup to restore
     * @param {(offer: object, signal: AbortSignal) => Promise<boolean>} [handlers.offerBackup] Show the pulled backup; resolves true
     *        after the download was triggered, false when the signal withdraws the offer
     * @param {number} [handlers.offerPollMs] Time in ms between two status polls while the offer is open
     * @param {(text: string, status: object) => void} [handlers.onStep] Step change
     * @param {(done: number, total: number) => void} [handlers.onProgress] Transfer progress
     * @param {(message: string) => void} [handlers.onMessage] Note for the owner
     * @param {() => boolean} [handlers.isCancelled] Stop following (the job keeps running)
     * @param {(ms: number) => Promise<void>} [handlers.sleep] Wait between two polls
     * @param {string} [handlers.mac] MAC address of the device, used if the status has none
     */
    constructor(transport, handlers) {
        this.transport = transport;
        this.handlers = handlers;
        this.handled = new Set();
        this.shown = null;
        this.previousStep = "";
        this.isOfferWithdrawn = false;
    }

    /**
     * Poll the status until the job ended, the device is lost or the follower is cancelled.
     * @returns {Promise<{result: string, status: object|null, previousStep: string}>}
     *          result: done, failed, rebooted (device gone after the reboot step), lost or cancelled
     */
    async follow() {
        const sleep = this.handlers.sleep ?? delay;
        let outcome = null;
        let failures = 0;
        let lastStatus = null;

        while (null === outcome) {
            const status = await readJobStatus(this.transport);

            if ((null === status) && ("reboot" === lastStatus?.step)) {
                // The device went away after the reboot step: the job is done.
                outcome = { result: "rebooted", status: lastStatus };
            } else if (true === this.handlers.isCancelled?.()) {
                outcome = { result: "cancelled", status: lastStatus };
            } else if (null === status) {
                failures += 1;

                if (LOST_POLLS <= failures) {
                    outcome = { result: "lost", status: lastStatus };
                }
            } else {
                failures = 0;
                lastStatus = status;
                outcome = await this.process(status);
            }

            if (null === outcome) {
                await sleep(POLL_INTERVAL_MS);
            }
        }

        outcome.previousStep = this.previousStep;

        return outcome;
    }

    /**
     * Handle one status of the job.
     * @param {Object<string, string>} status Parsed job status
     * @returns {Promise<{result: string, status: object}|null>} Outcome if the job ended, else null
     */
    async process(status) {
        const key = `${status.step ?? ""}|${status.wait ?? ""}`;
        const action = nextClientAction(status);
        let outcome = null;

        if (key !== this.shown) {
            this.previousStep = (null === this.shown) ? "" : this.shown.split("|")[0];
            this.shown = key;

            const text = stepText(status);

            if ("" !== text) {
                this.handlers.onStep?.(text, status);
            }
        }

        if (ClientAction.DONE === action) {
            outcome = { result: "done", status };
        } else if (ClientAction.FAILED === action) {
            outcome = { result: "failed", status };
        } else if ((ClientAction.POLL !== action) && !this.handled.has(status.wait)) {
            this.handled.add(status.wait);
            await this.handOver(status.wait, action, status);
        } else {
            // Poll again.
        }

        return outcome;
    }

    /**
     * Do the transfer, which the job waits for, and acknowledge it. The
     * acknowledge is written also if the transfer failed: the job then fails
     * at once on its own check (checksum or missing input), before res is
     * touched, instead of waiting for the timeout.
     * @param {string} token Hand-over token
     * @param {string} action Client action of the token
     * @param {Object<string, string>} status Parsed job status
     * @returns {Promise<void>}
     */
    async handOver(token, action, status) {
        let isAcknowledged = false;
        let isChecked = false;

        try {
            isAcknowledged = 0 === (await this.transport.shell(`[ -f ${JOB_DIR}/ack-${token} ]`)).exitCode;
            isChecked = true;
        } catch {
            // The device was lost: not acknowledged, the next status ends the follow or repeats the hand-over.
        }

        if (!isChecked) {
            this.handled.delete(token);
        } else if (isAcknowledged) {
            this.handlers.onMessage?.(`The ${token} hand-over was already done by another client.`);
        } else {
            let content = ACK_DONE;

            try {
                if (ClientAction.PULL_BACKUP === action) {
                    content = await this.pullBackup(status);
                } else if (ClientAction.PUSH_PACKAGE === action) {
                    await this.pushPackage();
                } else {
                    await this.pushBackup();
                }
            } catch (error) {
                this.handlers.onMessage?.(`Failed: ${error.message}`);
                content = (ClientAction.PULL_BACKUP === action) ? NO_CHECKSUM : ACK_DONE;
            }

            if (null === content) {
                // Not to be acknowledged (the owner did not download the backup). A lost device or a job,
                // which ended meanwhile, needs no text: the next status reports it.
                if ((true !== this.handlers.isCancelled?.()) && !this.isOfferWithdrawn) {
                    this.handlers.onMessage?.("The backup was not downloaded, so the job is not continued. It ends by itself after 10 minutes without writing anything.");
                }
            } else if (!(await writeAck(this.transport, token, content))) {
                this.handlers.onMessage?.(`Writing the ${token} acknowledge failed, it is repeated.`);
                this.handled.delete(token);
            }
        }
    }

    /**
     * Pull the backup and its side file, offer them for download and get the acknowledge content.
     * @param {Object<string, string>} status Parsed job status with the checksum of the job
     * @returns {Promise<string|null>} Acknowledge content, null if it must not be acknowledged
     */
    async pullBackup(status) {
        let pulledSha256 = null;
        let bin = null;
        let json = null;

        try {
            bin = await this.transport.pull(`${JOB_DIR}/backup.bin`, this.handlers.onProgress);
            json = await this.transport.pull(`${JOB_DIR}/backup.json`);
            pulledSha256 = await sha256Hex(bin);
        } catch (error) {
            this.handlers.onMessage?.(`Pulling the backup failed: ${error.message}`);
        }

        const deviceSha256 = status.sha256 ?? "";
        let decision = ackDecision({ pulledSha256, deviceSha256, isDownloadTriggered: false });

        if (decision.offerDownload) {
            const mac = status.mac || this.handlers.mac || "";
            const isTriggered = await this.awaitOffer({
                bin,
                json,
                sha256: pulledSha256,
                mac,
                isPristine: "1" === status.pristine,
                names: backupFileNames(mac, new Date()),
            });

            decision = ackDecision({ pulledSha256, deviceSha256, isDownloadTriggered: true === isTriggered });
        } else if (null !== pulledSha256) {
            this.handlers.onMessage?.(`The pulled backup has the SHA-256 ${pulledSha256}, the device has ${deviceSha256}; it is not offered.`);
        }

        return decision.ack;
    }

    /**
     * Offer the pulled backup and wait until the owner triggered the download.
     * The job status is polled meanwhile: if the job no longer waits for the
     * backup (ack timeout, another client acknowledged) or the device is lost,
     * the offer is withdrawn through its abort signal.
     * @param {object} offer Pulled backup, see the offerBackup handler
     * @returns {Promise<boolean>} True if the download was triggered
     */
    async awaitOffer(offer) {
        const controller = new AbortController();
        const pollMs = this.handlers.offerPollMs ?? OFFER_POLL_MS;
        let isSettled = false;
        let timer = null;
        let wake = null;

        this.isOfferWithdrawn = false;

        const offered = Promise.resolve(this.handlers.offerBackup?.(offer, controller.signal)).then((isTriggered) => {
            isSettled = true;
            clearTimeout(timer);
            wake?.();
            return true === isTriggered;
        }, () => {
            isSettled = true;
            clearTimeout(timer);
            wake?.();
            return false;
        });

        while (!isSettled && !controller.signal.aborted) {
            await new Promise((resolve) => {
                wake = resolve;
                timer = setTimeout(resolve, pollMs);
            });

            if (!isSettled) {
                const current = (true === this.handlers.isCancelled?.()) ? null : await readJobStatus(this.transport);
                const isLost = true === this.handlers.isCancelled?.();

                if (isLost || ((null !== current) && (ClientAction.PULL_BACKUP !== nextClientAction(current)))) {
                    this.isOfferWithdrawn = true;
                    controller.abort();
                }
            }
        }

        // A withdrawn offer is never acknowledged, also if the download was triggered meanwhile.
        return controller.signal.aborted ? false : offered;
    }

    /**
     * Push program, supervisor and the data archive into the package folder.
     * @returns {Promise<void>}
     */
    async pushPackage() {
        const programs = await Promise.all(PACKAGE_PROGRAMS.map(async (name) => ({ bytes: await this.handlers.getFile(name), remote: `${PKG_DIR}/${name}` })));
        const data = { bytes: await this.handlers.getFile(PACKAGE_DATA), remote: `${PKG_DIR}/${PACKAGE_DATA}` };

        await pushFiles(this.transport, programs, true, this.handlers.onProgress);
        await pushFiles(this.transport, [data], false, this.handlers.onProgress);
    }

    /**
     * Push the backup to restore and its side file into the job directory.
     * @returns {Promise<void>}
     * @throws {Error} If no backup was chosen
     */
    async pushBackup() {
        const backup = this.handlers.getRestoreBackup?.() ?? null;

        if (null === backup) {
            throw new Error("The restore job waits for its backup, but no backup file is selected on this page. The job fails without writing anything; select the backup and start the restore again.");
        }

        await pushFiles(this.transport, [
            { bytes: backup.bin, remote: `${JOB_DIR}/backup.bin` },
            { bytes: backup.json, remote: `${JOB_DIR}/backup.json` },
        ], false, this.handlers.onProgress);
    }
}
