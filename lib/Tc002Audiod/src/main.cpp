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
 * @file   main.cpp
 * @brief  Entry point of the Ulanzi TC002 audio helper pixelix-audiod
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * Usage:
 * @verbatim
 *   pixelix-audiod --fd <n>    Play the tone commands of the socket <n>.
 *   pixelix-audiod --selftest  Play a 440 Hz tone for 500 ms.
 * @endverbatim
 *
 * Pixelix starts the helper with one end of a SOCK_SEQPACKET socket pair.
 * The helper is linked dynamically against the glibc of the device, because
 * it loads the vendor library libmi_ao.so.
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Audiod.h"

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

static void onStopSignal(int signalNumber);
static bool installSignalHandlers();
static bool parseFd(const char* text, int& fd);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/** Exit code: wrong usage. */
static const int EXIT_USAGE                   = 1;

/** Set by the signal handler to stop the helper. */
static volatile sig_atomic_t gIsStopRequested = 0;

/******************************************************************************
 * Public Methods
 *****************************************************************************/

/******************************************************************************
 * Protected Methods
 *****************************************************************************/

/******************************************************************************
 * Private Methods
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

/**
 * Entry point of the audio helper.
 *
 * @param[in] argc  Number of arguments
 * @param[in] argv  Arguments
 *
 * @return Exit code, see Audiod::EXIT_OK, Audiod::EXIT_AUDIO_FAILED and EXIT_USAGE.
 */
int main(int argc, char** argv)
{
    int    exitCode = EXIT_USAGE;
    int    fd       = -1;
    Audiod audiod(gIsStopRequested);

    if (false == installSignalHandlers())
    {
        fprintf(stderr, "audiod: Failed to install the signal handlers.\n");
    }
    else if ((2 == argc) && (0 == strcmp(argv[1], "--selftest")))
    {
        exitCode = audiod.selfTest();
    }
    else if ((3 == argc) && (0 == strcmp(argv[1], "--fd")) && (true == parseFd(argv[2], fd)))
    {
        exitCode = audiod.run(fd);
    }
    else
    {
        fprintf(stderr, "Usage: %s --fd <n> | --selftest\n", (0 < argc) ? argv[0] : "pixelix-audiod");
    }

    return exitCode;
}

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * Signal handler, which requests the stop.
 *
 * @param[in] signalNumber  Signal number
 */
static void onStopSignal(int signalNumber)
{
    (void)signalNumber;

    gIsStopRequested = 1;
}

/**
 * Install the stop handler for SIGTERM and SIGINT and ignore SIGPIPE. The
 * handler is installed without SA_RESTART, so it interrupts a blocking wait.
 *
 * @return If successful, it returns true otherwise false.
 */
static bool installSignalHandlers()
{
    struct sigaction stopAction;
    struct sigaction ignoreAction;

    (void)memset(&stopAction, 0, sizeof(stopAction));
    (void)memset(&ignoreAction, 0, sizeof(ignoreAction));

    stopAction.sa_handler   = onStopSignal;
    ignoreAction.sa_handler = SIG_IGN;
    (void)sigemptyset(&stopAction.sa_mask);
    (void)sigemptyset(&ignoreAction.sa_mask);

    return (0 == sigaction(SIGTERM, &stopAction, nullptr)) && (0 == sigaction(SIGINT, &stopAction, nullptr)) &&
           (0 == sigaction(SIGPIPE, &ignoreAction, nullptr));
}

/**
 * Parse a file descriptor argument and check that it is open.
 *
 * @param[in]   text    Argument
 * @param[out]  fd      File descriptor
 *
 * @return If it is a valid open file descriptor, it returns true otherwise false.
 */
static bool parseFd(const char* text, int& fd)
{
    bool  isValid = false;
    char* end     = nullptr;
    long  value   = 0L;

    errno         = 0;
    value         = strtol(text, &end, 10);

    if ((0 != errno) || (end == text) || ('\0' != *end) || (0L > value) || (1024L < value))
    {
        /* Guard path: not a number in the range of file descriptors. */
    }
    else if (0 > fcntl(static_cast<int>(value), F_GETFD))
    {
        /* Guard path: not an open file descriptor. */
    }
    else
    {
        fd      = static_cast<int>(value);
        isValid = true;
    }

    return isValid;
}
