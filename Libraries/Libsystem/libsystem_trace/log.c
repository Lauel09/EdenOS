/**
 * log.c
 * Author: Zoe Knox      Created: 2026-02-15
 *
 * Copyright (C) 2026 Zoe Knox. All rights reserved.
 * SPDX: BSD-2-Clause
 *
 * This is an original implementation of Apple's libsystem_trace.dylib based on
 * open-source code, including ASL, XNU, Swift, and other sources, and the API
 * specs on developer.apple.com. It is not based on decompilation or diassembly
 * of any closed-source object files.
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

/* We really want to use the structs internally */
#undef OS_OBJECT_USE_OBJC
#define OS_OBJECT_USE_OBJC 0

#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <limits.h>
#include <unistd.h>
#include <string.h>
#include <ctype.h>
#include <wchar.h>
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <time.h>
#include <signal.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <syslog.h>
/* Apple ships two syslog(3) symbols (libsystem_asl): the default
 * `syslog$DARWIN_EXTSN` routes through os_log (which is where we are), while
 * the legacy `_syslog` mirrors into the ASL text store drained by syslogd into
 * /var/log/system.log.  Call the legacy symbol so os_log messages are
 * readable there.  Apple: libsystem_asl syslog.c (syslog_legacy /
 * syslog_os_log). */
extern void ravyn_syslog_legacy(int, const char*, ...) __asm__("_syslog");
#include <mach/mach_time.h>
#include <mach-o/loader.h>
#include <objc/runtime.h>
#include <objc/message.h>
#include <strings.h>
#include <CoreFoundation/CFString.h>
#include "log_internal.h"
#include "../eden_unimpl.h"
#include <os/log_private.h>
#include <os/log_encode_types.h>
#include <os/log_encode.h>
#include "init.h"


struct os_log_s _os_log_default = { .os_obj_ref_cnt = INT_MAX, .os_obj_xref_cnt = INT_MAX };
struct os_log_s _os_log_disabled = { .os_obj_ref_cnt = INT_MAX, .os_obj_xref_cnt = INT_MAX };
struct os_log_s _os_log_null = { .os_obj_ref_cnt = INT_MAX, .os_obj_xref_cnt = INT_MAX };

/* Apple models os_log_t as an Objective-C os_object (SDK: os/log.h
 * OS_OBJECT_DECL_SWIFT(os_log); os/object.h OS_OBJECT_USE_OBJC).  libdispatch
 * exports os_retain()/os_release() as objc_retain()/objc_release(), which
 * operate on the object's isa at offset 0.  A log object therefore needs a
 * real isa pointing at a registered class; a raw calloc'd buffer faults. */
static Class os_log_cls = Nil;

static void
_os_log_create_class(void)
{
    os_log_cls = objc_getClass("OS_os_log");
    if (!os_log_cls) {
        /* Prefer NSObject as superclass when the ObjC runtime has it; a root
         * class is the fallback.  Either yields a valid isa so objc_retain()
         * on an os_log_t is safe. */
        Class super = objc_getClass("NSObject");
        os_log_cls = objc_allocateClassPair(super, "OS_os_log", 0);
        if (os_log_cls)
            objc_registerClassPair(os_log_cls);
    }
    /* Apple's global log constants are os_objects too; give them the same
     * valid isa so os_retain()/os_release() are safe on them.  This runs the
     * first time a log is created, i.e. after the ObjC runtime is up. */
    _os_log_default.isa = os_log_cls;
    _os_log_default.os_obj_ref_cnt = INT_MAX;
    _os_log_default.os_obj_xref_cnt = INT_MAX;
    _os_log_disabled.isa = os_log_cls;
    _os_log_disabled.os_obj_ref_cnt = INT_MAX;
    _os_log_disabled.os_obj_xref_cnt = INT_MAX;
    _os_log_null.isa = os_log_cls;
    _os_log_null.os_obj_ref_cnt = INT_MAX;
    _os_log_null.os_obj_xref_cnt = INT_MAX;
}

static Class os_log_class(void)
{
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    (void)pthread_once(&once, _os_log_create_class);
    return os_log_cls;
}

__BEGIN_DECLS

void _libtrace_emit(struct os_log_s* log, os_log_type_t type, const char* msg);
static void log_emit_va(struct os_log_s* log, os_log_type_t type,
    const char* format, va_list args);

os_log_t
os_log_create(const char* subsystem, const char* category)
{
    static pthread_mutex_t registry_lock = PTHREAD_MUTEX_INITIALIZER;
    static struct os_log_s* registry;
    Class cls = os_log_class();
    const char* sub = subsystem ? subsystem : "";
    const char* cat = category ? category : "";

    pthread_mutex_lock(&registry_lock);
    for (struct os_log_s* it = registry; it; it = it->next) {
        if (!strcmp(it->subsystem, sub) && !strcmp(it->category, cat)) {
            pthread_mutex_unlock(&registry_lock);
            return (os_log_t)it;
        }
    }

    struct os_log_s* log = calloc(1, sizeof(struct os_log_s));
    if (!log) {
        pthread_mutex_unlock(&registry_lock);
        return (os_log_t)NULL;
    }

    /* Real os_object: isa at offset 0, immortal refcounts (INT_MAX =
     * _OS_OBJECT_GLOBAL_REFCNT) because log is permanently cached in
     * registry and must never be freed by ARC/os_release(). */
    log->isa = cls;
    log->os_obj_ref_cnt = INT_MAX;
    log->os_obj_xref_cnt = INT_MAX;

    /* Keep the subsystem/category as C strings.  The previous code stored
     * CFStringRefs here but __os_log_impl printed them with %s, and the
     * CFString symbol is unresolved in a flat-namespace probe anyway. */
    log->subsystem = strdup(sub);
    log->category = strdup(cat);

    /* Apple routes os_log(3) through the unified log / ASL text store. */
    log->sink_type = OS_LOG_SINK_TYPE_SYSLOG;
    log->sink_dest = 0;

    log->next = registry;
    registry = log;
    pthread_mutex_unlock(&registry_lock);
    return (os_log_t)log;
}

bool
os_log_shim_enabled(os_log_t log, os_log_type_t type)
{
    (void)log;
    (void)type;
    return true;
}

static int trace_mode = -1;

static int
trace_mode_init(void)
{
    const char* m = getenv("OS_ACTIVITY_MODE");
    if (m && strcmp(m, "disable") == 0)
        return 256;
    if (m && strcmp(m, "debug") == 0)
        return 3;
    if (m && strcmp(m, "info") == 0)
        return 1;
    return 0;
}

long
os_trace_get_mode(void)
{
    int m = __atomic_load_n(&trace_mode, __ATOMIC_RELAXED);
    if (m < 0) {
        m = trace_mode_init();
        __atomic_store_n(&trace_mode, m, __ATOMIC_RELAXED);
    }
    return m;
}

void
os_trace_set_mode(long mode)
{
    /* Host probe: the value is masked to 24 bits (a fresh 257 stays 257,
     * -1 reads back 0xffffff) and a mode of 256 or more is sticky: later
     * calls are ignored (256 then 2 stays 256). */
    int cur = (int)os_trace_get_mode();
    if (cur >= 256)
        return;
    __atomic_store_n(&trace_mode, (int)(mode & 0xFFFFFF), __ATOMIC_RELAXED);
}

bool os_log_type_enabled(os_log_t log, os_log_type_t type)
{
    /* Host probe: NULL, OS_LOG_DISABLED and OS_LOG_NULL enable nothing;
     * OS_ACTIVITY_MODE=disable disables every level, debug enables DEBUG
     * (os_trace_set_mode follows the same mode), every other level is on. */
    if (!log || log == (os_log_t)&_os_log_disabled ||
        log == (os_log_t)&_os_log_null)
        return false;
    long mode = os_trace_get_mode();
    if (mode & 256)
        return false;
    if (type == OS_LOG_TYPE_DEBUG)
        return (mode & 2) != 0;
    return true;
}

bool
os_log_info_enabled(os_log_t log)
{
    return os_log_shim_enabled(log, OS_LOG_TYPE_INFO)
        && os_log_type_enabled(log, OS_LOG_TYPE_INFO);
}

bool
os_log_debug_enabled(os_log_t log)
{
    return os_log_shim_enabled(log, OS_LOG_TYPE_DEBUG)
        && os_log_type_enabled(log, OS_LOG_TYPE_DEBUG);
}

static const char* _typeToStr(os_log_type_t type)
{
    switch (type) {
        case OS_LOG_TYPE_DEFAULT: return "Normal";
        case OS_LOG_TYPE_INFO: return "Info";
        case OS_LOG_TYPE_DEBUG: return "Debug";
        case OS_LOG_TYPE_ERROR: return "ERROR";
        case OS_LOG_TYPE_FAULT: return "FAULT";
    }
    return "unknown";
}

__OSX_AVAILABLE_STARTING(__MAC_10_12, __IPHONE_10_0)
OS_EXPORT OS_NOTHROW
void
os_log_with_args(os_log_t oslog, os_log_type_t type, const char* format, va_list args, void* ret_addr)
{
    (void)ret_addr;
    if (!format)
        return;
    log_emit_va((struct os_log_s*)oslog, type, format, args);
}

__WATCHOS_AVAILABLE(3.0) __OSX_AVAILABLE(10.12) __IOS_AVAILABLE(10.0) __TVOS_AVAILABLE(10.0)
OS_EXPORT OS_NOTHROW
void
_os_log_internal(void* dso, os_log_t log, os_log_type_t type, const char* message, ...)
{
    (void)dso;
    va_list args;
    if (!message)
        return;
    va_start(args, message);
    log_emit_va((struct os_log_s*)log, type, message, args);
    va_end(args);
}

__WATCHOS_AVAILABLE(3.0) __OSX_AVAILABLE(10.12) __IOS_AVAILABLE(10.0) __TVOS_AVAILABLE(10.0)
OS_EXPORT OS_NOTHROW
int
_os_log_internal_driverKit(void* dso, os_log_t log, os_log_type_t type, const char* message, ...)
{
    return 0; // FIXME: should return EPERM, ENOBUFS, EINVAL on error
}

/**
 * @function os_log_encode
 * @abstract Encodes the provided variable arguments using the provided
 *           format string into the memory pointed to by buffer. It will
 *           write at most buffer_size bytes. The encoded buffer can then
 *           be passed to os_log_pack_size() and os_log_pack_fill().
 * @param buffer       Pointer to destination buffer
 * @param buffer_size  Size of the destination buffer
 * @param format       printf-style format string
 * @param args         Varargs list to fill in format string
 * @param flags        Currently not used
 * @return The number of bytes written to the buffer. Zero is returned
 *         if buffer is NULL, buffer_size is too small, or an error
 *         occurred in serialization.
 */
size_t os_log_encode(void* buffer,
    size_t buffer_size,
    const char* format,
    va_list args,
    uint32_t flags)
{
    char compspace[1024];

    if (buffer == NULL || format == NULL || 
            buffer_size <= sizeof(struct os_log_buffer_s))
        return 0;

    memset(buffer, 0, buffer_size);
    os_log_buffer_context_t ctx = calloc(1, sizeof(struct
            os_log_buffer_context_s));

    ctx->log = OS_LOG_DEFAULT;
    ctx->buffer = (os_log_buffer_t)buffer;
    ctx->content_sz = buffer_size - sizeof(struct os_log_buffer_s);
    ctx->comp = compspace;
    ctx->comp_sz = sizeof(compspace);

    bool ret = _os_log_encode(format, args, errno, ctx);
    free(ctx);

    if(ret)
        return sizeof(struct os_log_buffer_s) + ctx->content_off;

    return 0;
}

/* Wrapper used by os/assumes.h */
size_t __os_log_encode(void* buffer,
    size_t buffer_size,
    const char* format,
    ...)
{
    va_list args;
    va_start(args, format);
    size_t size = os_log_encode(buffer, buffer_size, format, args, 0);
    va_end(args);
    return size;
}

size_t os_log_pack_size(const char* format, void* args, uint32_t flags)
{
    size_t psize = sizeof(struct os_log_pack_s);
    _os_log_arg_header* ah = args;
    const char* fmtp = format;

    if (!format)
        return 0;
    if (!args)
        return psize + strlen(format) + 1;

    psize += strlen(format) + 1;

    /* Use format specifiers to enumerate the args chunk */
    while (*fmtp) {
        if (*fmtp == '%') {
            fmtp++;
            if (*fmtp != '%')
                psize += ah->payload_size;
        }
        fmtp++;
    }

    return psize;
}

uint8_t* os_log_pack_fill(void* pack,
    size_t pack_size,
    int saved_errno,
    const void* dso,
    const char* format)
{
    Dl_info info;

    if (!pack || pack_size == 0 || !format)
        return NULL;

    if (pack_size < strlen(format) + sizeof(struct os_log_pack_s))
        return NULL;

    uint8_t* payload = (uint8_t*)pack + sizeof(struct os_log_pack_s);
    struct os_log_pack_s *s = (struct os_log_pack_s *)pack;

    s->olp_continuous_time = mach_continuous_time();
    clock_gettime(CLOCK_REALTIME, &s->olp_wall_time);

    /* Find the mach_header */
    if (dladdr(dso, &info))
        s->olp_mh = info.dli_fbase;

    s->olp_pc = dso;
    s->olp_format = (const char *)payload;
    memcpy(s->olp_format, format, strlen(format) + 1);

    payload += strlen(format) + 1;
    return payload;
}

void os_log_pack_send(os_log_pack_t pack,
    os_log_t log,
    os_log_type_t type)
{
    if (!pack || !pack->olp_format)
        return;
    const char *fmt = pack->olp_format;
    char msg[4096];
    _libtrace_expand(fmt, (const uint8_t *)(fmt + strlen(fmt) + 1),
        2048, errno, _libtrace_dt_mode(), msg, sizeof(msg));
    _libtrace_emit((struct os_log_s *)log, type, msg);
}

static int
_typeToPriority(os_log_type_t type)
{
    switch (type) {
        case OS_LOG_TYPE_INFO:  return LOG_INFO;
        case OS_LOG_TYPE_DEBUG: return LOG_DEBUG;
        case OS_LOG_TYPE_FAULT: return LOG_CRIT;
        default:                return LOG_NOTICE;
    }
}

struct log_argbuf {
    const uint8_t* p;
    const uint8_t* end;
    uint8_t cnt;
    uint8_t idx;
};

static bool
log_argbuf_init(struct log_argbuf* a, const uint8_t* buf, uint32_t size)
{
    if (!buf || size < 2)
        return false;
    a->p = buf + 2;
    a->end = buf + size;
    a->cnt = buf[1];
    a->idx = 0;
    return true;
}

static const uint8_t*
log_argbuf_next(struct log_argbuf* a, uint8_t* desc, uint16_t* size)
{
    if (a->idx >= a->cnt || a->p + 2 > a->end)
        return NULL;
    *desc = a->p[0];
    *size = a->p[1];
    a->p += 2;
    if (a->p + *size > a->end)
        return NULL;
    const uint8_t* value = a->p;
    a->p += *size;
    a->idx++;
    return value;
}

static uint64_t
load_le(const uint8_t* p, uint16_t n)
{
    uint64_t v = 0;
    for (uint16_t i = 0; i < n && i < 8; i++)
        v |= (uint64_t)p[i] << (8 * i);
    return v;
}

__attribute__((visibility("hidden")))
bool
_libtrace_dt_mode(void)
{
    static int cached = -1;
    if (cached < 0)
        /* Host: the variable's presence enables debug output, whatever its
         * value (even "" or "0"); unset disables it. */
        cached = getenv("OS_ACTIVITY_DT_MODE") ? 1 : 0;
    return cached != 0;
}

/* An os_log %@ argument can be an ObjC object or a plain CoreFoundation
 * object (a CFString from CFSTR, NSData bridged the other way, ...).  A CF
 * object's isa is a CF runtime class, not an ObjC class, so objc_msgSend on
 * it is undefined.  Only message objects whose isa is a registered ObjC
 * class (or a tagged pointer, which the runtime handles itself); everything
 * else is described through CoreFoundation when it is loaded. */
static bool
log_is_objc_object(id obj, Class* out)
{
    uintptr_t isa = *(uintptr_t*)(void*)obj;
    if (!isa)
        return false;
#if defined(__arm64__)
    if (isa & (UINT64_C(1) << 63)) {
        if (out)
            *out = Nil;
        return true;
    }
#else
    if (isa & 1) {
        if (out)
            *out = Nil;
        return true;
    }
#endif
    unsigned int count = objc_getClassList(NULL, 0);
    if (!count)
        return false;
    Class stack_classes[256];
    Class* classes = count <= 256 ? stack_classes
        : malloc(count * sizeof(Class));
    if (!classes)
        return false;
    count = objc_getClassList(classes, count);
    bool found = false;
    for (unsigned int i = 0; i < count; i++) {
        if ((uintptr_t)classes[i] == isa) {
            found = true;
            if (out)
                *out = classes[i];
            break;
        }
    }
    if (classes != stack_classes)
        free(classes);
    return found;
}

static void
log_cf_object_description(const void* obj, char* out, size_t outsz)
{
    static CFStringRef (*copy_description)(CFTypeRef);
    static Boolean (*get_c_string)(CFStringRef, char*, CFIndex, CFStringEncoding);
    static void (*cf_release)(CFTypeRef);
    static CFTypeID (*get_type_id)(CFTypeRef);
    static CFTypeID (*string_type_id)(void);

    if (!copy_description) {
        copy_description = (CFStringRef (*)(CFTypeRef))
            dlsym(RTLD_DEFAULT, "CFCopyDescription");
        get_c_string = (Boolean (*)(CFStringRef, char*, CFIndex, CFStringEncoding))
            dlsym(RTLD_DEFAULT, "CFStringGetCString");
        cf_release = (void (*)(CFTypeRef))dlsym(RTLD_DEFAULT, "CFRelease");
        get_type_id = (CFTypeID (*)(CFTypeRef))dlsym(RTLD_DEFAULT, "CFGetTypeID");
        string_type_id = (CFTypeID (*)(void))dlsym(RTLD_DEFAULT, "CFStringGetTypeID");
    }
    out[0] = '\0';
    if (get_c_string) {
        /* A CFString logs its contents, like the bridged NSString does on
         * the host; other CF objects log their CFCopyDescription. */
        if (get_type_id && string_type_id
            && get_type_id((CFTypeRef)obj) == string_type_id()) {
            if (get_c_string((CFStringRef)obj, out, (CFIndex)outsz - 1,
                kCFStringEncodingUTF8))
                return;
            out[0] = '\0';
        }
        if (copy_description && cf_release) {
            CFStringRef desc = copy_description((CFTypeRef)obj);
            if (desc) {
                if (!get_c_string(desc, out, (CFIndex)outsz - 1, kCFStringEncodingUTF8))
                    out[0] = '\0';
                cf_release(desc);
            }
        }
    }
    if (!out[0])
        snprintf(out, outsz, "<%p>", obj);
}

static void
log_object_description(id obj, char* out, size_t outsz)
{
    if (!obj) {
        snprintf(out, outsz, "(null)");
        return;
    }
    Class cls = Nil;
    if (log_is_objc_object(obj, &cls)) {
        SEL desc_sel = sel_registerName("description");
        id desc = (!cls || class_respondsToSelector(cls, desc_sel))
            ? ((id(*)(id, SEL))objc_msgSend)(obj, desc_sel) : nil;
        const char* utf8 = NULL;
        if (desc) {
            Class desc_cls = object_getClass(desc);
            SEL utf8_sel = sel_registerName("UTF8String");
            if (desc_cls && class_respondsToSelector(desc_cls, utf8_sel))
                utf8 = ((const char*(*)(id, SEL))objc_msgSend)(desc, utf8_sel);
        }
        if (utf8) {
            snprintf(out, outsz, "%s", utf8);
            return;
        }
    }
    log_cf_object_description((const void*)obj, out, outsz);
}

static void
log_append(char** o, char* end, const char* s, size_t n)
{
    if (*o + n > end)
        n = (size_t)(end - *o);
    memcpy(*o, s, n);
    *o += n;
}

static void
log_appendf(char** o, char* end, const char* fmt, ...)
{
    size_t avail = (size_t)(end - *o) + 1;
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(*o, avail, fmt, ap);
    va_end(ap);
    if (n <= 0)
        return;
    if ((size_t)n >= avail)
        *o = end;
    else
        *o += n;
}

/* Render one string argument with its printf spec.  Host os_log ignores a
 * zero precision on %s ("%.0s" prints the whole string), so drop it. */
static void
log_append_string(char** o, char* end, const char* spec, const char* str)
{
    char spec2[64];
    char fmt2[80];
    size_t n;

    if (!str) {
        log_appendf(o, end, "(null)");
        return;
    }
    snprintf(spec2, sizeof(spec2), "%s", spec);
    n = strlen(spec2);
    if (n >= 2 && spec2[n - 1] == '0' && spec2[n - 2] == '.')
        spec2[n - 2] = '\0';
    snprintf(fmt2, sizeof(fmt2), "%ss", spec2);
    log_appendf(o, end, fmt2, str);
}

__attribute__((visibility("hidden")))
void
_libtrace_expand(const char* format, const uint8_t* buf, uint32_t size,
    int saved_errno, bool show_private, char* out, size_t outsz)
{
    struct log_argbuf a;
    bool have_args = log_argbuf_init(&a, buf, size);
    char* o = out;
    char* end = out + outsz - 1;
    const char* f = format;

    while (*f && o < end) {
        if (*f != '%') {
            *o++ = *f++;
            continue;
        }
        if (f[1] == '%') {
            *o++ = '%';
            f += 2;
            continue;
        }
        const char* p = f + 1;
        char ann[96];
        ann[0] = '\0';
        if (*p == '{') {
            const char* e = strchr(p, '}');
            if (e) {
                size_t n = (size_t)(e - p - 1);
                if (n >= sizeof(ann))
                    n = sizeof(ann) - 1;
                memcpy(ann, p + 1, n);
                ann[n] = '\0';
                p = e + 1;
            }
        }
        bool annot_private = strstr(ann, "private") != NULL;
        bool annot_public = strstr(ann, "public") != NULL;
        bool annot_errno = strstr(ann, "errno") != NULL;
        bool annot_bool = strstr(ann, "BOOL") != NULL;

        /* printf spec with flags, width/precision (resolving '*'), no length */
        char spec[64];
        size_t si = 0;
        bool has_prec = false, prec_star = false;
        spec[si++] = '%';
        while (*p && strchr("-+ #0'", *p) && si < 40)
            spec[si++] = *p++;
        for (int part = 0; part < 2; part++) {
            if (*p == '*') {
                uint8_t d = 0;
                uint16_t vs = 0;
                const uint8_t* v = have_args
                    ? log_argbuf_next(&a, &d, &vs) : NULL;
                int sv = v ? (int)(int32_t)load_le(v, vs) : 0;
                if (si < 50)
                    si += (size_t)snprintf(spec + si, sizeof(spec) - si,
                        "%d", sv);
                p++;
                if (part == 1)
                    prec_star = true;
            } else {
                while (isdigit((unsigned char)*p) && si < 52) {
                    if (part == 1)
                        has_prec = true;
                    spec[si++] = *p++;
                }
            }
            if (part == 0) {
                if (*p != '.')
                    break;
                spec[si++] = '.';
                p++;
            }
        }
        char lenmod[3] = { 0 };
        int li = 0;
        while (*p && strchr("hljztLq", *p) && li < 2)
            lenmod[li++] = *p++;
        char conv = *p ? *p++ : 0;
        f = p;
        spec[si] = '\0';

        uint8_t desc = 0;
        uint16_t vsize = 0;
        const uint8_t* value = NULL;
        /* clang encodes a %s precision as an extra int argument (host arg
         * buffer dump: "%.3s" -> [int 3][string]); '*' already consumed it. */
        if (have_args && conv == 's' && has_prec && !prec_star) {
            uint8_t pd = 0;
            uint16_t pv = 0;
            (void)log_argbuf_next(&a, &pd, &pv);
        }
        if (have_args && conv != 'm')
            value = log_argbuf_next(&a, &desc, &vsize);
        uint8_t type = desc >> 4;
        bool priv = (desc & 0x1) != 0;
        if (annot_public)
            priv = false;
        else if (annot_private)
            priv = true;

        if (conv == 'm') {
            log_appendf(&o, end, "%s", strerror(saved_errno));
            continue;
        }
        if (!value && conv != 's' && conv != '@' && conv != 'p') {
            log_appendf(&o, end, "<decode: missing>");
            continue;
        }
        if (annot_errno && (conv == 'd' || conv == 'i')) {
            int n = (int)load_le(value, vsize);
            /* Host: "[N: strerror(N)]", with 0 rendered as Success. */
            log_appendf(&o, end, "[%d: %s]", n,
                n == 0 ? "Success" : strerror(n));
            continue;
        }
        if (annot_bool && (conv == 'd' || conv == 'i')) {
            log_appendf(&o, end, "%s", load_le(value, vsize) ? "YES" : "NO");
            continue;
        }
        if (type == 2 || (type == 4 && vsize == 4)) {
            /* string: clang stores a pointer, the XNU encoder an arginfo */
            const char* str = (type == 2 && vsize == 8)
                ? (const char*)(uintptr_t)load_le(value, 8) : NULL;
            if (priv && !show_private)
                log_appendf(&o, end, "<private>");
            else
                log_append_string(&o, end, spec, str);
        } else if (type == 4) {
            char tmp[512];
            log_object_description((id)(uintptr_t)(value
                ? load_le(value, vsize) : 0), tmp, sizeof(tmp));
            if (priv && !show_private)
                log_appendf(&o, end, "<private>");
            else
                log_appendf(&o, end, "%s", tmp);
        } else if (type == 3 || conv == 'p') {
            if (priv && !show_private)
                log_appendf(&o, end, "<private>");
            else
                log_appendf(&o, end, "0x%llx",
                    (unsigned long long)(value ? load_le(value, vsize) : 0));
        } else if (conv == 's') {
            const char* str = value
                ? (const char*)(uintptr_t)load_le(value, vsize) : NULL;
            if (priv && !show_private)
                log_appendf(&o, end, "<private>");
            else
                log_append_string(&o, end, spec, str);
        } else if (conv == 'c') {
            log_appendf(&o, end, "%c", (int)load_le(value, vsize));
        } else if (strchr("diouxX", conv)) {
            uint64_t raw = load_le(value, vsize);
            if (vsize < 8 && (conv == 'd' || conv == 'i')) {
                int shift = 64 - 8 * vsize;
                raw = (uint64_t)((int64_t)(raw << shift) >> shift);
            }
            char fmt2[80];
            snprintf(fmt2, sizeof(fmt2), "%sll%c", spec, conv);
            if (conv == 'd' || conv == 'i')
                log_appendf(&o, end, fmt2, (long long)raw);
            else
                log_appendf(&o, end, fmt2, (unsigned long long)raw);
        } else if (strchr("fFeEgGaA", conv)) {
            double d;
            uint64_t raw = load_le(value, vsize);
            memcpy(&d, &raw, sizeof(d));
            char fmt2[80];
            snprintf(fmt2, sizeof(fmt2), "%s%c", spec, conv);
            log_appendf(&o, end, fmt2, d);
        } else if (conv == '@') {
            char tmp[512];
            log_object_description((id)(uintptr_t)load_le(value, vsize),
                tmp, sizeof(tmp));
            if (priv && !show_private)
                log_appendf(&o, end, "<private>");
            else
                log_appendf(&o, end, "%s", tmp);
        } else {
            log_appendf(&o, end, "<decode: %%%c>", conv ? conv : '?');
        }
    }
    *o = '\0';
}

/* libsystem_asl's syslog(3) shim calls os_log_with_args() back into this
 * library, so emitting from inside an emit would recurse without bound.
 * Drop nested emits; the outer call already reports the message. */
static pthread_once_t emit_guard_once = PTHREAD_ONCE_INIT;
static pthread_key_t emit_guard_key;
static void
emit_guard_init(void)
{
    (void)pthread_key_create(&emit_guard_key, NULL);
}

static uint8_t
_typeToElogLevel(os_log_type_t type)
{
    switch (type) {
        case OS_LOG_TYPE_DEBUG:   return 0;
        case OS_LOG_TYPE_INFO:    return 1;
        case OS_LOG_TYPE_DEFAULT: return 2;
        case OS_LOG_TYPE_ERROR:   return 3;
        case OS_LOG_TYPE_FAULT:   return 4;
        default:                  return 2;
    }
}

extern uint64_t os_activity_get_identifier(void *activity, uint64_t *parent_id);
extern struct os_activity_s _os_activity_current;

static void
_libtrace_emit_common(struct os_log_s* log, os_log_type_t type,
    uint8_t source, uint64_t spid, const char* msg)
{
    const char* subsystem = (log && log->subsystem && *log->subsystem)
        ? log->subsystem : getprogname();
    const char* category = (log && log->category && *log->category)
        ? log->category : "default";
    /* Host DT output prints the category bracket only when the handle has a
     * category at all: OS_LOG_DEFAULT prints none, an empty category prints
     * "[]".  Subsystems are never shown. */
    const char* dt_category = (log && log->category) ? log->category : NULL;

    pthread_once(&emit_guard_once, emit_guard_init);
    if (pthread_getspecific(emit_guard_key))
        return;
    pthread_setspecific(emit_guard_key, (void*)1);

    bool disabled = (os_trace_get_mode() & 256) != 0;
    bool sent_to_logd = false;
    if (!disabled) {
        uint64_t aid = os_activity_get_identifier(&_os_activity_current, NULL);
        sent_to_logd = _libtrace_logd_send(source, _typeToElogLevel(type),
            aid, spid, subsystem, category, msg);
    }

    if (_libtrace_dt_mode()) {
        /* Host probe: OS_ACTIVITY_MODE=disable suppresses DT output too. */
        if (!disabled && source != 2) {
            struct timespec now;
            struct tm tm;
            clock_gettime(CLOCK_REALTIME, &now);
            localtime_r(&now.tv_sec, &tm);
            char ts[32], zone[8];
            strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", &tm);
            strftime(zone, sizeof(zone), "%z", &tm);
            if (dt_category)
                fprintf(stderr, "%s.%06d%s %s[%d:%llu] [%s] %s\n", ts,
                    (int)(now.tv_nsec / 1000), zone, getprogname(), getpid(),
                    (unsigned long long)(uintptr_t)pthread_self(), dt_category,
                    msg);
            else
                fprintf(stderr, "%s.%06d%s %s[%d:%llu] %s\n", ts,
                    (int)(now.tv_nsec / 1000), zone, getprogname(), getpid(),
                    (unsigned long long)(uintptr_t)pthread_self(), msg);
            fflush(stderr);
        }
    } else if (!disabled && !sent_to_logd) {
        /* Early-boot fallback when logd is not yet up: write compact line to stderr. */
        fprintf(stderr, "[%s] %s/%s: %s\n", _typeToStr(type), subsystem, category, msg);
    }
    pthread_setspecific(emit_guard_key, NULL);
}

__attribute__((visibility("hidden")))
void
_libtrace_emit(struct os_log_s* log, os_log_type_t type, const char* msg)
{
    _libtrace_emit_common(log, type, 1 /* os_log */, 0, msg);
}

__attribute__((visibility("hidden")))
void
_libtrace_emit_signpost(struct os_log_s* log, uint64_t spid, const char* msg)
{
    _libtrace_emit_common(log, OS_LOG_TYPE_INFO, 2 /* signpost */, spid, msg);
}

static void
log_emit_va(struct os_log_s* log, os_log_type_t type, const char* format,
    va_list args)
{
    char clean[1024];
    size_t ci = 0;

    for (const char* p = format; *p && ci < sizeof(clean) - 1;) {
        if (p[0] == '%' && p[1] == '{') {
            const char* e = strchr(p, '}');
            if (e) {
                clean[ci++] = '%';
                p = e + 1;
                continue;
            }
        }
        if (p[0] == '%' && p[1] == '@') {
            clean[ci++] = '%';
            clean[ci++] = 'p';
            p += 2;
            continue;
        }
        clean[ci++] = *p++;
    }
    clean[ci] = '\0';

    char msg[4096];
    vsnprintf(msg, sizeof(msg), clean, args);
    _libtrace_emit(log, type, msg);
}

void __os_log_impl(void* dso,
    os_log_t log,
    os_log_type_t type,
    const char* format,
    uint8_t* buffer,
    uint32_t buffer_size)
{
    (void)dso;
    if (!format)
        return;
    char msg[4096];
    _libtrace_expand(format, buffer, buffer_size, errno, _libtrace_dt_mode(),
        msg, sizeof(msg));
    _libtrace_emit((struct os_log_s*)log, type, msg);
}

/* Target of libtrace's os_log_send_and_compose() macro (used by os_crash()
 * from os/assumes.h).  Composes the message into the caller's buffer and
 * returns it; _os_crash_msg() aborts with the result.  Apple: libtrace
 * os/log_private.h (SPI, not published). */
char *
_os_log_send_and_compose_impl(uint32_t flags, const char **fmt_p, char *buf,
    size_t bufsz, os_log_t log, os_log_type_t type, const char *format, ...)
{
    va_list args;

    (void)flags;
    if (fmt_p)
        *fmt_p = format;
    if (!buf || bufsz == 0 || !format)
        return buf;

    va_start(args, format);
    vsnprintf(buf, bufsz, format, args);
    va_end(args);

    _libtrace_emit((struct os_log_s*)log, type, buf);
    return buf;
}

/* Y7: Apple's SDK os/log.h declares these with ONE leading underscore in C
 * (Mach-O symbol `__os_log_error_impl`) and 6 arguments including the
 * os_log_type_t.  The previous ravyn names (`__os_log_*_impl`, 5 args) put an
 * extra underscore in the symbol table and dropped the type argument, so any
 * binary built against Apple's SDK called an unexported symbol.  Fix ravyn to
 * Apple's ABI (SDK: usr/include/os/log.h:448-473). */
void _os_log_debug_impl(void* dso,
    os_log_t log,
    os_log_type_t type,
    const char* format,
    uint8_t* buffer,
    uint32_t buffer_size)
{
    __os_log_impl(dso, log, type, format, buffer, buffer_size);
}

void _os_log_error_impl(void* dso,
    os_log_t log,
    os_log_type_t type,
    const char* format,
    uint8_t* buffer,
    uint32_t buffer_size)
{
    /* The error/fault entry points are the canonical level regardless of the
     * numeric type a caller supplies (Apple SDK: ERROR=0x10, FAULT=0x11). */
    (void)type;
    __os_log_impl(dso, log, OS_LOG_TYPE_ERROR, format, buffer, buffer_size);
}

void _os_log_fault_impl(void* dso,
    os_log_t log,
    os_log_type_t type,
    const char* format,
    uint8_t* buffer,
    uint32_t buffer_size)
{
    (void)type;
    __os_log_impl(dso, log, OS_LOG_TYPE_FAULT, format, buffer, buffer_size);
}

size_t _os_log_pack_init(void* pack,
    size_t pack_size,
    int saved_errno,
    const void* dso,
    const char* format,
    va_list args)
{

}

size_t _os_trace_encode(void* buffer,
    size_t buffer_size,
    const char* format,
    va_list args,
    uint32_t flags)
{
    return os_log_encode(buffer, buffer_size, format, args, flags);
}

void _os_trace_encode_and_send(void* dso,
    os_log_t log,
    os_log_type_t type,
    const char* format,
    va_list args,
    uint32_t flags)
{
    size_t buffer_size = 4096;
    char buffer[buffer_size];
    os_log_pack_t pack;

    size_t len = os_log_encode(buffer, buffer_size, format, args, flags);
    if (!len)
        return;

    //os_log_pack_size()
}

void _os_trace_debug(const char* message)
{
    _os_trace_encode_and_send(__builtin_return_address(0),
                              OS_LOG_DEFAULT,
                              OS_LOG_TYPE_DEBUG,
                              message,
                              NULL,
                              0);
}

void _os_trace_error(const char* message)
{
    _os_trace_encode_and_send(__builtin_return_address(0),
                              OS_LOG_DEFAULT,
                              OS_LOG_TYPE_ERROR,
                              message,
                              NULL,
                              0);
}

void _os_log_simple(void* dso,
    os_log_t log,
    os_log_type_t type,
    const char* message)
{
    (void)dso;
    if (message)
        _libtrace_emit((struct os_log_s*)log, type, message);
}

void _os_log_simple_impl(void* dso,
    os_log_t log,
    os_log_type_t type,
    const char* message)
{
    _os_log_simple(dso, log, type, message);
}

void _os_log_error(void* dso, os_log_t log, const char* format, ...)
{
    (void)dso;
    va_list args;
    if (!format)
        return;
    va_start(args, format);
    log_emit_va((struct os_log_s*)log, OS_LOG_TYPE_ERROR, format, args);
    va_end(args);
}

void _os_log_fault(void* dso, os_log_t log, const char* format, ...)
{
    (void)dso;
    va_list args;
    if (!format)
        return;
    va_start(args, format);
    log_emit_va((struct os_log_s*)log, OS_LOG_TYPE_FAULT, format, args);
    va_end(args);
}

void _os_log_info(void* dso, os_log_t log, const char* format, ...)
{
    (void)dso;
    va_list args;
    if (!format)
        return;
    va_start(args, format);
    log_emit_va((struct os_log_s*)log, OS_LOG_TYPE_INFO, format, args);
    va_end(args);
}

void _os_log_debug(void* dso, os_log_t log, const char* format, ...)
{
    (void)dso;
    va_list args;
    if (!format)
        return;
    va_start(args, format);
    log_emit_va((struct os_log_s*)log, OS_LOG_TYPE_DEBUG, format, args);
    va_end(args);
}

void _os_log_set_mode(uint32_t mode)
{
}

uint32_t _os_log_get_mode(void)
{
    return 0; // FIXME: what should this return?
}

void _os_log_preferences_refresh(void)
{
}

// Heuristic: treat small or obviously sensitive data as private
static bool
isLikelyPrivateData(const UInt8 *bytes, CFIndex len)
{
    if (len == 0 || len > 4096) return false;

    // Simple heuristic: check for ASCII ranges typical of passwords/tokens
    int printable = 0;
    for (CFIndex i = 0; i < len; i++) {
        if (bytes[i] >= 32 && bytes[i] <= 126)
            printable++;
    }

    // If mostly printable and short → likely a secret
    if (len <= 64 && printable > (len * 0.8))
        return true;

    return false;
}

bool
_NSCF2data(const void *obj, char *string_value, size_t string_sz, bool *is_private)
{
    if (!string_value || string_sz == 0)
        return false;

    string_value[0] = '\0';
    if (is_private) *is_private = false;

    // Check if this is toll‑free bridged CFData/NSData
    if (!obj || !CFGetTypeID(obj) || CFGetTypeID(obj) != CFDataGetTypeID()) {
        snprintf(string_value, string_sz, "<not CFData>");
        return false;
    }

    CFDataRef data = (CFDataRef)obj;
    CFIndex len = CFDataGetLength(data);
    const UInt8 *bytes = CFDataGetBytePtr(data);

    if (!bytes) {
        snprintf(string_value, string_sz, "<null bytes>");
        return false;
    }

    // Determine privacy
    bool privateFlag = isLikelyPrivateData(bytes, len);
    if (is_private) *is_private = privateFlag;

    if (privateFlag) {
        // Redacted output similar to Apple logging
        snprintf(string_value, string_sz,
                 "<NSData %ld bytes: private>", (long)len);
        return true;
    }

    // Non‑private: produce a hex dump (truncated to fit buffer)
    size_t maxBytes = (string_sz - 1) / 2; // 2 chars per byte
    if (maxBytes > (size_t)len) maxBytes = len;

    char *p = string_value;
    for (size_t i = 0; i < maxBytes; i++) {
        snprintf(p, 3, "%02X", bytes[i]);
        p += 2;
    }

    // If truncated, append ellipsis
    if (maxBytes < (size_t)len && (p - string_value + 4) < string_sz) {
        strcpy(p, "...");
    }

    return true;
}

bool _os_log_string_is_public(const char* str)
{
    return true; // FIXME
}

/* Export-parity surface: SPI names the host tbd exports.  Implementations
 * with known semantics delegate; the rest log EDEN_UNIMPL and return a
 * benign default (see Docs/compat/C38.md). */

size_t
_os_log_pack_size(const char* format, void* args, uint32_t flags)
{
    return os_log_pack_size(format, args, flags);
}

uint8_t*
_os_log_pack_fill(void* pack, size_t pack_size, int saved_errno,
    const void* dso, const char* format)
{
    return os_log_pack_fill(pack, pack_size, saved_errno, dso, format);
}

void
_os_log_release(os_log_t log)
{
    if (log && ((struct os_log_s *)log)->isa)
        os_release((id)log);
}

void
_os_log_unreliable_impl(void* dso, os_log_t log, os_log_type_t type,
    const char* format, uint8_t* buffer, uint32_t buffer_size)
{
    __os_log_impl(dso, log, type, format, buffer, buffer_size);
}

const char*
os_log_type_get_name(os_log_type_t type)
{
    switch (type) {
    case OS_LOG_TYPE_DEFAULT: return "Default";
    case OS_LOG_TYPE_INFO: return "Info";
    case OS_LOG_TYPE_DEBUG: return "Debug";
    case OS_LOG_TYPE_ERROR: return "Error";
    case OS_LOG_TYPE_FAULT: return "Fault";
    }
    return "Unknown";
}

/* SDK: os_log_is_enabled(log) is 1-arg, deprecated, always returns true. */
bool
os_log_is_enabled(os_log_t log)
{
    (void)log;
    return true;
}

bool
os_log_is_debug_enabled(os_log_t log)
{
    return os_log_type_enabled(log, OS_LOG_TYPE_DEBUG);
}

void
os_log_with_args_4syslog(os_log_t log, os_log_type_t type, const char* format,
    va_list args, void* ret_addr)
{
    os_log_with_args(log, type, format, args, ret_addr);
}

static void
_os_log_stub_null(const char* name)
{
    eden_unimpl_report("libsystem_trace", name);
}

void* _os_log_get_nscf_formatter(void) { _os_log_stub_null("_os_log_get_nscf_formatter"); return NULL; }
void _os_log_set_nscf_formatter(void* f) { (void)f; _os_log_stub_null("_os_log_set_nscf_formatter"); }
void* _os_log_preferences_compute(void) { _os_log_stub_null("_os_log_preferences_compute"); return NULL; }
void* _os_log_preferences_copy_cache(void) { _os_log_stub_null("_os_log_preferences_copy_cache"); return NULL; }
void* _os_log_preferences_load(void) { _os_log_stub_null("_os_log_preferences_load"); return NULL; }
void* _os_log_preferences_load_sysprefs(void) { _os_log_stub_null("_os_log_preferences_load_sysprefs"); return NULL; }
void* _os_log_preferences_merge(void) { _os_log_stub_null("_os_log_preferences_merge"); return NULL; }
/* INFO_NEEDED: host returns 239 for every log (default/custom/disabled/
 * other) while its log store is unreachable; semantics unknown. */
os_log_type_t os_log_get_type(os_log_t log) { (void)log; _os_log_stub_null("os_log_get_type"); return OS_LOG_TYPE_DEFAULT; }
/* INFO_NEEDED: host traps under (), (log) and variadic-copy-message guesses. */
bool os_log_compare_enablement(void) { _os_log_stub_null("os_log_compare_enablement"); return false; }
char* os_log_copy_decorated_message(void) { _os_log_stub_null("os_log_copy_decorated_message"); return NULL; }
char* os_log_copy_message_string(void) { _os_log_stub_null("os_log_copy_message_string"); return NULL; }
/* INFO_NEEDED: host crashes inside both counters under the () ABI today. */
unsigned long long os_log_errors_count(void) { _os_log_stub_null("os_log_errors_count"); return 0; }
unsigned long long os_log_faults_count(void) { _os_log_stub_null("os_log_faults_count"); return 0; }
void os_log_fault_default_callback(void) { _os_log_stub_null("os_log_fault_default_callback"); }
void os_log_fmt_compose(void) { _os_log_stub_null("os_log_fmt_compose"); }
void os_log_fmt_convert_trace(void) { _os_log_stub_null("os_log_fmt_convert_trace"); }
void os_log_fmt_extract_pubdata(void) { _os_log_stub_null("os_log_fmt_extract_pubdata"); }
/* Host probe: returns NULL for every probed plugin name ("", x, log,
 * os_log, trace, fmt, default, os, system). */
void* os_log_fmt_get_plugin(const char* name) { (void)name; return NULL; }
void os_log_pack_compose(void) { _os_log_stub_null("os_log_pack_compose"); }
void os_log_pack_send_and_compose(void) { _os_log_stub_null("os_log_pack_send_and_compose"); }
void os_log_set_client_type(void) { _os_log_stub_null("os_log_set_client_type"); }
void os_log_set_enabled(void) { _os_log_stub_null("os_log_set_enabled"); }
void os_log_set_fault_callback(void) { _os_log_stub_null("os_log_set_fault_callback"); }
void os_log_set_hook(void) { _os_log_stub_null("os_log_set_hook"); }
void os_log_set_hook_with_params(void) { _os_log_stub_null("os_log_set_hook_with_params"); }
void os_log_set_test_callback(void) { _os_log_stub_null("os_log_set_test_callback"); }
bool os_log_shim_legacy_logging_enabled(void) { _os_log_stub_null("os_log_shim_legacy_logging_enabled"); return false; }
void os_log_shim_to_stdout(void) { _os_log_stub_null("os_log_shim_to_stdout"); }
void os_log_shim_with_CFString(void) { _os_log_stub_null("os_log_shim_with_CFString"); }
void os_log_shim_with_CFString_4NSLog(void) { _os_log_stub_null("os_log_shim_with_CFString_4NSLog"); }
void os_metric_dimensions_add(void) { _os_log_stub_null("os_metric_dimensions_add"); }
void* os_metric_dimensions_create(void) { _os_log_stub_null("os_metric_dimensions_create"); return NULL; }
void* os_metric_group_create(void) { _os_log_stub_null("os_metric_group_create"); return NULL; }
void os_set_logging_unreliable_for_current_thread(void) { _os_log_stub_null("os_set_logging_unreliable_for_current_thread"); }
void* os_state_add_handler(void) { _os_log_stub_null("os_state_add_handler"); return NULL; }
void os_state_remove_handler(void) { _os_log_stub_null("os_state_remove_handler"); }
void* _os_state_request_for_pidlist(void) { _os_log_stub_null("_os_state_request_for_pidlist"); return NULL; }
void* _os_metric_double_create_impl(void) { _os_log_stub_null("_os_metric_double_create_impl"); return NULL; }
void _os_metric_double_op_impl(void) { _os_log_stub_null("_os_metric_double_op_impl"); }
void* _os_metric_int64_create_impl(void) { _os_log_stub_null("_os_metric_int64_create_impl"); return NULL; }
void _os_metric_int64_op_impl(void) { _os_log_stub_null("_os_metric_int64_op_impl"); }
void* _os_metric_label_create_impl(void) { _os_log_stub_null("_os_metric_label_create_impl"); return NULL; }
void* _os_metric_label_create_v(void) { _os_log_stub_null("_os_metric_label_create_v"); return NULL; }
void _os_metric_reset_impl(void) { _os_log_stub_null("_os_metric_reset_impl"); }
void _os_metric_set_scale_impl(void) { _os_log_stub_null("_os_metric_set_scale_impl"); }
void _os_metric_set_unit_impl(void) { _os_log_stub_null("_os_metric_set_unit_impl"); }
void* _os_metric_uint64_create_impl(void) { _os_log_stub_null("_os_metric_uint64_create_impl"); return NULL; }
void _os_metric_uint64_op_impl(void) { _os_log_stub_null("_os_metric_uint64_op_impl"); }
/* Backtrace objects: host-verified signatures are create_from_current(),
 * create_from_pcs(pcs,len), get_length(bt), copy_description(bt) and
 * destroy(bt) (host probe: current is nonnull with len>0, pcs(3) len==3).
 * get_frames/create_from_return_address/create_from_buffer signatures
 * trap on the host under every guessed ABI: INFO_NEEDED, kept logged. */
extern int backtrace(void **buffer, int size);

struct eden_bt {
    unsigned long len;
    void *frames[32];
};

static void *
eden_bt_new(void **frames, unsigned long len)
{
    struct eden_bt *bt = calloc(1, sizeof(*bt));
    if (!bt)
        return NULL;
    if (len > 32)
        len = 32;
    bt->len = len;
    for (unsigned long i = 0; i < len; i++)
        bt->frames[i] = frames[i];
    return bt;
}

void *
os_log_backtrace_create_from_current(void)
{
    void *buf[32];
    int n = backtrace(buf, 32);
    if (n < 0)
        n = 0;
    return eden_bt_new(buf, (unsigned long)n);
}

void *
os_log_backtrace_create_from_pcs(void **pcs, unsigned long len)
{
    if (!pcs && len)
        return NULL;
    return eden_bt_new(pcs, len);
}

void os_log_backtrace_destroy(void *bt)
{
    free(bt);
}

unsigned long
os_log_backtrace_get_length(void *bt)
{
    return bt ? ((struct eden_bt *)bt)->len : 0;
}

/* Host probe: one "<image-uuid> +0x<offset>\n" line per frame; a pc in no
 * image prints the zero uuid and +0x0. */
static void
bt_format_frame(char *out, size_t outsz, void *pc)
{
    Dl_info info;
    const char *uuid = "00000000-0000-0000-0000-000000000000";
    char uuidbuf[37];
    unsigned long long off = 0;

    if (dladdr(pc, &info) && info.dli_fbase) {
        const struct mach_header_64 *mh = info.dli_fbase;
        const uint8_t *p = (const uint8_t *)(mh + 1);
        off = (unsigned long long)((uintptr_t)pc -
            (uintptr_t)info.dli_fbase);
        for (uint32_t i = 0; i < mh->ncmds; i++) {
            const struct load_command *lc =
                (const struct load_command *)p;
            if (!lc->cmdsize)
                break;
            if (lc->cmd == LC_UUID) {
                const struct uuid_command *u =
                    (const struct uuid_command *)lc;
                snprintf(uuidbuf, sizeof(uuidbuf),
                    "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-"
                    "%02x%02x%02x%02x%02x%02x",
                    u->uuid[0], u->uuid[1], u->uuid[2], u->uuid[3],
                    u->uuid[4], u->uuid[5], u->uuid[6], u->uuid[7],
                    u->uuid[8], u->uuid[9], u->uuid[10], u->uuid[11],
                    u->uuid[12], u->uuid[13], u->uuid[14], u->uuid[15]);
                uuid = uuidbuf;
                break;
            }
            p += lc->cmdsize;
        }
    }
    snprintf(out, outsz, "%s +0x%llx\n", uuid, off);
}

char *
os_log_backtrace_copy_description(void *bt)
{
    struct eden_bt *b = bt;
    if (!b)
        return NULL;
    char *out = malloc(b->len * 48 + 64);
    if (!out)
        return NULL;
    size_t used = 0;
    out[0] = '\0';
    for (unsigned long i = 0; i < b->len; i++) {
        bt_format_frame(out + used, b->len * 48 + 64 - used,
            b->frames[i]);
        used += strlen(out + used);
    }
    return out;
}

void* os_log_backtrace_create_from_buffer(void) { _os_log_stub_null("os_log_backtrace_create_from_buffer"); return NULL; }
void* os_log_backtrace_create_from_return_address(void) { _os_log_stub_null("os_log_backtrace_create_from_return_address"); return NULL; }
void* os_log_backtrace_get_frames(void) { _os_log_stub_null("os_log_backtrace_get_frames"); return NULL; }
void* os_log_backtrace_copy_serialized_buffer(void) { _os_log_stub_null("os_log_backtrace_copy_serialized_buffer"); return NULL; }
void os_log_backtrace_print_to_blob(void) { _os_log_stub_null("os_log_backtrace_print_to_blob"); }
void os_log_backtrace_serialize_to_blob(void) { _os_log_stub_null("os_log_backtrace_serialize_to_blob"); }

/* os_trace_* (SDK: os/trace.h): host probe with tracing off is a faithful
 * no-op surface: debug disabled, info enabled, mode 256, set_mode has no
 * observable effect.  os_trace_get_type traps on the host under the
 * no-arg ABI: INFO_NEEDED (kept in trace_stubs.c, logged). */
bool os_trace_debug_enabled(void) { return (os_trace_get_mode() & 2) != 0; }
bool os_trace_info_enabled(void) { return true; }

