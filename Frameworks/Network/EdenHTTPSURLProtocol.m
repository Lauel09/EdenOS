/* SPDX-License-Identifier: MPL-2.0 */
#include "nw_internal.h"
#include <objc/runtime.h>
#include <objc/message.h>
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>

/* Runtime-registered NSURLProtocol subclass for HTTPS (TLS 1.2/1.3 + SecTrust).
 * Uses ObjC runtime only so Network.framework has zero link dependency on Foundation. */

typedef struct eden_https_runloop_entry {
    CFRunLoopRef cf_rl;
    CFStringRef cf_mode;
    CFRunLoopSourceRef source;
    struct eden_https_runloop_entry *next;
} eden_https_runloop_entry_t;

typedef struct eden_https_state {
    _Atomic int refcount;
    pthread_mutex_t lock;
    bool cancelled;
    eden_https_runloop_entry_t *entries;
} eden_https_state_t;

static Ivar s_eden_state_ivar = NULL;
static pthread_mutex_t s_state_init_lock = PTHREAD_MUTEX_INITIALIZER;

static id _msg0(id o, const char *s) {
    return ((id(*)(id, SEL))objc_msgSend)(o, sel_registerName(s));
}
static id _msg1(id o, const char *s, id a1) {
    return ((id(*)(id, SEL, id))objc_msgSend)(o, sel_registerName(s), a1);
}
static id _msg2(id o, const char *s, id a1, id a2) {
    return ((id(*)(id, SEL, id, id))objc_msgSend)(o, sel_registerName(s), a1, a2);
}
static const char *_utf8(id nsstr) {
    if (!nsstr) return NULL;
    return ((const char *(*)(id, SEL))objc_msgSend)(nsstr, sel_registerName("UTF8String"));
}
static id _nsstr(const char *cstr) {
    if (!cstr) return nil;
    Class cls = objc_getClass("NSString");
    if (!cls) return nil;
    return ((id(*)(Class, SEL, const char *))objc_msgSend)(cls, sel_registerName("stringWithUTF8String:"), cstr);
}

static void _eden_entry_destroy(eden_https_runloop_entry_t *e) {
    if (!e) return;
    if (e->cf_rl && e->source && e->cf_mode) {
        CFRunLoopRemoveSource(e->cf_rl, e->source, e->cf_mode);
        CFRunLoopWakeUp(e->cf_rl);
    }
    if (e->source) {
        CFRunLoopSourceInvalidate(e->source);
        CFRelease(e->source);
    }
    if (e->cf_mode) CFRelease(e->cf_mode);
    if (e->cf_rl) CFRelease(e->cf_rl);
    free(e);
}

static void _eden_state_clear_entries_locked(eden_https_state_t *st) {
    eden_https_runloop_entry_t *cur = st->entries;
    st->entries = NULL;
    while (cur) {
        eden_https_runloop_entry_t *next = cur->next;
        _eden_entry_destroy(cur);
        cur = next;
    }
}

static eden_https_state_t *_eden_state_retain(eden_https_state_t *st) {
    if (st) {
        atomic_fetch_add_explicit(&st->refcount, 1, memory_order_relaxed);
    }
    return st;
}

static void _eden_state_release(eden_https_state_t *st) {
    if (!st) return;
    if (atomic_fetch_sub_explicit(&st->refcount, 1, memory_order_acq_rel) == 1) {
        pthread_mutex_lock(&st->lock);
        _eden_state_clear_entries_locked(st);
        pthread_mutex_unlock(&st->lock);
        pthread_mutex_destroy(&st->lock);
        free(st);
    }
}

static eden_https_state_t **_eden_state_slot(id self) {
    if (!self || !s_eden_state_ivar) return NULL;
    ptrdiff_t off = ivar_getOffset(s_eden_state_ivar);
    return (eden_https_state_t **)((char *)self + off);
}

static eden_https_state_t *_eden_state_get(id self, bool create) {
    eden_https_state_t **slot = _eden_state_slot(self);
    if (!slot) return NULL;
    pthread_mutex_lock(&s_state_init_lock);
    eden_https_state_t *st = *slot;
    if (!st && create) {
        st = (eden_https_state_t *)calloc(1, sizeof(*st));
        if (st) {
            atomic_init(&st->refcount, 1);
            pthread_mutex_init(&st->lock, NULL);
            *slot = st;
        }
    }
    if (st) {
        _eden_state_retain(st);
    }
    pthread_mutex_unlock(&s_state_init_lock);
    return st;
}

static bool _eden_state_is_cancelled(eden_https_state_t *st) {
    if (!st) return true;
    pthread_mutex_lock(&st->lock);
    bool c = st->cancelled;
    pthread_mutex_unlock(&st->lock);
    return c;
}

static CFStringRef _eden_cf_mode_from_nsstring(id mode) {
    const char *mstr = _utf8(mode);
    if (!mstr || mstr[0] == '\0' ||
        strcmp(mstr, "kCFRunLoopDefaultMode") == 0 ||
        strcmp(mstr, "NSDefaultRunLoopMode") == 0) {
        return (CFStringRef)CFRetain(kCFRunLoopDefaultMode);
    }
    if (strcmp(mstr, "kCFRunLoopCommonModes") == 0 ||
        strcmp(mstr, "NSRunLoopCommonModes") == 0) {
        return (CFStringRef)CFRetain(kCFRunLoopCommonModes);
    }
    CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, mstr, kCFStringEncodingUTF8);
    return s ? s : (CFStringRef)CFRetain(kCFRunLoopDefaultMode);
}

static void _eden_state_add_runloop_locked(eden_https_state_t *st, CFRunLoopRef cf_rl, CFStringRef cf_mode) {
    if (!st || !cf_rl || !cf_mode || st->cancelled) return;
    for (eden_https_runloop_entry_t *e = st->entries; e; e = e->next) {
        if (e->cf_rl == cf_rl && CFEqual(e->cf_mode, cf_mode)) {
            return;
        }
    }
    eden_https_runloop_entry_t *entry = (eden_https_runloop_entry_t *)calloc(1, sizeof(*entry));
    if (!entry) return;
    CFRunLoopSourceContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    CFRunLoopSourceRef src = CFRunLoopSourceCreate(kCFAllocatorDefault, 0, &ctx);
    entry->cf_rl = (CFRunLoopRef)CFRetain(cf_rl);
    entry->cf_mode = (CFStringRef)CFRetain(cf_mode);
    entry->source = src;
    if (src) {
        CFRunLoopAddSource(cf_rl, src, cf_mode);
    }
    entry->next = st->entries;
    st->entries = entry;
}

static BOOL _eden_https_canInit(id self, SEL _cmd, id request) {
    (void)self; (void)_cmd;
    if (!request) return NO;
    id url = _msg0(request, "URL");
    id scheme = url ? _msg0(url, "scheme") : nil;
    const char *sc = _utf8(scheme);
    return (sc && strcasecmp(sc, "https") == 0) ? YES : NO;
}

static id _eden_https_canonical(id self, SEL _cmd, id request) {
    (void)self; (void)_cmd;
    return request;
}

static id _build_headers_dict(const char *raw_headers) {
    Class dictCls = objc_getClass("NSMutableDictionary");
    if (!dictCls) return nil;
    id dict = _msg0((id)dictCls, "dictionary");
    if (!raw_headers || !dict) return dict;
    const char *p = strstr(raw_headers, "\r\n");
    if (!p) return dict;
    p += 2;
    while (*p) {
        const char *eol = strstr(p, "\r\n");
        size_t llen = eol ? (size_t)(eol - p) : strlen(p);
        if (llen == 0) break;
        const char *colon = memchr(p, ':', llen);
        if (colon) {
            char *k = strndup(p, (size_t)(colon - p));
            const char *vs = colon + 1;
            while (vs < p + llen && (*vs == ' ' || *vs == '\t')) vs++;
            char *v = strndup(vs, (size_t)((p + llen) - vs));
            if (k && v) {
                id nsk = _nsstr(k);
                id nsv = _nsstr(v);
                if (nsk && nsv) _msg2(dict, "setObject:forKey:", nsv, nsk);
            }
            free(k);
            free(v);
        }
        if (!eol) break;
        p = eol + 2;
    }
    return dict;
}


static int _eden_header_name_is_system(const char *name) {
    return strcasecmp(name, "Host") == 0 ||
           strcasecmp(name, "Content-Length") == 0 ||
           strcasecmp(name, "Connection") == 0 ||
           strcasecmp(name, "Transfer-Encoding") == 0;
}

static int _eden_header_has_line_break(const char *s) {
    return s && (strchr(s, '\r') != NULL || strchr(s, '\n') != NULL);
}

static void _eden_header_append(char **buf, size_t *len, size_t *cap,
                                const char *name, const char *value) {
    size_t nl = strlen(name), vl = strlen(value);
    size_t need = *len + nl + 2 + vl + 2 + 1;
    if (need > *cap) {
        size_t ncap = *cap ? *cap : 512;
        while (ncap < need) ncap *= 2;
        char *nb = (char *)realloc(*buf, ncap);
        if (!nb) return;
        *buf = nb;
        *cap = ncap;
    }
    char *p = *buf + *len;
    memcpy(p, name, nl);
    p += nl;
    *p++ = ':';
    *p++ = ' ';
    if (vl) memcpy(p, value, vl);
    p += vl;
    *p++ = '\r';
    *p++ = '\n';
    *p = '\0';
    *len = (size_t)(p - *buf);
}

static int _eden_parse_content_length(const char *s, uint64_t *out) {
    if (!s || !out) return 0;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return 0;
    uint64_t v = 0;
    for (; *s; s++) {
        if (*s < '0' || *s > '9') return 0;
        unsigned d = (unsigned)(*s - '0');
        if (v > (~0ULL - d) / 10ULL) return 0;
        v = v * 10ULL + d;
    }
    *out = v;
    return 1;
}

static char *_eden_build_extra_headers(id request, id url,
                                       uint64_t *contentLengthOut, int *hasContentLengthOut) {
    char *out = NULL;
    size_t len = 0, cap = 0;
    int saw_cookie = 0;
    if (contentLengthOut) *contentLengthOut = 0;
    if (hasContentLengthOut) *hasContentLengthOut = 0;

    id headers = request ? _msg0(request, "allHTTPHeaderFields") : nil;
    if (headers) {
        id keys = _msg0(headers, "allKeys");
        unsigned long count = keys
            ? ((unsigned long(*)(id, SEL))objc_msgSend)(keys, sel_registerName("count"))
            : 0;
        for (unsigned long i = 0; i < count; i++) {
            id k = ((id(*)(id, SEL, unsigned long))objc_msgSend)(
                keys, sel_registerName("objectAtIndex:"), i);
            id v = k ? _msg1(headers, "objectForKey:", k) : nil;
            const char *ks = _utf8(k);
            const char *vs = _utf8(v);
            if (!vs && v) {
                id desc = _msg0(v, "description");
                vs = _utf8(desc);
            }
            if (!ks || !ks[0] || !vs) continue;
            if (_eden_header_has_line_break(ks) || _eden_header_has_line_break(vs)) continue;
            if (strcasecmp(ks, "Content-Length") == 0) {
                uint64_t cl = 0;
                if (_eden_parse_content_length(vs, &cl)) {
                    if (contentLengthOut) *contentLengthOut = cl;
                    if (hasContentLengthOut) *hasContentLengthOut = 1;
                }
                continue;
            }
            if (_eden_header_name_is_system(ks)) continue;
            if (strcasecmp(ks, "Cookie") == 0) saw_cookie = 1;
            _eden_header_append(&out, &len, &cap, ks, vs);
        }
    }

    if (!saw_cookie && request && url) {
        BOOL handle_cookies = ((BOOL(*)(id, SEL))objc_msgSend)(
            request, sel_registerName("HTTPShouldHandleCookies"));
        if (handle_cookies) {
            Class storage_cls = objc_getClass("NSHTTPCookieStorage");
            Class cookie_cls = objc_getClass("NSHTTPCookie");
            id storage = storage_cls ? _msg0((id)storage_cls, "sharedHTTPCookieStorage") : nil;
            id cookies = storage ? _msg1(storage, "cookiesForURL:", url) : nil;
            id fields = (cookie_cls && cookies)
                ? _msg1((id)cookie_cls, "requestHeaderFieldsWithCookies:", cookies)
                : nil;
            id cookie_key = _nsstr("Cookie");
            id cookie_val = fields && cookie_key ? _msg1(fields, "objectForKey:", cookie_key) : nil;
            const char *cv = _utf8(cookie_val);
            if (cv && cv[0] && !_eden_header_has_line_break(cv)) {
                _eden_header_append(&out, &len, &cap, "Cookie", cv);
            }
        }
    }
    return out;
}


static int _eden_stream_read_body(void *ctx, uint8_t *buf, size_t max_len, size_t *out_len) {
    id stream = (id)ctx;
    long n;
    @autoreleasepool {
        n = ((long(*)(id, SEL, uint8_t *, unsigned long))objc_msgSend)(
            stream, sel_registerName("read:maxLength:"), buf, (unsigned long)max_len);
    }
    if (n < 0) {
        *out_len = 0;
        return -1;
    }
    *out_len = (size_t)n;
    return 0;
}

static void _eden_https_startLoading(id self, SEL _cmd) {
    (void)_cmd;
    id request = _msg0(self, "request");
    id client = _msg0(self, "client");
    if (!request || !client) return;

    eden_https_state_t *st = _eden_state_get(self, true);
    if (!st) return;

    pthread_mutex_lock(&st->lock);
    if (st->cancelled) {
        pthread_mutex_unlock(&st->lock);
        _eden_state_release(st);
        return;
    }
    if (!st->entries) {
        CFRunLoopRef cur_rl = CFRunLoopGetCurrent();
        if (cur_rl) {
            _eden_state_add_runloop_locked(st, cur_rl, kCFRunLoopDefaultMode);
        }
    }
    pthread_mutex_unlock(&st->lock);

    id url = _msg0(request, "URL");
    const char *host_c = _utf8(url ? _msg0(url, "host") : nil);
    id port_num = url ? _msg0(url, "port") : nil;
    uint16_t port = port_num ? (uint16_t)((long(*)(id, SEL))objc_msgSend)(port_num, sel_registerName("integerValue")) : 443;
    const char *path_c = _utf8(url ? _msg0(url, "path") : nil);
    const char *query_c = _utf8(url ? _msg0(url, "query") : nil);
    const char *method_c = _utf8(_msg0(request, "HTTPMethod"));
    double timeout = ((double(*)(id, SEL))objc_msgSend)(request, sel_registerName("timeoutInterval"));
    if (timeout <= 0.0) timeout = 30.0;

    char *full_path = NULL;
    if (path_c && path_c[0]) {
        if (query_c && query_c[0]) {
            size_t n = strlen(path_c) + strlen(query_c) + 2;
            full_path = malloc(n);
            if (full_path) snprintf(full_path, n, "%s?%s", path_c, query_c);
        } else {
            full_path = strdup(path_c);
        }
    } else {
        full_path = strdup("/");
    }

    char *host_copy = host_c ? strdup(host_c) : strdup("");
    char *method_copy = (method_c && method_c[0]) ? strdup(method_c) : strdup("GET");
    uint64_t app_content_length = 0;
    int has_app_content_length = 0;
    char *extra_headers = _eden_build_extra_headers(request, url, &app_content_length,
                                                    &has_app_content_length);

    id bodyData = _msg0(request, "HTTPBody");
    __block uint8_t *body_copy = NULL;
    __block size_t body_len = 0;
    if (bodyData) {
        body_len = ((size_t(*)(id, SEL))objc_msgSend)(bodyData, sel_registerName("length"));
        const void *bptr = ((const void *(*)(id, SEL))objc_msgSend)(bodyData, sel_registerName("bytes"));
        if (body_len > 0 && bptr) {
            body_copy = malloc(body_len);
            if (body_copy) memcpy(body_copy, bptr, body_len);
        }
    }
    id bodyStream = bodyData ? nil : _msg0(request, "HTTPBodyStream");
    if (bodyStream) _msg0(bodyStream, "retain");

    /* Retain self, client & url across background fetch and runloop delivery. */
    _msg0(self, "retain");
    _msg0(client, "retain");
    if (url) _msg0(url, "retain");

    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        @autoreleasepool {
            if (_eden_state_is_cancelled(st)) {
                free(host_copy);
                free(method_copy);
                free(full_path);
                free(body_copy);
                free(extra_headers);
                if (bodyStream) _msg0(bodyStream, "release");
                if (url) _msg0(url, "release");
                _msg0(client, "release");
                _msg0(self, "release");
                _eden_state_release(st);
                return;
            }

            eden_https_result_t *res = (eden_https_result_t *)calloc(1, sizeof(*res));
            int rc = -1;
            if (res) {
                if (bodyStream) {
                    _msg0(bodyStream, "open");
                    rc = _eden_https_perform_stream(
                        method_copy, host_copy, port, full_path, extra_headers,
                        _eden_stream_read_body, (void *)bodyStream,
                        has_app_content_length != 0, app_content_length,
                        true, timeout, res);
                    _msg0(bodyStream, "close");
                    _msg0(bodyStream, "release");
                } else {
                    rc = _eden_https_perform(method_copy, host_copy, port, full_path, extra_headers,
                                             body_copy, body_len, true, timeout, res);
                }
            } else if (bodyStream) {
                _msg0(bodyStream, "release");
            }
            free(host_copy);
            free(method_copy);
            free(full_path);
            free(body_copy);
            free(extra_headers);

            CFRunLoopRef target_rl = NULL;
            CFMutableArrayRef cf_modes = NULL;
            pthread_mutex_lock(&st->lock);
            if (st->cancelled) {
                pthread_mutex_unlock(&st->lock);
                if (res) {
                    _eden_https_result_free(res);
                    free(res);
                }
                if (url) _msg0(url, "release");
                _msg0(client, "release");
                _msg0(self, "release");
                _eden_state_release(st);
                return;
            }
            if (st->entries && st->entries->cf_rl) {
                target_rl = (CFRunLoopRef)CFRetain(st->entries->cf_rl);
                cf_modes = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
                for (eden_https_runloop_entry_t *e = st->entries; e; e = e->next) {
                    if (e->cf_rl == target_rl && e->cf_mode && cf_modes) {
                        CFArrayAppendValue(cf_modes, e->cf_mode);
                    }
                }
            }
            pthread_mutex_unlock(&st->lock);

            if (!target_rl) {
                CFRunLoopRef main_rl = CFRunLoopGetMain();
                if (main_rl) {
                    target_rl = (CFRunLoopRef)CFRetain(main_rl);
                }
            }

            if (!target_rl) {
                if (cf_modes) CFRelease(cf_modes);
                if (res) {
                    _eden_https_result_free(res);
                    free(res);
                }
                if (url) _msg0(url, "release");
                _msg0(client, "release");
                _msg0(self, "release");
                _eden_state_release(st);
                return;
            }

            CFTypeRef mode_arg = kCFRunLoopCommonModes;
            if (cf_modes && CFArrayGetCount(cf_modes) == 1) {
                mode_arg = CFArrayGetValueAtIndex(cf_modes, 0);
            } else if (cf_modes && CFArrayGetCount(cf_modes) > 1) {
                mode_arg = cf_modes;
            }

            CFRunLoopPerformBlock(target_rl, mode_arg, ^{
                @autoreleasepool {
                    if (!_eden_state_is_cancelled(st)) {
                        if (rc != 0 || !res) {
                            long err_code = -1200; /* NSURLErrorSecureConnectionFailed */
                            if (res && res->url_error != 0) {
                                err_code = (long)res->url_error;
                            } else if (res && res->tls_osstatus != 0) {
                                err_code = (long)_eden_sec_status_to_nsurl_error(res->tls_osstatus);
                            } else if (res && res->dns_err != 0) {
                                err_code = -1003; /* NSURLErrorCannotFindHost */
                            } else if (res && res->posix_errno == ETIMEDOUT) {
                                err_code = -1001; /* NSURLErrorTimedOut */
                            } else if (res && res->posix_errno != 0) {
                                err_code = -1004; /* NSURLErrorCannotConnectToHost */
                            }
                            Class errCls = objc_getClass("NSError");
                            id dom = _nsstr("NSURLErrorDomain");
                            id nserr = errCls ? ((id(*)(Class, SEL, id, long, id))objc_msgSend)(
                                errCls, sel_registerName("errorWithDomain:code:userInfo:"), dom, err_code, nil) : nil;
                            if (!_eden_state_is_cancelled(st)) {
                                ((void(*)(id, SEL, id, id))objc_msgSend)(
                                    client, sel_registerName("URLProtocol:didFailWithError:"), self, nserr);
                            }
                        } else {
                            id headers = _build_headers_dict(res->raw_headers);
                            Class respCls = objc_getClass("NSHTTPURLResponse");
                            id resp = nil;
                            if (respCls) {
                                id allocd = _msg0((id)respCls, "alloc");
                                id verStr = _nsstr("HTTP/1.1");
                                if (class_respondsToSelector(respCls, sel_registerName("initWithURL:statusCode:HTTPVersion:headerFields:"))) {
                                    resp = ((id(*)(id, SEL, id, long, id, id))objc_msgSend)(
                                        allocd, sel_registerName("initWithURL:statusCode:HTTPVersion:headerFields:"),
                                        url, (long)res->status_code, verStr, headers);
                                } else {
                                    resp = ((id(*)(id, SEL, id, long, id))objc_msgSend)(
                                        allocd, sel_registerName("initWithURL:statusCode:headers:"),
                                        url, (long)res->status_code, headers);
                                }
                            }
                            if (resp && !_eden_state_is_cancelled(st)) {
                                ((void(*)(id, SEL, id, id, long))objc_msgSend)(
                                    client, sel_registerName("URLProtocol:didReceiveResponse:cacheStoragePolicy:"),
                                    self, resp, 2L /* NSURLCacheStorageNotAllowed */);
                            }
                            if (res->body && res->body_len > 0 && !_eden_state_is_cancelled(st)) {
                                Class dataCls = objc_getClass("NSData");
                                id nsdata = dataCls ? ((id(*)(Class, SEL, const void *, size_t))objc_msgSend)(
                                    dataCls, sel_registerName("dataWithBytes:length:"), res->body, res->body_len) : nil;
                                if (nsdata && !_eden_state_is_cancelled(st)) {
                                    ((void(*)(id, SEL, id, id))objc_msgSend)(
                                        client, sel_registerName("URLProtocol:didLoadData:"), self, nsdata);
                                }
                            }
                            if (!_eden_state_is_cancelled(st)) {
                                ((void(*)(id, SEL, id))objc_msgSend)(
                                    client, sel_registerName("URLProtocolDidFinishLoading:"), self);
                            }
                            if (resp) _msg0(resp, "release");
                        }
                    }

                    pthread_mutex_lock(&st->lock);
                    _eden_state_clear_entries_locked(st);
                    pthread_mutex_unlock(&st->lock);

                    if (res) {
                        _eden_https_result_free(res);
                        free(res);
                    }
                    if (url) _msg0(url, "release");
                    _msg0(client, "release");
                    _msg0(self, "release");
                    _eden_state_release(st);
                }
            });
            CFRunLoopWakeUp(target_rl);

            if (cf_modes) CFRelease(cf_modes);
            CFRelease(target_rl);
        }
    });
}

static void _eden_https_stopLoading(id self, SEL _cmd) {
    (void)_cmd;
    eden_https_state_t *st = _eden_state_get(self, true);
    if (!st) return;
    pthread_mutex_lock(&st->lock);
    st->cancelled = true;
    _eden_state_clear_entries_locked(st);
    pthread_mutex_unlock(&st->lock);
    _eden_state_release(st);
}

static void _eden_https_scheduleInRunLoop(id self, SEL _cmd, id runLoop, id mode) {
    (void)_cmd;
    if (!runLoop) return;
    eden_https_state_t *st = _eden_state_get(self, true);
    if (!st) return;
    CFRunLoopRef cf_rl = ((CFRunLoopRef(*)(id, SEL))objc_msgSend)(runLoop, sel_registerName("getCFRunLoop"));
    if (!cf_rl) cf_rl = CFRunLoopGetCurrent();
    CFStringRef cf_mode = _eden_cf_mode_from_nsstring(mode);
    if (cf_rl && cf_mode) {
        pthread_mutex_lock(&st->lock);
        _eden_state_add_runloop_locked(st, cf_rl, cf_mode);
        pthread_mutex_unlock(&st->lock);
    }
    if (cf_mode) CFRelease(cf_mode);
    _eden_state_release(st);
}

static void _eden_https_unscheduleFromRunLoop(id self, SEL _cmd, id runLoop, id mode) {
    (void)_cmd;
    if (!runLoop) return;
    eden_https_state_t *st = _eden_state_get(self, false);
    if (!st) return;
    CFRunLoopRef cf_rl = ((CFRunLoopRef(*)(id, SEL))objc_msgSend)(runLoop, sel_registerName("getCFRunLoop"));
    CFStringRef cf_mode = _eden_cf_mode_from_nsstring(mode);
    if (cf_rl && cf_mode) {
        pthread_mutex_lock(&st->lock);
        eden_https_runloop_entry_t **pp = &st->entries;
        while (*pp) {
            eden_https_runloop_entry_t *e = *pp;
            if (e->cf_rl == cf_rl && CFEqual(e->cf_mode, cf_mode)) {
                *pp = e->next;
                _eden_entry_destroy(e);
                break;
            }
            pp = &e->next;
        }
        pthread_mutex_unlock(&st->lock);
    }
    if (cf_mode) CFRelease(cf_mode);
    _eden_state_release(st);
}

static void _eden_https_dealloc(id self, SEL _cmd) {
    eden_https_state_t **slot = _eden_state_slot(self);
    eden_https_state_t *st = NULL;
    if (slot) {
        pthread_mutex_lock(&s_state_init_lock);
        st = *slot;
        *slot = NULL;
        pthread_mutex_unlock(&s_state_init_lock);
    }
    if (st) {
        _eden_state_release(st);
    }
    struct objc_super sup = { self, class_getSuperclass(object_getClass(self)) };
    ((void(*)(struct objc_super *, SEL))objc_msgSendSuper)(&sup, _cmd);
}

__attribute__((constructor))
static void _eden_register_https_url_protocol(void) {
    if (objc_getClass("EdenHTTPSURLProtocol") != Nil) return;
    Class base = objc_getClass("NSURLProtocol");
    if (base == Nil) return;
    Class cls = objc_allocateClassPair(base, "EdenHTTPSURLProtocol", 0);
    if (cls == Nil) return;
    uint8_t ptr_align = (sizeof(void *) >= 8) ? 3 : 2;
    class_addIvar(cls, "_edenState", sizeof(void *), ptr_align, "^v");
    Class meta = object_getClass((id)cls);
    class_addMethod(meta, sel_registerName("canInitWithRequest:"), (IMP)_eden_https_canInit, "c@:@");
    class_addMethod(meta, sel_registerName("canonicalRequestForRequest:"), (IMP)_eden_https_canonical, "@@:@");
    class_addMethod(cls, sel_registerName("startLoading"), (IMP)_eden_https_startLoading, "v@:");
    class_addMethod(cls, sel_registerName("stopLoading"), (IMP)_eden_https_stopLoading, "v@:");
    class_addMethod(cls, sel_registerName("scheduleInRunLoop:forMode:"), (IMP)_eden_https_scheduleInRunLoop, "v@:@@");
    class_addMethod(cls, sel_registerName("unscheduleFromRunLoop:forMode:"), (IMP)_eden_https_unscheduleFromRunLoop, "v@:@@");
    class_addMethod(cls, sel_registerName("dealloc"), (IMP)_eden_https_dealloc, "v@:");
    objc_registerClassPair(cls);
    s_eden_state_ivar = class_getInstanceVariable(cls, "_edenState");
    ((BOOL(*)(Class, SEL, Class))objc_msgSend)(base, sel_registerName("registerClass:"), cls);
}
