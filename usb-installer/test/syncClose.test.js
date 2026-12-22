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
 * Tests of the sync session close: QUIT is sent before dispose, also on errors.
 */

import { test } from "node:test";
import assert from "node:assert/strict";

import { closeSync, SYNC_QUIT_REQUEST } from "../src/tc002/syncClose.js";

/**
 * Create a fake sync session, which records the calls.
 * @param {{failOn?: string}} [options] Name of the call, which throws
 * @returns {{sync: object, calls: string[], written: Uint8Array[]}} Fake and its records
 */
function createFakeSync(options = {}) {
    const calls = [];
    const written = [];

    /**
     * Record a call and throw if it is the failing one.
     * @param {string} name Call name
     * @returns {void}
     */
    function record(name) {
        calls.push(name);

        if (name === options.failOn) {
            throw new Error(`${name} failed`);
        }
    }

    const sync = {
        /**
         * Lock the socket.
         * @returns {Promise<object>} Locked socket
         */
        async lockSocket() {
            record("lockSocket");

            return {
                /**
                 * Write bytes.
                 * @param {Uint8Array} bytes Bytes
                 * @returns {Promise<void>}
                 */
                async write(bytes) {
                    record("write");
                    written.push(bytes);
                },
                /**
                 * Flush the written bytes.
                 * @returns {Promise<void>}
                 */
                async flush() {
                    record("flush");
                },
                /**
                 * Release the lock.
                 * @returns {void}
                 */
                release() {
                    record("release");
                },
            };
        },
        /**
         * Dispose the session.
         * @returns {Promise<void>}
         */
        async dispose() {
            record("dispose");
        },
    };

    return { sync, calls, written };
}

test("QUIT request is the text QUIT with length 0", () => {
    assert.deepEqual([...SYNC_QUIT_REQUEST], [0x51, 0x55, 0x49, 0x54, 0, 0, 0, 0]);
});

test("closeSync writes QUIT, flushes, releases and disposes in this order", async () => {
    const { sync, calls, written } = createFakeSync();

    await closeSync(sync);

    assert.deepEqual(calls, ["lockSocket", "write", "flush", "release", "dispose"]);
    assert.equal(written.length, 1);
    assert.deepEqual([...written[0]], [0x51, 0x55, 0x49, 0x54, 0, 0, 0, 0]);
});

test("closeSync disposes if the lock fails", async () => {
    const { sync, calls } = createFakeSync({ failOn: "lockSocket" });

    await closeSync(sync);

    assert.deepEqual(calls, ["lockSocket", "dispose"]);
});

test("closeSync releases and disposes if the write fails", async () => {
    const { sync, calls } = createFakeSync({ failOn: "write" });

    await closeSync(sync);

    assert.deepEqual(calls, ["lockSocket", "write", "release", "dispose"]);
});

test("closeSync keeps the error of the transfer", async () => {
    const { sync, calls } = createFakeSync({ failOn: "write" });
    const transferError = new Error("transfer failed");
    let caught = null;

    try {
        try {
            throw transferError;
        } finally {
            await closeSync(sync);
        }
    } catch (error) {
        caught = error;
    }

    assert.equal(caught, transferError);
    assert.ok(calls.includes("dispose"));
});
