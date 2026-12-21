/**
 * log_internal.h
 * Author: Zoe Knox      Created: 2026-02-15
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

#ifndef __LOG_INTERNAL_H
#define __LOG_INTERNAL_H

#include <stdarg.h>
#include <sys/param.h>
#include <sys/types.h>
#include <Block.h>
#include <os/base.h>
#include <os/object.h>
#include <os/log.h>
#include <CoreFoundation/CFRuntime.h>
#include <unistd.h>
#include <os/log_private.h>

typedef enum : uint32_t {
    OS_LOG_SINK_TYPE_FD, // dest is a file descriptor number
    OS_LOG_SINK_TYPE_SOCKET, // dest is a struct sockaddr*
    OS_LOG_SINK_TYPE_MACH, // dest is a mach_port_t
    OS_LOG_SINK_TYPE_SYSLOG // dest is the ASL/syslogd text store
} _os_log_sink_type_t;

/* Apple's os_log_t is a real os_object (SDK: os/log.h declares
 * OS_OBJECT_DECL_SWIFT(os_log), i.e. an ObjC NSObject<OS_os_log> *).  The
 * object header must therefore occupy offset 0 so that os_retain()/os_release()
 * (which libdispatch implements as objc_retain()/objc_release(), USE_OBJC=1)
 * see a valid isa.  The previous layout began with a zeroed CFRuntimeBase
 * buffer, so os_retain() dereferenced a NULL isa and faulted at CR2=0x20. */
struct os_log_s {
    void* isa;                        /* offset 0: ObjC class (os_object isa) */
    int volatile os_obj_ref_cnt;      /* offset 8: libdispatch OS_object refcount */
    int volatile os_obj_xref_cnt;     /* offset 12: libdispatch OS_object external refcount */
    const char* subsystem;            /* reverse-DNS subsystem C string */
    const char* category;             /* category C string */
    uintptr_t sink_dest;              /* either int val or pointer */
    _os_log_sink_type_t sink_type;
    uint64_t generate_symptoms;
    uint32_t flags;
    struct os_log_s* next;            /* registry chain, one object per subsystem/category */
};

typedef void (^os_block_t)(void);
typedef void (*os_function_t)(void*);

extern size_t os_proc_available_memory(void);

/*
oslog
The OS_LOG_DEFAULT constant or a custom log object that you create with the os_log_create function.

type
A log type constant, such as OS_LOG_TYPE_DEFAULT, OS_LOG_TYPE_INFO, OS_LOG_TYPE_DEBUG, OS_LOG_TYPE_ERROR, or OS_LOG_TYPE_FAULT, that specifies the level of logging to check.

Return Value
true if logging at the specified level is in an enabled state; otherwise, false.
*/
extern bool os_log_type_enabled(os_log_t oslog, os_log_type_t type);

extern bool os_signpost_enabled(os_log_t log);

void _libtrace_emit(struct os_log_s* log, os_log_type_t type, const char* msg);
void _libtrace_emit_signpost(struct os_log_s* log, uint64_t spid, const char* msg);
void _libtrace_emit_signpost_v2(struct os_log_s* log, uint8_t signpost_type,
    uint8_t signpost_scope, uint64_t spid, const char* name, const char* msg);
void _libtrace_emit_activity(uint64_t aid, uint64_t parent_aid, const char* desc);
bool _libtrace_logd_send(uint8_t source, uint8_t level, uint64_t activity_id,
    uint64_t signpost_id, const char* subsystem, const char* category,
    const char* msg);
bool _libtrace_logd_send_v2(uint8_t source, uint8_t level, uint64_t activity_id,
    uint64_t parent_activity_id, uint64_t signpost_id, uint8_t signpost_type,
    uint8_t signpost_scope, const char* signpost_name, const char* subsystem,
    const char* category, const char* msg);
void _libtrace_logd_flush(void);
bool _libtrace_dt_mode(void);
bool _libtrace_show_private(const char* subsystem);
bool _libtrace_policy_debug_enabled(const char* subsystem);
long os_trace_get_mode(void);
void os_trace_set_mode(long mode);
void _libtrace_expand(const char* format, const uint8_t* buf, uint32_t size,
    int saved_errno, bool show_private, char* out, size_t outsz);

#endif /* __LOG_INTERNAL_H */
