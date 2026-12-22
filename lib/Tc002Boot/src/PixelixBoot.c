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
 * @file   PixelixBoot.c
 * @brief  Bootstrap library of the Ulanzi TC002
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * The stock zkgui loads this library, because EasyUI.cfg names it as startup
 * library (zkgui reads /tmp/EasyUI.cfg if it exists, otherwise
 * /res/etc/EasyUI.cfg). Its ELF constructor decides by the boot attempt
 * counter and replaces zkgui either by the Pixelix supervisor or by zkgui with
 * the stock configuration (Ulanzi fallback). It never touches the USB gadget
 * and never blocks: a soft reconnect while the host is connected lost USB for
 * good on the device, so the supervisor reconnects only if the host lost USB.
 * In the Ulanzi fallback no supervisor runs, therefore it starts the short
 * lived USB keeper ("supervisor usb-keeper") as detached process, which does
 * the same checks and exits after about 30 s.
 *
 * The library is freestanding: no libc, no compiler runtime, only raw ARM EABI
 * system calls. Therefore it must not contain code which the compiler turns
 * into library calls (e.g. memcpy/memset for large initializations); the link
 * with -z defs fails in this case.
 *
 * Debug option (off by default, set with -D at build time):
 * - PIXELIX_BOOT_TRACE: append one line per step (and syscall error numbers)
 *   to /tmp/pixelix-boot.trace.
 */

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <stdint.h>
#include <BootPolicy.h>

/******************************************************************************
 * Compiler Switches
 *****************************************************************************/

/******************************************************************************
 * Macros
 *****************************************************************************/

#ifndef PIXELIX_BOOT_FALLBACK_CFG

/** Stock configuration of zkgui, which is copied to the runtime configuration in the Ulanzi fallback. */
#define PIXELIX_BOOT_FALLBACK_CFG "/res/etc/EasyUI-ulanzi.cfg"

#endif /* PIXELIX_BOOT_FALLBACK_CFG */

/** Runtime configuration of zkgui. */
#define PIXELIX_BOOT_RUNTIME_CFG "/tmp/EasyUI.cfg"

/** Stock application. */
#define PIXELIX_BOOT_ZKGUI "/bin/zkgui"

/** Pixelix work directory. */
#define PIXELIX_BOOT_WORK_DIR "/data/pixelix"

/** Pixelix supervisor. */
#define PIXELIX_BOOT_SUPERVISOR "/data/pixelix/bin/supervisor"

/** Work directory of the USB keeper, so it keeps no directory of /data in use. */
#define PIXELIX_BOOT_KEEPER_DIR "/"

/** Boot attempt counter. */
#define PIXELIX_BOOT_ATTEMPTS "/data/pixelix/state/boot-attempts"

/** Temporary file of the boot attempt counter, renamed onto the counter after it was written. */
#define PIXELIX_BOOT_ATTEMPTS_TMP "/data/pixelix/state/boot-attempts.tmp"

/** Trace file, used only with PIXELIX_BOOT_TRACE. */
#define PIXELIX_BOOT_TRACE_FILE "/tmp/pixelix-boot.trace"

/* ARM EABI system call numbers */
#define SYS_FORK 2         /**< fork */
#define SYS_READ 3         /**< read */
#define SYS_WRITE 4        /**< write */
#define SYS_CLOSE 6        /**< close */
#define SYS_EXECVE 11      /**< execve */
#define SYS_CHDIR 12       /**< chdir */
#define SYS_SETSID 66      /**< setsid */
#define SYS_WAIT4 114      /**< wait4 */
#define SYS_FSYNC 118      /**< fsync */
#define SYS_EXIT_GROUP 248 /**< exit_group */
#define SYS_OPENAT 322     /**< openat */
#define SYS_UNLINKAT 328   /**< unlinkat */
#define SYS_RENAMEAT 329   /**< renameat */

/** Open relative to the current work directory. */
#define AT_FDCWD (-100)

/* Open flags (ARM Linux) */
#define O_RDONLY 0x0000   /**< Read only */
#define O_WRONLY 0x0001   /**< Write only */
#define O_CREAT 0x0040    /**< Create the file */
#define O_TRUNC 0x0200    /**< Truncate the file */
#define O_APPEND 0x0400   /**< Append to the file */
#define O_CLOEXEC 0x80000 /**< Close on exec */

/** File mode of created files (rw-r--r--). */
#define FILE_MODE 0644

/** Size of the copy buffer in bytes. */
#define COPY_BUFFER_SIZE 4096

/** Maximum size of the boot attempt counter file in bytes. */
#define ATTEMPTS_MAX_SIZE 16

/** Error number "interrupted system call". */
#define ERRNO_EINTR 4

/** Error number "I/O error", used if a write writes nothing. */
#define ERRNO_EIO 5

/** Error number "invalid argument". */
#define ERRNO_EINVAL 22

/** Maximum number of wait4 calls for the intermediate child of the USB keeper, if a signal interrupts it. */
#define WAIT_MAX_TRIES 8

/** Size of a trace line buffer in bytes. */
#define TRACE_LINE_SIZE 64

/** Exit code if even the Ulanzi fallback cannot be started. */
#define EXIT_CODE_EXEC_FAILED 127

/******************************************************************************
 * Types and classes
 *****************************************************************************/


/******************************************************************************
 * Prototypes
 *****************************************************************************/

static long sysCall0(long number);
static long sysCall1(long number, long arg0);
static long sysCall3(long number, long arg0, long arg1, long arg2);
static long sysCall4(long number, long arg0, long arg1, long arg2, long arg3);
static int  sysOpen(const char* path, int flags, int mode);
static int  sysRead(int fd, char* buf, int size);
static int  sysWrite(int fd, const char* buf, int size);
static void sysClose(int fd);
static int  sysFsync(int fd);
static int  sysChdir(const char* path);
static int  sysExecve(const char* path, char* const* argv, char* const* envp);
static void sysExitGroup(int code);
static void sysUnlink(const char* path);
static int  sysRename(const char* oldPath, const char* newPath);
static int  stringLength(const char* text);
static int  writeAll(int fd, const char* buf, int size);
static void trace(const char* step, int value);
static int  isSupervisorPresent(void);
static int  readAttempts(void);
static int  writeAttempts(int attempts);
static void startPixelix(char* const* envp);
static int  copyFallbackCfg(void);
static void runUsbKeeperLauncher(char* const* envp);
static void startUsbKeeper(char* const* envp);
static void startUlanzi(char* const* argv, char* const* envp);
static void pixelixBoot(int argc, char** argv, char** envp);

/******************************************************************************
 * Local Variables
 *****************************************************************************/

/******************************************************************************
 * External Functions
 *****************************************************************************/

/******************************************************************************
 * Local Functions
 *****************************************************************************/

/**
 * System call without argument.
 *
 * @param[in] number    System call number
 *
 * @return Result of the system call (negative errno on failure).
 */
static long sysCall0(long number)
{
    register long r0 __asm__("r0");
    register long r7 __asm__("r7") = number;

    __asm__ volatile("svc #0" : "=r"(r0) : "r"(r7) : "memory");

    return r0;
}

/**
 * System call with one argument.
 *
 * @param[in] number    System call number
 * @param[in] arg0      1st argument
 *
 * @return Result of the system call (negative errno on failure).
 */
static long sysCall1(long number, long arg0)
{
    register long r0 __asm__("r0") = arg0;
    register long r7 __asm__("r7") = number;

    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7) : "memory");

    return r0;
}

/**
 * System call with three arguments.
 *
 * @param[in] number    System call number
 * @param[in] arg0      1st argument
 * @param[in] arg1      2nd argument
 * @param[in] arg2      3rd argument
 *
 * @return Result of the system call (negative errno on failure).
 */
static long sysCall3(long number, long arg0, long arg1, long arg2)
{
    register long r0 __asm__("r0") = arg0;
    register long r1 __asm__("r1") = arg1;
    register long r2 __asm__("r2") = arg2;
    register long r7 __asm__("r7") = number;

    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");

    return r0;
}

/**
 * System call with four arguments.
 *
 * @param[in] number    System call number
 * @param[in] arg0      1st argument
 * @param[in] arg1      2nd argument
 * @param[in] arg2      3rd argument
 * @param[in] arg3      4th argument
 *
 * @return Result of the system call (negative errno on failure).
 */
static long sysCall4(long number, long arg0, long arg1, long arg2, long arg3)
{
    register long r0 __asm__("r0") = arg0;
    register long r1 __asm__("r1") = arg1;
    register long r2 __asm__("r2") = arg2;
    register long r3 __asm__("r3") = arg3;
    register long r7 __asm__("r7") = number;

    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r3), "r"(r7) : "memory");

    return r0;
}

/**
 * Open a file relative to the current work directory.
 *
 * @param[in] path  Path of the file
 * @param[in] flags Open flags
 * @param[in] mode  File mode, if the file is created
 *
 * @return File descriptor, or a negative value on failure.
 */
static int sysOpen(const char* path, int flags, int mode)
{
    return (int)sysCall4(SYS_OPENAT, AT_FDCWD, (long)(intptr_t)path, flags, mode);
}

/**
 * Read from a file.
 *
 * @param[in]  fd   File descriptor
 * @param[out] buf  Buffer
 * @param[in]  size Buffer size in bytes
 *
 * @return Number of bytes read, 0 at the end of the file or a negative value on failure.
 */
static int sysRead(int fd, char* buf, int size)
{
    return (int)sysCall3(SYS_READ, fd, (long)(intptr_t)buf, size);
}

/**
 * Write to a file.
 *
 * @param[in] fd    File descriptor
 * @param[in] buf   Data
 * @param[in] size  Data size in bytes
 *
 * @return Number of bytes written or a negative value on failure.
 */
static int sysWrite(int fd, const char* buf, int size)
{
    return (int)sysCall3(SYS_WRITE, fd, (long)(intptr_t)buf, size);
}

/**
 * Close a file.
 *
 * @param[in] fd    File descriptor
 */
static void sysClose(int fd)
{
    (void)sysCall1(SYS_CLOSE, fd);
}

/**
 * Flush a file to its storage.
 *
 * @param[in] fd    File descriptor
 *
 * @return 0 on success, otherwise a negative value.
 */
static int sysFsync(int fd)
{
    return (int)sysCall1(SYS_FSYNC, fd);
}

/**
 * Change the work directory.
 *
 * @param[in] path  Path of the directory
 *
 * @return 0 on success, otherwise a negative value.
 */
static int sysChdir(const char* path)
{
    return (int)sysCall1(SYS_CHDIR, (long)(intptr_t)path);
}

/**
 * Replace the process image. It returns only on failure.
 *
 * @param[in] path  Path of the executable
 * @param[in] argv  Arguments, terminated by a NULL pointer
 * @param[in] envp  Environment, terminated by a NULL pointer
 *
 * @return Negative errno, because it returns only on failure.
 */
static int sysExecve(const char* path, char* const* argv, char* const* envp)
{
    return (int)sysCall3(SYS_EXECVE, (long)(intptr_t)path, (long)(intptr_t)argv, (long)(intptr_t)envp);
}

/**
 * Exit the process with all its threads. It does not return.
 *
 * @param[in] code  Exit code
 */
static void sysExitGroup(int code)
{
    (void)sysCall1(SYS_EXIT_GROUP, code);
}

/**
 * Remove a file relative to the current work directory. Failures are ignored.
 *
 * @param[in] path  Path of the file
 */
static void sysUnlink(const char* path)
{
    (void)sysCall3(SYS_UNLINKAT, AT_FDCWD, (long)(intptr_t)path, 0L);
}

/**
 * Rename a file relative to the current work directory. An existing target is replaced atomically.
 *
 * @param[in] oldPath   Current path of the file
 * @param[in] newPath   New path of the file
 *
 * @return 0 on success, otherwise a negative error number.
 */
static int sysRename(const char* oldPath, const char* newPath)
{
    return (int)sysCall4(SYS_RENAMEAT, AT_FDCWD, (long)(intptr_t)oldPath, AT_FDCWD, (long)(intptr_t)newPath);
}

/**
 * Get the length of a zero terminated text.
 *
 * @param[in] text  Text
 *
 * @return Length in bytes (at most COPY_BUFFER_SIZE).
 */
static int stringLength(const char* text)
{
    int length = 0;

    while ((COPY_BUFFER_SIZE > length) && ('\0' != text[length]))
    {
        ++length;
    }

    return length;
}

/**
 * Write all data to a file, continuing after partial writes.
 *
 * @param[in] fd    File descriptor
 * @param[in] buf   Data
 * @param[in] size  Data size in bytes
 *
 * @return 0 if all data was written, otherwise a negative errno.
 */
static int writeAll(int fd, const char* buf, int size)
{
    int written = 0;
    int error   = 0;

    while ((0 == error) && (written < size))
    {
        int result = sysWrite(fd, &buf[written], size - written);

        if (0 > result)
        {
            error = result;
        }
        else if (0 == result)
        {
            error = -ERRNO_EIO;
        }
        else
        {
            written += result;
        }
    }

    return error;
}

/**
 * Append a step marker line "<step> <value>" to the trace file, if the trace
 * is enabled with PIXELIX_BOOT_TRACE. Failures are ignored.
 *
 * @param[in] step  Zero terminated step name
 * @param[in] value Value of the step, e.g. a result or a negative errno
 */
static void trace(const char* step, int value)
{
#ifdef PIXELIX_BOOT_TRACE
    char line[TRACE_LINE_SIZE];
    int  length    = 0;
    int  stepLen   = stringLength(step);
    int  magnitude = value;
    int  fd        = -1;

    while ((length < stepLen) && ((TRACE_LINE_SIZE - 16) > length))
    {
        line[length] = step[length];
        ++length;
    }

    line[length] = ' ';
    ++length;

    if (0 > value)
    {
        line[length] = '-';
        ++length;
        magnitude = -value;
    }

    /* The formatted number ends with a line feed. */
    length += bootPolicyFormatAttempts(magnitude, &line[length], TRACE_LINE_SIZE - length);

    fd      = sysOpen(PIXELIX_BOOT_TRACE_FILE, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, FILE_MODE);

    if (0 <= fd)
    {
        (void)writeAll(fd, line, length);
        sysClose(fd);
    }
#else  /* PIXELIX_BOOT_TRACE */
    (void)step;
    (void)value;
#endif /* PIXELIX_BOOT_TRACE */
}

/**
 * Is the supervisor installed?
 *
 * @return 1 if the supervisor can be opened, otherwise 0.
 */
static int isSupervisorPresent(void)
{
    int isPresent = 0;
    int fd        = sysOpen(PIXELIX_BOOT_SUPERVISOR, O_RDONLY | O_CLOEXEC, 0);

    if (0 <= fd)
    {
        isPresent = 1;
        sysClose(fd);
    }

    trace("supervisor-present", isPresent);

    return isPresent;
}

/**
 * Read the boot attempt counter.
 *
 * @return Boot attempts, or BOOT_POLICY_MAX_ATTEMPTS if the counter is missing, too long or invalid.
 */
static int readAttempts(void)
{
    /* Small enough to be initialized without a memset call. */
    char buf[ATTEMPTS_MAX_SIZE + 1] = { 0 };
    int  length                     = 0;
    int  isEnd                      = 0;
    int  isFailure                  = 0;
    int  attempts                   = BOOT_POLICY_MAX_ATTEMPTS;
    int  fd                         = sysOpen(PIXELIX_BOOT_ATTEMPTS, O_RDONLY | O_CLOEXEC, 0);

    if (0 > fd)
    {
        /* Not readable: counts as exhausted. */
        trace("open-attempts-error", fd);
    }
    else
    {
        /* One byte more than allowed is read to detect a too long file. */
        while ((0 == isEnd) && (0 == isFailure) && ((int)sizeof(buf) > length))
        {
            int result = sysRead(fd, &buf[length], (int)sizeof(buf) - length);

            if (0 > result)
            {
                isFailure = 1;
            }
            else if (0 == result)
            {
                isEnd = 1;
            }
            else
            {
                length += result;
            }
        }

        sysClose(fd);

        if ((0 == isFailure) && (ATTEMPTS_MAX_SIZE >= length))
        {
            attempts = bootPolicyParseAttempts(buf, length);
        }
    }

    trace("read-attempts", attempts);

    return attempts;
}

/**
 * Write the boot attempt counter and flush it to the flash. It is written to a
 * temporary file first, which replaces the counter by a rename, so a power
 * loss leaves either the old or the new counter, never an empty or partial one.
 *
 * @param[in] attempts  Boot attempts
 *
 * @return 1 on success, otherwise 0.
 */
static int writeAttempts(int attempts)
{
    char buf[ATTEMPTS_MAX_SIZE];
    int  error  = 0;
    int  length = bootPolicyFormatAttempts(attempts, buf, (int)sizeof(buf));
    int  fd     = -1;

    if (0 >= length)
    {
        error = -ERRNO_EINVAL;
    }
    else
    {
        fd = sysOpen(PIXELIX_BOOT_ATTEMPTS_TMP, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, FILE_MODE);

        if (0 > fd)
        {
            error = fd;
        }
    }

    if (0 <= fd)
    {
        error = writeAll(fd, buf, length);

        if (0 == error)
        {
            error = sysFsync(fd);
        }

        sysClose(fd);

        if (0 == error)
        {
            error = sysRename(PIXELIX_BOOT_ATTEMPTS_TMP, PIXELIX_BOOT_ATTEMPTS);
        }

        if (0 != error)
        {
            sysUnlink(PIXELIX_BOOT_ATTEMPTS_TMP);
        }
    }

    if (0 == error)
    {
        trace("write-attempts", attempts);
    }
    else
    {
        trace("write-attempts-error", error);
    }

    return (0 == error) ? 1 : 0;
}

/**
 * Start the Pixelix supervisor in the work directory. It returns only on failure.
 *
 * @param[in] envp  Environment
 */
static void startPixelix(char* const* envp)
{
    char* argv[2];
    int   result = 0;

    /* The pointers are set at runtime, so no relocated data is needed. */
    argv[0]      = PIXELIX_BOOT_SUPERVISOR;
    argv[1]      = 0;

    result       = sysChdir(PIXELIX_BOOT_WORK_DIR);

    if (0 != result)
    {
        trace("chdir-error", result);
    }
    else
    {
        trace("exec-supervisor", 0);
        result = sysExecve(PIXELIX_BOOT_SUPERVISOR, argv, envp);
        trace("exec-supervisor-error", result);
    }
}

/**
 * Copy the stock configuration to the runtime configuration of zkgui.
 *
 * @return 1 on success, otherwise 0.
 */
static int copyFallbackCfg(void)
{
    char buf[COPY_BUFFER_SIZE]; /* Intentionally not initialized: it avoids a memset call. */
    int  isEnd     = 0;
    int  isFailure = 0;
    int  srcFd     = sysOpen(PIXELIX_BOOT_FALLBACK_CFG, O_RDONLY | O_CLOEXEC, 0);
    int  dstFd     = -1;

    if (0 > srcFd)
    {
        isFailure = 1;
    }
    else
    {
        dstFd = sysOpen(PIXELIX_BOOT_RUNTIME_CFG, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, FILE_MODE);

        if (0 > dstFd)
        {
            isFailure = 1;
        }
    }

    while ((0 == isEnd) && (0 == isFailure))
    {
        int result = sysRead(srcFd, buf, (int)sizeof(buf));

        if (0 > result)
        {
            isFailure = 1;
        }
        else if (0 == result)
        {
            isEnd = 1;
        }
        else if (0 != writeAll(dstFd, buf, result))
        {
            isFailure = 1;
        }
        else
        {
            /* Chunk copied. */
        }
    }

    if (0 <= dstFd)
    {
        sysClose(dstFd);
    }

    if (0 <= srcFd)
    {
        sysClose(srcFd);
    }

    /* A truncated runtime configuration would be preferred by zkgui over the one in /res. */
    if ((0 != isFailure) && (0 <= dstFd))
    {
        sysUnlink(PIXELIX_BOOT_RUNTIME_CFG);
    }

    return (0 == isFailure) ? 1 : 0;
}

/**
 * Intermediate child of the USB keeper start: fork the USB keeper and exit at
 * once, so the keeper is adopted by init and never becomes a zombie of zkgui.
 * The keeper gets an own session and the work directory "/", then it executes
 * "supervisor usb-keeper". It does not return.
 *
 * @param[in] envp  Environment
 */
static void runUsbKeeperLauncher(char* const* envp)
{
    char* keeperArgv[3];
    long  pid     = sysCall0(SYS_FORK);
    int   result  = 0;

    /* The pointers are set at runtime, so no relocated data is needed. */
    keeperArgv[0] = "supervisor";
    keeperArgv[1] = "usb-keeper";
    keeperArgv[2] = 0;

    if (0 == pid)
    {
        (void)sysCall0(SYS_SETSID);
        (void)sysChdir(PIXELIX_BOOT_KEEPER_DIR);

        result = sysExecve(PIXELIX_BOOT_SUPERVISOR, keeperArgv, envp);
        trace("exec-keeper-error", result);
        sysExitGroup(EXIT_CODE_EXEC_FAILED);
    }
    else if (0 > pid)
    {
        trace("fork-keeper-error", (int)pid);
    }
    else
    {
        /* Keeper started. */
    }

    sysExitGroup(0);
}

/**
 * Start the USB keeper of the supervisor as detached process (double fork),
 * if the supervisor is installed. The caller only waits for the intermediate
 * child, which exits at once. A failure is ignored, the Ulanzi fallback
 * continues without the keeper.
 *
 * @param[in] envp  Environment
 */
static void startUsbKeeper(char* const* envp)
{
    long pid    = 0;
    long result = -ERRNO_EINTR;
    int  tries  = 0;

    if (0 == isSupervisorPresent())
    {
        /* Nothing to start. */
    }
    else
    {
        pid = sysCall0(SYS_FORK);

        if (0 == pid)
        {
            runUsbKeeperLauncher(envp);
        }
        else if (0 > pid)
        {
            trace("fork-launcher-error", (int)pid);
        }
        else
        {
            /* Reap the intermediate child, zkgui never waits for children. */
            while ((-ERRNO_EINTR == result) && (WAIT_MAX_TRIES > tries))
            {
                result = sysCall4(SYS_WAIT4, pid, 0L, 0L, 0L);
                ++tries;
            }

            trace("start-keeper", (int)result);
        }
    }
}

/**
 * Start the stock application (Ulanzi fallback). It returns only if the stock
 * configuration cannot be copied.
 *
 * If the copy failed, zkgui is not started again, because it would load this
 * library again and loop. Then the constructor just returns into zkgui, which
 * has this library as startup library, so there is no user interface until
 * the configuration is fixed. If the copy succeeded, zkgui loads the stock
 * library at its next start; therefore the process exits if the execve fails
 * and init restarts the service.
 *
 * @param[in] argv  Arguments of zkgui
 * @param[in] envp  Environment
 */
static void startUlanzi(char* const* argv, char* const* envp)
{
    char* defaultArgv[2];
    int   result   = 0;

    defaultArgv[0] = PIXELIX_BOOT_ZKGUI;
    defaultArgv[1] = 0;

    trace("fallback", 0);

    /* Also if the configuration cannot be copied: the device stays reachable over USB for the rescue. */
    startUsbKeeper(envp);

    if (0 == copyFallbackCfg())
    {
        trace("copy-cfg-error", 0);
    }
    else
    {
        trace("exec-zkgui", 0);

        if ((0 != argv) && (0 != argv[0]))
        {
            result = sysExecve(PIXELIX_BOOT_ZKGUI, argv, envp);
        }
        else
        {
            result = sysExecve(PIXELIX_BOOT_ZKGUI, defaultArgv, envp);
        }

        trace("exec-zkgui-error", result);
        sysExitGroup(EXIT_CODE_EXEC_FAILED);
    }
}

/**
 * Library constructor, which runs when zkgui loads the library. glibc passes
 * the arguments and the environment of the process to ELF constructors.
 *
 * @param[in] argc  Number of arguments
 * @param[in] argv  Arguments
 * @param[in] envp  Environment
 */
__attribute__((used, constructor)) static void pixelixBoot(int argc, char** argv, char** envp)
{
    int attempts = 0;

    trace("constructor", argc);

    attempts = readAttempts();

    if (0 == bootPolicyStartPixelix(isSupervisorPresent(), attempts))
    {
        /* Supervisor missing or too many failed boots: stock application. */
    }
    else if (0 == writeAttempts(attempts + 1))
    {
        /* Counter not writeable: stock application. */
    }
    else
    {
        startPixelix(envp);
    }

    /* Only reached if Pixelix shall not or could not be started. */
    startUlanzi(argv, envp);
}
