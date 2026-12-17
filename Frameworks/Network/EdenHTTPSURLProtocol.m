/* SPDX-License-Identifier: MPL-2.0 */
#include "nw_internal.h"
#include <objc/runtime.h>
#include <objc/message.h>
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>

/* Runtime-registered NSURLProtocol subclass for HTTPS (TLS 1.2/1.3 + SecTrust).
 * Uses ObjC runtime only so Network.framework has zero link dependency on Foundation. */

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

static void _eden_https_startLoading(id self, SEL _cmd) {
    (void)_cmd;
    id request = _msg0(self, "request");
    id client = _msg0(self, "client");
    if (!request || !client) return;

    id url = _msg0(request, "URL");
    const char *host_c = _utf8(url ? _msg0(url, "host") : nil);
    id port_num = url ? _msg0(url, "port") : nil;
    uint16_t port = port_num ? (uint16_t)((long(*)(id, SEL))objc_msgSend)(port_num, sel_registerName("integerValue")) : 443;
    const char *path_c = _utf8(url ? _msg0(url, "path") : nil);
    const char *query_c = _utf8(url ? _msg0(url, "query") : nil);
    const char *method_c = _utf8(_msg0(request, "HTTPMethod"));
    double timeout = ((double(*)(id, SEL))objc_msgSend)(request, sel_registerName("timeoutInterval"));
    if (timeout <= 0.0 || timeout > 120.0) timeout = 30.0;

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

    id bodyData = _msg0(request, "HTTPBody");
    uint8_t *body_copy = NULL;
    size_t body_len = 0;
    if (bodyData) {
        body_len = ((size_t(*)(id, SEL))objc_msgSend)(bodyData, sel_registerName("length"));
        const void *bptr = ((const void *(*)(id, SEL))objc_msgSend)(bodyData, sel_registerName("bytes"));
        if (body_len > 0 && bptr) {
            body_copy = malloc(body_len);
            if (body_copy) memcpy(body_copy, bptr, body_len);
        }
    }

    /* Retain self & client across background fetch */
    _msg0(self, "retain");
    _msg0(url, "retain");

    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        eden_https_result_t res;
        int rc = _eden_https_perform(method_copy, host_copy, port, full_path, NULL,
                                     body_copy, body_len, true, timeout, &res);
        free(host_copy);
        free(method_copy);
        free(full_path);
        free(body_copy);

        id cli = _msg0(self, "client");
        if (rc != 0) {
            long err_code = -1200; /* NSURLErrorSecureConnectionFailed */
            if (res.tls_osstatus != 0) {
                err_code = (long)_eden_sec_status_to_nsurl_error(res.tls_osstatus);
            } else if (res.dns_err != 0) {
                err_code = -1003; /* NSURLErrorCannotFindHost */
            } else if (res.posix_errno == ETIMEDOUT) {
                err_code = -1001; /* NSURLErrorTimedOut */
            } else if (res.posix_errno != 0) {
                err_code = -1004; /* NSURLErrorCannotConnectToHost */
            }
            Class errCls = objc_getClass("NSError");
            id dom = _nsstr("NSURLErrorDomain");
            id nserr = ((id(*)(Class, SEL, id, long, id))objc_msgSend)(
                errCls, sel_registerName("errorWithDomain:code:userInfo:"), dom, err_code, nil);
            if (cli) {
                ((void(*)(id, SEL, id, id))objc_msgSend)(
                    cli, sel_registerName("URLProtocol:didFailWithError:"), self, nserr);
            }
            _eden_https_result_free(&res);
            _msg0(url, "release");
            _msg0(self, "release");
            return;
        }

        id headers = _build_headers_dict(res.raw_headers);
        Class respCls = objc_getClass("NSHTTPURLResponse");
        id resp = nil;
        if (respCls) {
            id allocd = _msg0((id)respCls, "alloc");
            id verStr = _nsstr("HTTP/1.1");
            if (class_respondsToSelector(respCls, sel_registerName("initWithURL:statusCode:HTTPVersion:headerFields:"))) {
                resp = ((id(*)(id, SEL, id, long, id, id))objc_msgSend)(
                    allocd, sel_registerName("initWithURL:statusCode:HTTPVersion:headerFields:"),
                    url, (long)res.status_code, verStr, headers);
            } else {
                resp = ((id(*)(id, SEL, id, long, id))objc_msgSend)(
                    allocd, sel_registerName("initWithURL:statusCode:headers:"),
                    url, (long)res.status_code, headers);
            }
        }
        if (cli && resp) {
            ((void(*)(id, SEL, id, id, long))objc_msgSend)(
                cli, sel_registerName("URLProtocol:didReceiveResponse:cacheStoragePolicy:"),
                self, resp, 2L /* NSURLCacheStorageNotAllowed */);
        }
        if (cli && res.body && res.body_len > 0) {
            Class dataCls = objc_getClass("NSData");
            id nsdata = ((id(*)(Class, SEL, const void *, size_t))objc_msgSend)(
                dataCls, sel_registerName("dataWithBytes:length:"), res.body, res.body_len);
            if (nsdata) {
                ((void(*)(id, SEL, id, id))objc_msgSend)(
                    cli, sel_registerName("URLProtocol:didLoadData:"), self, nsdata);
            }
        }
        if (cli) {
            ((void(*)(id, SEL, id))objc_msgSend)(
                cli, sel_registerName("URLProtocolDidFinishLoading:"), self);
        }
        if (resp) _msg0(resp, "release");
        _eden_https_result_free(&res);
        _msg0(url, "release");
        _msg0(self, "release");
    });
}

static void _eden_https_stopLoading(id self, SEL _cmd) {
    (void)self; (void)_cmd;
}

static void _eden_https_scheduleInRunLoop(id self, SEL _cmd, id runLoop, id mode) {
    (void)self; (void)_cmd; (void)runLoop; (void)mode;
}

static void _eden_https_unscheduleFromRunLoop(id self, SEL _cmd, id runLoop, id mode) {
    (void)self; (void)_cmd; (void)runLoop; (void)mode;
}

__attribute__((constructor))
static void _eden_register_https_url_protocol(void) {
    if (objc_getClass("EdenHTTPSURLProtocol") != Nil) return;
    Class base = objc_getClass("NSURLProtocol");
    if (base == Nil) return;
    Class cls = objc_allocateClassPair(base, "EdenHTTPSURLProtocol", 0);
    if (cls == Nil) return;
    Class meta = object_getClass((id)cls);
    class_addMethod(meta, sel_registerName("canInitWithRequest:"), (IMP)_eden_https_canInit, "c@:@");
    class_addMethod(meta, sel_registerName("canonicalRequestForRequest:"), (IMP)_eden_https_canonical, "@@:@");
    class_addMethod(cls, sel_registerName("startLoading"), (IMP)_eden_https_startLoading, "v@:");
    class_addMethod(cls, sel_registerName("stopLoading"), (IMP)_eden_https_stopLoading, "v@:");
    class_addMethod(cls, sel_registerName("scheduleInRunLoop:forMode:"), (IMP)_eden_https_scheduleInRunLoop, "v@:@@");
    class_addMethod(cls, sel_registerName("unscheduleFromRunLoop:forMode:"), (IMP)_eden_https_unscheduleFromRunLoop, "v@:@@");
    objc_registerClassPair(cls);
    ((BOOL(*)(Class, SEL, Class))objc_msgSend)(base, sel_registerName("registerClass:"), cls);
}
