/**
 * signpost.c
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

#include <stdarg.h>
#include <stdint.h>
#include "signpost.h"
#include "log_internal.h"
#include "../eden_unimpl.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <pthread.h>

extern struct os_log_s _os_log_disabled;

/* Host (SDK os/signpost.h): ids are unique within the scope of the log
 * handle; a disabled log yields OS_SIGNPOST_ID_NULL.  Per-log counter
 * starting at 1 (host probe); the handle table is a guest-side registry. */
struct signpost_id_counter {
    os_log_t log;
    uint64_t next;
};
static struct signpost_id_counter signpost_counters[64];
static pthread_mutex_t signpost_id_lock = PTHREAD_MUTEX_INITIALIZER;

os_signpost_id_t
os_signpost_id_generate(os_log_t log)
{
    if (!log || log == (os_log_t)&_os_log_disabled)
        return 0;
    pthread_mutex_lock(&signpost_id_lock);
    struct signpost_id_counter *slot = &signpost_counters[0];
    for (unsigned i = 0; i < 64; i++) {
        if (!signpost_counters[i].log) {
            slot = &signpost_counters[i];
            break;
        }
        if (signpost_counters[i].log == log) {
            slot = &signpost_counters[i];
            break;
        }
    }
    if (slot->log != log)
        slot->log = log;
    uint64_t id = ++slot->next;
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
    /* Host probe: stable per pointer, distinct for distinct pointers, and
     * identical across log handles for the same pointer.  The exact hash
     * is private; the probe compares these properties, not the value. */
    (void)log;
    uint64_t h = signpost_mix((uint64_t)(uintptr_t)ptr);
    return h ? h : 1;
}

bool
os_signpost_enabled(os_log_t log)
{
    /* Host probe: NULL and OS_LOG_DISABLED are disabled. */
    if (!log || log == (os_log_t)&_os_log_disabled)
        return false;
    return true;
}

static void
signpost_emit(os_log_t log, os_signpost_type_t type, os_signpost_id_t spid,
    const char *name, const char *format, uint8_t *buf, uint32_t size)
{
    char msg[2048];
    char line[2304];

    (void)type;
    (void)spid;
    if (!format)
        format = "";
    _libtrace_expand(format, buf, size, errno, true, msg, sizeof(msg));
    const char *dt = getenv("OS_ACTIVITY_DT_MODE");
    if (dt && *dt && strcmp(dt, "0"))
        return;
    snprintf(line, sizeof(line), "%s: %s", name ? name : "", msg);
    /* Host DT mode does not print signposts to stderr; they go to the trace
     * stream, which the guest text log stands in for. */
    _libtrace_emit((struct os_log_s *)log, OS_LOG_TYPE_INFO, line);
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

/* Legacy ravyn entry points kept for in-tree callers. */
void
__os_signpost_emit_impl(os_log_t log, os_signpost_type_t type,
    os_signpost_id_t spid, const char *name, const char *format, ...)
{
    (void)log;
    (void)type;
    (void)spid;
    (void)name;
    (void)format;
}

void
__os_signpost_emit_unreliably_impl(os_log_t log, os_signpost_type_t type,
    os_signpost_id_t spid, const char *name, const char *format, ...)
{
    (void)log;
    (void)type;
    (void)spid;
    (void)name;
    (void)format;
}

void
os_signpost_interval_begin(os_log_t log, os_signpost_id_t spid,
    const char *name, const char *format, ...)
{
    (void)log;
    (void)spid;
    (void)name;
    (void)format;
}

void
os_signpost_interval_end(os_log_t log, os_signpost_id_t spid,
    const char *name, const char *format, ...)
{
    (void)log;
    (void)spid;
    (void)name;
    (void)format;
}

void
os_signpost_event_emit(os_log_t log, os_signpost_id_t spid,
    const char *name, const char *format, ...)
{
    (void)log;
    (void)spid;
    (void)name;
    (void)format;
}
