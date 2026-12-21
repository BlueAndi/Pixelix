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
 * adb over WebUSB for the Ulanzi TC002: connect, shell with exit code, push
 * and pull with progress. It implements the transport interface, which
 * jobClient.js uses.
 */

import { Adb, AdbDaemonTransport } from "@yume-chan/adb";
import AdbWebCredentialStore from "@yume-chan/adb-credential-web";
import { AdbDaemonWebUsbDevice, AdbDaemonWebUsbDeviceManager } from "@yume-chan/adb-daemon-webusb";
import { ReadableStream } from "@yume-chan/stream-extra";
import { closeSync } from "./syncClose.js";
import { splitExitCode, withExitCode } from "./jobClient.js";

/** USB gadget of the TC002 stock firmware ("Zkswe", Google vendor ID). */
const TC002_USB_FILTER = Object.freeze({ vendorId: 0x18d1, productId: 0xd002 });

/** Size of one pushed chunk; the sync protocol splits it into packets anyway. */
const PUSH_CHUNK_SIZE = 64 * 1024;

/** Name of the key store of the adb credentials (the TC002 does not ask for them, adb needs a store). */
const CREDENTIAL_STORE_NAME = "Pixelix USB installer";

/** Kinds of a failed connect, the page explains each one. */
export const ConnectFailure = Object.freeze({
    NOT_SUPPORTED: "not-supported",
    NOT_SELECTED: "not-selected",
    BUSY: "busy",
    ACCESS_DENIED: "access-denied",
    OTHER: "other",
});

/**
 * Raised, if the device could not be connected; kind tells why.
 */
export class AdbConnectError extends Error {
    /**
     * Create the error.
     * @param {string} kind One of ConnectFailure
     * @param {string} message Owner text
     * @param {Error} [cause] Original error
     */
    constructor(kind, message, cause) {
        super(message, { cause });
        this.name = "AdbConnectError";
        this.kind = kind;
    }
}

/**
 * Check whether the browser supports WebUSB.
 * @returns {boolean} True if adb over WebUSB is possible
 */
export function isWebUsbSupported() {
    return (undefined !== AdbDaemonWebUsbDeviceManager.BROWSER) && (true === window.isSecureContext);
}

/**
 * Check whether a WebUSB device is the TC002 gadget.
 * @param {USBDevice} device WebUSB device
 * @returns {boolean} True for the TC002
 */
function isTc002Device(device) {
    return (TC002_USB_FILTER.vendorId === device.vendorId) && (TC002_USB_FILTER.productId === device.productId);
}

/**
 * Let the owner allow the browser to use the TC002, without opening it.
 * The device is listed in the browser dialog only while it is on USB.
 * @returns {Promise<boolean>} True if a device was chosen
 */
export async function requestUsbPermission() {
    const manager = AdbDaemonWebUsbDeviceManager.BROWSER;

    if (undefined === manager) {
        throw new AdbConnectError(ConnectFailure.NOT_SUPPORTED, "This browser has no WebUSB. Use Chrome or Edge on a desktop computer.");
    }

    return undefined !== await manager.requestDevice({ filters: [TC002_USB_FILTER] });
}

/**
 * Wait for a USB connect event of the TC002 (the browser reports only allowed devices).
 * @param {number} timeoutMs Maximum time to wait in ms
 * @param {AbortSignal} [signal] Ends the wait early
 * @returns {Promise<boolean>} True if the device was attached, false on timeout or abort
 */
export function waitForUsbConnect(timeoutMs, signal) {
    return new Promise((resolve) => {
        let timer = null;

        /**
         * End the wait.
         * @param {boolean} isConnected Result
         * @returns {void}
         */
        function finish(isConnected) {
            window.clearTimeout(timer);
            navigator.usb.removeEventListener("connect", onConnect);
            signal?.removeEventListener("abort", onAbort);
            resolve(isConnected);
        }

        /**
         * Handle a USB connect event.
         * @param {USBConnectionEvent} event Connect event
         * @returns {void}
         */
        function onConnect(event) {
            if (isTc002Device(event.device)) {
                finish(true);
            }
        }

        /** End the wait on abort. */
        function onAbort() {
            finish(false);
        }

        if (true === signal?.aborted) {
            resolve(false);
        } else {
            timer = window.setTimeout(() => finish(false), timeoutMs);
            navigator.usb.addEventListener("connect", onConnect);
            signal?.addEventListener("abort", onAbort);
        }
    });
}

/**
 * Translate a connect error into an AdbConnectError.
 * @param {Error} error Error of WebUSB or the adb library
 * @returns {AdbConnectError} Error with its kind
 */
function toConnectError(error) {
    let result = new AdbConnectError(ConnectFailure.OTHER, `Connecting the device failed: ${error.message}`, error);

    if (error instanceof AdbConnectError) {
        result = error;
    } else if (error instanceof AdbDaemonWebUsbDevice.DeviceBusyError) {
        result = new AdbConnectError(ConnectFailure.BUSY, "The adb interface of the device is used by another program, e.g. an adb server on this computer.", error);
    } else if (("SecurityError" === error.name) || (/access denied/i).test(error.message)) {
        result = new AdbConnectError(ConnectFailure.ACCESS_DENIED, "The browser may not open the adb interface of the device, on Windows it needs the WinUSB driver.", error);
    } else {
        // Keep the generic text.
    }

    return result;
}

/**
 * Collect a stream of byte chunks into one array.
 * @param {ReadableStream<Uint8Array>} stream Byte stream
 * @param {(done: number) => void} [onProgress] Bytes received so far
 * @returns {Promise<Uint8Array>} All bytes
 */
async function readAll(stream, onProgress) {
    const chunks = [];
    const reader = stream.getReader();
    let length = 0;

    try {
        for (let part = await reader.read(); !part.done; part = await reader.read()) {
            // The chunk may be a view on a buffer, which the library reuses.
            chunks.push(part.value.slice());
            length += part.value.length;
            onProgress?.(length);
        }
    } finally {
        reader.releaseLock();
    }

    const bytes = new Uint8Array(length);
    let offset = 0;

    for (const chunk of chunks) {
        bytes.set(chunk, offset);
        offset += chunk.length;
    }

    return bytes;
}

/**
 * Connection to a TC002 by adb over WebUSB.
 */
export class Tc002AdbTransport {
    /**
     * Create the transport of an authenticated adb connection.
     * @param {Adb} adb adb connection
     * @param {AdbDaemonWebUsbDevice} device USB device
     */
    constructor(adb, device) {
        this.adb = adb;
        this.device = device;
        this.isConnected = true;
        adb.disconnected.then(() => {
            this.isConnected = false;
        }, () => {
            this.isConnected = false;
        });
    }

    /**
     * Ask the owner to choose the device and connect it.
     * @returns {Promise<Tc002AdbTransport>} Connected transport
     * @throws {AdbConnectError} If no device was chosen or it could not be connected
     */
    static async request() {
        const manager = AdbDaemonWebUsbDeviceManager.BROWSER;
        let device;

        if (undefined === manager) {
            throw new AdbConnectError(ConnectFailure.NOT_SUPPORTED, "This browser has no WebUSB. Use Chrome or Edge on a desktop computer.");
        }

        try {
            device = await manager.requestDevice({ filters: [TC002_USB_FILTER] });
        } catch (error) {
            throw toConnectError(error);
        }

        if (undefined === device) {
            throw new AdbConnectError(ConnectFailure.NOT_SELECTED, "No device was selected.");
        }

        return Tc002AdbTransport.open(device);
    }

    /**
     * Connect a device, which the owner already allowed, without asking (reconnect).
     * @returns {Promise<Tc002AdbTransport|null>} Connected transport, null if no allowed device is attached
     * @throws {AdbConnectError} If the device could not be connected
     */
    static async reconnect() {
        const manager = AdbDaemonWebUsbDeviceManager.BROWSER;
        let transport = null;

        if (undefined !== manager) {
            const devices = await manager.getDevices({ filters: [TC002_USB_FILTER] });

            if (0 < devices.length) {
                transport = await Tc002AdbTransport.open(devices[0]);
            }
        }

        return transport;
    }

    /**
     * Open the adb interface of a device and authenticate.
     * @param {AdbDaemonWebUsbDevice} device USB device
     * @returns {Promise<Tc002AdbTransport>} Connected transport
     * @throws {AdbConnectError} If the device could not be connected
     */
    static async open(device) {
        try {
            const connection = await device.connect();
            const transport = await AdbDaemonTransport.authenticate({
                serial: device.serial,
                connection,
                credentialStore: new AdbWebCredentialStore(CREDENTIAL_STORE_NAME),
            });

            return new Tc002AdbTransport(new Adb(transport), device);
        } catch (error) {
            throw toConnectError(error);
        }
    }

    /**
     * Run a shell command and get its exit code. The adbd of the TC002 does
     * not forward the exit code, therefore it is printed after the command.
     * @param {string} command Shell command
     * @returns {Promise<{exitCode: number, output: string}>} Exit code (255 if unknown) and output
     */
    async shell(command) {
        const socket = await this.adb.createSocket(`shell:${withExitCode(command)}`);
        const bytes = await readAll(socket.readable);

        return splitExitCode(new TextDecoder().decode(bytes));
    }

    /**
     * Send a shell command without waiting for its end (the rescue command,
     * whose background part outlives the USB connection). The output is read
     * in the background, so the adb connection never stalls.
     * @param {string} command Shell command, sent as it is
     * @returns {Promise<void>} Resolves when the device accepted the shell
     */
    async sendDetached(command) {
        const socket = await this.adb.createSocket(`shell:${command}`);

        readAll(socket.readable).catch(() => {
            // The device drops USB during the command, as intended.
        });
    }

    /**
     * Wait until the connection is lost.
     * @param {number} timeoutMs Maximum time to wait in ms
     * @returns {Promise<boolean>} True if the connection was lost, false if it still stands after the time
     */
    waitForDisconnect(timeoutMs) {
        return new Promise((resolve) => {
            const timer = window.setTimeout(() => resolve(false), timeoutMs);

            this.adb.disconnected.finally(() => {
                window.clearTimeout(timer);
                resolve(true);
            }).catch(() => {
                // Handled by finally.
            });
        });
    }

    /**
     * Push a file to the device.
     * @param {string} remotePath Path on the device
     * @param {Uint8Array} bytes Content
     * @param {(done: number, total: number) => void} [onProgress] Bytes sent so far
     * @returns {Promise<void>}
     */
    async push(remotePath, bytes, onProgress) {
        const sync = await this.adb.sync();
        let offset = 0;
        const file = new ReadableStream({
            /**
             * Hand out the next chunk of the file.
             * @param {ReadableStreamDefaultController<Uint8Array>} controller Stream controller
             * @returns {void}
             */
            pull(controller) {
                if (offset >= bytes.length) {
                    controller.close();
                } else {
                    const end = Math.min(bytes.length, offset + PUSH_CHUNK_SIZE);

                    controller.enqueue(bytes.subarray(offset, end));
                    offset = end;
                    onProgress?.(offset, bytes.length);
                }
            },
        });

        try {
            await sync.write({ filename: remotePath, file, permission: 0o644 });
        } finally {
            await closeSync(sync);
        }
    }

    /**
     * Pull a file from the device.
     * @param {string} remotePath Path on the device
     * @param {(done: number, total: number) => void} [onProgress] Bytes received so far
     * @returns {Promise<Uint8Array>} Content
     */
    async pull(remotePath, onProgress) {
        const sync = await this.adb.sync();

        try {
            const total = Number((await sync.lstat(remotePath)).size);

            return await readAll(sync.read(remotePath), (done) => onProgress?.(done, total));
        } finally {
            await closeSync(sync);
        }
    }

    /**
     * Close the connection and release the USB interface.
     * @returns {Promise<void>}
     */
    async close() {
        this.isConnected = false;

        try {
            await this.adb.close();
        } catch {
            // The device may be gone already.
        }
    }
}
