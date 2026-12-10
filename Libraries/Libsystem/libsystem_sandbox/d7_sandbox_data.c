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

/* Batch 14 — remaining numeric sandbox.h constants (host probe D7-probe14.c). */
const unsigned long long SANDBOX_EXTENSION_MACL_LEARNING = 0x100008000ULL;
const unsigned long long SANDBOX_EXTENSION_NOFOLLOW_ANY = 0x400000000002ULL;
const unsigned long long SANDBOX_EXTENSION_NO_REPORT = 0x4000000010ULL;
const unsigned long long SANDBOX_EXTENSION_NO_STORAGE_CLASS = 0x2000000040ULL;
const unsigned long long SANDBOX_PROFILE_TYPE_AUTOBOX = 0x500000004ULL;
const unsigned long long SANDBOX_PROFILE_TYPE_BASTION = 0x300000002ULL;
const unsigned long long SANDBOX_PROFILE_TYPE_GLOBAL_OVERRIDE = 0x5ULL;
const unsigned long long SANDBOX_STORAGE_CLASS_GROUP_ANY = 0x0ULL;
const unsigned long long SANDBOX_STORAGE_CLASS_PROPERTY_ACCEPTS_USER_APPROVAL =
    0x8000000000000000ULL;
const unsigned long long SANDBOX_STORAGE_CLASS_PROPERTY_READ_RESTRICTED =
    0x1ULL;
const unsigned long long
    SANDBOX_STORAGE_CLASS_PROPERTY_REPLACEMENT_RESTRICTED = 0x4ULL;
const unsigned long long SANDBOX_STORAGE_CLASS_PROPERTY_WRITE_RESTRICTED =
    0x2ULL;

/* Batch 15 — string constants (host probe D7-probe15.c). */
const char * const IOS_SANDBOX_APPLICATION_GROUP =
    "com.apple.sandbox.application-group";
const char * const IOS_SANDBOX_CONTAINER = "com.apple.sandbox.container";
const char kSBXProfileNoInternet[] = "no-internet";
const char kSBXProfileNoNetwork[] = "no-network";
const char kSBXProfileNoWrite[] = "no-write";
const char kSBXProfileNoWriteExceptTemporary[] =
    "no-write-except-temporary";
const char kSBXProfilePureComputation[] = "pure-computation";
