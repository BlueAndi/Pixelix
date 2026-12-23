# Updating the vendored mbed TLS

`lib/MbedTls/mbedtls/` is **third-party source**. It is a pruned copy of the
upstream mbed TLS release tarball and must never be reformatted, re-styled or
`clang-format`ed. Pixelix' own files in `lib/MbedTls/` are `library.json`,
`link_bcrypt.py` and this file. The one vendored file which is changed on
purpose is `mbedtls/include/mbedtls/mbedtls_config.h`, see *Configuration*.

## Current version

| Item | Value |
| ---- | ----- |
| Upstream | <https://github.com/Mbed-TLS/mbedtls> |
| Release | `mbedtls-3.6.8` (3.6 LTS branch, never 4.x) |
| Tarball | `mbedtls-3.6.8.tar.bz2` from the GitHub release assets |
| SHA-256 | `bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b` |
| License | Apache-2.0 OR GPL-2.0-or-later, Pixelix uses it under Apache-2.0 |

The SHA-256 is the one published in `mbedtls-3.6.8-sha256sum.txt`, which is
attached to the release.

## Prune rule

Keep, relative to the top directory of the tarball:

- `library/` (the `*.c` and `*.h` sources)
- `include/` (the public headers: `mbedtls/` and `psa/`)
- `LICENSE`

Delete everything else, plus the build files inside the kept directories
(`library/CMakeLists.txt`, `library/Makefile`, `include/CMakeLists.txt`).
`programs/`, `tests/`, `docs/`, `scripts/`, `framework/`, `3rdparty/`,
`visualc/` and the other top level files are not needed, because PlatformIO
builds the sources itself.

The `srcFilter` of `library.json` compiles `library/*.c`. Which modules end up
in the program is decided by the configuration, a module which is switched off
compiles to an empty object file.

## Update procedure

1. Download the newest `mbedtls-3.6.N.tar.bz2` of the 3.6 LTS branch from
   <https://github.com/Mbed-TLS/mbedtls/releases>, together with its
   `-sha256sum.txt`, and verify the SHA-256.
2. Replace `mbedtls/library` and `mbedtls/include` and `mbedtls/LICENSE`
   with the new ones, apply the prune rule.
3. Restore the Pixelix `mbedtls/include/mbedtls/mbedtls_config.h` (the upstream
   file was just overwritten). Compare it against the new upstream default for
   options which were added, removed or renamed, and re-run the tests.
4. Bump `version` in `library.json` and the table in this file.
5. Run `platformio test --environment test --filter test_MbedTls` and build the
   `native` and `ulanzi-tc002-LED-52x16` environments.

## Configuration

`mbedtls_config.h` replaces the upstream default. It is a compact file which
lists only the options that are enabled, derived from the upstream default
configuration. mbed TLS checks the configuration for consistency while
compiling (`check_config.h`), so a wrong combination is an `#error`.

Enabled additionally to the upstream default:

| Option | Why |
| ------ | --- |
| `MBEDTLS_THREADING_C`, `MBEDTLS_THREADING_PTHREAD` | The HTTPS server sessions and the TLS client run in different threads. |
| `MBEDTLS_SSL_IN_CONTENT_LEN 16384` | Incoming records are up to the maximum TLS record size. |
| `MBEDTLS_SSL_OUT_CONTENT_LEN 4096` | Outgoing records are limited, which saves RAM per connection. |

`MBEDTLS_HAVE_TIME` and `MBEDTLS_HAVE_TIME_DATE` stay enabled (certificate
validity), as well as TLS 1.2 and 1.3 (server and client), SNI, ALPN, ECDHE-ECDSA
and ECDHE-RSA, secp256r1, secp384r1 and x25519, AES-GCM, AES-CCM,
ChaCha20-Poly1305, SHA-1 (WebSocket handshake) and SHA-2, RSA (verification of
the certificate chain of common servers), ECDSA, X.509 parse and write, PEM
parse and write, PK parse and write, entropy, CTR-DRBG and the PSA crypto
subsystem, which TLS 1.3 requires.

Disabled compared to the upstream default:

- `MBEDTLS_NET_C` (sockets are provided by Pixelix), `MBEDTLS_FS_IO` (files are
  read by Pixelix and passed as buffers), `MBEDTLS_SELF_TEST`,
  `MBEDTLS_DEBUG_C`, `MBEDTLS_TIMING_C`, `MBEDTLS_PSA_CRYPTO_STORAGE_C`,
  `MBEDTLS_PSA_ITS_FILE_C`
- Legacy and unused algorithms: DES, MD5, RIPEMD-160, SHA-3, ARIA, Camellia,
  CMAC, DHM, ECJPAKE, LMS, NIST key wrap, PKCS#5, PKCS#7, PKCS#12, the CFB, OFB
  and XTS cipher modes, the zero padding variants of CBC
- Curves other than secp256r1, secp384r1 and x25519
- Key exchanges other than ECDHE-ECDSA and ECDHE-RSA (PSK, DHE, static RSA and
  static ECDH), TLS 1.3 PSK modes
- DTLS in all its variants, renegotiation, context serialization, keying
  material export, X.509 CRL parsing
- Hardware accelerators: AES-NI, AES-CE, PadLock, which are not needed on the
  targets and keep the build identical between the Windows and the Zig builds

## Entropy

mbed TLS gets its entropy from the operating system: `BCryptGenRandom` on
Windows, `getrandom()` on Linux, also in the static musl program of the Ulanzi
TC002. Only Windows needs an extra library, `link_bcrypt.py` adds it. It
evaluates `PIXELIX_TARGET_OS` like `lib/HalNative/link_sockets.py`, so the
cross build for the TC002 on a Windows host does not link `bcrypt`.

## Replaced stubs

The native environments used to carry minimal stand-ins for `mbedtls/sha1.h`,
`mbedtls/base64.h` and `mbedtls/platform.h` in `lib/HalNative` (needed by
ESPAsyncWebServer for the WebSocket handshake). They were removed, because this
library provides the real ones, and two sets of headers with the same name
cannot coexist.

## Local patches

**None.** Everything except `mbedtls_config.h` is byte-for-byte upstream. An
edit of vendored source must be recorded here with its diff and reason,
otherwise the next update silently drops it.
