/*
 * D7: libsystem_sandbox exported constants (host probe D7-probe13.c).
 *
 * Apple's public sandbox.h constants, exported as data symbols by
 * libSystem.B.tbd / libsystem_sandbox.tbd.  Values are byte-for-byte the host
 * x86_64 values read via dlsym.  SDK: usr/include/sandbox.h.
 */
#include <stdint.h>

/* String constants: the symbol's value is a pointer to a C string. */
const char * const APP_SANDBOX_READ = "com.apple.app-sandbox.read";
const char * const APP_SANDBOX_READ_WRITE =
    "com.apple.app-sandbox.read-write";
const char * const APP_SANDBOX_IOKIT_CLIENT =
    "com.apple.app-sandbox.iokit-client";
const char * const APP_SANDBOX_MACH = "com.apple.app-sandbox.mach";

/* Numeric filter-type / extension / profile constants. */
const unsigned long long SANDBOX_CHECK_NO_APPROVAL = 0x800000000000000ULL;
const unsigned long long SANDBOX_CHECK_ALLOW_APPROVAL = 0x400000008000000ULL;
const unsigned long long SANDBOX_CHECK_POSIX_READABLE = 0x200000004000000ULL;
const unsigned long long SANDBOX_CHECK_POSIX_WRITEABLE = 0x2000000ULL;
const unsigned long long SANDBOX_EXTENSION_CANONICAL = 0x1000000002ULL;
const unsigned long long SANDBOX_EXTENSION_DEFAULT = 0x400000000ULL;
const unsigned long long SANDBOX_EXTENSION_NOFOLLOW = 0x200000020ULL;
const unsigned long long SANDBOX_EXTENSION_PREFIXMATCH = 0x200000004ULL;
const unsigned long long SANDBOX_EXTENSION_USER_INTENT = 0x800000004000ULL;
const unsigned long long SANDBOX_PROFILE_TYPE_PLATFORM = 0x200000001ULL;
const unsigned long long SANDBOX_PROFILE_TYPE_PROCESS = 0x400000003ULL;
