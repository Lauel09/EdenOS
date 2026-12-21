/**
 * log.h
 * Author: Zoe Knox      Created: 2026-7-3
 *
 * Copyright (C) 2026 Zoe Knox. All rights reserved.
 * SPDX: BSD-2-Clause
 *
 * This is an original implementation of Apple's libsystem_trace.dylib based on
 * open-source code, including ASL, XNU, Swift, and other sources, and the API
 * specs on developer.apple.com.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#ifndef __OS_LOG_H__
#define __OS_LOG_H__

#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdbool.h>
#include <os/object.h>

#if __has_include_next(<os/log.h>)
#include_next <os/log.h>
#endif

#ifndef __os_log_h
#define __os_log_h

__BEGIN_DECLS

extern void *__dso_handle;

#ifndef os_log_t
#if OS_OBJECT_USE_OBJC
OS_OBJECT_DECL(os_log);
#else
typedef struct os_log_s *os_log_t;
#endif
#endif

#ifndef OS_LOG_DISABLED
#define OS_LOG_DISABLED NULL
#endif

#ifndef OS_LOG_DEFAULT
#define OS_LOG_DEFAULT OS_OBJECT_GLOBAL_OBJECT(os_log_t, _os_log_default)
OS_EXPORT struct os_log_s _os_log_default;
#endif

OS_ENUM(os_log_type, uint8_t,
    OS_LOG_TYPE_DEFAULT = 0x00,
    OS_LOG_TYPE_INFO    = 0x01,
    OS_LOG_TYPE_DEBUG   = 0x02,
    OS_LOG_TYPE_ERROR   = 0x10,
    OS_LOG_TYPE_FAULT   = 0x11);

OS_EXPORT OS_NOTHROW
void _os_log_internal(void *dso, os_log_t log, os_log_type_t type,
                      const char *message, ...);

#define os_log_with_type(log, type, format, ...) \
    _os_log_internal(&__dso_handle, (log), (type), (format), ##__VA_ARGS__)
#define os_log(log, format, ...) \
    os_log_with_type((log), OS_LOG_TYPE_DEFAULT, (format), ##__VA_ARGS__)
#define os_log_info(log, format, ...) \
    os_log_with_type((log), OS_LOG_TYPE_INFO, (format), ##__VA_ARGS__)
#define os_log_debug(log, format, ...) \
    os_log_with_type((log), OS_LOG_TYPE_DEBUG, (format), ##__VA_ARGS__)
#define os_log_error(log, format, ...) \
    os_log_with_type((log), OS_LOG_TYPE_ERROR, (format), ##__VA_ARGS__)
#define os_log_fault(log, format, ...) \
    os_log_with_type((log), OS_LOG_TYPE_FAULT, (format), ##__VA_ARGS__)

__END_DECLS
#endif /* __os_log_h */

typedef struct os_log_pack_s* os_log_pack_t;

extern struct os_log_s _os_log_disabled;
extern struct os_log_s _os_log_null;

__BEGIN_DECLS
/**
 * @function os_log_create
 * @abstract Creates a custom log object
 * @param subsystem  An identifier in reverse DNS notation
 * @param category   A category string within the subsystem
 * @return An os_log_t object to be passed to logging functions. The object
 *         is retained and should be released when done.
 */
__OSX_AVAILABLE_STARTING(__MAC_10_12, __IPHONE_10_0)
OS_EXPORT OS_WARN_RESULT OS_OBJECT_RETURNS_RETAINED
os_log_t OS_NOTHROW os_log_create(const char* subsystem, const char* category);

/**
 * @function os_log_type_enabled
 * @abstract Returns true if messages of `type` are enabled on `log`
 * @param log  The log object to query
 * @param type Type of log message to test if enabled
 */
__OSX_AVAILABLE_STARTING(__MAC_10_12, __IPHONE_10_0)
OS_EXPORT
bool os_log_type_enabled(os_log_t log, os_log_type_t type);

/**
 * @function os_log_info_enabled
 * @abstract Shortcut to check if OS_LOG_TYPE_INFO messages are enabled
 *           on `log`. See `os_log_type_enabled` for a generic interface.
 * @param log A log object
 */
__OSX_AVAILABLE_STARTING(__MAC_10_12, __IPHONE_10_0)
OS_EXPORT OS_NOTHROW
bool os_log_info_enabled(os_log_t log);

/**
 * @function os_log_debug_enabled
 * @abstract Shortcut to check if OS_LOG_TYPE_DEBUG messages are enabled 
 *           on `log`. See `os_log_type_enabled` for a generic interface.
 * @param log A log object
 */
__OSX_AVAILABLE_STARTING(__MAC_10_12, __IPHONE_10_0)
OS_EXPORT OS_NOTHROW
bool os_log_debug_enabled(os_log_t log);

/**
 * @function os_log_shim_enabled
 * @abstract Returns true if os_log logging is available for the specified
 *           log object and type of message. This is always true in ravynOS.
 * @param log  A log object
 * @param type Type of messages to check if enabled
 */
__OSX_AVAILABLE_STARTING(__MAC_10_12, __IPHONE_10_0)
OS_EXPORT OS_NOTHROW
bool os_log_shim_enabled(os_log_t log, os_log_type_t type);

/* Y7: Apple's SDK os/log.h:440-473.  These are the function targets of the
 * OS_LOG_CALL_WITH_FORMAT macros used by Apple-built binaries.  The C names
 * have ONE leading underscore (Mach-O symbol `__os_log_*_impl`). */
OS_EXPORT OS_NOTHROW OS_COLD
void _os_log_debug_impl(void *dso, os_log_t log, os_log_type_t type,
    const char *format, uint8_t *buf, uint32_t size);
OS_EXPORT OS_NOTHROW OS_COLD
void _os_log_error_impl(void *dso, os_log_t log, os_log_type_t type,
    const char *format, uint8_t *buf, uint32_t size);
OS_EXPORT OS_NOTHROW OS_COLD
void _os_log_fault_impl(void *dso, os_log_t log, os_log_type_t type,
    const char *format, uint8_t *buf, uint32_t size);

__END_DECLS

#endif // __OS_LOG_H__
