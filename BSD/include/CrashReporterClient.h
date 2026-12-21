/* SPDX-License-Identifier: MPL-2.0
 *
 * CrashReporterClient.h -- ABI-exact macOS CrashReporterClient interface
 * for __DATA,__crash_info annotations consumed by CoreServices/ReportCrash.
 */

#ifndef _CRASHREPORTERCLIENT_H
#define _CRASHREPORTERCLIENT_H

#include <stddef.h>
#include <stdint.h>

#ifdef LIBC_NO_LIBCRASHREPORTERCLIENT

#define CRGetCrashLogMessage()   ((const char *)0)
#define CRGetCrashLogMessage2()  ((const char *)0)
#define CRSetCrashLogMessage(x)  do { (void)(x); } while (0)
#define CRSetCrashLogMessage2(x) do { (void)(x); } while (0)
#define CRSetCrashLogBacktrace(x) do { (void)(x); } while (0)

#else /* !LIBC_NO_LIBCRASHREPORTERCLIENT */

#define CRASHREPORTER_ANNOTATIONS_VERSION 5
#define CRASHREPORTER_ANNOTATIONS_SEGMENT "__DATA"
#define CRASHREPORTER_ANNOTATIONS_SECTION "__crash_info"
#define CRASH_REPORTER_CLIENT_HIDDEN __attribute__((visibility("hidden")))

#define CRASHREPORTER_ANNOTATIONS_INITIALIZER() \
    { CRASHREPORTER_ANNOTATIONS_VERSION, 0, 0, 0, 0, 0, 0, 0 }

struct crashreporter_annotations_t {
    uint64_t version;          /* 4 or 5 */
    uint64_t message;          /* const char * in target VA space */
    uint64_t signature_string; /* const char * */
    uint64_t backtrace;        /* const char * */
    uint64_t message2;         /* const char * */
    uint64_t thread;           /* uint64_t */
    uint64_t dialog_mode;      /* uint64_t */
    uint64_t abort_cause;      /* uint64_t (version >= 5) */
};

#if defined(__cplusplus) && __cplusplus >= 201103L
static_assert(sizeof(struct crashreporter_annotations_t) == 64,
              "crashreporter_annotations_t must be 64 bytes");
static_assert(offsetof(struct crashreporter_annotations_t, version) == 0, "version offset");
static_assert(offsetof(struct crashreporter_annotations_t, message) == 8, "message offset");
static_assert(offsetof(struct crashreporter_annotations_t, signature_string) == 16, "signature_string offset");
static_assert(offsetof(struct crashreporter_annotations_t, backtrace) == 24, "backtrace offset");
static_assert(offsetof(struct crashreporter_annotations_t, message2) == 32, "message2 offset");
static_assert(offsetof(struct crashreporter_annotations_t, thread) == 40, "thread offset");
static_assert(offsetof(struct crashreporter_annotations_t, dialog_mode) == 48, "dialog_mode offset");
static_assert(offsetof(struct crashreporter_annotations_t, abort_cause) == 56, "abort_cause offset");
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(struct crashreporter_annotations_t) == 64,
               "crashreporter_annotations_t must be 64 bytes");
_Static_assert(offsetof(struct crashreporter_annotations_t, version) == 0, "version offset");
_Static_assert(offsetof(struct crashreporter_annotations_t, message) == 8, "message offset");
_Static_assert(offsetof(struct crashreporter_annotations_t, signature_string) == 16, "signature_string offset");
_Static_assert(offsetof(struct crashreporter_annotations_t, backtrace) == 24, "backtrace offset");
_Static_assert(offsetof(struct crashreporter_annotations_t, message2) == 32, "message2 offset");
_Static_assert(offsetof(struct crashreporter_annotations_t, thread) == 40, "thread offset");
_Static_assert(offsetof(struct crashreporter_annotations_t, dialog_mode) == 48, "dialog_mode offset");
_Static_assert(offsetof(struct crashreporter_annotations_t, abort_cause) == 56, "abort_cause offset");
#endif

#ifdef __cplusplus
extern "C" {
#endif

#ifdef CRASHREPORTER_ANNOTATIONS_EXTERN
CRASH_REPORTER_CLIENT_HIDDEN
extern struct crashreporter_annotations_t gCRAnnotations;
#else
CRASH_REPORTER_CLIENT_HIDDEN
__attribute__((used, weak, section(CRASHREPORTER_ANNOTATIONS_SEGMENT "," CRASHREPORTER_ANNOTATIONS_SECTION)))
struct crashreporter_annotations_t gCRAnnotations = CRASHREPORTER_ANNOTATIONS_INITIALIZER();
#endif

static inline void
CRSetCrashLogMessage(const char *msg)
{
    gCRAnnotations.version = CRASHREPORTER_ANNOTATIONS_VERSION;
    gCRAnnotations.message = (uint64_t)(uintptr_t)msg;
}

static inline void
CRSetCrashLogMessage2(const char *msg)
{
    gCRAnnotations.version = CRASHREPORTER_ANNOTATIONS_VERSION;
    gCRAnnotations.message2 = (uint64_t)(uintptr_t)msg;
}

static inline const char *
CRGetCrashLogMessage(void)
{
    return (const char *)(uintptr_t)gCRAnnotations.message;
}

static inline const char *
CRGetCrashLogMessage2(void)
{
    return (const char *)(uintptr_t)gCRAnnotations.message2;
}

static inline void
CRSetCrashLogBacktrace(const char *bt)
{
    gCRAnnotations.version = CRASHREPORTER_ANNOTATIONS_VERSION;
    gCRAnnotations.backtrace = (uint64_t)(uintptr_t)bt;
}

#ifdef __cplusplus
}
#endif

#endif /* !LIBC_NO_LIBCRASHREPORTERCLIENT */

#endif /* _CRASHREPORTERCLIENT_H */
