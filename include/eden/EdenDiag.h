/* SPDX-License-Identifier: MPL-2.0 */
/*
 * EdenDiag.h -- Unified logging and fail-loud invariant macros for EdenOS.
 *
 * Format:
 *   [EDEN][<SUBSYSTEM>][<LEVEL>] <message>
 *   EDEN_ASSERT_FAIL [<file>:<line> <func>] <expr>: <message>
 *
 * Designed so tools/tests/eden-regress.sh, tools/tests/lib/gate-common.sh,
 * and tools/qemu/eden-debug.sh immediately detect silent corruption or
 * invariant violations on serial logs without external dependencies.
 */

#ifndef EDEN_DIAG_H
#define EDEN_DIAG_H

#include <stdio.h>
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    EDEN_LOG_ERROR = 0,
    EDEN_LOG_WARN  = 1,
    EDEN_LOG_INFO  = 2,
    EDEN_LOG_DEBUG = 3
} EdenLogLevel;

static inline const char *eden_log_level_name(EdenLogLevel level) {
    switch (level) {
        case EDEN_LOG_ERROR: return "ERROR";
        case EDEN_LOG_WARN:  return "WARN";
        case EDEN_LOG_INFO:  return "INFO";
        case EDEN_LOG_DEBUG: return "DEBUG";
        default:             return "LOG";
    }
}

#ifndef EDEN_LOG_MIN_LEVEL
#  define EDEN_LOG_MIN_LEVEL EDEN_LOG_INFO
#endif

#define EDEN_LOG(subsys, level, fmt, ...)                                      \
    do {                                                                       \
        if ((int)(level) <= (int)(EDEN_LOG_MIN_LEVEL)) {                       \
            fprintf(stderr, "[EDEN][%s][%s] " fmt "\n",                        \
                    (subsys), eden_log_level_name(level), ##__VA_ARGS__);      \
            fflush(stderr);                                                    \
        }                                                                      \
    } while (0)

#define EDEN_LOG_ERR(subsys, fmt, ...)  EDEN_LOG(subsys, EDEN_LOG_ERROR, fmt, ##__VA_ARGS__)
#define EDEN_LOG_WARN(subsys, fmt, ...) EDEN_LOG(subsys, EDEN_LOG_WARN,  fmt, ##__VA_ARGS__)
#define EDEN_LOG_INFO(subsys, fmt, ...) EDEN_LOG(subsys, EDEN_LOG_INFO,  fmt, ##__VA_ARGS__)
#define EDEN_LOG_DBG(subsys, fmt, ...)  EDEN_LOG(subsys, EDEN_LOG_DEBUG, fmt, ##__VA_ARGS__)

/* Side-effect-free invariant assertions: always enabled unless EDEN_NDEBUG is
 * explicitly set (never silently compiled away in release builds by default). */
#ifdef EDEN_NDEBUG
#  define EDEN_ASSERT(cond) ((void)0)
#  define EDEN_ASSERT_MSG(cond, fmt, ...) ((void)0)
#else
#  define EDEN_ASSERT(cond)                                                    \
    do {                                                                       \
        if (!(cond)) {                                                         \
            fprintf(stderr, "EDEN_ASSERT_FAIL [%s:%d %s] (%s)\n",              \
                    __FILE__, __LINE__, __func__, #cond);                      \
            fflush(stderr);                                                    \
            abort();                                                           \
        }                                                                      \
    } while (0)

#  define EDEN_ASSERT_MSG(cond, fmt, ...)                                      \
    do {                                                                       \
        if (!(cond)) {                                                         \
            fprintf(stderr, "EDEN_ASSERT_FAIL [%s:%d %s] (%s): " fmt "\n",     \
                    __FILE__, __LINE__, __func__, #cond, ##__VA_ARGS__);       \
            fflush(stderr);                                                    \
            abort();                                                           \
        }                                                                      \
    } while (0)
#endif

/* Compile-time layout/ABI assertion helper (works in C11 and C++11+). */
#if defined(__cplusplus)
#  define EDEN_STATIC_ASSERT(cond, msg) static_assert((cond), msg)
#else
#  define EDEN_STATIC_ASSERT(cond, msg) _Static_assert((cond), msg)
#endif

#ifdef __cplusplus
}
#endif

#endif /* EDEN_DIAG_H */
