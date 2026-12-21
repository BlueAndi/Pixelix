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

import { ESPLoader, Transport } from "esptool-js";
import { ImprovSerial } from "improv-wifi-serial-sdk/dist/serial.js";
import "bootstrap/dist/css/bootstrap.min.css";
import "./style.css";
import { Tc002Page } from "./tc002/tc002Page.js";

const IMPROV_AUTHORIZED_STATE = 0x02;
const AUTHORIZATION_TIMEOUT_MS = 60000;
/** Interval in ms between device state polls while waiting for the button press. */
const AUTHORIZATION_KEEP_ALIVE_MS = 10000;
/** Interval in ms between countdown updates in the authorization dialog. */
const AUTHORIZATION_COUNTDOWN_MS = 1000;
/** Dialog text while the device waits for a button press. */
const AUTHORIZATION_PROMPT = "Pixelix accepts Wi-Fi credentials over USB only after a button on the device was pressed. Press any button on the device now.";
/** Dialog text after the button press window expired. */
const AUTHORIZATION_TIMEOUT_PROMPT = "No button press was detected. Check that the device runs the Pixelix application and that it is the device on the selected USB port, then try again.";
/**
 * Time in ms to wait for the first Improv answer.
 */
const IMPROV_DETECTION_TIMEOUT_MS = 30000;
/**
 * Time in ms to wait for a device that already runs its application. The Improv
 * request is sent every second, so this allows one retry before the installer
 * falls back to waiting for a booting device.
 */
const IMPROV_QUICK_DETECTION_TIMEOUT_MS = 1500;
/** Time in ms after a reset, within which the device is assumed to be still booting. */
const DEVICE_BOOT_WINDOW_MS = 20000;
/** Firmware application baud rate used by Improv and MiniTerminal. */
const SERIAL_BAUD_RATE = 115200;
/**
 * Baud rate used for flashing. It equals the ROM baud rate, so esptool-js never
 * switches the rate. Higher rates lose the connection on some USB-UART bridges
 * (CH340) and cables, which leaves the board in the download mode.
 */
const FLASH_BAUD_RATE = 115200;
/**
 * Web Serial receive buffer size in bytes. The default of 255 bytes overflows
 * while the device writes its log output, which aborts the read stream.
 */
const SERIAL_BUFFER_SIZE = 8192;
/** Web Serial options for every port opened by the installer. */
const SERIAL_OPTIONS = { baudRate: SERIAL_BAUD_RATE, bufferSize: SERIAL_BUFFER_SIZE };
/**
 * Boards with a 3.3 V flash whose GPIO12 (MTDI) is not tied to a defined level.
 * The ESP32 samples GPIO12 on reset to choose the flash supply voltage. If the
 * floating pin is read as high, the flash is supplied with 1.8 V only: reading
 * mostly still works, but erasing never completes and esptool-js times out with
 * "Serial data stream stopped". The supply is only switched to 3.3 V if the
 * flash chip is additionally listed in FLASH_3V3_JEDEC_IDS.
 */
const FLASH_3V3_ENVIRONMENTS = ["ulanzi-tc001-LED-32x8"];
/**
 * Flash chips which are known to need a 3.3 V supply, as JEDEC ID
 * (manufacturer, memory type, capacity). A 1.8 V flash would be damaged by
 * 3.3 V, therefore only add a chip after checking its datasheet.
 */
const FLASH_3V3_JEDEC_IDS = [
    0x5e4016, // Zbit ZB25VQ32, 2.3 V to 3.6 V
];
/** JEDEC IDs read from a flash chip which does not answer. */
const FLASH_JEDEC_ID_NO_ANSWER = [0x000000, 0xffffff];
/** ESP32 strapping register, latched on reset. */
const ESP32_GPIO_STRAP_REG = 0x3ff44038;
/** Strapping bit of GPIO12 (MTDI): set means a 1.8 V flash supply was selected. */
const ESP32_GPIO_STRAP_VDD_SDIO_1V8 = 0x20;
/** ESP32 flash supply (VDD_SDIO) regulator configuration register. */
const ESP32_RTC_CNTL_SDIO_CONF_REG = 0x3ff48074;
/** XPD_SDIO_REG | SDIO_TIEH | SDIO_FORCE: regulator on at 3.3 V, regardless of the strapping. */
const ESP32_RTC_CNTL_SDIO_FORCE_3V3 = 0x80c00000;
const MAX_TERMINAL_OUTPUT_LENGTH = 48000;
/** Number of leading SHA-256 hex digits used as cache-busting query of an image URL. */
const IMAGE_CACHE_KEY_LENGTH = 16;
const WIFI_CREDENTIAL_COMMAND = /^write\s+wifi\s+(ssid|passphrase)\b/i;
/** Factory image signature: boot log partition line or its terminal help entry. */
const FACTORY_IMAGE_MARKER = /Partition\s*:\s*Factory|activate app/i;
/** Last line of a complete help output, sent by the application and the factory image. */
const HELP_COMPLETE_MARKER = /^OK\s*$/m;
/** Factory image replies which end the application activation attempt. */
const FACTORY_ACTIVATION_RESULT = /^OK\s*$|Cannot switch|Could Not Activate|not found|Failed to set/im;
/** Factory image replies reporting a failed activation. */
const FACTORY_ACTIVATION_FAILURE = /Cannot switch|Could Not Activate|not found|Failed to set/i;
/** Time in ms to look for the factory image on the serial port. */
const FACTORY_PROBE_TIMEOUT_MS = 4000;
/** Time in ms to wait for the factory image to answer the activation command. */
const FACTORY_ACTIVATION_TIMEOUT_MS = 4000;
/** Time in ms the board needs to restart into the application partition. */
const FACTORY_RESTART_DELAY_MS = 3000;
/** Time in ms to hold the ESP32 in reset (EN low) when leaving the flasher. */
const HARD_RESET_PULSE_MS = 100;
/** Kind of a release target, which is installed over adb (Ulanzi TC002) instead of flashed over Web Serial. */
const TC002_KIND = "tc002-adb";

const elements = {
    versionSelect: document.getElementById("version-select"),
    prereleaseWarning: document.getElementById("prerelease-warning"),
    releaseVersion: document.getElementById("release-version"),
    boardCount: document.getElementById("board-count"),
    boardSelect: document.getElementById("board-select"),
    connectButton: document.getElementById("connect-button"),
    chipStatus: document.getElementById("chip-status"),
    bootloaderHelp: document.getElementById("bootloader-help"),
    driverHelp: document.getElementById("driver-help"),
    buildInfo: document.getElementById("build-info"),
    flashButton: document.getElementById("flash-button"),
    keepSettings: document.getElementById("keep-settings"),
    progressWrap: document.getElementById("progress-wrap"),
    flashProgress: document.getElementById("flash-progress"),
    progressLabel: document.getElementById("progress-label"),
    wifiConnectButton: document.getElementById("wifi-connect-button"),
    authorizationStatus: document.getElementById("authorization-status"),
    authorizationDialog: document.getElementById("authorization-dialog"),
    authorizationDialogMessage: document.getElementById("authorization-dialog-message"),
    authorizationCountdown: document.getElementById("authorization-countdown"),
    authorizationRetryButton: document.getElementById("authorization-retry-button"),
    authorizationCancelButton: document.getElementById("authorization-cancel-button"),
    wifiForm: document.getElementById("wifi-form"),
    ssidInput: document.getElementById("ssid-input"),
    passwordInput: document.getElementById("password-input"),
    provisionButton: document.getElementById("provision-button"),
    terminalConnectButton: document.getElementById("terminal-connect-button"),
    terminalClearButton: document.getElementById("terminal-clear-button"),
    terminalResetButton: document.getElementById("terminal-reset-button"),
    terminalState: document.getElementById("terminal-state"),
    terminalOutput: document.getElementById("terminal-output"),
    terminalForm: document.getElementById("terminal-form"),
    terminalCommand: document.getElementById("terminal-command"),
    statusList: document.getElementById("status-list"),
    esp32Steps: [
        document.getElementById("step-connect"),
        document.getElementById("step-flash"),
        document.getElementById("step-wifi"),
        document.getElementById("terminal-panel"),
        document.getElementById("wifi-fallback"),
    ],
};

let catalog;
let selectedRelease;
let releaseRequestId = 0;
let improvSessionToken = 0;
let preferredEnvironment;
let manifest;
let selectedTarget;
let serialPort;
let transport;
let loader;
let improv;
let lastImprovState;
let devicePortReady = false;
let isFlashing = false;
let terminalReader;
let terminalReadTask;
let terminalDisconnectRequested = false;
/** Time stamp in ms of the last reset pulse, used to tell a booting device from a running one. */
let lastResetAt = 0;
/** Whether the background tab warning was already shown for the running flash. */
let isBackgroundWarningShown = false;
/** Steps of the Ulanzi TC002 path, shown instead of the ESP32 steps for a TC002 target. */
const tc002Page = new Tc002Page({ addStatus, setStepState, onBusyChange: updateSerialControls });

/**
 * Add a timestamped message to the installer status list.
 * @param {string} message Status text
 * @param {string} [status="info"] Status style: info, success, or error
 * @returns {void}
 */
function addStatus(message, status = "info") {
    const item = document.createElement("li");
    item.className = `status-${status}`;
    item.textContent = `${new Date().toLocaleTimeString()}  ${message}`;
    elements.statusList.prepend(item);
}

/**
 * Append text to the bounded serial console buffer and scroll to its end.
 * @param {string} text Text received from the device or active protocol
 * @returns {void}
 */
function appendTerminalOutput(text) {
    elements.terminalOutput.textContent += text;
    if (MAX_TERMINAL_OUTPUT_LENGTH < elements.terminalOutput.textContent.length) {
        elements.terminalOutput.textContent = elements.terminalOutput.textContent.slice(-MAX_TERMINAL_OUTPUT_LENGTH);
    }
    elements.terminalOutput.scrollTop = elements.terminalOutput.scrollHeight;
}

/**
 * Show the correct manual download-mode sequence for a board.
 * @param {{board?: string}|null|undefined} target Selected firmware target
 * @returns {void}
 */
function updateBootloaderInstructions(target) {
    const boardId = target?.board?.toLowerCase() ?? "";

    if (boardId.includes("esp32doit-devkit-v1")) {
        elements.bootloaderHelp.textContent =
            "ESP32 DevKit V1: if sync times out, hold BOOT, tap EN/RESET, then release BOOT when the connection starts. Other boards usually enter download mode automatically.";
    } else {
        elements.bootloaderHelp.textContent =
            "Most boards enter download mode automatically. If sync fails, hold BOOT while tapping RESET/EN, then release it when connection starts.";
    }
}

/**
 * Synchronize controls with the current serial-port owner and device state.
 * @returns {void}
 */
function updateSerialControls() {
    const isConsoleConnected = Boolean(terminalReader);
    const isSessionOwned = Boolean(transport || improv);
    let consoleState = "DISCONNECTED";

    if (transport) {
        consoleState = "FLASH OUTPUT";
    } else if (improv) {
        consoleState = "IMPROV STATUS";
    } else if (isConsoleConnected) {
        consoleState = "CONNECTED";
    }

    elements.terminalState.textContent = consoleState;
    elements.terminalState.dataset.state = isConsoleConnected ? "connected" : "disconnected";
    elements.terminalConnectButton.textContent = isConsoleConnected ? "Close serial console" : "Open serial console";
    elements.terminalConnectButton.disabled = isSessionOwned || !("serial" in navigator);
    elements.terminalResetButton.disabled = isFlashing || Boolean(improv) || !("serial" in navigator);
    elements.terminalForm.hidden = !isConsoleConnected;
    elements.connectButton.disabled = !manifest || !selectedTarget || isSessionOwned || isFlashing;
    elements.flashButton.disabled = !manifest || !selectedTarget || !loader || !transport || Boolean(improv || isFlashing);
    elements.flashButton.textContent = elements.keepSettings.checked ? "Install, keep settings" : "Erase and install";
    elements.keepSettings.disabled = isFlashing;
    elements.wifiConnectButton.disabled = !devicePortReady || Boolean(improv || isFlashing);
    elements.boardSelect.disabled = !manifest || isFlashing || tc002Page.isBusy();
    elements.versionSelect.disabled = !catalog || isFlashing || tc002Page.isBusy();
}

/**
 * Ask the user to choose a serial device. If no device was chosen, which also
 * happens when no device shows up at all, the driver help is opened.
 * @returns {Promise<SerialPort>} The chosen, still closed serial port
 * @throws {Error} If no device was chosen
 */
async function requestSerialPort() {
    try {
        return await navigator.serial.requestPort();
    } catch (error) {
        if ("NotFoundError" === error.name) {
            elements.driverHelp.open = true;
            throw new Error("No USB device was selected. If the device is not listed, check the cable and the USB driver.");
        }
        throw error;
    }
}

/**
 * Reopen the previously selected serial port or request a device selection.
 * @returns {Promise<SerialPort>} An open Web Serial port at firmware baud rate
 * @throws {Error} If the user cancels selection or the port cannot be opened
 */
async function openSerialPort() {
    if (serialPort) {
        if ((null !== serialPort.readable) && (null !== serialPort.writable)) {
            return serialPort;
        }

        try {
            await serialPort.open(SERIAL_OPTIONS);
            return serialPort;
        } catch (error) {
            serialPort = undefined;
            addStatus(`USB serial port changed after restart. Select it again: ${error.message}`);
        }
    }

    serialPort = await requestSerialPort();
    await serialPort.open(SERIAL_OPTIONS);
    return serialPort;
}

/**
 * Update one setup step's visible state label.
 * @param {string} stepId Step DOM id prefix
 * @param {string} state Human-readable state
 * @returns {void}
 */
function setStepState(stepId, state) {
    const label = document.getElementById(`${stepId}-state`);
    label.textContent = state;
    label.dataset.state = state.toLowerCase();
}

/**
 * Compare a target ESP family with the detected ROM family.
 * @param {string} expectedChip Chip family required by the selected target
 * @param {string} detectedChip Chip family reported by esptool-js
 * @returns {boolean} Whether the detected chip matches the target
 */
function expectedChipMatches(expectedChip, detectedChip) {
    return expectedChip.replaceAll("-", "").toLowerCase() === detectedChip.replaceAll("-", "").toLowerCase();
}

/**
 * Get the identifier of a manifest target: the PlatformIO environment of an
 * ESP32 target, the board of a TC002 target.
 * @param {{environment?: string, board?: string}} target Manifest target
 * @returns {string} Target identifier
 */
function getTargetId(target) {
    return target.environment ?? target.board;
}

/**
 * Check whether a target is installed over adb (Ulanzi TC002).
 * @param {{kind?: string}|null|undefined} target Manifest target
 * @returns {boolean} True for a TC002 target
 */
function isTc002Target(target) {
    return TC002_KIND === target?.kind;
}

/**
 * Show the steps of the selected target's kind: the TC002 steps for a TC002
 * target, the ESP32 steps otherwise.
 * @returns {Promise<void>}
 */
async function applyTargetKind() {
    const isTc002 = isTc002Target(selectedTarget);

    for (const step of elements.esp32Steps) {
        step.hidden = isTc002;
    }

    await tc002Page.setTarget(isTc002 ? selectedTarget : null);
}

/**
 * Find the selected manifest target for a board environment.
 * @param {string} environment PlatformIO environment identifier (board of a TC002 target)
 * @returns {object|undefined} Matching firmware target
 */
function findTarget(environment) {
    let selectedTarget;
    for (const target of manifest.targets) {
        if (getTargetId(target) === environment) {
            selectedTarget = target;
            break;
        }
    }
    return selectedTarget;
}

/**
 * Build the visible label of a release in the version selector.
 * @param {{version: string, prerelease: boolean}} release Catalog release
 * @param {boolean} isDefault True if it is the preselected stable release
 * @returns {string} Option text
 */
function getReleaseLabel(release, isDefault) {
    let label = release.version;

    if (release.tag !== release.version) {
        label += ` (tag ${release.tag})`;
    }

    if (release.prerelease) {
        label += " – Pre-release, not recommended for production";
    } else if (isDefault) {
        label += " (latest stable)";
    }

    return label;
}

/**
 * Fetch a JSON file of the installer site.
 * @param {string} url Site relative URL
 * @param {string} errorMessage Message used if the file is not available
 * @returns {Promise<object>} Parsed JSON
 * @throws {Error} If the file cannot be loaded
 */
async function fetchJson(url, errorMessage) {
    const response = await fetch(url, { cache: "no-store" });
    const contentType = response.headers.get("content-type") ?? "";
    if (!response.ok || !contentType.includes("application/json")) {
        throw new Error(errorMessage);
    }

    return response.json();
}

/**
 * Load the release catalog and populate the version selector.
 * The latest stable release is preselected.
 * @returns {Promise<void>}
 * @throws {Error} If the catalog cannot be loaded or is invalid
 */
async function loadCatalog() {
    const data = await fetchJson("./releases.json", "No release catalog is available in this preview.");
    const releases = Array.isArray(data.releases) ? data.releases : [];
    let defaultRelease;

    if (data.defaultTag) {
        defaultRelease = releases.find((release) => release.tag === data.defaultTag);
    } else {
        defaultRelease = releases.find((release) => release.version === data.default);
    }

    if ((1 !== data.schema) || (!data.default) || (!defaultRelease) ||
        (defaultRelease.version !== data.default)) {
        throw new Error("The release catalog is invalid.");
    }

    catalog = data;
    elements.versionSelect.replaceChildren();

    for (const release of catalog.releases) {
        const option = document.createElement("option");
        option.value = release.tag;
        option.textContent = getReleaseLabel(release, release.tag === defaultRelease.tag);
        elements.versionSelect.append(option);
    }

    elements.versionSelect.value = defaultRelease.tag;
    setStepState("version", "Ready");
    await loadRelease(defaultRelease, beginReleaseRequest(defaultRelease));
}

/**
 * Register a release request. It supersedes every earlier one, so it has to
 * be called synchronously when the user changes the selection.
 * @param {{version: string, prerelease: boolean}} release Requested catalog release
 * @returns {number} Request identifier
 */
function beginReleaseRequest(release) {
    selectedRelease = release;
    releaseRequestId += 1;
    return releaseRequestId;
}

/**
 * Load the firmware manifest of a release and populate the board selector.
 * Only the most recently registered request is applied.
 * @param {{version: string, prerelease: boolean, manifest: string}} release Catalog release
 * @param {number} requestId Identifier returned by beginReleaseRequest
 * @returns {Promise<void>}
 * @throws {Error} If the release manifest cannot be loaded or parsed
 */
async function loadRelease(release, requestId) {
    if (requestId !== releaseRequestId) {
        return;
    }

    manifest = undefined;
    selectedTarget = undefined;
    elements.prereleaseWarning.hidden = !release.prerelease;
    elements.releaseVersion.textContent = release.prerelease ? `${release.version} (pre-release)` : release.version;
    elements.boardSelect.replaceChildren();
    updateSerialControls();

    const loadedManifest = await fetchJson(release.manifest, `The firmware of version ${release.version} is not available.`);
    if (requestId !== releaseRequestId) {
        return;
    }

    if ((!Array.isArray(loadedManifest.targets)) || (0 === loadedManifest.targets.length)) {
        throw new Error(`The firmware manifest of version ${release.version} is invalid.`);
    }

    manifest = loadedManifest;
    elements.boardCount.textContent = `${manifest.targets.length} board builds`;

    // No board is preselected, because flashing the wrong display configuration
    // is a likely mistake. The placeholder can not be chosen again later.
    const placeholder = document.createElement("option");
    placeholder.value = "";
    placeholder.textContent = "Choose your board…";
    placeholder.disabled = true;
    elements.boardSelect.append(placeholder);

    for (const target of manifest.targets) {
        const option = document.createElement("option");
        option.value = getTargetId(target);
        option.textContent = getTargetId(target);
        elements.boardSelect.append(option);
    }

    // A board chosen for another version stays chosen, if this version supports it.
    selectedTarget = findTarget(preferredEnvironment);
    elements.boardSelect.value = selectedTarget ? getTargetId(selectedTarget) : "";
    await applyTargetKind();
    updateBootloaderInstructions(selectedTarget);
    setStepState("board", selectedTarget ? "Ready" : "Waiting");
    elements.chipStatus.textContent = selectedTarget ? "Select the USB device to detect its chip." : "Choose your board first.";

    updateSerialControls();
    addStatus(`Version ${release.version}: ${manifest.targets.length} board configurations are ready.`);
    if (preferredEnvironment && !selectedTarget) {
        addStatus(`${preferredEnvironment} is not available in this version. Choose your board again.`, "error");
    }
}

/**
 * Handle a version selection change.
 * A flasher or Improv session belongs to the previous selection, therefore it
 * is closed and the device has to be connected again.
 * @param {Event} event Change event from the version selector
 * @returns {Promise<void>}
 */
async function handleVersionSelection(event) {
    const selector = /** @type {HTMLSelectElement} */ (event.currentTarget);
    const release = catalog.releases.find((entry) => entry.tag === selector.value);

    if (isFlashing || tc002Page.isBusy()) {
        selector.value = selectedRelease.tag;
        return;
    }

    const requestId = beginReleaseRequest(release);
    devicePortReady = false;

    // Invalidate the old firmware and abort a pending Wi-Fi connect before anything is awaited.
    manifest = undefined;
    selectedTarget = undefined;
    improvSessionToken += 1;
    elements.chipStatus.textContent = "Select the USB device to detect its chip.";
    updateSerialControls();

    try {
        if (transport) {
            await disconnectFlasher();
            appendTerminalOutput("\r\n[Version changed; connect the device again to detect its chip.]\r\n");
        }
        if (improv) {
            await closeImprovSession();
        }
        // A TC002 connection belongs to the package of the previous version.
        await applyTargetKind();
        if (requestId !== releaseRequestId) {
            return;
        }

        setStepState("board", "Waiting");
        setStepState("connect", "Waiting");
        setStepState("flash", "Waiting");
        setStepState("wifi", "Waiting");
        elements.wifiForm.hidden = true;
        elements.authorizationStatus.textContent = "";
        elements.chipStatus.textContent = "Select the USB device to detect its chip.";
        addStatus(`Selected version ${release.version}${release.prerelease ? " (pre-release, not recommended for productive use)" : ""}.`);

        await loadRelease(release, requestId);
    } catch (error) {
        if (requestId === releaseRequestId) {
            handleManifestError(error);
        }
    }
}

/**
 * Handle a board/display target selection change.
 * A flasher session belongs to the chip check of the previously selected
 * target, therefore it is closed and the device has to be connected again.
 * @param {Event} event Change event from the board selector
 * @returns {Promise<void>}
 */
async function handleBoardSelection(event) {
    const selector = /** @type {HTMLSelectElement} */ (event.currentTarget);
    selectedTarget = findTarget(selector.value);
    if (!selectedTarget) {
        setStepState("board", "Waiting");
        await applyTargetKind();
        updateSerialControls();
        return;
    }
    preferredEnvironment = getTargetId(selectedTarget);
    devicePortReady = false;
    setStepState("board", "Ready");

    if (transport) {
        await disconnectFlasher();
        appendTerminalOutput("\r\n[Board changed; connect the device again to detect its chip.]\r\n");
    }

    setStepState("connect", "Waiting");
    setStepState("flash", "Waiting");
    elements.chipStatus.textContent = "Select the USB device to detect its chip.";
    updateBootloaderInstructions(selectedTarget);
    await applyTargetKind();
    updateSerialControls();
    addStatus(`Selected ${getTargetId(selectedTarget)}.`);
}

/**
 * Select a serial device, detect its ESP chip, and enable compatible actions.
 * @returns {Promise<void>}
 * @throws {Error} If serial access, chip detection, or target matching fails
 */
async function connectToBoard() {
    if (terminalReader) {
        await disconnectTerminal();
    }
    if (improv) {
        await closeImprovSession();
    }

    devicePortReady = false;
    elements.connectButton.disabled = true;
    elements.chipStatus.textContent = "Choose the board's serial device in the browser dialog.";

    try {
        serialPort = serialPort ?? await requestSerialPort();
        transport = new Transport(serialPort, true);
        loader = new ESPLoader({
            transport,
            baudrate: FLASH_BAUD_RATE,
            serialOptions: { bufferSize: SERIAL_BUFFER_SIZE },
            terminal: {
                /** Keep existing console output while esptool starts. */
                clean() { },
                /**
                 * Forward a complete esptool log line to both status surfaces.
                 * @param {string} message Log line
                 * @returns {void}
                 */
                writeLine(message) {
                    addStatus(message);
                    appendTerminalOutput(`${message}\r\n`);
                },
                /**
                 * Forward a partial esptool log message to both status surfaces.
                 * @param {string} message Log fragment
                 * @returns {void}
                 */
                write(message) {
                    if (message.trim()) {
                        addStatus(message.trim());
                        appendTerminalOutput(message);
                    }
                },
            },
        });
        updateSerialControls();

        await loader.main();
        if (!selectedTarget) {
            throw new Error("The selected version changed; connect the device again.");
        }
        const detectedChip = loader.chip.CHIP_NAME;
        if (!expectedChipMatches(selectedTarget.chip, detectedChip)) {
            throw new Error(`Selected target needs ${selectedTarget.chip}; detected ${detectedChip}.`);
        }
        await ensureFlashVoltage();

        elements.chipStatus.textContent = `Detected ${detectedChip}.`;
        elements.flashButton.disabled = false;
        devicePortReady = true;
        setStepState("connect", "Connected");
        updateSerialControls();
        addStatus(`Detected ${detectedChip}; target matches.`, "success");
        appendTerminalOutput(`\r\n[Detected ${detectedChip}; board is ready.]\r\n`);
    } catch (error) {
        devicePortReady = false;
        elements.chipStatus.textContent = error.message;
        addStatus(error.message, "error");
        // The connect attempt may have left the board in the download mode.
        await resetBoardQuietly();
        await disconnectFlasher();
        updateSerialControls();
    }
}

/**
 * Supply the flash with 3.3 V if the reset strapping selected 1.8 V on a board
 * with a floating GPIO12 and the flash chip is known to be a 3.3 V type. The
 * setting lasts until the next reset. An unknown flash chip is left untouched.
 * @returns {Promise<void>}
 * @throws {Error} If the register access fails or the flash chip does not answer
 */
async function ensureFlashVoltage() {
    const isAffectedBoard = "ESP32" === loader.chip.CHIP_NAME && FLASH_3V3_ENVIRONMENTS.includes(selectedTarget.environment);

    if (!isAffectedBoard) {
        return;
    }

    const strapping = await loader.readReg(ESP32_GPIO_STRAP_REG);

    if (0 === (strapping & ESP32_GPIO_STRAP_VDD_SDIO_1V8)) {
        return;
    }

    // esptool-js reports the ID as read from the bus: manufacturer in the lowest byte.
    const rawId = await loader.readFlashId();
    const jedecId = ((rawId & 0xff) << 16) | (rawId & 0xff00) | ((rawId >> 16) & 0xff);
    const jedecIdText = jedecId.toString(16).padStart(6, "0");

    if (FLASH_JEDEC_ID_NO_ANSWER.includes(jedecId)) {
        throw new Error("The flash chip does not answer, because the board selected a 1.8 V flash supply on reset. Connect the device again.");
    }

    if (!FLASH_3V3_JEDEC_IDS.includes(jedecId)) {
        addStatus(`The board selected a 1.8 V flash supply on reset. The flash chip ${jedecIdText} is not known as 3.3 V type, so the supply is left unchanged. If the installation stops, connect the device again.`, "error");
        appendTerminalOutput(`\r\n[Flash supply stays at 1.8 V: flash chip ${jedecIdText} is not known as 3.3 V type.]\r\n`);
        return;
    }

    await loader.writeReg(ESP32_RTC_CNTL_SDIO_CONF_REG, ESP32_RTC_CNTL_SDIO_FORCE_3V3, ESP32_RTC_CNTL_SDIO_FORCE_3V3);
    addStatus(`The board selected a 1.8 V flash supply on reset. Switched it to 3.3 V for the installation (flash chip ${jedecIdText}).`);
    appendTerminalOutput(`\r\n[Flash supply switched from 1.8 V to 3.3 V, flash chip ${jedecIdText}.]\r\n`);
}

/**
 * Fetch a firmware image and verify its SHA-256 digest before flashing.
 * The image URL is the same for every release of a board, therefore a part of
 * the manifest digest is appended as query, so that a cached image of a
 * previous release is never served for a new one.
 * @param {{file: string, url: string, sha256: string, offset: number}} image Manifest image
 * @returns {Promise<{data: Uint8Array, address: number}>} Verified bytes and flash offset
 * @throws {Error} If fetching or checksum validation fails
 */
async function fetchImage(image) {
    const cacheKey = image.sha256.slice(0, IMAGE_CACHE_KEY_LENGTH);
    const response = await fetch(`./${image.url}?v=${cacheKey}`);
    if (!response.ok) {
        throw new Error(`Could not download ${image.file} (${response.status}).`);
    }

    const data = new Uint8Array(await response.arrayBuffer());
    const digest = await crypto.subtle.digest("SHA-256", data);
    const checksum = Array.from(new Uint8Array(digest), byteToHex).join("");

    if (checksum !== image.sha256) {
        throw new Error(`${image.file} failed its SHA-256 check.`);
    }

    return { data, address: image.offset };
}

/**
 * Format one checksum byte as a two-character lowercase hexadecimal string.
 * @param {number} byte Unsigned byte
 * @returns {string} Two-character hexadecimal byte
 */
function byteToHex(byte) {
    return byte.toString(16).padStart(2, "0");
}

/**
 * Sum uncompressed image sizes for aggregate progress calculation.
 * @param {Array<{data: Uint8Array}>} images Images being written
 * @returns {number} Total image bytes
 */
function getTotalImageBytes(images) {
    let totalBytes = 0;
    for (const image of images) {
        totalBytes += image.data.length;
    }
    return totalBytes;
}

/**
 * Update aggregate progress using the current image's compressed transfer ratio.
 * @param {number} fileIndex Index reported by esptool-js
 * @param {number} written Compressed bytes sent for this image
 * @param {number} compressedTotal Total compressed bytes for this image
 * @param {Array<{data: Uint8Array}>} files All images in flash order
 * @param {number} totalBytes Sum of original image sizes
 * @returns {void}
 */
function updateFlashProgress(fileIndex, written, compressedTotal, files, totalBytes) {
    const image = files[fileIndex];
    if (!image || (0 >= totalBytes)) {
        return;
    }

    const completedBeforeImage = getTotalImageBytes(files.slice(0, fileIndex));
    const imageFraction = 0 < compressedTotal
        ? Math.min(1, written / compressedTotal)
        : 0;
    const completedBytes = completedBeforeImage + (image.data.length * imageFraction);
    const percent = Math.min(100, Math.floor((completedBytes / totalBytes) * 100));
    elements.flashProgress.value = percent;
    elements.progressLabel.textContent = `${percent}%`;
}

/**
 * Flash the selected target's verified images to the detected ESP32.
 * @returns {Promise<void>}
 * @throws {Error} If an image cannot be fetched or the flash operation fails
 */
async function flashBoard() {
    if (!loader || !transport || isFlashing || !manifest || !selectedTarget) {
        return;
    }

    isFlashing = true;
    isBackgroundWarningShown = false;
    updateSerialControls();
    elements.flashButton.disabled = true;
    elements.connectButton.disabled = true;
    elements.progressWrap.hidden = false;
    elements.flashProgress.value = 0;
    setStepState("flash", "Preparing");

    try {
        const detectedChip = loader.chip.CHIP_NAME;
        if (!expectedChipMatches(selectedTarget.chip, detectedChip)) {
            throw new Error(`Selected target needs ${selectedTarget.chip}; detected ${detectedChip}.`);
        }

        const files = await Promise.all(selectedTarget.images.map(fetchImage));
        const totalBytes = getTotalImageBytes(files);
        const eraseAll = selectedTarget.eraseAll && !elements.keepSettings.checked;
        const eraseInfo = eraseAll ? "Erasing flash" : "Keeping the stored device settings";

        addStatus(`Verified all ${files.length} images. ${eraseInfo} and installing ${selectedTarget.environment}.`);
        if (selectedRelease?.prerelease) {
            addStatus(`Installing pre-release ${selectedRelease.version}. Not recommended for productive use.`);
        }
        setStepState("flash", "Flashing");

        await loader.writeFlash({
            fileArray: files,
            flashMode: selectedTarget.flashMode,
            flashFreq: selectedTarget.flashFrequency,
            flashSize: selectedTarget.flashSize,
            eraseAll,
            compress: true,
            /**
             * Translate esptool-js per-image compressed progress to total image progress.
             * @param {number} fileIndex Image index
             * @param {number} written Compressed bytes written for this image
             * @param {number} compressedTotal Compressed size of this image
             * @returns {void}
             */
            reportProgress(fileIndex, written, compressedTotal) {
                updateFlashProgress(fileIndex, written, compressedTotal, files, totalBytes);
            },
        });

        await hardResetBoard();
        await disconnectFlasher();
        setStepState("flash", "Complete");
        devicePortReady = true;
        updateSerialControls();
        addStatus(
            eraseAll
                ? "Firmware installed. Reconnect to the device for Wi-Fi setup."
                : "Firmware installed. The stored settings were kept, so Wi-Fi setup is only needed if the device does not connect.",
            "success"
        );
        appendTerminalOutput("\r\n[Firmware flashed. The device rebooted; USB remains connected.]\r\n");
    } catch (error) {
        devicePortReady = false;
        setStepState("flash", "Failed");
        elements.chipStatus.textContent = error.message;
        addStatus(error.message, "error");
        appendTerminalOutput(`\r\n[Flash failed: ${error.message}]\r\n`);
        // Leave the download mode, otherwise the board stays silent (the Ulanzi whistles).
        await resetBoardQuietly();
        await disconnectFlasher();
        updateSerialControls();
    } finally {
        isFlashing = false;
        updateSerialControls();
    }
}

/**
 * Pulse the ESP32 reset: pull EN low via RTS while IO0 (DTR) stays released, then
 * let the board boot its application. The hard reset of esptool-js 0.7.0 only
 * releases RTS without ever pulling EN low, so a board left in the ROM download
 * mode by the connect would stay there (the Ulanzi then whistles) and Improv
 * could not answer.
 * @param {(dtr: boolean, rts: boolean) => Promise<void>} setSignals Sets the DTR and RTS lines
 * @returns {Promise<void>}
 */
async function pulseReset(setSignals) {
    await setSignals(false, true);
    await new Promise((resolve) => window.setTimeout(resolve, HARD_RESET_PULSE_MS));
    await setSignals(false, false);
    lastResetAt = Date.now();
}

/**
 * Reset the board into its application on an error path. The device may already
 * be gone, so a failing reset is only reported in the console.
 * @returns {Promise<void>}
 */
async function resetBoardQuietly() {
    try {
        await hardResetBoard();
    } catch (error) {
        appendTerminalOutput(`\r\n[Reset failed: ${error.message}]\r\n`);
    }
}

/**
 * Reset the device from the serial console, e.g. to leave the download mode.
 * The esptool-js connection is released afterwards, because the board no longer
 * runs the flasher stub. A port opened only for the reset is closed again.
 * @returns {Promise<void>}
 */
async function resetDeviceFromConsole() {
    if (isFlashing || improv) {
        return;
    }

    elements.terminalResetButton.disabled = true;

    try {
        if (transport) {
            await hardResetBoard();
            await disconnectFlasher();
            setStepState("connect", "Waiting");
            addStatus("Device reset into its application. Choose the USB device again before installing.");
        } else {
            const isConsoleOpen = Boolean(terminalReader);
            const port = await openSerialPort();

            appendTerminalOutput("\r\n[Resetting the device.]\r\n");
            await pulseReset((dtr, rts) => port.setSignals({ dataTerminalReady: dtr, requestToSend: rts }));
            devicePortReady = true;
            if (!isConsoleOpen && (null !== port.readable) && (false === port.readable.locked)) {
                await port.close();
            }
            addStatus("Device reset into its application.");
        }
    } catch (error) {
        addStatus(`Device reset failed: ${error.message}`, "error");
        appendTerminalOutput(`\r\n[Reset failed: ${error.message}]\r\n`);
    } finally {
        updateSerialControls();
    }
}

/**
 * Warn once per flash when the page goes to the background, because browsers
 * throttle timers of hidden tabs, which slows down or breaks the transfer.
 * @returns {void}
 */
function handleVisibilityChange() {
    if (isFlashing && document.hidden && !isBackgroundWarningShown) {
        isBackgroundWarningShown = true;
        addStatus("Keep this page in the foreground while installing. Background tabs are slowed down by the browser.", "error");
    }
}

/**
 * Reset the board into its application after flashing.
 * @returns {Promise<void>}
 */
async function hardResetBoard() {
    if (transport) {
        appendTerminalOutput("\r\n[Resetting the board into the application.]\r\n");
        await pulseReset((dtr, rts) => transport.setSignals(dtr, rts));
    }
}

/**
 * Close esptool-js transport and release its serial stream locks.
 * @returns {Promise<void>}
 */
async function disconnectFlasher() {
    if (transport) {
        try {
            await transport.disconnect();
        } catch {
            // The device may already have disconnected during reset.
        }
        transport = undefined;
        loader = undefined;
    }
    updateSerialControls();
}

/**
 * Open the standalone diagnostic console using the selected Web Serial device.
 * @returns {Promise<void>}
 */
async function connectTerminal() {
    if (transport || improv) {
        appendTerminalOutput("\r\n[Close the active flasher or Improv session before opening the terminal.]\r\n");
    } else {
        elements.terminalConnectButton.disabled = true;
        try {
            const port = await openSerialPort();
            const reader = port.readable.getReader();
            terminalReader = reader;
            devicePortReady = true;
            terminalDisconnectRequested = false;
            appendTerminalOutput("\r\n[Serial console connected at 115200 baud.]\r\n");
            updateSerialControls();
            terminalReadTask = readTerminal(reader);
        } catch (error) {
            serialPort = undefined;
            devicePortReady = false;
            elements.terminalConnectButton.disabled = false;
            updateSerialControls();
            appendTerminalOutput(`\r\n[Could not open serial console: ${error.message}]\r\n`);
        }
    }
}

/**
 * Read and display serial data until the port is disconnected or closed.
 * @param {ReadableStreamDefaultReader<Uint8Array>} reader Locked serial reader
 * @returns {Promise<void>}
 */
async function readTerminal(reader) {
    const decoder = new TextDecoder();

    try {
        while (true) {
            const { value, done } = await reader.read();
            if (done) {
                break;
            }
            if (value) {
                appendTerminalOutput(decoder.decode(value, { stream: true }));
            }
        }
        appendTerminalOutput(decoder.decode());
    } catch (error) {
        if (!terminalDisconnectRequested) {
            appendTerminalOutput(`\r\n[Serial connection ended: ${error.message}]\r\n`);
        }
    } finally {
        reader.releaseLock();
        if (terminalReader === reader) {
            terminalReader = undefined;
            terminalReadTask = undefined;
            updateSerialControls();
        }
    }
}

/**
 * Cancel the diagnostic reader and close its port without removing permission.
 * @returns {Promise<void>}
 */
async function disconnectTerminal() {
    const reader = terminalReader;
    terminalDisconnectRequested = true;

    if (reader) {
        await reader.cancel();
        if (terminalReadTask) {
            await terminalReadTask;
        }
    }

    if (serialPort && (null !== serialPort.readable) && (false === serialPort.readable.locked) &&
        (null !== serialPort.writable) && (false === serialPort.writable.locked)) {
        await serialPort.close();
    }

    terminalReader = undefined;
    terminalReadTask = undefined;
    terminalDisconnectRequested = false;
    appendTerminalOutput("\r\n[Serial console disconnected.]\r\n");
    updateSerialControls();
}

/**
 * Send one safe MiniTerminal diagnostic command.
 * @param {SubmitEvent} event Terminal form submission
 * @returns {Promise<void>}
 */
async function sendTerminalCommand(event) {
    event.preventDefault();
    const command = elements.terminalCommand.value.trim();

    if ("" === command) {
        return;
    }
    if (WIFI_CREDENTIAL_COMMAND.test(command)) {
        appendTerminalOutput("\r\n[Use Improv Wi-Fi setup for credentials; the firmware terminal echoes typed input.]\r\n");
        elements.terminalCommand.value = "";
        return;
    }
    if (!serialPort || !serialPort.writable || serialPort.writable.locked) {
        appendTerminalOutput("\r\n[Serial port is not writable.]\r\n");
    } else {
        const writer = serialPort.writable.getWriter();
        try {
            await writer.write(new TextEncoder().encode(`${command}\n`));
            elements.terminalCommand.value = "";
        } catch (error) {
            appendTerminalOutput(`\r\n[Command could not be sent: ${error.message}]\r\n`);
        } finally {
            writer.releaseLock();
        }
    }
}

/**
 * Raised when the button press window expired without a press.
 */
class AuthorizationTimeoutError extends Error {
    /** Create the error with a user-facing message. */
    constructor() {
        super(`No button press was detected within ${AUTHORIZATION_TIMEOUT_MS / 1000} s.`);
        this.name = "AuthorizationTimeoutError";
    }
}

/**
 * Raised when the user cancels the Wi-Fi setup from the authorization dialog.
 */
class AuthorizationCancelledError extends Error {
    /** Create the error with a user-facing message. */
    constructor() {
        super("Wi-Fi setup cancelled.");
        this.name = "AuthorizationCancelledError";
    }
}

/**
 * Show the authorization dialog in its waiting state.
 * @returns {void}
 */
function showAuthorizationDialog() {
    elements.authorizationDialogMessage.textContent = AUTHORIZATION_PROMPT;
    elements.authorizationRetryButton.hidden = true;
    elements.authorizationCancelButton.textContent = "Cancel";

    if (!elements.authorizationDialog.open) {
        elements.authorizationDialog.showModal();
    }
    elements.authorizationCancelButton.focus();
}

/**
 * Switch the authorization dialog to its timed-out state with a retry option.
 * @returns {void}
 */
function showAuthorizationTimeout() {
    elements.authorizationDialogMessage.textContent = AUTHORIZATION_TIMEOUT_PROMPT;
    elements.authorizationCountdown.textContent = `Timed out after ${AUTHORIZATION_TIMEOUT_MS / 1000} s`;
    elements.authorizationRetryButton.hidden = false;
    elements.authorizationCancelButton.textContent = "Close";
    elements.authorizationRetryButton.focus();
}

/**
 * Close the authorization dialog if it is open.
 * @returns {void}
 */
function closeAuthorizationDialog() {
    if (elements.authorizationDialog.open) {
        elements.authorizationDialog.close();
    }
}

/**
 * Wait for the user to authorize Improv provisioning using a device button.
 * The dialog shows the remaining time. The device state is polled meanwhile, which
 * keeps the firmware's Improv session alive and picks up an authorization whose
 * state packet was missed.
 * @param {ImprovSerial} service Active Improv Serial service
 * @returns {Promise<void>} Resolves when the service enters its authorized state
 * @throws {AuthorizationTimeoutError} If physical authorization does not arrive before the timeout
 * @throws {AuthorizationCancelledError} If the user cancels the dialog
 * @throws {Error} If the Improv session is closed meanwhile
 */
function waitForAuthorization(service) {
    if (service.state === IMPROV_AUTHORIZED_STATE) {
        return Promise.resolve();
    }

    /**
     * Register the authorization listeners, the countdown and the keep-alive poll.
     * @param {(value?: void | PromiseLike<void>) => void} resolve Promise resolve callback
     * @param {(reason?: Error) => void} reject Promise reject callback
     * @returns {void}
     */
    function registerAuthorizationListener(resolve, reject) {
        const deadline = Date.now() + AUTHORIZATION_TIMEOUT_MS;
        let countdownTimer;
        let keepAliveTimer;

        /** Remove every listener and timer of this wait. */
        function cleanUp() {
            window.clearInterval(countdownTimer);
            window.clearInterval(keepAliveTimer);
            service.removeEventListener("state-changed", onStateChanged);
            service.removeEventListener("disconnect", onDisconnect);
            elements.authorizationCancelButton.removeEventListener("click", onCancel);
            elements.authorizationDialog.removeEventListener("cancel", onCancel);
        }

        /**
         * Resolve when Improv reports physical authorization.
         * @param {CustomEvent<number>} event Improv state-change event
         * @returns {void}
         */
        function onStateChanged(event) {
            if (event.detail === IMPROV_AUTHORIZED_STATE) {
                cleanUp();
                closeAuthorizationDialog();
                resolve();
            }
        }

        /**
         * Reject when the user cancels via button or Escape key.
         * @param {Event} event Click or dialog cancel event
         * @returns {void}
         */
        function onCancel(event) {
            event.preventDefault();
            cleanUp();
            closeAuthorizationDialog();
            reject(new AuthorizationCancelledError());
        }

        /** Reject when the Improv session is closed while waiting. */
        function onDisconnect() {
            cleanUp();
            closeAuthorizationDialog();
            reject(new Error("The Improv session was closed before the device was authorized."));
        }

        /** Update the remaining time; reject once the window expired. */
        function updateCountdown() {
            const remainingMs = deadline - Date.now();

            if (0 >= remainingMs) {
                cleanUp();
                showAuthorizationTimeout();
                reject(new AuthorizationTimeoutError());
            } else {
                elements.authorizationCountdown.textContent = `Waiting for a button press … ${Math.ceil(remainingMs / 1000)} s`;
            }
        }

        /**
         * Poll the device state. The firmware treats the request as session activity
         * and answers with its current state, so an authorization given earlier is
         * reported even if its unsolicited state packet was lost.
         */
        function keepAlive() {
            service.requestCurrentState(AUTHORIZATION_KEEP_ALIVE_MS).catch(() => {
                // A device that stopped answering is reported by the countdown.
            });
        }

        showAuthorizationDialog();
        updateCountdown();
        countdownTimer = window.setInterval(updateCountdown, AUTHORIZATION_COUNTDOWN_MS);
        keepAliveTimer = window.setInterval(keepAlive, AUTHORIZATION_KEEP_ALIVE_MS);
        service.addEventListener("state-changed", onStateChanged);
        service.addEventListener("disconnect", onDisconnect);
        elements.authorizationCancelButton.addEventListener("click", onCancel);
        elements.authorizationDialog.addEventListener("cancel", onCancel);
    }

    return new Promise(registerAuthorizationListener);
}

/**
 * Let the user choose between retrying the authorization and closing the dialog
 * after the button press window expired.
 * @returns {Promise<boolean>} True to wait for the button press again, false to give up
 */
function awaitAuthorizationRetryChoice() {
    /**
     * Register the dialog button listeners.
     * @param {(value: boolean) => void} resolve Promise resolve callback
     * @returns {void}
     */
    function registerChoiceListeners(resolve) {
        /** Remove the choice listeners. */
        function cleanUp() {
            elements.authorizationRetryButton.removeEventListener("click", onRetry);
            elements.authorizationCancelButton.removeEventListener("click", onClose);
            elements.authorizationDialog.removeEventListener("cancel", onClose);
            elements.authorizationDialog.removeEventListener("close", onClosed);
        }

        /** Resolve with giving up when the dialog was closed elsewhere, e.g. by a session close. */
        function onClosed() {
            cleanUp();
            resolve(false);
        }

        /** Resolve with a retry. */
        function onRetry() {
            cleanUp();
            resolve(true);
        }

        /**
         * Resolve with giving up.
         * @param {Event} event Click or dialog cancel event
         * @returns {void}
         */
        function onClose(event) {
            event.preventDefault();
            cleanUp();
            closeAuthorizationDialog();
            resolve(false);
        }

        elements.authorizationRetryButton.addEventListener("click", onRetry);
        elements.authorizationCancelButton.addEventListener("click", onClose);
        elements.authorizationDialog.addEventListener("cancel", onClose);
        elements.authorizationDialog.addEventListener("close", onClosed);
    }

    return new Promise(registerChoiceListeners);
}

/**
 * Send a command and collect the serial output until it is complete or times out.
 * The port is left open, but its readable stream is cancelled and the port must be
 * closed and reopened before the next use.
 * @param {SerialPort} port Open Web Serial port
 * @param {string} command Command line to send repeatedly until output is complete
 * @param {(text: string) => boolean} isComplete Returns true when enough output was received
 * @param {number} timeoutMs Maximum time to collect output
 * @returns {Promise<string>} Collected output
 */
async function exchangeSerialText(port, command, isComplete, timeoutMs) {
    const writer = port.writable.getWriter();
    const reader = port.readable.getReader();
    const decoder = new TextDecoder();
    const encoder = new TextEncoder();
    let text = "";

    /**
     * Send the command; the device may have been busy booting before.
     * @returns {void}
     */
    const sendCommand = () => {
        writer.write(encoder.encode(`${command}\n`)).catch(() => { });
    };
    const timeout = window.setTimeout(() => reader.cancel().catch(() => { }), timeoutMs);
    const retry = window.setInterval(sendCommand, 1500);

    try {
        sendCommand();
        while (!isComplete(text)) {
            const { value, done } = await reader.read();
            if (done) {
                break;
            }
            text += decoder.decode(value, { stream: true });
        }
    } catch {
        // The device restarting during the command ends the stream; the collected text is still valid.
    } finally {
        window.clearTimeout(timeout);
        window.clearInterval(retry);
        await reader.cancel().catch(() => { });
        reader.releaseLock();
        writer.releaseLock();
    }

    return text;
}

/**
 * Discard pending serial input, e.g. the late `OK` of an earlier command.
 * @param {SerialPort} port Open Web Serial port
 * @param {number} durationMs Time to keep discarding input
 * @returns {Promise<void>}
 */
async function drainSerialInput(port, durationMs) {
    const reader = port.readable.getReader();
    const timeout = window.setTimeout(() => reader.cancel().catch(() => { }), durationMs);

    try {
        while (!(await reader.read()).done) {
            // Input is intentionally discarded.
        }
    } catch {
        // A restarting device ends the stream.
    } finally {
        window.clearTimeout(timeout);
        reader.releaseLock();
    }
}

/**
 * Send one command line without waiting for an answer.
 * @param {SerialPort} port Open Web Serial port
 * @param {string} command Command line to send
 * @returns {Promise<void>}
 */
async function sendSerialLine(port, command) {
    const writer = port.writable.getWriter();

    try {
        await writer.write(new TextEncoder().encode(`${command}\n`));
    } finally {
        writer.releaseLock();
    }
}

/**
 * Close the selected port, ignoring errors of a device which already vanished.
 * @param {SerialPort} port Web Serial port
 * @returns {Promise<void>}
 */
async function closeSerialPortQuietly(port) {
    try {
        await port.close();
    } catch {
        // The device may have restarted and disconnected already.
    }
}

/**
 * Make sure the application partition runs, because the factory image has no Improv support.
 * A freshly flashed board starts the factory image, which must be told to activate the
 * application and restart.
 * @param {SerialPort} port Open Web Serial port
 * @returns {Promise<SerialPort>} Open port, ready for Improv
 * @throws {Error} If the factory image refuses to activate the application
 */
async function ensureApplicationPartition(port) {
    // Both images end their help output with "OK", after the command list that
    // carries the factory marker. A running device therefore ends the probe early.
    const probe = await exchangeSerialText(port, "help", (text) => FACTORY_IMAGE_MARKER.test(text) || HELP_COMPLETE_MARKER.test(text), FACTORY_PROBE_TIMEOUT_MS);

    if (!FACTORY_IMAGE_MARKER.test(probe)) {
        return port;
    }

    addStatus("Factory image detected. Activating the application partition…");
    elements.authorizationStatus.textContent = "Factory image detected. Activating the application…";
    await drainSerialInput(port, 500);
    const result = await exchangeSerialText(port, "activate app", (text) => FACTORY_ACTIVATION_RESULT.test(text), FACTORY_ACTIVATION_TIMEOUT_MS);
    appendTerminalOutput(`\r\n[Factory image answered: ${result.trim() || "(no answer)"}]\r\n`);
    if (FACTORY_ACTIVATION_FAILURE.test(result)) {
        await closeSerialPortQuietly(port);
        throw new Error(`The factory image could not activate the application: ${result.trim()}`);
    }

    // The factory image only selects the boot partition; the restart must be requested separately.
    await sendSerialLine(port, "restart");
    await closeSerialPortQuietly(port);
    // The reply may be lost while the board restarts, so verify which image runs afterwards.
    await new Promise((resolve) => window.setTimeout(resolve, FACTORY_RESTART_DELAY_MS));
    const reopened = await openSerialPort();
    const verify = await exchangeSerialText(reopened, "help", (text) => FACTORY_IMAGE_MARKER.test(text), FACTORY_PROBE_TIMEOUT_MS);

    if (FACTORY_IMAGE_MARKER.test(verify)) {
        await closeSerialPortQuietly(reopened);
        throw new Error("The factory image is still running after the activation. Reset the board and try again, or flash the complete firmware again.");
    }

    await closeSerialPortQuietly(reopened);
    return openSerialPort();
}

/** Improv SDK logger, which keeps protocol details out of the status area. */
const QUIET_IMPROV_LOGGER = {
    /** Suppress protocol logs from the status area. */
    log() { },
    /** Suppress protocol debug output. */
    debug() { },
    /** Suppress protocol error output; the UI handles state events. */
    error() { },
};

/**
 * Start an Improv session on the open port and wait for the device to answer.
 * Errors are reported only for a detected device, so a timed out detection
 * attempt does not show up as an Improv error.
 * @param {SerialPort} port Open Web Serial port
 * @param {number} timeoutMs Time in ms to wait for the first answer
 * @returns {Promise<{session: ImprovSerial, deviceInfo: object | undefined}>} Detected session and device info
 * @throws {Error} If the device does not answer in time
 */
async function startImprovSession(port, timeoutMs) {
    const session = new ImprovSerial(port, QUIET_IMPROV_LOGGER);

    improv = session;
    lastImprovState = undefined;
    updateSerialControls();
    session.addEventListener("state-changed", handleImprovStateChanged);

    try {
        const deviceInfo = await session.initialize(timeoutMs);
        session.addEventListener("error-changed", handleImprovErrorChanged);
        return { session, deviceInfo };
    } catch (error) {
        session.removeEventListener("state-changed", handleImprovStateChanged);
        throw error;
    }
}

/**
 * Open Improv on the selected port, returning a running board to its application first.
 * @returns {Promise<void>}
 */
async function connectForWifiSetup() {
    if (isFlashing) {
        return;
    }

    // Closing the session invalidates the token, so a stale attempt must not touch a newer session.
    improvSessionToken += 1;
    const sessionToken = improvSessionToken;

    elements.wifiConnectButton.disabled = true;
    elements.authorizationStatus.textContent = "Connecting to Improv Serial…";

    try {
        if (terminalReader) {
            await disconnectTerminal();
        }
        // A board that was connected to esptool-js sits in the ROM download mode. It is
        // reset only after the port was reopened, so no later close or open of the port
        // can toggle DTR/RTS into the download mode again.
        const needsReset = Boolean(transport);
        if (transport) {
            await disconnectFlasher();
        }
        if (sessionToken !== improvSessionToken) {
            return;
        }
        let port = await openSerialPort();
        if (needsReset) {
            appendTerminalOutput("\r\n[Resetting the board into the application.]\r\n");
            await pulseReset((dtr, rts) => port.setSignals({ dataTerminalReady: dtr, requestToSend: rts }));
        }
        port = await ensureApplicationPartition(port);
        if (sessionToken !== improvSessionToken) {
            if ((null !== port.readable) && (false === port.readable.locked) &&
                (null !== port.writable) && (false === port.writable.locked)) {
                await port.close();
            }
            return;
        }
        appendTerminalOutput("\r\n[Improv Wi-Fi session started. Waiting for button authorization.]\r\n");

        // A running device answers at once. Only a device which was reset recently
        // may still show its startup screen, so only then the long wait is used first.
        const isBooting = (Date.now() - lastResetAt) < DEVICE_BOOT_WINDOW_MS;
        let session;
        let deviceInfo;

        if (!isBooting) {
            try {
                ({ session, deviceInfo } = await startImprovSession(port, IMPROV_QUICK_DETECTION_TIMEOUT_MS));
            } catch {
                // Not answering at once: the device may still boot, so wait longer below.
            }
            if (sessionToken !== improvSessionToken) {
                return;
            }
        }
        if (undefined === session) {
            elements.authorizationStatus.textContent = "Waiting for the device to finish its startup…";
            ({ session, deviceInfo } = await startImprovSession(port, IMPROV_DETECTION_TIMEOUT_MS));
        }
        if (sessionToken !== improvSessionToken) {
            return;
        }

        elements.wifiForm.hidden = false;
        elements.authorizationStatus.textContent = `Press any physical button on the device to authorize Wi-Fi setup. ${deviceInfo?.name ?? "Pixelix"} is waiting.`;
        appendTerminalOutput(`\r\n[${deviceInfo?.name ?? "Pixelix"} is waiting for a physical button.]\r\n`);
        setStepState("wifi", "Waiting for button");

        let isAuthorized = false;
        while (!isAuthorized) {
            try {
                await waitForAuthorization(session);
                isAuthorized = true;
            } catch (error) {
                if (!(error instanceof AuthorizationTimeoutError) || (sessionToken !== improvSessionToken)) {
                    throw error;
                }
                addStatus(error.message, "error");
                appendTerminalOutput(`\r\n[${error.message}]\r\n`);
                if (!(await awaitAuthorizationRetryChoice())) {
                    throw new AuthorizationCancelledError();
                }
                if (sessionToken !== improvSessionToken) {
                    return;
                }
                appendTerminalOutput("\r\n[Waiting for a physical button again.]\r\n");
            }
        }
        if (sessionToken !== improvSessionToken) {
            return;
        }

        elements.authorizationStatus.textContent = "Authorized. Enter the Wi-Fi credentials.";
        elements.provisionButton.disabled = false;
    } catch (error) {
        if (sessionToken !== improvSessionToken) {
            return;
        }

        const isCancelled = error instanceof AuthorizationCancelledError;

        elements.authorizationStatus.textContent = error.message;
        addStatus(error.message, isCancelled ? "info" : "error");
        appendTerminalOutput(`\r\n[Wi-Fi setup ${isCancelled ? "cancelled" : `failed: ${error.message}`}]\r\n`);
        setStepState("wifi", isCancelled ? "Waiting" : "Failed");
        elements.wifiConnectButton.disabled = false;
        if (improv) {
            await closeImprovSession();
        } else if (serialPort && serialPort.readable && !serialPort.readable.locked) {
            await serialPort.close();
        }
    }
}

/**
 * Update installer and console output when Improv state changes.
 * @param {CustomEvent<number>} event Improv state-change event
 * @returns {void}
 */
function handleImprovStateChanged(event) {
    // The keep-alive poll reports the state repeatedly; only log an actual change.
    if (lastImprovState !== event.detail) {
        lastImprovState = event.detail;
        appendTerminalOutput(`\r\n[Improv state: ${event.detail}]\r\n`);
    }
    if (event.detail === IMPROV_AUTHORIZED_STATE) {
        elements.authorizationStatus.textContent = "Authorized. Enter the Wi-Fi credentials.";
        elements.provisionButton.disabled = false;
        setStepState("wifi", "Authorized");
    }
}

/**
 * Forward an Improv error code to the serial console without exposing credentials.
 * @param {CustomEvent<number>} event Improv error-change event
 * @returns {void}
 */
function handleImprovErrorChanged(event) {
    if (0 !== event.detail) {
        appendTerminalOutput(`\r\n[Improv error: ${event.detail}]\r\n`);
    }
}

/**
 * Close the Improv reader and release the selected serial port.
 * @returns {Promise<void>}
 */
async function closeImprovSession() {
    improvSessionToken += 1;
    closeAuthorizationDialog();

    if (improv) {
        const session = improv;
        improv = undefined;
        await session.close();
    }

    if (serialPort && (null !== serialPort.readable) && (false === serialPort.readable.locked) &&
        (null !== serialPort.writable) && (false === serialPort.writable.locked)) {
        await serialPort.close();
    }

    updateSerialControls();
}

/**
 * Submit Wi-Fi credentials to Improv after physical authorization.
 * @param {SubmitEvent} event Wi-Fi form submission
 * @returns {Promise<void>}
 */
async function provisionWifi(event) {
    event.preventDefault();
    const ssid = elements.ssidInput.value;
    const password = elements.passwordInput.value;
    const encoder = new TextEncoder();

    if ((0 === encoder.encode(ssid).length) || (32 < encoder.encode(ssid).length) || (64 < encoder.encode(password).length)) {
        elements.authorizationStatus.textContent = "SSID must be 1–32 UTF-8 bytes and the password at most 64 bytes.";
        return;
    }

    elements.provisionButton.disabled = true;
    setStepState("wifi", "Saving");
    elements.authorizationStatus.textContent = "Sending credentials directly to the device over USB…";

    try {
        await improv.provision(ssid, password, 30000);
        elements.passwordInput.value = "";
        elements.authorizationStatus.textContent = "Credentials saved. Pixelix is restarting; it will join the selected Wi-Fi network.";
        setStepState("wifi", "Restarting");
        addStatus("Wi-Fi credentials accepted; the device is restarting.", "success");
        appendTerminalOutput("\r\n[Wi-Fi credentials accepted. Device restarting.]\r\n");
        await closeImprovSession();
        updateSerialControls();
    } catch (error) {
        elements.passwordInput.value = "";
        elements.authorizationStatus.textContent = "Wi-Fi setup failed. Check the credentials or use the captive portal.";
        elements.provisionButton.disabled = false;
        addStatus(`Wi-Fi provisioning failed: ${error.message}`, "error");
        appendTerminalOutput(`\r\n[Wi-Fi provisioning failed: ${error.message}]\r\n`);
    }
}

/**
 * Show the unsupported-browser message when Web Serial is unavailable.
 * @returns {void}
 */
function handleUnsupportedSerial() {
    elements.chipStatus.textContent = "Web Serial requires a secure context in a Chromium based desktop browser (Chrome, Edge, Opera, Brave).";
    elements.connectButton.disabled = true;
    elements.wifiConnectButton.disabled = true;
    elements.terminalConnectButton.disabled = true;
}

/**
 * Display manifest loading errors in the installer and activity list.
 * @param {Error} error Manifest loading failure
 * @returns {void}
 */
function handleManifestError(error) {
    elements.chipStatus.textContent = error.message;
    addStatus(error.message, "error");
}

/**
 * Toggle standalone terminal ownership of the serial port.
 * @returns {void}
 */
function toggleTerminalConnection() {
    if (terminalReader) {
        disconnectTerminal().catch(handleTerminalError);
    } else {
        connectTerminal();
    }
}

/**
 * Report a terminal connection/close failure in installer status.
 * @param {Error} error Terminal failure
 * @returns {void}
 */
function handleTerminalError(error) {
    addStatus(error.message, "error");
}

/**
 * Clear the serial console output buffer.
 * @returns {void}
 */
function clearTerminalOutput() {
    elements.terminalOutput.textContent = "";
}

/**
 * Clear the installer status activity list.
 * @returns {void}
 */
function clearInstallerStatus() {
    elements.statusList.replaceChildren();
}

/**
 * Show which installer build is served, so a stale cached or deployed copy is
 * recognized. The values are injected by the Vite configuration at build time.
 * @returns {void}
 */
function showBuildInfo() {
    const buildInfo = __INSTALLER_BUILD__;

    if (buildInfo.commit) {
        const builtAt = new Date(buildInfo.builtAt);
        const date = Number.isNaN(builtAt.getTime()) ? buildInfo.builtAt : builtAt.toISOString().slice(0, 16).replace("T", " ");
        elements.buildInfo.textContent = `Installer build ${buildInfo.commit}${buildInfo.dirty ? "+" : ""}, ${date} UTC`;
        elements.buildInfo.hidden = false;
    }
}

showBuildInfo();

if (!("serial" in navigator) || !window.isSecureContext) {
    handleUnsupportedSerial();
} else {
    updateSerialControls();
    loadCatalog().catch(handleManifestError);
}

elements.versionSelect.addEventListener("change", handleVersionSelection);
elements.boardSelect.addEventListener("change", handleBoardSelection);
elements.connectButton.addEventListener("click", connectToBoard);
elements.flashButton.addEventListener("click", flashBoard);
elements.keepSettings.addEventListener("change", updateSerialControls);
elements.wifiConnectButton.addEventListener("click", connectForWifiSetup);
elements.wifiForm.addEventListener("submit", provisionWifi);
elements.terminalConnectButton.addEventListener("click", toggleTerminalConnection);
elements.terminalClearButton.addEventListener("click", clearTerminalOutput);
elements.terminalResetButton.addEventListener("click", resetDeviceFromConsole);
document.addEventListener("visibilitychange", handleVisibilityChange);
elements.terminalForm.addEventListener("submit", sendTerminalCommand);
document.getElementById("clear-status").addEventListener("click", clearInstallerStatus);