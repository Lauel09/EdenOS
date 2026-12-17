/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/* ravynOS build compat: neutral os/log.h for building Apple open-source
 * libxml2 2.9.13 in the private sysroot.  Apple's sources call os_log_fault /
 * os_log_error only for debug logging; the ravynOS SDK's os/log.h is an
 * in-progress implementation that is not source-compatible with Apple's.
 * This header shadows it for this build only (SDK contents are untouched). */
#ifndef RAVYN_C2_OS_LOG_COMPAT_H
#define RAVYN_C2_OS_LOG_COMPAT_H
#include <stdbool.h>
typedef void *os_log_t;
typedef int os_log_type_t;
#define OS_LOG_DEFAULT ((os_log_t)0)
#define OS_LOG_DISABLED ((os_log_t)0)
#define os_log(log, ...) ((void)0)
#define os_log_info(log, ...) ((void)0)
#define os_log_debug(log, ...) ((void)0)
#define os_log_error(log, ...) ((void)0)
#define os_log_fault(log, ...) ((void)0)
#define os_log_with_type(log, type, ...) ((void)0)
#define os_log_create(subsystem, category) ((os_log_t)0)
#endif
