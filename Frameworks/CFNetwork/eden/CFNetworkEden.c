/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreFoundation/CoreFoundation.h>
#include "CFRuntime.h"
#include "CFStreamAbstract.h"
#include <Security/Security.h>
#include "nw_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <netdb.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <pthread.h>

/* ---- Public CFNetwork constants ---- */

const CFStringRef kCFErrorDomainCFNetwork = CFSTR("kCFErrorDomainCFNetwork");
const CFStringRef kCFHTTPVersion1_0 = CFSTR("HTTP/1.0");
const CFStringRef kCFHTTPVersion1_1 = CFSTR("HTTP/1.1");
const CFStringRef kCFHTTPVersion2_0 = CFSTR("HTTP/2.0");

const CFStringRef kCFStreamPropertyHTTPResponseHeader = CFSTR("kCFStreamPropertyHTTPResponseHeader");
const CFStringRef kCFStreamPropertyHTTPFinalURL = CFSTR("kCFStreamPropertyHTTPFinalURL");
const CFStringRef kCFStreamPropertyHTTPShouldAutoredirect = CFSTR("kCFStreamPropertyHTTPShouldAutoredirect");
const CFStringRef kCFStreamPropertyHTTPAttemptPersistentConnection = CFSTR("kCFStreamPropertyHTTPAttemptPersistentConnection");

const CFStringRef kCFStreamPropertySSLSettings = CFSTR("kCFStreamPropertySSLSettings");
const CFStringRef kCFStreamSSLLevel = CFSTR("kCFStreamSSLLevel");
const CFStringRef kCFStreamSSLPeerName = CFSTR("kCFStreamSSLPeerName");
const CFStringRef kCFStreamSSLValidatesCertificateChain = CFSTR("kCFStreamSSLValidatesCertificateChain");
const CFStringRef kCFStreamPropertySSLPeerTrust = CFSTR("kCFStreamPropertySSLPeerTrust");
const CFStringRef kCFStreamSocketSecurityLevelNegotiatedSSL = CFSTR("kCFStreamSocketSecurityLevelNegotiatedSSL");
const CFStringRef kCFStreamSocketSecurityLevelTLSv1 = CFSTR("kCFStreamSocketSecurityLevelTLSv1");
const CFStringRef kCFStreamSocketSecurityLevelNone = CFSTR("kCFStreamSocketSecurityLevelNone");

const SInt32 kCFStreamErrorDomainHTTP = 4;
const SInt32 kCFStreamErrorDomainNetDB = 12;
const SInt32 kCFStreamErrorDomainSSL = 3;

/* ---- CFHTTPMessage ---- */

typedef struct __CFHTTPMessage {
    CFRuntimeBase base;
    Boolean isRequest;
    CFStringRef version;
    CFStringRef method;
    CFURLRef url;
    CFIndex statusCode;
    CFStringRef statusLine;
    CFMutableDictionaryRef headers;
    CFMutableDataRef body;
    Boolean headerComplete;
} *CFHTTPMessageRef;

static CFTypeID g_http_msg_type_id = 0;
static pthread_once_t g_cfn_once = PTHREAD_ONCE_INIT;

static void _http_msg_finalize(CFTypeRef cf) {
    CFHTTPMessageRef m = (CFHTTPMessageRef)cf;
    if (m->version) CFRelease(m->version);
    if (m->method) CFRelease(m->method);
    if (m->url) CFRelease(m->url);
    if (m->statusLine) CFRelease(m->statusLine);
    if (m->headers) CFRelease(m->headers);
    if (m->body) CFRelease(m->body);
}

/* ---- CFHost ---- */

typedef struct __CFHost {
    CFRuntimeBase base;
    CFStringRef hostname;
    CFMutableArrayRef addresses;
    Boolean resolved;
} *CFHostRef;

static CFTypeID g_host_type_id = 0;

static void _host_finalize(CFTypeRef cf) {
    CFHostRef h = (CFHostRef)cf;
    if (h->hostname) CFRelease(h->hostname);
    if (h->addresses) CFRelease(h->addresses);
}

static void _cfn_register_types(void) {
    static const CFRuntimeClass httpCls = {
        .version = 0, .className = "CFHTTPMessage", .finalize = _http_msg_finalize
    };
    static const CFRuntimeClass hostCls = {
        .version = 0, .className = "CFHost", .finalize = _host_finalize
    };
    g_http_msg_type_id = _CFRuntimeRegisterClass(&httpCls);
    g_host_type_id = _CFRuntimeRegisterClass(&hostCls);
}

CFTypeID CFHTTPMessageGetTypeID(void) {
    pthread_once(&g_cfn_once, _cfn_register_types);
    return g_http_msg_type_id;
}

static CFHTTPMessageRef _http_msg_alloc(CFAllocatorRef alloc) {
    pthread_once(&g_cfn_once, _cfn_register_types);
    CFHTTPMessageRef m = (CFHTTPMessageRef)_CFRuntimeCreateInstance(
        alloc, g_http_msg_type_id, sizeof(struct __CFHTTPMessage) - sizeof(CFRuntimeBase), NULL);
    if (!m) return NULL;
    m->headers = CFDictionaryCreateMutable(alloc, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    m->body = CFDataCreateMutable(alloc, 0);
    return m;
}

CFHTTPMessageRef CFHTTPMessageCreateRequest(CFAllocatorRef alloc, CFStringRef requestMethod,
    CFURLRef url, CFStringRef httpVersion) {
    CFHTTPMessageRef m = _http_msg_alloc(alloc);
    if (!m) return NULL;
    m->isRequest = true;
    m->method = requestMethod ? (CFStringRef)CFRetain(requestMethod) : (CFStringRef)CFRetain(CFSTR("GET"));
    m->url = url ? (CFURLRef)CFRetain(url) : NULL;
    m->version = httpVersion ? (CFStringRef)CFRetain(httpVersion) : (CFStringRef)CFRetain(kCFHTTPVersion1_1);
    m->headerComplete = true;
    return m;
}

CFHTTPMessageRef CFHTTPMessageCreateResponse(CFAllocatorRef alloc, CFIndex statusCode,
    CFStringRef statusDescription, CFStringRef httpVersion) {
    CFHTTPMessageRef m = _http_msg_alloc(alloc);
    if (!m) return NULL;
    m->isRequest = false;
    m->statusCode = statusCode;
    m->version = httpVersion ? (CFStringRef)CFRetain(httpVersion) : (CFStringRef)CFRetain(kCFHTTPVersion1_1);
    if (statusDescription) {
        m->statusLine = CFStringCreateWithFormat(alloc, NULL, CFSTR("%@ %ld %@"), m->version, (long)statusCode, statusDescription);
    } else {
        m->statusLine = CFStringCreateWithFormat(alloc, NULL, CFSTR("%@ %ld"), m->version, (long)statusCode);
    }
    m->headerComplete = true;
    return m;
}

CFHTTPMessageRef CFHTTPMessageCreateEmpty(CFAllocatorRef alloc, Boolean isRequest) {
    CFHTTPMessageRef m = _http_msg_alloc(alloc);
    if (!m) return NULL;
    m->isRequest = isRequest;
    m->version = (CFStringRef)CFRetain(kCFHTTPVersion1_1);
    return m;
}

CFHTTPMessageRef CFHTTPMessageCreateCopy(CFAllocatorRef alloc, CFHTTPMessageRef message) {
    if (!message) return NULL;
    CFHTTPMessageRef c = _http_msg_alloc(alloc);
    if (!c) return NULL;
    c->isRequest = message->isRequest;
    c->statusCode = message->statusCode;
    c->headerComplete = message->headerComplete;
    if (message->version) c->version = (CFStringRef)CFRetain(message->version);
    if (message->method) c->method = (CFStringRef)CFRetain(message->method);
    if (message->url) c->url = (CFURLRef)CFRetain(message->url);
    if (message->statusLine) c->statusLine = (CFStringRef)CFRetain(message->statusLine);
    if (message->headers) {
        CFRelease(c->headers);
        c->headers = CFDictionaryCreateMutableCopy(alloc, 0, message->headers);
    }
    if (message->body) {
        CFRelease(c->body);
        c->body = CFDataCreateMutableCopy(alloc, 0, message->body);
    }
    return c;
}

Boolean CFHTTPMessageIsRequest(CFHTTPMessageRef message) {
    return message ? message->isRequest : false;
}

CFStringRef CFHTTPMessageCopyVersion(CFHTTPMessageRef message) {
    return (message && message->version) ? (CFStringRef)CFRetain(message->version) : NULL;
}

CFDataRef CFHTTPMessageCopyBody(CFHTTPMessageRef message) {
    if (!message || !message->body) return NULL;
    return CFDataCreateCopy(kCFAllocatorDefault, message->body);
}

void CFHTTPMessageSetBody(CFHTTPMessageRef message, CFDataRef bodyData) {
    if (!message) return;
    if (message->body) CFRelease(message->body);
    message->body = bodyData ? CFDataCreateMutableCopy(kCFAllocatorDefault, 0, bodyData) : CFDataCreateMutable(kCFAllocatorDefault, 0);
}

CFStringRef CFHTTPMessageCopyHeaderFieldValue(CFHTTPMessageRef message, CFStringRef headerField) {
    if (!message || !message->headers || !headerField) return NULL;
    CFTypeRef v = CFDictionaryGetValue(message->headers, headerField);
    if (v) return (CFStringRef)CFRetain(v);
    /* Case-insensitive header lookup */
    CFIndex n = CFDictionaryGetCount(message->headers);
    if (n <= 0) return NULL;
    const void **keys = malloc((size_t)n * sizeof(void *));
    const void **vals = malloc((size_t)n * sizeof(void *));
    CFStringRef found = NULL;
    if (keys && vals) {
        CFDictionaryGetKeysAndValues(message->headers, keys, vals);
        for (CFIndex i = 0; i < n; i++) {
            if (CFStringCompare((CFStringRef)keys[i], headerField, kCFCompareCaseInsensitive) == kCFCompareEqualTo) {
                found = (CFStringRef)CFRetain(vals[i]);
                break;
            }
        }
    }
    free(keys);
    free(vals);
    return found;
}

CFDictionaryRef CFHTTPMessageCopyAllHeaderFields(CFHTTPMessageRef message) {
    if (!message || !message->headers) return NULL;
    return CFDictionaryCreateCopy(kCFAllocatorDefault, message->headers);
}

void CFHTTPMessageSetHeaderFieldValue(CFHTTPMessageRef message, CFStringRef headerField, CFStringRef value) {
    if (!message || !message->headers || !headerField) return;
    if (value) CFDictionarySetValue(message->headers, headerField, value);
    else CFDictionaryRemoveValue(message->headers, headerField);
}

Boolean CFHTTPMessageIsHeaderComplete(CFHTTPMessageRef message) {
    return message ? message->headerComplete : false;
}

CFURLRef CFHTTPMessageCopyRequestURL(CFHTTPMessageRef request) {
    return (request && request->url) ? (CFURLRef)CFRetain(request->url) : NULL;
}

CFStringRef CFHTTPMessageCopyRequestMethod(CFHTTPMessageRef request) {
    return (request && request->method) ? (CFStringRef)CFRetain(request->method) : NULL;
}

CFIndex CFHTTPMessageGetResponseStatusCode(CFHTTPMessageRef response) {
    return response ? response->statusCode : 0;
}

CFStringRef CFHTTPMessageCopyResponseStatusLine(CFHTTPMessageRef response) {
    return (response && response->statusLine) ? (CFStringRef)CFRetain(response->statusLine) : NULL;
}

Boolean CFHTTPMessageAppendBytes(CFHTTPMessageRef message, const UInt8 *newBytes, CFIndex numBytes) {
    if (!message || !newBytes || numBytes <= 0) return false;
    CFDataAppendBytes(message->body, newBytes, numBytes);
    if (!message->headerComplete) {
        const UInt8 *p = CFDataGetBytePtr(message->body);
        CFIndex len = CFDataGetLength(message->body);
        for (CFIndex i = 0; i + 3 < len; i++) {
            if (p[i] == '\r' && p[i+1] == '\n' && p[i+2] == '\r' && p[i+3] == '\n') {
                message->headerComplete = true;
                char *hdr = strndup((const char *)p, (size_t)i);
                if (hdr) {
                    const char *eol = strstr(hdr, "\r\n");
                    if (!message->isRequest) {
                        size_t sllen = eol ? (size_t)(eol - hdr) : strlen(hdr);
                        char *sl = strndup(hdr, sllen);
                        if (sl) {
                            if (message->statusLine) CFRelease(message->statusLine);
                            message->statusLine = CFStringCreateWithCString(kCFAllocatorDefault, sl, kCFStringEncodingUTF8);
                            const char *sp = strchr(sl, ' ');
                            if (sp) message->statusCode = atoi(sp + 1);
                            free(sl);
                        }
                    }
                    if (eol) {
                        const char *q = eol + 2;
                        while (*q) {
                            const char *nl = strstr(q, "\r\n");
                            size_t ll = nl ? (size_t)(nl - q) : strlen(q);
                            const char *col = memchr(q, ':', ll);
                            if (col) {
                                char *k = strndup(q, (size_t)(col - q));
                                const char *vs = col + 1;
                                while (vs < q + ll && (*vs == ' ' || *vs == '\t')) vs++;
                                char *v = strndup(vs, (size_t)((q + ll) - vs));
                                if (k && v) {
                                    CFStringRef ck = CFStringCreateWithCString(kCFAllocatorDefault, k, kCFStringEncodingUTF8);
                                    CFStringRef cv = CFStringCreateWithCString(kCFAllocatorDefault, v, kCFStringEncodingUTF8);
                                    if (ck && cv) CFDictionarySetValue(message->headers, ck, cv);
                                    if (ck) CFRelease(ck);
                                    if (cv) CFRelease(cv);
                                }
                                free(k);
                                free(v);
                            }
                            if (!nl) break;
                            q = nl + 2;
                        }
                    }
                    free(hdr);
                }
                CFDataDeleteBytes(message->body, CFRangeMake(0, i + 4));
                break;
            }
        }
    }
    return true;
}

/* ---- CFReadStreamCreateForHTTPRequest ---- */

typedef struct {
    CFHTTPMessageRef request;
    CFHTTPMessageRef responseHeader;
    eden_https_result_t res;
    bool performed;
    bool ok;
    size_t read_offset;
    bool auto_redirect;
} cf_http_stream_ctx_t;

static void *_http_stream_create(CFReadStreamRef stream, void *info) {
    (void)stream;
    return info;
}

static void _http_stream_finalize(CFReadStreamRef stream, void *info) {
    (void)stream;
    cf_http_stream_ctx_t *ctx = (cf_http_stream_ctx_t *)info;
    if (!ctx) return;
    if (ctx->request) CFRelease(ctx->request);
    if (ctx->responseHeader) CFRelease(ctx->responseHeader);
    _eden_https_result_free(&ctx->res);
    free(ctx);
}

static void _parse_headers_into_msg(CFHTTPMessageRef msg, const char *raw_headers) {
    if (!msg || !raw_headers) return;
    const char *p = strstr(raw_headers, "\r\n");
    if (!p) return;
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
                CFStringRef ck = CFStringCreateWithCString(kCFAllocatorDefault, k, kCFStringEncodingUTF8);
                CFStringRef cv = CFStringCreateWithCString(kCFAllocatorDefault, v, kCFStringEncodingUTF8);
                if (ck && cv) CFHTTPMessageSetHeaderFieldValue(msg, ck, cv);
                if (ck) CFRelease(ck);
                if (cv) CFRelease(cv);
            }
            free(k);
            free(v);
        }
        if (!eol) break;
        p = eol + 2;
    }
}

static Boolean _http_stream_open(CFReadStreamRef stream, CFErrorRef *error, Boolean *openComplete, void *info) {
    (void)stream;
    cf_http_stream_ctx_t *ctx = (cf_http_stream_ctx_t *)info;
    *openComplete = true;
    if (!ctx || !ctx->request || !ctx->request->url) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainCFNetwork, -1000, NULL);
        return false;
    }

    CFURLRef absURL = CFURLCopyAbsoluteURL(ctx->request->url);
    CFStringRef urlStr = absURL ? CFURLGetString(absURL) : CFURLGetString(ctx->request->url);
    char ubuf[2048] = {0};
    if (urlStr) CFStringGetCString(urlStr, ubuf, sizeof(ubuf), kCFStringEncodingUTF8);
    if (absURL) CFRelease(absURL);

    bool use_tls = (strncasecmp(ubuf, "https://", 8) == 0);
    const char *p = strstr(ubuf, "://");
    const char *host_start = p ? p + 3 : ubuf;
    const char *slash = strchr(host_start, '/');
    const char *host_end = slash ? slash : host_start + strlen(host_start);
    const char *colon = NULL;
    for (const char *q = host_start; q < host_end; q++) {
        if (*q == ':') { colon = q; break; }
    }
    char host[512] = {0};
    uint16_t port = use_tls ? 443 : 80;
    if (colon) {
        size_t hlen = (size_t)(colon - host_start);
        if (hlen >= sizeof(host)) hlen = sizeof(host) - 1;
        memcpy(host, host_start, hlen);
        port = (uint16_t)strtoul(colon + 1, NULL, 10);
    } else {
        size_t hlen = (size_t)(host_end - host_start);
        if (hlen >= sizeof(host)) hlen = sizeof(host) - 1;
        memcpy(host, host_start, hlen);
    }
    const char *path = slash ? slash : "/";

    char method[32] = "GET";
    if (ctx->request->method) {
        CFStringGetCString(ctx->request->method, method, sizeof(method), kCFStringEncodingUTF8);
    }

    const uint8_t *body_ptr = ctx->request->body ? CFDataGetBytePtr(ctx->request->body) : NULL;
    size_t body_len = ctx->request->body ? (size_t)CFDataGetLength(ctx->request->body) : 0;

    ctx->performed = true;
    int rc = _eden_https_perform(method, host, port, path, NULL, body_ptr, body_len, use_tls, 30.0, &ctx->res);
    if (rc != 0) {
        ctx->ok = false;
        CFIndex code = -1200;
        if (ctx->res.tls_osstatus != 0) {
            code = (CFIndex)_eden_sec_status_to_nsurl_error(ctx->res.tls_osstatus);
        } else if (ctx->res.dns_err != 0) {
            code = -1003;
        } else if (ctx->res.posix_errno == ETIMEDOUT) {
            code = -1001;
        } else if (ctx->res.posix_errno != 0) {
            code = -1004;
        }
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainCFNetwork, code, NULL);
        return false;
    }

    ctx->ok = true;
    ctx->read_offset = 0;
    ctx->responseHeader = CFHTTPMessageCreateResponse(kCFAllocatorDefault, ctx->res.status_code, NULL, kCFHTTPVersion1_1);
    if (ctx->responseHeader && ctx->res.raw_headers) {
        _parse_headers_into_msg(ctx->responseHeader, ctx->res.raw_headers);
    }
    return true;
}

static CFIndex _http_stream_read(CFReadStreamRef stream, UInt8 *buffer, CFIndex bufferLength,
    CFErrorRef *error, Boolean *atEOF, void *info) {
    (void)stream;
    cf_http_stream_ctx_t *ctx = (cf_http_stream_ctx_t *)info;
    if (!ctx || !ctx->ok) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainCFNetwork, -1000, NULL);
        *atEOF = true;
        return -1;
    }
    if (ctx->read_offset >= ctx->res.body_len) {
        *atEOF = true;
        return 0;
    }
    size_t rem = ctx->res.body_len - ctx->read_offset;
    size_t take = ((size_t)bufferLength < rem) ? (size_t)bufferLength : rem;
    memcpy(buffer, ctx->res.body + ctx->read_offset, take);
    ctx->read_offset += take;
    *atEOF = (ctx->read_offset >= ctx->res.body_len);
    return (CFIndex)take;
}

static Boolean _http_stream_canRead(CFReadStreamRef stream, CFErrorRef *error, void *info) {
    (void)stream; (void)error;
    cf_http_stream_ctx_t *ctx = (cf_http_stream_ctx_t *)info;
    return (ctx && ctx->ok && ctx->read_offset < ctx->res.body_len);
}

static void _http_stream_close(CFReadStreamRef stream, void *info) {
    (void)stream; (void)info;
}

static CFTypeRef _http_stream_copyProperty(CFReadStreamRef stream, CFStringRef propertyName, void *info) {
    (void)stream;
    cf_http_stream_ctx_t *ctx = (cf_http_stream_ctx_t *)info;
    if (!ctx || !propertyName) return NULL;
    if (CFEqual(propertyName, kCFStreamPropertyHTTPResponseHeader) && ctx->responseHeader) {
        return CFRetain(ctx->responseHeader);
    }
    if (CFEqual(propertyName, kCFStreamPropertyHTTPFinalURL) && ctx->request && ctx->request->url) {
        return CFRetain(ctx->request->url);
    }
    return NULL;
}

static Boolean _http_stream_setProperty(CFReadStreamRef stream, CFStringRef propertyName, CFTypeRef propertyValue, void *info) {
    (void)stream;
    cf_http_stream_ctx_t *ctx = (cf_http_stream_ctx_t *)info;
    if (!ctx || !propertyName) return false;
    if (CFEqual(propertyName, kCFStreamPropertyHTTPShouldAutoredirect) && propertyValue == kCFBooleanTrue) {
        ctx->auto_redirect = true;
        return true;
    }
    return true;
}

CFReadStreamRef CFReadStreamCreateForHTTPRequest(CFAllocatorRef alloc, CFHTTPMessageRef requestHeaders) {
    if (!requestHeaders) return NULL;
    cf_http_stream_ctx_t *ctx = calloc(1, sizeof(*ctx));
    if (!ctx) return NULL;
    ctx->request = CFHTTPMessageCreateCopy(alloc, requestHeaders);

    static const CFReadStreamCallBacks cbs = {
        .version = 2,
        .create = _http_stream_create,
        .finalize = _http_stream_finalize,
        .copyDescription = NULL,
        .open = _http_stream_open,
        .openCompleted = NULL,
        .read = _http_stream_read,
        .getBuffer = NULL,
        .canRead = _http_stream_canRead,
        .close = _http_stream_close,
        .copyProperty = _http_stream_copyProperty,
        .setProperty = _http_stream_setProperty,
        .requestEvents = NULL,
        .schedule = NULL,
        .unschedule = NULL
    };
    return CFReadStreamCreate(alloc, &cbs, ctx);
}

/* ---- CFHost ---- */

CFTypeID CFHostGetTypeID(void) {
    pthread_once(&g_cfn_once, _cfn_register_types);
    return g_host_type_id;
}

CFHostRef CFHostCreateWithName(CFAllocatorRef alloc, CFStringRef hostname) {
    if (!hostname) return NULL;
    pthread_once(&g_cfn_once, _cfn_register_types);
    CFHostRef h = (CFHostRef)_CFRuntimeCreateInstance(
        alloc, g_host_type_id, sizeof(struct __CFHost) - sizeof(CFRuntimeBase), NULL);
    if (!h) return NULL;
    h->hostname = (CFStringRef)CFRetain(hostname);
    return h;
}

Boolean CFHostStartInfoResolution(CFHostRef theHost, int info, CFStreamError *error) {
    (void)info;
    if (!theHost || !theHost->hostname) return false;
    char hbuf[512] = {0};
    if (!CFStringGetCString(theHost->hostname, hbuf, sizeof(hbuf), kCFStringEncodingUTF8)) return false;
    struct addrinfo hints = {0}, *res = NULL;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    int gai = getaddrinfo(hbuf, NULL, &hints, &res);
    if (gai != 0 || !res) {
        if (error) { error->domain = kCFStreamErrorDomainNetDB; error->error = gai; }
        return false;
    }
    if (theHost->addresses) CFRelease(theHost->addresses);
    theHost->addresses = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        CFDataRef d = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)ai->ai_addr, (CFIndex)ai->ai_addrlen);
        if (d) {
            CFArrayAppendValue(theHost->addresses, d);
            CFRelease(d);
        }
    }
    freeaddrinfo(res);
    theHost->resolved = true;
    return true;
}

CFArrayRef CFHostGetAddressing(CFHostRef theHost, Boolean *hasBeenResolved) {
    if (hasBeenResolved) *hasBeenResolved = theHost ? theHost->resolved : false;
    return theHost ? theHost->addresses : NULL;
}

/* ---- CFStreamCreatePairWithSocketToHost ---- */

void CFStreamCreatePairWithSocketToHost(CFAllocatorRef alloc, CFStringRef host, UInt32 port,
    CFReadStreamRef *readStream, CFWriteStreamRef *writeStream) {
    if (readStream) *readStream = NULL;
    if (writeStream) *writeStream = NULL;
    if (!host) return;
    char hbuf[512] = {0}, pbuf[16] = {0};
    if (!CFStringGetCString(host, hbuf, sizeof(hbuf), kCFStringEncodingUTF8)) return;
    snprintf(pbuf, sizeof(pbuf), "%u", (unsigned)port);
    struct addrinfo hints = {0}, *res = NULL;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(hbuf, pbuf, &hints, &res) != 0 || !res) return;
    int fd = -1;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) continue;
        if (connect(fd, ai->ai_addr, ai->ai_addrlen) == 0) break;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    if (fd >= 0) {
        CFStreamCreatePairWithSocket(alloc, (CFSocketNativeHandle)fd, readStream, writeStream);
    }
}
