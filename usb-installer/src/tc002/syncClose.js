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
 * Closing of an adb sync session. Kept free of browser packages, so node can test it.
 */

/**
 * Sync request QUIT (the text "QUIT", then the length 0, little endian). The
 * adbd of the TC002 restarts if the host closes a sync session without it, and
 * the next request on the USB connection then fails.
 */
export const SYNC_QUIT_REQUEST = Object.freeze(new Uint8Array([0x51, 0x55, 0x49, 0x54, 0x00, 0x00, 0x00, 0x00]));

/**
 * Close a sync session: send QUIT, then dispose it. Sending QUIT is best
 * effort, a failure there is ignored, so it never hides the error of the
 * transfer. The lock of the sync socket is always released, dispose always runs.
 * @param {{lockSocket: function(): Promise<{write: function(Uint8Array): Promise<void>, flush: function(): Promise<void>, release: function(): void}>, dispose: function(): Promise<void>}} sync Sync session of the adb library
 * @returns {Promise<void>}
 */
export async function closeSync(sync) {
    let lock = null;

    try {
        lock = await sync.lockSocket();
        await lock.write(SYNC_QUIT_REQUEST.slice());
        await lock.flush();
    } catch {
        // Best effort: the session is closed anyway.
    }

    try {
        lock?.release();
    } catch {
        // Best effort.
    }

    await sync.dispose();
}
