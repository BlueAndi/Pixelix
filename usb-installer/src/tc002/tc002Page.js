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
 * Steps of the Ulanzi TC002 path of the USB installer: Connect, State,
 * Back up, Install and Restore. The procedure runs on the device as a
 * detached job; this page only transports files and shows the progress
 * (see jobClient.js).
 */

import { AdbConnectError, ConnectFailure, isWebUsbSupported, requestUsbPermission, Tc002AdbTransport, waitForUsbConnect } from "./adbTransport.js";
import {
    backupMetaText,
    checkDevice,
    createRescue,
    endReport,
    hasInstalledSupervisor,
    installationText,
    JOB_EXIT,
    JOB_LOG,
    JobFollower,
    pickBackupFiles,
    pushSupervisor,
    readDeviceState,
    readJobStatus,
    recordBackupDownload,
    RESCUE_COMMAND,
    RESCUE_WAIT_DEVICE_MS,
    RESCUE_WAIT_GONE_MS,
    RESCUE_WAIT_RETURN_MS,
    RescuePhase,
    rescueStep,
    rescueText,
    restoreNeedsConfirmation,
    sha256Hex,
    startJob,
} from "./jobClient.js";

/** Number of leading SHA-256 hex digits used as cache-busting query of a package file URL. */
const FILE_CACHE_KEY_LENGTH = 16;

/** Maximum number of characters of the job log shown on the page. */
const MAX_LOG_LENGTH = 48000;

/** Time in ms until the object URL of a downloaded backup file is released. */
const DOWNLOAD_URL_LIFETIME_MS = 60000;

/** Time in ms to wait after a USB connect event, until the device is opened. */
const RECONNECT_DELAY_MS = 1500;

/** Attempts to open the device after it came back from the rescue reconnect. */
const RESCUE_CONNECT_TRIES = 5;

/** Time in ms between two attempts to open the device after the rescue reconnect. */
const RESCUE_CONNECT_RETRY_MS = 1000;

/** Owner names of the jobs. */
const JOB_TITLES = Object.freeze({
    backup: "Back up",
    install: "Install Pixelix",
    restore: "Restore",
    update: "Update",
});

/** Step of the page, which belongs to a job. */
const JOB_STEPS = Object.freeze({
    backup: "tc002-backup",
    install: "tc002-install",
    restore: "tc002-restore",
});

/** Owner labels of the device state keys of "supervisor status". */
const STATE_LABELS = Object.freeze({
    "res": "res partition",
    "boot-attempts": "Failed starts",
    "job": "Job",
    "mem-available-kib": "Free memory (KiB)",
    "data-free-kib": "Free in /data (KiB)",
    "mac": "MAC address",
    "program-version": "Installed Pixelix version",
    "supervisor-version": "Installed supervisor version",
});

/** Owner hints of a failed connect. */
const CONNECT_HINTS = Object.freeze({
    [ConnectFailure.BUSY]: "Run \"adb kill-server\" on this computer, close other adb tools and connect again.",
    [ConnectFailure.ACCESS_DENIED]: "Install the WinUSB driver for \"Zkswe\" with Zadig (see below), plug the device in again and connect again.",
    [ConnectFailure.NOT_SELECTED]: "If the TC002 is not listed, see the hints below.",
});

/**
 * Release a byte buffer as file download.
 * @param {Uint8Array} bytes Content
 * @param {string} name File name
 * @returns {void}
 */
function downloadBytes(bytes, name) {
    const url = URL.createObjectURL(new Blob([bytes], { type: "application/octet-stream" }));
    const link = document.createElement("a");

    link.href = url;
    link.download = name;
    link.hidden = true;
    document.body.append(link);
    link.click();
    link.remove();
    window.setTimeout(() => URL.revokeObjectURL(url), DOWNLOAD_URL_LIFETIME_MS);
}

/**
 * Scroll an element into view, without animation if the owner prefers reduced motion.
 * @param {HTMLElement} element Element to bring into view
 * @param {ScrollLogicalPosition} block Vertical alignment
 * @returns {void}
 */
function revealElement(element, block) {
    const isReducedMotion = window.matchMedia?.("(prefers-reduced-motion: reduce)")?.matches ?? false;

    element.scrollIntoView({ behavior: isReducedMotion ? "auto" : "smooth", block });
}

/**
 * Read a selected file.
 * @param {File} file Selected file
 * @returns {Promise<Uint8Array>} Content
 */
async function readFile(file) {
    return new Uint8Array(await file.arrayBuffer());
}

/**
 * The TC002 steps of the installer page.
 */
export class Tc002Page {
    /**
     * Create the page part and register its event handlers.
     * @param {object} context Functions of the installer page
     * @param {(message: string, status?: string) => void} context.addStatus Add a line to the installer status
     * @param {(stepId: string, state: string) => void} context.setStepState Set the state label of a step
     * @param {() => void} context.onBusyChange Called when a connect or job starts or ends
     */
    constructor(context) {
        this.context = context;
        this.target = null;
        this.transport = null;
        this.mac = "";
        this.files = new Map();
        this.isWorking = false;
        this.isFollowing = false;
        this.isResumePending = false;
        this.isRescuing = false;
        this.lastStep = "";
        this.restoreBackup = null;
        this.offerResolve = null;
        this.offer = null;
        this.offerDownloads = { bin: false, json: false };
        this.rescue = createRescue();
        this.rescueAbort = null;
        this.elements = {
            flow: document.getElementById("tc002-flow"),
            connectButton: document.getElementById("tc002-connect-button"),
            connectStatus: document.getElementById("tc002-connect-status"),
            driverHelp: document.getElementById("tc002-driver-help"),
            stateIntro: document.getElementById("tc002-state-intro"),
            stateList: document.getElementById("tc002-state-list"),
            lastJob: document.getElementById("tc002-last-job"),
            refreshButton: document.getElementById("tc002-refresh-button"),
            logButton: document.getElementById("tc002-log-button"),
            log: document.getElementById("tc002-log"),
            backupButton: document.getElementById("tc002-backup-button"),
            installButton: document.getElementById("tc002-install-button"),
            restoreFiles: document.getElementById("tc002-restore-files"),
            wipeData: document.getElementById("tc002-wipe-data"),
            restoreButton: document.getElementById("tc002-restore-button"),
            restoreConfirm: document.getElementById("tc002-restore-confirm"),
            restoreConfirmText: document.getElementById("tc002-restore-confirm-text"),
            restoreForceButton: document.getElementById("tc002-restore-force-button"),
            jobStep: document.getElementById("step-tc002-job"),
            jobTitle: document.getElementById("tc002-job-title"),
            jobStepText: document.getElementById("tc002-job-step"),
            progressWrap: document.getElementById("tc002-progress-wrap"),
            progress: document.getElementById("tc002-progress"),
            progressLabel: document.getElementById("tc002-progress-label"),
            backupOffer: document.getElementById("tc002-backup-offer"),
            backupNames: document.getElementById("tc002-backup-names"),
            backupSha: document.getElementById("tc002-backup-sha"),
            downloadButtons: {
                bin: document.getElementById("tc002-download-bin-button"),
                json: document.getElementById("tc002-download-json-button"),
            },
            report: document.getElementById("tc002-report"),
            reportTitle: document.getElementById("tc002-report-title"),
            reportLines: document.getElementById("tc002-report-lines"),
            grantButton: document.getElementById("tc002-grant-button"),
            rescueButton: document.getElementById("tc002-rescue-button"),
            rescueCancelButton: document.getElementById("tc002-rescue-cancel-button"),
            rescueStatus: document.getElementById("tc002-rescue-status"),
        };

        this.elements.connectButton.addEventListener("click", () => this.connect());
        this.elements.refreshButton.addEventListener("click", () => this.refreshState());
        this.elements.logButton.addEventListener("click", () => this.showJobLog());
        this.elements.backupButton.addEventListener("click", () => this.runJob("backup", []));
        this.elements.installButton.addEventListener("click", () => this.runJob("install", []));
        this.elements.restoreButton.addEventListener("click", () => this.restore(false));
        this.elements.restoreForceButton.addEventListener("click", () => this.restore(true));
        this.elements.restoreFiles.addEventListener("change", () => this.handleRestoreSelection());
        this.elements.downloadButtons.bin.addEventListener("click", () => this.downloadBackupFile("bin"));
        this.elements.downloadButtons.json.addEventListener("click", () => this.downloadBackupFile("json"));
        this.elements.grantButton.addEventListener("click", () => this.grantAccess());
        this.elements.rescueButton.addEventListener("click", () => this.startRescue());
        this.elements.rescueCancelButton.addEventListener("click", () => this.rescueAbort?.abort());
        window.addEventListener("beforeunload", (event) => this.handleBeforeUnload(event));

        if (isWebUsbSupported()) {
            navigator.usb.addEventListener("connect", () => this.handleUsbConnect());
        }
    }

    /**
     * Check whether a connect or a job keeps the page busy; the version and board must not change meanwhile.
     * @returns {boolean} True if busy
     */
    isBusy() {
        return this.isWorking || this.isFollowing || this.isRescuing;
    }

    /**
     * Select the TC002 target of a release, or leave the TC002 path (null).
     * @param {object|null} target TC002 target of the release manifest ({board, kind, version, files})
     * @returns {Promise<void>}
     */
    async setTarget(target) {
        if (target !== this.target) {
            this.target = target;
            this.files.clear();
            this.isResumePending = false;
            await this.disconnect();
            this.context.setStepState("tc002-connect", "Waiting");
            this.elements.connectStatus.textContent = isWebUsbSupported()
                ? "Choose the USB device to connect the TC002."
                : "This browser has no WebUSB. Use Chrome or Edge on a desktop computer.";
        }

        this.elements.flow.hidden = (null === target);
        this.updateControls();
    }

    /**
     * Synchronize the buttons with the connection and job state.
     * @returns {void}
     */
    updateControls() {
        const isReady = (null !== this.transport) && !this.isBusy();

        this.elements.connectButton.disabled = (null === this.target) || this.isBusy() || !isWebUsbSupported();
        this.elements.connectButton.textContent = (null === this.transport) ? "Choose USB device" : "Connect again";
        this.elements.refreshButton.disabled = !isReady;
        this.elements.logButton.disabled = (null === this.transport) || this.isWorking;
        this.elements.backupButton.disabled = !isReady;
        this.elements.installButton.disabled = !isReady;
        this.elements.restoreFiles.disabled = !isReady;
        this.elements.restoreButton.disabled = !isReady || (0 === this.elements.restoreFiles.files.length);
        this.elements.restoreForceButton.disabled = !isReady;
        this.elements.grantButton.disabled = (null === this.target) || this.isBusy() || !isWebUsbSupported();
        this.elements.rescueButton.disabled = (null === this.target) || (null !== this.transport) || this.isBusy() || !isWebUsbSupported();
        this.elements.rescueCancelButton.hidden = !this.isRescuing;
    }

    /**
     * Mark the page busy or idle and let the installer update its controls.
     * @param {boolean} isWorking True while a connect, a job start or a refresh runs
     * @returns {void}
     */
    setWorking(isWorking) {
        this.isWorking = isWorking;
        this.updateControls();
        this.context.onBusyChange();
    }

    /**
     * Get a file of the TC002 package of the selected release, checked against its SHA-256.
     * @param {string} name File name in the package manifest
     * @returns {Promise<Uint8Array>} Content
     * @throws {Error} If the file is not in the package, cannot be downloaded or is damaged
     */
    async getFile(name) {
        if (!this.files.has(name)) {
            const entry = this.target?.files?.find((file) => file.name === name);

            if (undefined === entry) {
                throw new Error(`The TC002 package of this version has no ${name}.`);
            }

            const response = await fetch(`./${entry.url}?v=${entry.sha256.slice(0, FILE_CACHE_KEY_LENGTH)}`);

            if (!response.ok) {
                throw new Error(`Could not download ${name} (${response.status}).`);
            }

            const bytes = new Uint8Array(await response.arrayBuffer());

            if ((bytes.length !== entry.size) || (await sha256Hex(bytes) !== entry.sha256.toLowerCase())) {
                throw new Error(`${name} failed its SHA-256 check.`);
            }

            this.files.set(name, bytes);
        }

        return this.files.get(name);
    }

    /**
     * Ask the owner to choose the device, connect it and show its state.
     * @returns {Promise<void>}
     */
    async connect() {
        this.setWorking(true);
        this.elements.connectStatus.textContent = "Choose the TC002 (\"Zkswe\") in the browser dialog.";

        try {
            await this.disconnect();
            await this.attach(await Tc002AdbTransport.request());
        } catch (error) {
            this.reportConnectError(error);
        } finally {
            this.setWorking(false);
        }
    }

    /**
     * Report a failed connect with its hint.
     * @param {Error} error Connect error
     * @returns {void}
     */
    reportConnectError(error) {
        const hint = (error instanceof AdbConnectError) ? (CONNECT_HINTS[error.kind] ?? "") : "";

        this.elements.connectStatus.textContent = `${error.message} ${hint}`.trim();
        this.context.setStepState("tc002-connect", "Failed");
        this.context.addStatus(error.message, "error");

        if ((error instanceof AdbConnectError) && (ConnectFailure.OTHER !== error.kind)) {
            this.elements.driverHelp.open = true;
        }
    }

    /**
     * Take over a connected device: check it, push the supervisor, show the
     * state and resume a running job or show how the last one ended.
     * @param {Tc002AdbTransport} transport Connected transport
     * @returns {Promise<void>}
     */
    async attach(transport) {
        this.transport = transport;
        transport.adb.disconnected.then(() => this.handleDisconnect(transport), () => this.handleDisconnect(transport));

        try {
            this.elements.connectStatus.textContent = "Checking the device…";
            this.mac = await checkDevice(transport);
            this.elements.connectStatus.textContent = "Loading the supervisor of the chosen version…";
            await pushSupervisor(transport, await this.getFile("supervisor"));
        } catch (error) {
            await this.disconnect();
            throw error;
        }

        // The job status is read first: a job, which runs since an earlier connection, is followed and its hand-overs continued.
        const status = await readJobStatus(transport);

        this.isResumePending = false;
        this.lastStep = "";
        this.elements.connectStatus.textContent = `Connected to the TC002 ${this.mac}.`;
        this.context.setStepState("tc002-connect", "Connected");
        this.context.addStatus(`Connected to the Ulanzi TC002 ${this.mac}.`, "success");

        try {
            await this.showState();
        } catch (error) {
            this.context.addStatus(`Reading the device state failed: ${error.message}`, "error");
        }

        if ("running" === status?.state) {
            this.context.addStatus(`The job "${JOB_TITLES[status.job] ?? status.job}" runs on the device, continuing it.`);
            this.follow(status.job);
        } else if (null !== status) {
            this.showLastJob(status);
        } else {
            // No job ran since the device started.
        }
    }

    /**
     * Close the connection on purpose.
     * @returns {Promise<void>}
     */
    async disconnect() {
        const transport = this.transport;

        this.transport = null;

        if (null !== transport) {
            await transport.close();
        }

        this.updateControls();
    }

    /**
     * Handle a lost connection.
     * @param {Tc002AdbTransport} transport Transport, which was disconnected
     * @returns {void}
     */
    handleDisconnect(transport) {
        if (transport === this.transport) {
            const isReboot = this.isFollowing && ("reboot" === this.lastStep);

            this.transport = null;
            this.isResumePending = this.isFollowing && !isReboot;

            if (isReboot) {
                this.elements.connectStatus.textContent = "The device reboots.";
                this.context.setStepState("tc002-connect", "Waiting");
            } else {
                this.elements.connectStatus.textContent = "The connection to the device was lost. A running job keeps running on the device; connect again to continue it.";
                this.context.setStepState("tc002-connect", "Lost");
                this.context.addStatus("The USB connection to the TC002 was lost.", "error");
            }

            // An offered backup is not acknowledged any more; after the reconnect it is pulled and offered again.
            this.offerResolve?.(false);
            this.offerResolve = null;
            this.updateControls();
        }
    }

    /**
     * Reconnect a device, which comes back while a job was followed (permission granted earlier).
     * @returns {Promise<void>}
     */
    async handleUsbConnect() {
        if ((null !== this.target) && (null === this.transport) && this.isResumePending && !this.isBusy()) {
            this.setWorking(true);

            try {
                await new Promise((resolve) => window.setTimeout(resolve, RECONNECT_DELAY_MS));
                const transport = await Tc002AdbTransport.reconnect();

                if (null !== transport) {
                    this.context.addStatus("The TC002 is back, reconnecting.");
                    await this.attach(transport);
                }
            } catch (error) {
                this.reportConnectError(error);
            } finally {
                this.setWorking(false);
            }
        }
    }

    /**
     * Warn before the page is closed while a job is followed (the job itself keeps running).
     * @param {BeforeUnloadEvent} event Unload event
     * @returns {void}
     */
    handleBeforeUnload(event) {
        if (this.isFollowing) {
            event.preventDefault();
        }
    }

    /**
     * Read and show the device state ("supervisor status").
     * @returns {Promise<void>}
     */
    async showState() {
        const state = await readDeviceState(this.transport);
        const items = [];

        for (const [key, label] of Object.entries(STATE_LABELS)) {
            if (Object.hasOwn(state, key)) {
                const term = document.createElement("dt");
                const value = document.createElement("dd");

                term.textContent = label;
                value.textContent = ("" === state[key]) ? "–" : state[key];
                items.push(term, value);
            }
        }

        this.elements.stateList.replaceChildren(...items);
        this.elements.stateList.hidden = false;
        this.elements.stateIntro.textContent = installationText(state, await hasInstalledSupervisor(this.transport));
        this.context.setStepState("tc002-state", "Ready");
    }

    /**
     * Refresh the device state on request.
     * @returns {Promise<void>}
     */
    async refreshState() {
        this.setWorking(true);

        try {
            await this.showState();
            const status = await readJobStatus(this.transport);

            if (null !== status) {
                this.showLastJob(status);
            }
        } catch (error) {
            this.context.addStatus(`Reading the device state failed: ${error.message}`, "error");
        } finally {
            this.setWorking(false);
        }
    }

    /**
     * Show how the last job ended.
     * @param {Object<string, string>} status Parsed job status
     * @returns {void}
     */
    showLastJob(status) {
        const title = JOB_TITLES[status.job] ?? status.job;
        let text = `Last job: ${title}, ${status.state}.`;

        if ("done" === status.state || "failed" === status.state) {
            const report = endReport(status);

            text = `Last job: ${title}. ${report.title} ${report.lines.join(" ")}`.trim();

            if (report.offerRestore) {
                this.context.setStepState("tc002-restore", "Needed");
            }
        }

        this.elements.lastJob.textContent = text;
        this.elements.lastJob.hidden = false;
    }

    /**
     * Show the job log of the device.
     * @returns {Promise<void>}
     */
    async showJobLog() {
        try {
            const { exitCode, output } = await this.transport.shell(`cat ${JOB_LOG}`);

            this.elements.log.textContent = (0 === exitCode) ? output.slice(-MAX_LOG_LENGTH) : "No job log on the device.";
            this.elements.log.hidden = false;
        } catch (error) {
            this.context.addStatus(`Reading the job log failed: ${error.message}`, "error");
        }
    }

    /**
     * A new backup selection withdraws the confirmation, which was asked for the previous one.
     * @returns {void}
     */
    handleRestoreSelection() {
        this.elements.restoreConfirm.hidden = true;
        this.updateControls();
    }

    /**
     * Restore the selected backup. A .bin without its .json gets a side file
     * with the MAC of the connected device, its SHA-256 and pristine false,
     * after the owner confirmed it.
     * @param {boolean} isForced True after the owner confirmed a foreign or non-pristine backup or one without info file (--force)
     * @returns {Promise<void>}
     */
    async restore(isForced) {
        try {
            const selected = pickBackupFiles(this.elements.restoreFiles.files, isForced);
            const bin = await readFile(selected.bin);
            const json = (null === selected.json)
                ? new TextEncoder().encode(backupMetaText(this.mac, await sha256Hex(bin), false))
                : await readFile(selected.json);

            this.restoreBackup = { bin, json };
        } catch (error) {
            if (true === error.isMissingInfo) {
                this.elements.restoreConfirmText.textContent = `${error.message} Restore it anyway? Nothing was written so far.`;
                this.elements.restoreConfirm.hidden = false;
                this.elements.restoreForceButton.focus({ preventScroll: true });
            } else {
                this.context.addStatus(error.message, "error");
                this.context.setStepState("tc002-restore", "Failed");
            }

            return;
        }

        const options = (isForced ? ["--force"] : []).concat(this.elements.wipeData.checked ? ["--wipe-data"] : []);

        this.elements.restoreConfirm.hidden = true;
        await this.runJob("restore", options);
    }

    /**
     * Push the inputs of a job, start it and follow it. A job, which runs
     * already, is followed instead (its inputs stay untouched).
     * @param {string} name Name of the job: backup, install or restore
     * @param {string[]} options Options of the job
     * @returns {Promise<void>}
     */
    async runJob(name, options) {
        let start = null;

        this.setWorking(true);
        this.showJob(name);
        this.setJobStep("Preparing the job…", null);

        try {
            start = await startJob(this.transport, { name, options, getFile: (file) => this.getFile(file) });
        } catch (error) {
            this.finishJob(name, { isSuccess: false, title: `Starting the job failed: ${error.message}`, lines: [], offerRestore: false });
        } finally {
            this.setWorking(false);
        }

        if (null === start) {
            // Reported above.
        } else if (start.started) {
            this.context.addStatus(`${JOB_TITLES[name]} started on the device.`);
            this.follow(name);
        } else if (start.busy && ("running" === start.status?.state)) {
            this.context.addStatus(`Another job (${start.status.job}) runs on the device, ${JOB_TITLES[name]} was not started. Following the running job.`, "error");
            this.follow(start.status.job);
        } else if (start.busy) {
            this.finishJob(name, { isSuccess: false, title: `Another job runs on the device, ${JOB_TITLES[name]} was not started.`, lines: [], offerRestore: false });
        } else {
            const what = (JOB_EXIT.USAGE === start.exitCode) ? "rejected its arguments" : `failed (exit code ${start.exitCode})`;

            this.finishJob(name, { isSuccess: false, title: `Starting the job ${what}.`, lines: [start.output.trim()].filter(Boolean), offerRestore: false });
        }
    }

    /**
     * Follow a running job until it ends or the device is lost.
     * @param {string} name Name of the job
     * @returns {Promise<void>}
     */
    async follow(name) {
        const transport = this.transport;
        const follower = new JobFollower(transport, {
            getFile: (file) => this.getFile(file),
            getRestoreBackup: () => this.restoreBackup,
            offerBackup: (offer, signal) => this.offerBackup(offer, signal),
            onStep: (text, status) => {
                this.lastStep = status.step ?? "";
                this.setJobStep(text, null);
            },
            onProgress: (done, total) => this.setJobProgress(done, total),
            onMessage: (message) => this.context.addStatus(message),
            isCancelled: () => (transport !== this.transport) || !transport.isConnected,
            mac: this.mac,
        });

        this.isFollowing = true;
        this.showJob(name);
        this.updateControls();
        this.context.onBusyChange();

        try {
            const outcome = await follower.follow();

            this.handleOutcome(name, outcome);
        } catch (error) {
            this.finishJob(name, { isSuccess: false, title: `Following the job failed: ${error.message}`, lines: [], offerRestore: false });
        } finally {
            this.isFollowing = false;
            this.hideBackupOffer();
            this.updateControls();
            this.context.onBusyChange();
        }

        if ((null !== this.transport) && (transport === this.transport) && transport.isConnected) {
            await this.refreshState();
        }
    }

    /**
     * Report the outcome of a followed job.
     * @param {string} name Name of the job
     * @param {{result: string, status: object|null, previousStep: string}} outcome Outcome of the follower
     * @returns {void}
     */
    handleOutcome(name, outcome) {
        const job = outcome.status?.job ?? name;

        if (("done" === outcome.result) || ("failed" === outcome.result)) {
            const report = endReport(outcome.status, outcome.previousStep);

            this.finishJob(job, report);

            if (("restore" === job) && restoreNeedsConfirmation(outcome.status)) {
                this.elements.restoreConfirmText.textContent = `${report.title} Restore it anyway? Nothing was written so far.`;
                this.elements.restoreConfirm.hidden = false;
            }
        } else if ("rebooted" === outcome.result) {
            this.finishJob(job, endReport({ job, state: "done" }));
        } else {
            this.isResumePending = true;
            this.setJobState("Lost");
            this.setJobStep("The device does not answer any more. The job keeps running on the device; connect again (step 03) to continue it.", null);
            this.context.addStatus("Lost the device while following the job. Connect again to continue.", "error");
        }
    }

    /**
     * Show the job panel for a job.
     * @param {string} name Name of the job
     * @returns {void}
     */
    showJob(name) {
        this.elements.jobStep.hidden = false;
        this.elements.jobTitle.textContent = JOB_TITLES[name] ?? name;
        this.elements.report.hidden = true;
        this.elements.progressWrap.hidden = false;
        this.setJobState("Running");
        revealElement(this.elements.jobStep, "start");

        if (Object.hasOwn(JOB_STEPS, name)) {
            this.context.setStepState(JOB_STEPS[name], "Running");
        }
    }

    /**
     * Set the state label of the job panel.
     * @param {string} state State text
     * @returns {void}
     */
    setJobState(state) {
        this.context.setStepState("tc002-job", state);
    }

    /**
     * Show the current step; the progress bar is indeterminate, because a step has no progress value.
     * @param {string} text Step text
     * @param {number|null} percent Progress in percent, null for indeterminate
     * @returns {void}
     */
    setJobStep(text, percent) {
        this.elements.jobStepText.textContent = text;

        if (null === percent) {
            this.elements.progress.removeAttribute("value");
            this.elements.progressLabel.textContent = "";
        } else {
            this.elements.progress.value = percent;
            this.elements.progressLabel.textContent = `${percent}%`;
        }
    }

    /**
     * Show the progress of a transfer.
     * @param {number} done Bytes transferred
     * @param {number} total Bytes in total
     * @returns {void}
     */
    setJobProgress(done, total) {
        if (0 < total) {
            const percent = Math.min(100, Math.floor((done / total) * 100));

            this.elements.progress.value = percent;
            this.elements.progressLabel.textContent = `${percent}%`;
        }
    }

    /**
     * Show the end of a job.
     * @param {string} name Name of the job
     * @param {{isSuccess: boolean, title: string, lines: string[], offerRestore: boolean}} report Owner report
     * @returns {void}
     */
    finishJob(name, report) {
        const items = report.lines.map((line) => {
            const item = document.createElement("li");

            item.textContent = line;
            return item;
        });

        this.elements.jobStep.hidden = false;
        this.elements.progressWrap.hidden = true;
        this.elements.jobStepText.textContent = "";
        this.elements.reportTitle.textContent = report.title;
        this.elements.reportLines.replaceChildren(...items);
        this.elements.report.className = `alert tc002-report ${report.isSuccess ? "alert-success" : "alert-danger"}`;
        this.elements.report.hidden = false;
        this.setJobState(report.isSuccess ? "Complete" : "Failed");

        if (Object.hasOwn(JOB_STEPS, name)) {
            this.context.setStepState(JOB_STEPS[name], report.isSuccess ? "Complete" : "Failed");
        }

        if (report.offerRestore) {
            this.context.setStepState("tc002-restore", "Needed");
        }

        this.context.addStatus([report.title, ...report.lines].join(" "), report.isSuccess ? "success" : "error");
    }

    /**
     * Offer the pulled backup for download, one button per file. Resolves after
     * the owner started both downloads, or with false when the job no longer
     * waits for it (signal).
     * @param {{bin: Uint8Array, json: Uint8Array, sha256: string, isPristine: boolean, names: {bin: string, json: string}}} offer Pulled backup
     * @param {AbortSignal} [signal] Withdraws the offer
     * @returns {Promise<boolean>} True after both downloads were triggered
     */
    offerBackup(offer, signal) {
        this.offer = offer;
        this.offerDownloads = { bin: false, json: false };
        this.elements.backupNames.textContent = `${offer.names.bin}, ${offer.names.json} (${offer.isPristine ? "original Ulanzi firmware" : "taken with Pixelix installed"})`;
        this.elements.backupSha.textContent = offer.sha256;
        this.elements.backupOffer.hidden = false;
        this.elements.downloadButtons.bin.disabled = false;
        this.elements.downloadButtons.json.disabled = false;
        revealElement(this.elements.backupOffer, "center");
        this.elements.downloadButtons.bin.focus({ preventScroll: true });
        this.setJobStep("Waiting for the download of the backup", null);
        this.context.addStatus(`Backup read, SHA-256 ${offer.sha256}. Download both files to continue.`);

        return new Promise((resolve) => {
            this.offerResolve = resolve;
            signal?.addEventListener("abort", () => {
                if (this.offerResolve === resolve) {
                    this.context.addStatus("The job no longer waits for the backup, the download offer was withdrawn.");
                    this.hideBackupOffer();
                }
            });
        });
    }

    /**
     * Download one file of the offered backup; each file has its own click,
     * because a browser may block a second download of the same click. The
     * job continues after both files were downloaded.
     * @param {string} kind File to download: "bin" or "json"
     * @returns {void}
     */
    downloadBackupFile(kind) {
        const offer = this.offer;

        if (null !== offer) {
            const result = recordBackupDownload(this.offerDownloads, kind);

            downloadBytes(offer[kind], offer.names[kind]);
            this.elements.downloadButtons[kind].disabled = true;
            this.offerDownloads = result.downloaded;

            if (result.isComplete) {
                this.context.addStatus(`Backup downloaded as ${offer.names.bin} and ${offer.names.json} (SHA-256 ${offer.sha256}). Keep both files.`, "success");
                this.offerResolve?.(true);
                this.offerResolve = null;
            } else {
                this.context.addStatus(`Downloaded ${offer.names[kind]}. Now download ${offer.names[result.nextKind]} too: the restore needs both files.`);
                this.elements.downloadButtons[result.nextKind].focus({ preventScroll: true });
            }
        }
    }

    /**
     * Hide the backup offer; an unanswered offer is resolved without download.
     * @returns {void}
     */
    hideBackupOffer() {
        this.offerResolve?.(false);
        this.offerResolve = null;
        this.offer = null;
        this.elements.backupOffer.hidden = true;
    }

    /**
     * Let the owner allow the browser to use the TC002, which the rescue needs once.
     * @returns {Promise<void>}
     */
    async grantAccess() {
        try {
            const isGranted = await requestUsbPermission();

            this.elements.rescueStatus.textContent = isGranted
                ? "Access granted. Start the rescue now."
                : "No device was chosen. The TC002 is listed only during about 2.5 s after power-on; try again.";
        } catch (error) {
            this.elements.rescueStatus.textContent = error.message;
        }
    }

    /**
     * Advance the rescue and show its state.
     * @param {string} event Rescue event, see rescueStep()
     * @param {string} [reason] Owner text of a failure
     * @returns {void}
     */
    setRescue(event, reason = "") {
        const labels = { [RescuePhase.IDLE]: "Waiting", [RescuePhase.DONE]: "Complete", [RescuePhase.FAILED]: "Failed" };

        this.rescue = rescueStep(this.rescue, event, reason);
        this.elements.rescueStatus.textContent = rescueText(this.rescue);
        this.context.setStepState("tc002-rescue", labels[this.rescue.phase] ?? "Running");

        if (RescuePhase.FAILED === this.rescue.phase) {
            this.context.addStatus(this.rescue.reason, "error");
        }
    }

    /**
     * Rescue a device, which drops USB about 2.5 s after power-on: wait for it,
     * send the reconnect command within the window, wait for it to come back,
     * connect it and show its state.
     * @returns {Promise<void>}
     */
    async startRescue() {
        const controller = new AbortController();
        let transport = null;

        this.rescueAbort = controller;
        this.isRescuing = true;
        this.setRescue("start");
        this.updateControls();
        this.context.onBusyChange();

        try {
            await this.disconnect();

            if (!(await waitForUsbConnect(RESCUE_WAIT_DEVICE_MS, controller.signal))) {
                this.setRescue(controller.signal.aborted ? "cancel" : "timeout");
            } else {
                // Within the USB window: open the device and send the command at once.
                this.setRescue("device-seen");
                transport = await Tc002AdbTransport.reconnect();

                if (null === transport) {
                    throw new Error("the TC002 was gone before it could be opened.");
                }

                await transport.sendDetached(RESCUE_COMMAND);
                this.setRescue("sent");
                this.context.addStatus("Rescue command sent to the TC002.");
                transport = await this.awaitRescueReturn(transport, controller.signal);

                if (null !== transport) {
                    this.setRescue("connected");
                    this.context.addStatus("The TC002 stays connected over USB.", "success");
                }
            }
        } catch (error) {
            await transport?.close();
            transport = null;
            this.setRescue("fail", `The attempt failed: ${error.message}`);
        } finally {
            this.isRescuing = false;
            this.rescueAbort = null;
            this.updateControls();
            this.context.onBusyChange();
        }

        if (null !== transport) {
            this.setWorking(true);

            try {
                await this.attach(transport);
            } catch (error) {
                this.reportConnectError(error);
            } finally {
                this.setWorking(false);
            }
        }
    }

    /**
     * Wait until the device dropped USB after the rescue command and came back, then open it.
     * @param {Tc002AdbTransport} transport Transport, over which the command was sent
     * @param {AbortSignal} signal Cancels the wait
     * @returns {Promise<Tc002AdbTransport|null>} Connected transport, null on timeout or cancel
     * @throws {Error} If the device came back, but could not be opened
     */
    async awaitRescueReturn(transport, signal) {
        let result = null;

        if (!(await transport.waitForDisconnect(RESCUE_WAIT_GONE_MS))) {
            // The device kept USB (e.g. a device in the Ulanzi fallback with the USB keeper).
            result = transport;
        } else if (!(await waitForUsbConnect(RESCUE_WAIT_RETURN_MS, signal))) {
            await transport.close();
            this.setRescue(signal.aborted ? "cancel" : "timeout");
        } else {
            let lastError = null;

            await transport.close();
            this.setRescue("device-back");

            for (let tries = 0; (null === result) && (RESCUE_CONNECT_TRIES > tries); tries += 1) {
                await new Promise((resolve) => window.setTimeout(resolve, RESCUE_CONNECT_RETRY_MS));

                try {
                    result = await Tc002AdbTransport.reconnect();
                } catch (error) {
                    lastError = error;
                }
            }

            if (null === result) {
                throw lastError ?? new Error("the TC002 came back, but it could not be opened.");
            }
        }

        return result;
    }
}
