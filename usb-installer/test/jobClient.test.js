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
 * Tests of the TC002 job client: status format, hand-overs, resume and owner texts.
 * The device is replaced by a fake transport, which replays job status texts.
 */

import { test } from "node:test";
import assert from "node:assert/strict";

import {
    ackDecision,
    backupFileNames,
    backupMetaText,
    ClientAction,
    createRescue,
    endReport,
    errorText,
    installationText,
    JOB_DIR,
    JobFollower,
    nextClientAction,
    parseJobStatus,
    pickBackupFiles,
    recordBackupDownload,
    RESCUE_COMMAND,
    RescuePhase,
    rescueStep,
    rescueText,
    resIsSquashfs,
    restoreNeedsConfirmation,
    sha256Hex,
    splitExitCode,
    startJob,
    stepText,
    withExitCode,
} from "../src/tc002/jobClient.js";

/**
 * Build the text of a job status file.
 * @param {Object<string, string>} values Status keys and values
 * @returns {string} key=value lines as printed by "supervisor job-status"
 */
function statusText(values) {
    return Object.entries(values).map(([key, value]) => `${key}=${value}\n`).join("");
}

/**
 * Fake transport: replays one job status per "job-status" call, keeps the
 * files on the device in a map and records every command.
 */
class FakeTransport {
    /**
     * Create the fake.
     * @param {Array<string|null>} statuses Job status texts, null = no status; the last one repeats
     * @param {{jobExitCode?: number, files?: Object<string, Uint8Array>}} [options] Exit code of "job", device files
     */
    constructor(statuses, options = {}) {
        this.statuses = statuses;
        this.index = 0;
        this.isAckCheckBroken = options.isAckCheckBroken ?? false;
        this.jobExitCode = options.jobExitCode ?? 0;
        this.files = new Map(Object.entries(options.files ?? {}));
        this.commands = [];
        this.pushed = [];
        this.pulled = [];
    }

    /**
     * Run a shell command.
     * @param {string} command Shell command
     * @returns {Promise<{exitCode: number, output: string}>} Exit code and output
     */
    async shell(command) {
        let result = { exitCode: 0, output: "" };

        this.commands.push(command);

        if (command.endsWith(`job-status ${JOB_DIR}`)) {
            const text = this.statuses[Math.min(this.index, this.statuses.length - 1)];

            this.index += 1;
            result = (null === text) ? { exitCode: 1, output: "No job status.\n" } : { exitCode: 0, output: text };
        } else if (command.includes(" job ")) {
            result = { exitCode: this.jobExitCode, output: "" };
        } else if (command.startsWith("getprop ro.product.model")) {
            result = { exitCode: 0, output: "Zkswe_SSD21X_SPINOR\n" };
        } else if (command.startsWith("cat /proc/mounts")) {
            result = { exitCode: 0, output: "/dev/mtdblock3 /res squashfs ro,relatime 0 0\n" };
        } else if (command.startsWith("cat /sys/class/net/wlan0/address")) {
            result = { exitCode: 0, output: "AA:BB:CC:00:11:22\n" };
        } else if (command.startsWith("[ -f ") && this.isAckCheckBroken) {
            throw new Error("USB device lost");
        } else if (command.startsWith("[ -f ")) {
            result = { exitCode: this.files.has(command.slice(5, command.indexOf(" ]"))) ? 0 : 1, output: "" };
        } else {
            this.applyFileCommands(command);
        }

        return result;
    }

    /**
     * Apply the file changes of an "echo > file", "chmod" and "mv -f" command chain.
     * @param {string} command Shell command
     * @returns {void}
     */
    applyFileCommands(command) {
        for (const part of command.split(" && ")) {
            const echo = /^echo (\S+) > (\S+)$/.exec(part);
            const move = /^mv -f (\S+) (\S+)$/.exec(part);

            if (echo) {
                this.files.set(echo[2], new TextEncoder().encode(`${echo[1]}\n`));
            } else if (move) {
                this.files.set(move[2], this.files.get(move[1]));
                this.files.delete(move[1]);
            }
        }
    }

    /**
     * Push a file.
     * @param {string} remote Path on the device
     * @param {Uint8Array} bytes Content
     * @returns {Promise<void>}
     */
    async push(remote, bytes) {
        this.pushed.push(remote);
        this.files.set(remote, bytes);
    }

    /**
     * Pull a file.
     * @param {string} remote Path on the device
     * @returns {Promise<Uint8Array>} Content
     */
    async pull(remote) {
        this.pulled.push(remote);

        if (!this.files.has(remote)) {
            throw new Error(`No such file: ${remote}`);
        }

        return this.files.get(remote);
    }

    /**
     * Get the text content of a device file.
     * @param {string} remote Path on the device
     * @returns {string|undefined} Content
     */
    text(remote) {
        return this.files.has(remote) ? new TextDecoder().decode(this.files.get(remote)) : undefined;
    }
}

/**
 * Package files of a test, the bytes are the names.
 * @param {string} name File name in the package
 * @returns {Promise<Uint8Array>} Content
 */
async function getFile(name) {
    return new TextEncoder().encode(name);
}

/**
 * Create a follower, which never waits between two polls.
 * @param {FakeTransport} transport Fake device
 * @param {object} [handlers] Further handlers
 * @returns {JobFollower} Follower
 */
function createFollower(transport, handlers = {}) {
    return new JobFollower(transport, {
        getFile,
        sleep: async () => { },
        ...handlers,
    });
}

test("parses status", () => {
    const status = parseJobStatus("job=install\r\nstate=running\nstep=wait-client\nwait=backup-pulled\nno separator\n=no key\nmessage=a=b\nsha256=ABC\n");

    assert.deepEqual(status, {
        job: "install",
        state: "running",
        step: "wait-client",
        wait: "backup-pulled",
        message: "a=b",
        sha256: "ABC",
    });
    assert.deepEqual(parseJobStatus(""), {});
});

test("exit code marker is appended and removed", () => {
    assert.equal(withExitCode("ls /tmp"), "ls /tmp; echo __RC__$?");
    assert.deepEqual(splitExitCode("a\r\nb\r\n__RC__3\r\n"), { exitCode: 3, output: "a\nb\n" });
    assert.deepEqual(splitExitCode("lost"), { exitCode: 255, output: "lost" });
});

test("next client action follows the state and the hand-over token", () => {
    assert.equal(nextClientAction(null), ClientAction.NONE);
    assert.equal(nextClientAction({ state: "done" }), ClientAction.DONE);
    assert.equal(nextClientAction({ state: "failed", wait: "backup-pulled" }), ClientAction.FAILED);
    assert.equal(nextClientAction({ state: "running", step: "read-res" }), ClientAction.POLL);
    assert.equal(nextClientAction({ state: "running", step: "wait-client", wait: "backup-pulled" }), ClientAction.PULL_BACKUP);
    assert.equal(nextClientAction({ state: "running", step: "wait-client", wait: "package-pushed" }), ClientAction.PUSH_PACKAGE);
    assert.equal(nextClientAction({ state: "running", step: "wait-client", wait: "backup-pushed" }), ClientAction.PUSH_BACKUP);
    assert.equal(nextClientAction({ state: "running", step: "wait-client", wait: "unknown" }), ClientAction.POLL);
});

test("backup file names use the MAC without colons and the date", () => {
    assert.deepEqual(backupFileNames("AA:BB:CC:00:11:22", new Date(2026, 11, 3)), {
        bin: "tc002-res-aabbcc001122-20261203.bin",
        json: "tc002-res-aabbcc001122-20261203.json",
    });
});

test("res must be mounted as squashfs", () => {
    assert.equal(resIsSquashfs("/dev/mtdblock3 /res squashfs ro 0 0\n"), true);
    assert.equal(resIsSquashfs("/dev/mtdblock3 /res jffs2 ro 0 0\n/dev/x /resx squashfs ro 0 0\n"), false);
});

test("ack only after matching checksum", () => {
    const sha = "a".repeat(64);

    // Matching checksum: acknowledged only after the download was triggered.
    assert.deepEqual(ackDecision({ pulledSha256: sha, deviceSha256: sha.toUpperCase(), isDownloadTriggered: false }), { ack: null, offerDownload: true });
    assert.deepEqual(ackDecision({ pulledSha256: sha, deviceSha256: sha, isDownloadTriggered: true }), { ack: sha, offerDownload: true });
    // Differing checksum: no download; the own checksum makes the job fail with ack-mismatch.
    assert.deepEqual(ackDecision({ pulledSha256: "b".repeat(64), deviceSha256: sha, isDownloadTriggered: false }), { ack: "b".repeat(64), offerDownload: false });
    // Failed pull: an acknowledge which never matches ends the job before res is touched.
    assert.deepEqual(ackDecision({ pulledSha256: null, deviceSha256: sha, isDownloadTriggered: false }), { ack: "none", offerDownload: false });
});

test("backup hand-over offers the download before the acknowledge", async () => {
    const backup = new TextEncoder().encode("res image");
    const sha = await sha256Hex(backup);
    const transport = new FakeTransport([
        statusText({ job: "backup", state: "running", step: "wait-client", wait: "backup-pulled", sha256: sha, mac: "aa:bb:cc:00:11:22", pristine: "1" }),
        statusText({ job: "backup", state: "running", step: "remove-backup" }),
        statusText({ job: "backup", state: "done", step: "done" }),
    ], { files: { [`${JOB_DIR}/backup.bin`]: backup, [`${JOB_DIR}/backup.json`]: new TextEncoder().encode("{}") } });
    const offers = [];
    const follower = createFollower(transport, {
        offerBackup: async (offer) => {
            // Not acknowledged before the owner triggered the download.
            assert.equal(transport.text(`${JOB_DIR}/ack-backup-pulled`), undefined);
            offers.push(offer);
            return true;
        },
    });

    const outcome = await follower.follow();

    assert.equal(outcome.result, "done");
    assert.equal(offers.length, 1);
    assert.equal(offers[0].sha256, sha);
    assert.deepEqual(offers[0].names, backupFileNames("aa:bb:cc:00:11:22", new Date()));
    assert.equal(new TextDecoder().decode(offers[0].bin), "res image");
    assert.equal(transport.text(`${JOB_DIR}/ack-backup-pulled`), `${sha}\n`);
    assert.equal(transport.files.has(`${JOB_DIR}/ack-backup-pulled.tmp`), false);
});

test("backup hand-over with a differing checksum offers no download", async () => {
    const backup = new TextEncoder().encode("res image");
    const sha = await sha256Hex(backup);
    const transport = new FakeTransport([
        statusText({ job: "install", state: "running", step: "wait-client", wait: "backup-pulled", sha256: "0".repeat(64) }),
        statusText({ job: "install", state: "failed", step: "wait-client", error: "ack-mismatch", message: "Checksum differs.", flash: "none" }),
    ], { files: { [`${JOB_DIR}/backup.bin`]: backup, [`${JOB_DIR}/backup.json`]: new Uint8Array() } });
    let offered = false;
    const follower = createFollower(transport, { offerBackup: async () => { offered = true; return true; } });

    const outcome = await follower.follow();

    assert.equal(outcome.result, "failed");
    assert.equal(offered, false);
    assert.equal(transport.text(`${JOB_DIR}/ack-backup-pulled`), `${sha}\n`);
});

test("resumes at wait=package-pushed after reconnect", async () => {
    const transport = new FakeTransport([
        statusText({ job: "install", state: "running", step: "wait-client", wait: "package-pushed", flash: "none" }),
        statusText({ job: "install", state: "running", step: "flash", flash: "started" }),
        statusText({ job: "install", state: "running", step: "reboot", flash: "written" }),
        null,
    ]);
    const steps = [];
    const follower = createFollower(transport, { onStep: (text) => steps.push(text) });

    const outcome = await follower.follow();

    assert.equal(outcome.result, "rebooted");
    assert.deepEqual(transport.pushed, [`${JOB_DIR}/pkg/program.tmp`, `${JOB_DIR}/pkg/supervisor.tmp`, `${JOB_DIR}/pkg/data.tar.tmp`]);
    assert.equal(transport.text(`${JOB_DIR}/pkg/program`), "program");
    assert.equal(transport.text(`${JOB_DIR}/pkg/data.tar`), "data.tar");
    assert.equal(transport.text(`${JOB_DIR}/ack-package-pushed`), "1\n");
    assert.ok(transport.commands.includes(`chmod 755 ${JOB_DIR}/pkg/program.tmp ${JOB_DIR}/pkg/supervisor.tmp && mv -f ${JOB_DIR}/pkg/program.tmp ${JOB_DIR}/pkg/program && mv -f ${JOB_DIR}/pkg/supervisor.tmp ${JOB_DIR}/pkg/supervisor`));
    assert.deepEqual(steps, ["Pushing the Pixelix package", "Flashing res (do not power off the device)", "Rebooting"]);
});

test("a hand-over, which another client acknowledged, is not repeated", async () => {
    const transport = new FakeTransport([
        statusText({ job: "install", state: "running", step: "wait-client", wait: "package-pushed" }),
        statusText({ job: "install", state: "done", step: "done" }),
    ], { files: { [`${JOB_DIR}/ack-package-pushed`]: new TextEncoder().encode("1\n") } });

    const outcome = await createFollower(transport).follow();

    assert.equal(outcome.result, "done");
    assert.deepEqual(transport.pushed, []);
});

test("restore pushes the chosen backup at backup-pushed", async () => {
    const transport = new FakeTransport([
        statusText({ job: "restore", state: "running", step: "wait-client", wait: "backup-pushed" }),
        statusText({ job: "restore", state: "done", step: "done" }),
    ]);
    const restoreBackup = { bin: new TextEncoder().encode("bin"), json: new TextEncoder().encode("json") };

    const outcome = await createFollower(transport, { getRestoreBackup: () => restoreBackup }).follow();

    assert.equal(outcome.result, "done");
    assert.equal(transport.text(`${JOB_DIR}/backup.bin`), "bin");
    assert.equal(transport.text(`${JOB_DIR}/backup.json`), "json");
    assert.equal(transport.text(`${JOB_DIR}/ack-backup-pushed`), "1\n");
});

test("a lost device ends the follower with a hint", async () => {
    const transport = new FakeTransport([statusText({ job: "install", state: "running", step: "build-image" }), null]);

    const outcome = await createFollower(transport).follow();

    assert.equal(outcome.result, "lost");
});

test("busy pre-check leaves a running job untouched", async () => {
    const transport = new FakeTransport([statusText({ job: "backup", state: "running", step: "read-res" })]);

    const start = await startJob(transport, { name: "install", options: [], getFile });

    assert.equal(start.started, false);
    assert.equal(start.busy, true);
    assert.deepEqual(transport.pushed, [`${JOB_DIR}/supervisor.tmp`]);
    assert.equal(transport.commands.some((command) => command.includes(" job install ")), false);
});

test("an install job gets its tools and the bootstrap library before it starts", async () => {
    const transport = new FakeTransport([null]);

    const start = await startJob(transport, { name: "install", options: [], getFile });

    assert.equal(start.started, true);
    assert.equal(start.mac, "aa:bb:cc:00:11:22");
    assert.deepEqual(transport.pushed, [
        `${JOB_DIR}/supervisor.tmp`,
        `${JOB_DIR}/unsquashfs.tmp`,
        `${JOB_DIR}/mksquashfs.tmp`,
        `${JOB_DIR}/libpixelix-boot.so.tmp`,
    ]);
    assert.ok(transport.commands.includes(`${JOB_DIR}/supervisor job install ${JOB_DIR}`));
});

test("the job lock is the final authority", async () => {
    const transport = new FakeTransport([null], { jobExitCode: 3 });

    const start = await startJob(transport, { name: "backup", options: [], getFile });

    assert.equal(start.started, false);
    assert.equal(start.busy, true);
    assert.equal(start.status, null);
});

test("a job, which the lock reports, is read to be followed", async () => {
    const running = statusText({ job: "restore", state: "running", step: "stop-services" });
    const transport = new FakeTransport([null, running], { jobExitCode: 3 });

    const start = await startJob(transport, { name: "backup", options: [], getFile });

    assert.equal(start.busy, true);
    assert.equal(start.status.job, "restore");
    assert.equal(start.status.state, "running");
});

test("maps failed state to message", () => {
    const halfWritten = endReport({ job: "install", state: "failed", error: "flash-failed", message: "Write error at 0x10000.", flash: "started" });

    assert.equal(halfWritten.isSuccess, false);
    assert.equal(halfWritten.title, "Writing res failed.");
    assert.ok(halfWritten.lines.includes("Device: Write error at 0x10000."));
    assert.ok(halfWritten.lines.some((line) => line.startsWith("res may be half written.")));
    assert.equal(halfWritten.offerRestore, true);

    const mismatch = endReport({ job: "install", state: "failed", error: "ack-mismatch", message: "", flash: "none" });

    assert.equal(mismatch.offerRestore, false);
    assert.ok([mismatch.title, ...mismatch.lines].some((line) => line.includes("Nothing was written")));

    const written = endReport({ job: "restore", state: "failed", error: "internal", flash: "written" });

    assert.ok(written.lines.some((line) => line.includes("power-cycle")));
    assert.equal(errorText("no-such-code"), "The job failed (no-such-code).");
    assert.equal(endReport({ job: "backup", state: "done" }).isSuccess, true);
    assert.equal(endReport({ job: "install", state: "done" }, "start-services").title, "Dry run done: nothing was flashed.");
});

test("a foreign or non-pristine backup needs the confirmation", () => {
    assert.equal(restoreNeedsConfirmation({ state: "failed", error: "restore-mac" }), true);
    assert.equal(restoreNeedsConfirmation({ state: "failed", error: "restore-not-pristine" }), true);
    assert.equal(restoreNeedsConfirmation({ state: "failed", error: "restore-checksum" }), false);
});

test("step texts cover the hand-overs and unknown steps", () => {
    assert.equal(stepText({ step: "wait-client", wait: "backup-pulled" }), "Pulling the backup");
    assert.equal(stepText({ step: "build-image" }), "Building the new res image (takes a few minutes)");
    assert.equal(stepText({ step: "new-step" }), "new-step");
});

test("backup files are picked by their extension", () => {
    const bin = { name: "tc002-res-aabbcc001122-20261203.bin" };
    const json = { name: "tc002-res-aabbcc001122-20261203.JSON" };

    assert.deepEqual(pickBackupFiles([json, bin]), { bin, json });
    assert.deepEqual(pickBackupFiles([json, bin], true), { bin, json });
    assert.throws(() => pickBackupFiles([bin, bin, json]), /one \.bin/);
    assert.throws(() => pickBackupFiles([json]), /one \.bin/);
    assert.throws(() => pickBackupFiles([json], true), /one \.bin/);
    assert.throws(() => pickBackupFiles([]), /one \.bin/);
});

test("a backup without info file is picked only after the confirmation", () => {
    const bin = { name: "tc002-res-aabbcc001122-20261203.bin" };

    assert.throws(() => pickBackupFiles([bin]), (error) => (true === error.isMissingInfo) && /MAC and the original firmware/.test(error.message));
    assert.deepEqual(pickBackupFiles([bin], true), { bin, json: null });
});

test("the synthetic info file has the format of the job", () => {
    const text = backupMetaText("AA:BB:CC:00:11:22", "ab12", false);

    assert.equal(text, "{\n    \"mac\": \"aa:bb:cc:00:11:22\",\n    \"sha256\": \"ab12\",\n    \"pristine\": false\n}\n");
    assert.deepEqual(JSON.parse(text), { mac: "aa:bb:cc:00:11:22", sha256: "ab12", pristine: false });
});

test("the backup offer is complete after both files were downloaded, each with its own click", () => {
    const none = { bin: false, json: false };
    const first = recordBackupDownload(none, "bin");

    assert.deepEqual(first, { downloaded: { bin: true, json: false }, isComplete: false, nextKind: "json" });
    assert.deepEqual(none, { bin: false, json: false });
    assert.deepEqual(recordBackupDownload(first.downloaded, "bin"), first);
    assert.deepEqual(recordBackupDownload(first.downloaded, "json"), { downloaded: { bin: true, json: true }, isComplete: true, nextKind: null });
    assert.deepEqual(recordBackupDownload(none, "json"), { downloaded: { bin: false, json: true }, isComplete: false, nextKind: "bin" });
});

test("a disconnect after the reboot step counts as rebooted, otherwise as cancelled", async () => {
    let isGone = false;
    const rebooting = new FakeTransport([statusText({ job: "restore", state: "running", step: "reboot", flash: "written" }), null]);
    const rebootFollower = createFollower(rebooting, { isCancelled: () => isGone, onStep: () => { isGone = true; } });

    assert.equal((await rebootFollower.follow()).result, "rebooted");

    const building = new FakeTransport([statusText({ job: "install", state: "running", step: "build-image" }), null]);
    const buildFollower = createFollower(building, { isCancelled: () => 1 < building.index });

    assert.equal((await buildFollower.follow()).result, "cancelled");
});

test("rescue command is the verified one", () => {
    assert.equal(RESCUE_COMMAND, "trap '' HUP; ( ping -c 5 127.0.0.1 > /dev/null; echo disconnect > /sys/class/udc/soc:Sstar-udc/soft_connect; echo connect > /sys/class/udc/soc:Sstar-udc/soft_connect ) &");
});

test("rescue attempts follow the USB window", () => {
    let rescue = createRescue();

    assert.equal(rescue.phase, RescuePhase.IDLE);
    // Events out of order are ignored.
    assert.deepEqual(rescueStep(rescue, "sent"), rescue);

    rescue = rescueStep(rescue, "start");
    assert.deepEqual([rescue.phase, rescue.attempt], [RescuePhase.WAIT_DEVICE, 1]);
    rescue = rescueStep(rescue, "device-seen");
    assert.equal(rescue.phase, RescuePhase.SENDING);
    rescue = rescueStep(rescue, "fail", "The device was gone before the command was sent.");
    assert.equal(rescue.phase, RescuePhase.FAILED);
    assert.match(rescueText(rescue), /gone before the command/);
    assert.match(rescueText(rescue), /Try again/);

    // The second attempt.
    rescue = rescueStep(rescue, "start");
    assert.deepEqual([rescue.phase, rescue.attempt, rescue.reason], [RescuePhase.WAIT_DEVICE, 2, ""]);
    assert.match(rescueText(rescue), /attempt 2/);
    rescue = rescueStep(rescueStep(rescue, "device-seen"), "sent");
    assert.equal(rescue.phase, RescuePhase.WAIT_RETURN);
    rescue = rescueStep(rescue, "device-back");
    assert.equal(rescue.phase, RescuePhase.CONNECTING);
    rescue = rescueStep(rescue, "connected");
    assert.equal(rescue.phase, RescuePhase.DONE);

    // A device, which keeps USB after the command, is connected at once.
    const kept = rescueStep(rescueStep(rescueStep(rescueStep(createRescue(), "start"), "device-seen"), "sent"), "connected");

    assert.equal(kept.phase, RescuePhase.DONE);

    // A timeout while waiting fails the attempt, a cancel ends it.
    const waiting = rescueStep(createRescue(), "start");

    assert.equal(rescueStep(waiting, "timeout").phase, RescuePhase.FAILED);
    assert.equal(rescueStep(waiting, "cancel").phase, RescuePhase.IDLE);
    assert.equal(rescueStep(rescueStep(waiting, "timeout"), "timeout").attempt, 1);
});

test("installation text tells a stock device from an installed one", () => {
    assert.match(installationText({ "res": "stock" }, false), /Stock device/);
    assert.match(installationText({ "res": "pixelix", "boot-attempts": "0" }, true), /Pixelix is installed/);
    assert.match(installationText({ "res": "pixelix", "boot-attempts": "3" }, true), /Ulanzi fallback/);
    assert.match(installationText({ "res": "pixelix" }, false), /\/data\/pixelix is missing/);
    assert.match(installationText({ "res": "stock" }, true), /res holds the stock firmware/);
    assert.match(installationText({ "res": "unknown" }, false), /unknown/);
});

test("a USB drop at the acknowledge check ends the follow as cancelled", async () => {
    let isGone = false;
    const transport = new FakeTransport([
        statusText({ job: "install", state: "running", step: "wait-client", wait: "package-pushed" }),
        null,
    ], { isAckCheckBroken: true });
    const follower = createFollower(transport, {
        isCancelled: () => isGone,
        onStep: () => {
            isGone = true;
        },
    });

    const outcome = await follower.follow();

    assert.equal(outcome.result, "cancelled");
    assert.deepEqual(transport.pushed, []);
    assert.equal(transport.files.has(`${JOB_DIR}/ack-package-pushed`), false);
});

test("a backup offer, which ends by a disconnect, writes no acknowledge and no timeout text", async () => {
    const backup = new TextEncoder().encode("res image");
    const sha = await sha256Hex(backup);
    let isGone = false;
    const transport = new FakeTransport([
        statusText({ job: "install", state: "running", step: "wait-client", wait: "backup-pulled", sha256: sha }),
        null,
    ], { files: { [`${JOB_DIR}/backup.bin`]: backup, [`${JOB_DIR}/backup.json`]: new Uint8Array() } });
    const messages = [];
    const follower = createFollower(transport, {
        isCancelled: () => isGone,
        onMessage: (message) => messages.push(message),
        offerBackup: async () => {
            isGone = true;
            return false;
        },
    });

    const outcome = await follower.follow();

    assert.equal(outcome.result, "cancelled");
    assert.equal(transport.files.has(`${JOB_DIR}/ack-backup-pulled`), false);
    assert.equal(messages.some((message) => message.includes("10 minutes")), false);
});

test("an ack timeout on the device withdraws the open backup offer", async () => {
    const backup = new TextEncoder().encode("res image");
    const sha = await sha256Hex(backup);
    const transport = new FakeTransport([
        statusText({ job: "install", state: "running", step: "wait-client", wait: "backup-pulled", sha256: sha }),
        statusText({ job: "install", state: "running", step: "wait-client", wait: "backup-pulled", sha256: sha }),
        statusText({ job: "install", state: "failed", step: "wait-client", error: "ack-timeout", flash: "none" }),
    ], { files: { [`${JOB_DIR}/backup.bin`]: backup, [`${JOB_DIR}/backup.json`]: new Uint8Array() } });
    let isWithdrawn = false;
    const follower = createFollower(transport, {
        offerPollMs: 1,
        // The owner never downloads; only the withdrawal ends the offer.
        offerBackup: (offer, signal) => new Promise((resolve) => {
            signal.addEventListener("abort", () => {
                isWithdrawn = true;
                resolve(false);
            });
        }),
    });

    const outcome = await follower.follow();

    assert.equal(isWithdrawn, true);
    assert.equal(outcome.result, "failed");
    assert.equal(outcome.status.error, "ack-timeout");
    assert.equal(transport.files.has(`${JOB_DIR}/ack-backup-pulled`), false);
});
