/* SPDX-License-Identifier: MPL-2.0 */
/* Darwin os_signpost implementation preserving signpost_type, signpost_scope, and signpost_name. */

#include <stdarg.h>
#include <stdint.h>
#include "signpost.h"
#include "log_internal.h"
#include "../../../CoreServices/logd/c/elog_wire.h"
#include "../eden_unimpl.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <pthread.h>

extern struct os_log_s _os_log_disabled;

#define DARWIN_OS_SIGNPOST_EVENT          0x00
#define DARWIN_OS_SIGNPOST_INTERVAL_BEGIN 0x01
#define DARWIN_OS_SIGNPOST_INTERVAL_END   0x02

static uint64_t next_signpost_id;
static pthread_mutex_t signpost_id_lock = PTHREAD_MUTEX_INITIALIZER;

static bool
signpost_disabled(os_log_t log)
{
    return !log || log == (os_log_t)&_os_log_disabled
        || (os_trace_get_mode() & 256);
}

static uint8_t
darwin_signpost_type_to_elog(os_signpost_type_t type)
{
    switch (type) {
        case DARWIN_OS_SIGNPOST_EVENT:          return ELOG_SP_TYPE_EVENT;
        case DARWIN_OS_SIGNPOST_INTERVAL_BEGIN: return ELOG_SP_TYPE_BEGIN;
        case DARWIN_OS_SIGNPOST_INTERVAL_END:   return ELOG_SP_TYPE_END;
        default:                                return ELOG_SP_TYPE_EVENT;
    }
}

static uint8_t
infer_signpost_scope(const char *format)
{
    if (!format)
        return ELOG_SP_SCOPE_PROCESS;
    if (strstr(format, "scope=thread") || strstr(format, "isAnimation=YES"))
        return ELOG_SP_SCOPE_THREAD;
    if (strstr(format, "scope=system"))
        return ELOG_SP_SCOPE_SYSTEM;
    return ELOG_SP_SCOPE_PROCESS;
}

os_signpost_id_t
os_signpost_id_generate(os_log_t log)
{
    uint64_t id;

    if (signpost_disabled(log))
        return 0;
    pthread_mutex_lock(&signpost_id_lock);
    id = ++next_signpost_id;
    pthread_mutex_unlock(&signpost_id_lock);
    return id;
}

static uint64_t
signpost_mix(uint64_t x)
{
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

os_signpost_id_t
os_signpost_id_make_with_pointer(os_log_t log, const void *ptr)
{
    if (signpost_disabled(log))
        return 0;
    uint64_t h = signpost_mix((uint64_t)(uintptr_t)ptr);
    return h ? h : 1;
}

bool
os_signpost_enabled(os_log_t log)
{
    return !signpost_disabled(log);
}

static void
signpost_emit(os_log_t log, os_signpost_type_t type, os_signpost_id_t spid,
    const char *name, const char *format, uint8_t *buf, uint32_t size)
{
    if (signpost_disabled(log))
        return;

    struct os_log_s *ls = (struct os_log_s *)log;
    const char *sub = (ls && ls->subsystem && *ls->subsystem) ? ls->subsystem : getprogname();
    char msg[2048];
    if (!format)
        format = "";
    _libtrace_expand(format, buf, size, errno, _libtrace_show_private(sub), msg, sizeof(msg));

    uint8_t sp_type = darwin_signpost_type_to_elog(type);
    uint8_t sp_scope = infer_signpost_scope(format);
    _libtrace_emit_signpost_v2(ls, sp_type, sp_scope, (uint64_t)spid,
        name ? name : "", msg);
}

static void
signpost_emit_va(os_log_t log, os_signpost_type_t type, os_signpost_id_t spid,
    const char *name, const char *format, va_list ap)
{
    if (signpost_disabled(log))
        return;
    char msg[2048];
    if (format && *format) {
        vsnprintf(msg, sizeof(msg), format, ap);
    } else {
        msg[0] = '\0';
    }
    uint8_t sp_type = darwin_signpost_type_to_elog(type);
    uint8_t sp_scope = infer_signpost_scope(format);
    _libtrace_emit_signpost_v2((struct os_log_s *)log, sp_type, sp_scope,
        (uint64_t)spid, name ? name : "", msg);
}

void
_os_signpost_emit_with_name_impl(void *dso, os_log_t log,
    os_signpost_type_t type, os_signpost_id_t spid, const char *name,
    const char *format, uint8_t *buf, uint32_t size)
{
    (void)dso;
    signpost_emit(log, type, spid, name, format, buf, size);
}

void
_os_signpost_emit_unreliably_with_name_impl(void *dso, os_log_t log,
    os_signpost_type_t type, os_signpost_id_t spid, const char *name,
    const char *format, uint8_t *buf, uint32_t size)
{
    (void)dso;
    signpost_emit(log, type, spid, name, format, buf, size);
}

void
_os_signpost_emit_impl(void *dso, os_log_t log, os_signpost_type_t type,
    os_signpost_id_t spid, const char *format, uint8_t *buf, uint32_t size)
{
    (void)dso;
    signpost_emit(log, type, spid, "", format, buf, size);
}

void
_os_signpost_pack_fill(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_signpost_pack_fill);
}

void
_os_signpost_pack_send(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_signpost_pack_send);
}

void
os_signpost_set_introspection_hook_4Perf(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", os_signpost_set_introspection_hook_4Perf);
}

void
__os_signpost_emit_impl(os_log_t log, os_signpost_type_t type,
    os_signpost_id_t spid, const char *name, const char *format, ...)
{
    va_list ap;
    va_start(ap, format);
    signpost_emit_va(log, type, spid, name, format, ap);
    va_end(ap);
}

void
__os_signpost_emit_unreliably_impl(os_log_t log, os_signpost_type_t type,
    os_signpost_id_t spid, const char *name, const char *format, ...)
{
    va_list ap;
    va_start(ap, format);
    signpost_emit_va(log, type, spid, name, format, ap);
    va_end(ap);
}

void
os_signpost_interval_begin(os_log_t log, os_signpost_id_t spid,
    const char *name, const char *format, ...)
{
    va_list ap;
    va_start(ap, format);
    signpost_emit_va(log, DARWIN_OS_SIGNPOST_INTERVAL_BEGIN, spid, name, format, ap);
    va_end(ap);
}

void
os_signpost_interval_end(os_log_t log, os_signpost_id_t spid,
    const char *name, const char *format, ...)
{
    va_list ap;
    va_start(ap, format);
    signpost_emit_va(log, DARWIN_OS_SIGNPOST_INTERVAL_END, spid, name, format, ap);
    va_end(ap);
}

void
os_signpost_event_emit(os_log_t log, os_signpost_id_t spid,
    const char *name, const char *format, ...)
{
    va_list ap;
    va_start(ap, format);
    signpost_emit_va(log, DARWIN_OS_SIGNPOST_EVENT, spid, name, format, ap);
    va_end(ap);
}
