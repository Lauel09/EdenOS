/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreFoundation/CoreFoundation.h>
#include "CFRuntime.h"
#include "CFStreamAbstract.h"
#include "CFProxySupport.h"
#include "CFHost.h"
#include <Security/Security.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <curl/curl.h>
#include "nw_internal.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <ctype.h>
#include <errno.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <netinet/in.h>
#include <pthread.h>
#include <fnmatch.h>
#include <dlfcn.h>
#include <unistd.h>

static const char *_cfn_ca_file(void) {
    const char *env = getenv("EDEN_SSL_CERT_FILE");
    return (env && env[0]) ? env : "/etc/ssl/cert.pem";
}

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
const CFStringRef kCFStreamSSLAllowsAnyRoot = CFSTR("kCFStreamSSLAllowsAnyRoot");
const CFStringRef kCFStreamSSLAllowsExpiredCertificates = CFSTR("kCFStreamSSLAllowsExpiredCertificates");
const CFStringRef kCFStreamSSLAllowsExpiredRoots = CFSTR("kCFStreamSSLAllowsExpiredRoots");
const CFStringRef kCFStreamSSLCertificates = CFSTR("kCFStreamSSLCertificates");
const CFStringRef kCFStreamSSLIsServer = CFSTR("kCFStreamSSLIsServer");
const CFStringRef kCFStreamPropertySSLPeerTrust = CFSTR("kCFStreamPropertySSLPeerTrust");
const CFStringRef kCFStreamSocketSecurityLevelNegotiatedSSL = CFSTR("kCFStreamSocketSecurityLevelNegotiatedSSL");
const CFStringRef kCFStreamSocketSecurityLevelTLSv1 = CFSTR("kCFStreamSocketSecurityLevelTLSv1");
const CFStringRef kCFStreamSocketSecurityLevelNone = CFSTR("kCFStreamSocketSecurityLevelNone");

const SInt32 kCFStreamErrorDomainHTTP = 4;
const SInt32 kCFStreamErrorDomainNetDB = 12;
const SInt32 kCFStreamErrorDomainSystemConfiguration = 13;
const SInt32 kCFStreamErrorDomainSSL = 3;

/* ---- Public CFProxySupport constants ---- */

const CFStringRef kCFProxyTypeKey = CFSTR("kCFProxyTypeKey");
const CFStringRef kCFProxyHostNameKey = CFSTR("kCFProxyHostNameKey");
const CFStringRef kCFProxyPortNumberKey = CFSTR("kCFProxyPortNumberKey");
const CFStringRef kCFProxyUsernameKey = CFSTR("kCFProxyUsernameKey");
const CFStringRef kCFProxyPasswordKey = CFSTR("kCFProxyPasswordKey");
const CFStringRef kCFProxyAutoConfigurationURLKey = CFSTR("kCFProxyAutoConfigurationURLKey");
const CFStringRef kCFProxyAutoConfigurationJavaScriptKey = CFSTR("kCFProxyAutoConfigurationJavaScriptKey");

const CFStringRef kCFProxyTypeNone = CFSTR("kCFProxyTypeNone");
const CFStringRef kCFProxyTypeHTTP = CFSTR("kCFProxyTypeHTTP");
const CFStringRef kCFProxyTypeHTTPS = CFSTR("kCFProxyTypeHTTPS");
const CFStringRef kCFProxyTypeSOCKS = CFSTR("kCFProxyTypeSOCKS");
const CFStringRef kCFProxyTypeFTP = CFSTR("kCFProxyTypeFTP");
const CFStringRef kCFProxyTypeAutoConfigurationURL = CFSTR("kCFProxyTypeAutoConfigurationURL");
const CFStringRef kCFProxyTypeAutoConfigurationJavaScript = CFSTR("kCFProxyTypeAutoConfigurationJavaScript");

const CFStringRef kCFNetworkProxiesHTTPEnable = CFSTR("HTTPEnable");
const CFStringRef kCFNetworkProxiesHTTPProxy = CFSTR("HTTPProxy");
const CFStringRef kCFNetworkProxiesHTTPPort = CFSTR("HTTPPort");
const CFStringRef kCFNetworkProxiesHTTPSEnable = CFSTR("HTTPSEnable");
const CFStringRef kCFNetworkProxiesHTTPSProxy = CFSTR("HTTPSProxy");
const CFStringRef kCFNetworkProxiesHTTPSPort = CFSTR("HTTPSPort");
const CFStringRef kCFNetworkProxiesSOCKSEnable = CFSTR("SOCKSEnable");
const CFStringRef kCFNetworkProxiesSOCKSProxy = CFSTR("SOCKSProxy");
const CFStringRef kCFNetworkProxiesSOCKSPort = CFSTR("SOCKSPort");
const CFStringRef kCFNetworkProxiesProxyAutoConfigEnable = CFSTR("ProxyAutoConfigEnable");
const CFStringRef kCFNetworkProxiesProxyAutoConfigURLString = CFSTR("ProxyAutoConfigURLString");
const CFStringRef kCFNetworkProxiesProxyAutoConfigJavaScript = CFSTR("ProxyAutoConfigJavaScript");
const CFStringRef kCFNetworkProxiesExceptionsList = CFSTR("ExceptionsList");
const CFStringRef kCFNetworkProxiesExcludeSimpleHostnames = CFSTR("ExcludeSimpleHostnames");

static pthread_once_t g_curl_init_once = PTHREAD_ONCE_INIT;
static void _cfn_curl_global_init(void) {
    curl_global_init(CURL_GLOBAL_DEFAULT);
}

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

typedef struct {
    CFRunLoopRef rl;
    CFStringRef mode;
} cf_host_rl_entry_t;

struct __CFHost {
    CFRuntimeBase base;
    pthread_mutex_t lock;
    Boolean lockInit;

    CFStringRef hostname;
    CFDataRef initAddress;

    CFMutableArrayRef addresses;
    Boolean addressesResolved;
    CFMutableArrayRef names;
    Boolean namesResolved;
    CFDataRef reachability;
    Boolean reachabilityResolved;

    CFHostClientCallBack clientCB;
    CFHostClientContext clientContext;
    Boolean hasClientContext;

    CFRunLoopSourceRef rlSource;
    cf_host_rl_entry_t *schedules;
    size_t scheduleCount;
    size_t scheduleCap;

    uint64_t activeGen;
    Boolean inFlight;
    CFHostInfoType activeType;

    Boolean hasPendingCallback;
    CFHostInfoType pendingType;
    CFStreamError pendingError;
};

static CFTypeID g_host_type_id = 0;

static void _host_finalize(CFTypeRef cf) {
    CFHostRef h = (CFHostRef)cf;
    if (h->rlSource) {
        for (size_t i = 0; i < h->scheduleCount; i++) {
            CFRunLoopRemoveSource(h->schedules[i].rl, h->rlSource, h->schedules[i].mode);
            CFRelease(h->schedules[i].rl);
            CFRelease(h->schedules[i].mode);
        }
        free(h->schedules);
        h->schedules = NULL;
        h->scheduleCount = 0;
        h->scheduleCap = 0;
        CFRunLoopSourceInvalidate(h->rlSource);
        CFRelease(h->rlSource);
        h->rlSource = NULL;
    } else if (h->schedules) {
        for (size_t i = 0; i < h->scheduleCount; i++) {
            CFRelease(h->schedules[i].rl);
            CFRelease(h->schedules[i].mode);
        }
        free(h->schedules);
        h->schedules = NULL;
        h->scheduleCount = 0;
        h->scheduleCap = 0;
    }
    if (h->hostname) CFRelease(h->hostname);
    if (h->initAddress) CFRelease(h->initAddress);
    if (h->addresses) CFRelease(h->addresses);
    if (h->names) CFRelease(h->names);
    if (h->reachability) CFRelease(h->reachability);
    if (h->hasClientContext && h->clientContext.release) {
        h->clientContext.release(h->clientContext.info);
    }
    if (h->lockInit) {
        pthread_mutex_destroy(&h->lock);
    }
}

static CFStringRef _host_copy_description(CFTypeRef cf) {
    CFHostRef h = (CFHostRef)cf;
    CFStringRef infoDesc = NULL;
    pthread_mutex_lock(&h->lock);
    CFAllocatorCopyDescriptionCallBack descCB =
        h->hasClientContext ? h->clientContext.copyDescription : NULL;
    void *clientInfo = h->hasClientContext ? h->clientContext.info : NULL;
    CFStringRef hn = h->hostname ? (CFStringRef)CFRetain(h->hostname) : NULL;
    pthread_mutex_unlock(&h->lock);
    if (descCB) {
        infoDesc = descCB(clientInfo);
    }
    CFStringRef out = NULL;
    if (hn && infoDesc) {
        out = CFStringCreateWithFormat(kCFAllocatorDefault, NULL,
                                       CFSTR("<CFHost %p>{name = %@, info = %@}"), (void *)h, hn,
                                       infoDesc);
    } else if (hn) {
        out = CFStringCreateWithFormat(kCFAllocatorDefault, NULL, CFSTR("<CFHost %p>{name = %@}"),
                                       (void *)h, hn);
    } else if (infoDesc) {
        out = CFStringCreateWithFormat(kCFAllocatorDefault, NULL, CFSTR("<CFHost %p>{info = %@}"),
                                       (void *)h, infoDesc);
    } else {
        out = CFStringCreateWithFormat(kCFAllocatorDefault, NULL, CFSTR("<CFHost %p>"), (void *)h);
    }
    if (hn) CFRelease(hn);
    if (infoDesc) CFRelease(infoDesc);
    return out;
}

static void _cfn_register_types(void) {
    static const CFRuntimeClass httpCls = {
        .version = 0, .className = "CFHTTPMessage", .finalize = _http_msg_finalize
    };
    static const CFRuntimeClass hostCls = {
        .version = 0,
        .className = "CFHost",
        .finalize = _host_finalize,
        .copyFormattingDesc = NULL,
        .copyDebugDesc = _host_copy_description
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

/* ---- CFProxySupport & PAC Evaluator ---- */

static Boolean _cfdict_get_bool_val(CFDictionaryRef dict, CFStringRef key) {
    if (!dict || !key) return false;
    CFTypeRef v = CFDictionaryGetValue(dict, key);
    if (!v) return false;
    if (CFGetTypeID(v) == CFBooleanGetTypeID()) return CFBooleanGetValue((CFBooleanRef)v);
    if (CFGetTypeID(v) == CFNumberGetTypeID()) {
        int iv = 0;
        if (CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &iv)) return iv != 0;
    }
    return false;
}

static int _cfdict_get_int_val(CFDictionaryRef dict, CFStringRef key, int fallback) {
    if (!dict || !key) return fallback;
    CFTypeRef v = CFDictionaryGetValue(dict, key);
    if (!v) return fallback;
    if (CFGetTypeID(v) == CFNumberGetTypeID()) {
        int iv = fallback;
        if (CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &iv)) return iv;
    }
    return fallback;
}

static Boolean _host_matches_pattern(const char *host, const char *pattern) {
    if (!host || !pattern || !*pattern) return false;
    /* CIDR check a.b.c.d/prefix */
    const char *slash = strchr(pattern, '/');
    if (slash) {
        char netbuf[64] = {0};
        size_t nlen = (size_t)(slash - pattern);
        if (nlen < sizeof(netbuf)) {
            memcpy(netbuf, pattern, nlen);
            int prefix = atoi(slash + 1);
            struct in_addr haddr, naddr;
            if (inet_pton(AF_INET, host, &haddr) == 1 && inet_pton(AF_INET, netbuf, &naddr) == 1) {
                uint32_t mask = (prefix <= 0) ? 0 : (prefix >= 32 ? 0xFFFFFFFFu : (~0u << (32 - prefix)));
                if ((ntohl(haddr.s_addr) & mask) == (ntohl(naddr.s_addr) & mask)) return true;
            }
        }
        return false;
    }
    if (strcasecmp(host, pattern) == 0) return true;
    /* Leading dot .example.com matches example.com and sub.example.com */
    if (pattern[0] == '.') {
        size_t hlen = strlen(host), plen = strlen(pattern);
        if (strcasecmp(host, pattern + 1) == 0) return true;
        if (hlen >= plen && strcasecmp(host + hlen - plen, pattern) == 0) return true;
    }
    /* Leading wildcard *.example.com */
    if (pattern[0] == '*' && pattern[1] == '.') {
        const char *suffix = pattern + 1; /* .example.com */
        size_t hlen = strlen(host), slen = strlen(suffix);
        if (strcasecmp(host, suffix + 1) == 0) return true;
        if (hlen >= slen && strcasecmp(host + hlen - slen, suffix) == 0) return true;
    }
    if (fnmatch(pattern, host, FNM_CASEFOLD) == 0) return true;
    return false;
}

static CFDictionaryRef _make_proxy_dict(CFStringRef type, const char *host, int port) {
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 4,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!d) return NULL;
    CFDictionarySetValue(d, kCFProxyTypeKey, type);
    if (host && *host) {
        CFStringRef hs = CFStringCreateWithCString(kCFAllocatorDefault, host, kCFStringEncodingUTF8);
        if (hs) {
            CFDictionarySetValue(d, kCFProxyHostNameKey, hs);
            CFRelease(hs);
        }
    }
    if (port > 0) {
        CFNumberRef pn = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &port);
        if (pn) {
            CFDictionarySetValue(d, kCFProxyPortNumberKey, pn);
            CFRelease(pn);
        }
    }
    return d;
}

static CFArrayRef _make_direct_proxy_array(void) {
    CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 1, &kCFTypeArrayCallBacks);
    if (!arr) return NULL;
    CFDictionaryRef d = _make_proxy_dict(kCFProxyTypeNone, NULL, 0);
    if (d) {
        CFArrayAppendValue(arr, d);
        CFRelease(d);
    }
    return arr;
}

static CFArrayRef _parse_pac_result_string(const char *pac_str) {
    CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!arr) return NULL;
    if (!pac_str || !*pac_str) {
        CFDictionaryRef d = _make_proxy_dict(kCFProxyTypeNone, NULL, 0);
        if (d) { CFArrayAppendValue(arr, d); CFRelease(d); }
        return arr;
    }
    char *copy = strdup(pac_str);
    if (!copy) return arr;
    char *saveptr = NULL;
    for (char *tok = strtok_r(copy, ";", &saveptr); tok; tok = strtok_r(NULL, ";", &saveptr)) {
        while (*tok && isspace((unsigned char)*tok)) tok++;
        char *end = tok + strlen(tok);
        while (end > tok && isspace((unsigned char)end[-1])) *--end = '\0';
        if (!*tok) continue;
        if (strncasecmp(tok, "DIRECT", 6) == 0) {
            CFDictionaryRef d = _make_proxy_dict(kCFProxyTypeNone, NULL, 0);
            if (d) { CFArrayAppendValue(arr, d); CFRelease(d); }
            continue;
        }
        CFStringRef ptype = NULL;
        int defport = 80;
        const char *rest = NULL;
        if (strncasecmp(tok, "PROXY ", 6) == 0) {
            ptype = kCFProxyTypeHTTP; defport = 80; rest = tok + 6;
        } else if (strncasecmp(tok, "HTTPS ", 6) == 0) {
            ptype = kCFProxyTypeHTTPS; defport = 443; rest = tok + 6;
        } else if (strncasecmp(tok, "SOCKS5 ", 7) == 0) {
            ptype = kCFProxyTypeSOCKS; defport = 1080; rest = tok + 7;
        } else if (strncasecmp(tok, "SOCKS4 ", 7) == 0) {
            ptype = kCFProxyTypeSOCKS; defport = 1080; rest = tok + 7;
        } else if (strncasecmp(tok, "SOCKS ", 6) == 0) {
            ptype = kCFProxyTypeSOCKS; defport = 1080; rest = tok + 6;
        }
        if (ptype && rest) {
            while (*rest && isspace((unsigned char)*rest)) rest++;
            char hbuf[256] = {0};
            int port = defport;
            const char *col = strrchr(rest, ':');
            if (col) {
                size_t hl = (size_t)(col - rest);
                if (hl >= sizeof(hbuf)) hl = sizeof(hbuf) - 1;
                memcpy(hbuf, rest, hl);
                port = atoi(col + 1);
            } else {
                strncpy(hbuf, rest, sizeof(hbuf) - 1);
            }
            CFDictionaryRef d = _make_proxy_dict(ptype, hbuf, port);
            if (d) { CFArrayAppendValue(arr, d); CFRelease(d); }
        }
    }
    free(copy);
    if (CFArrayGetCount(arr) == 0) {
        CFDictionaryRef d = _make_proxy_dict(kCFProxyTypeNone, NULL, 0);
        if (d) { CFArrayAppendValue(arr, d); CFRelease(d); }
    }
    return arr;
}

static bool _pac_eval_single_cond(const char *cond, const char *url, const char *host) {
    while (*cond && isspace((unsigned char)*cond)) cond++;
    bool neg = false;
    while (*cond == '!') {
        neg = !neg;
        cond++;
        while (*cond && isspace((unsigned char)*cond)) cond++;
    }
    if (*cond == '(') {
        const char *end = strrchr(cond, ')');
        if (end && end > cond) {
            char *inner = strndup(cond + 1, (size_t)(end - cond - 1));
            bool r = inner ? _pac_eval_single_cond(inner, url, host) : false;
            free(inner);
            return neg ? !r : r;
        }
    }

    bool res = false;
    if (strncmp(cond, "isPlainHostName", 15) == 0) {
        res = (strchr(host, '.') == NULL);
    } else if (strncmp(cond, "dnsDomainIs", 11) == 0) {
        const char *q1 = strchr(cond, '"');
        if (!q1) q1 = strchr(cond, '\'');
        if (q1) {
            char qc = *q1;
            const char *q2 = strchr(q1 + 1, qc);
            if (q2) {
                char *dom = strndup(q1 + 1, (size_t)(q2 - q1 - 1));
                if (dom) {
                    size_t hl = strlen(host), dl = strlen(dom);
                    res = (hl >= dl && strcasecmp(host + hl - dl, dom) == 0);
                    free(dom);
                }
            }
        }
    } else if (strncmp(cond, "localHostOrDomainIs", 19) == 0) {
        const char *q1 = strchr(cond, '"');
        if (!q1) q1 = strchr(cond, '\'');
        if (q1) {
            char qc = *q1;
            const char *q2 = strchr(q1 + 1, qc);
            if (q2) {
                char *hd = strndup(q1 + 1, (size_t)(q2 - q1 - 1));
                if (hd) {
                    res = (strcasecmp(host, hd) == 0 ||
                           (strchr(host, '.') == NULL && strncasecmp(hd, host, strlen(host)) == 0 && hd[strlen(host)] == '.'));
                    free(hd);
                }
            }
        }
    } else if (strncmp(cond, "shExpMatch", 10) == 0) {
        /* shExpMatch(host_or_url, "pattern") */
        const char *lp = strchr(cond, '(');
        const char *comma = lp ? strchr(lp, ',') : NULL;
        if (lp && comma) {
            bool use_url = (strstr(lp, "url") && strstr(lp, "url") < comma);
            const char *target = use_url ? url : host;
            const char *q1 = strchr(comma, '"');
            if (!q1) q1 = strchr(comma, '\'');
            if (q1) {
                char qc = *q1;
                const char *q2 = strchr(q1 + 1, qc);
                if (q2) {
                    char *pat = strndup(q1 + 1, (size_t)(q2 - q1 - 1));
                    if (pat) {
                        res = (fnmatch(pat, target, FNM_CASEFOLD) == 0);
                        free(pat);
                    }
                }
            }
        }
    } else if (strncmp(cond, "isInNet", 7) == 0) {
        /* isInNet(host, "pattern", "mask") */
        const char *q1 = strchr(cond, '"');
        if (!q1) q1 = strchr(cond, '\'');
        if (q1) {
            char qc = *q1;
            const char *q2 = strchr(q1 + 1, qc);
            const char *q3 = q2 ? strchr(q2 + 1, qc) : NULL;
            const char *q4 = q3 ? strchr(q3 + 1, qc) : NULL;
            if (q2 && q3 && q4) {
                char *pat = strndup(q1 + 1, (size_t)(q2 - q1 - 1));
                char *msk = strndup(q3 + 1, (size_t)(q4 - q3 - 1));
                if (pat && msk) {
                    struct in_addr ha, pa, ma;
                    if (inet_pton(AF_INET, host, &ha) == 1 &&
                        inet_pton(AF_INET, pat, &pa) == 1 &&
                        inet_pton(AF_INET, msk, &ma) == 1) {
                        res = ((ha.s_addr & ma.s_addr) == (pa.s_addr & ma.s_addr));
                    }
                }
                free(pat);
                free(msk);
            }
        }
    } else if (strstr(cond, "==") || strstr(cond, "!=")) {
        bool is_eq = (strstr(cond, "==") != NULL);
        const char *q1 = strchr(cond, '"');
        if (!q1) q1 = strchr(cond, '\'');
        if (q1) {
            char qc = *q1;
            const char *q2 = strchr(q1 + 1, qc);
            if (q2) {
                char *val = strndup(q1 + 1, (size_t)(q2 - q1 - 1));
                if (val) {
                    bool cmp = (strncasecmp(cond, "url", 3) == 0) ? (strcasecmp(url, val) == 0) : (strcasecmp(host, val) == 0);
                    res = is_eq ? cmp : !cmp;
                    free(val);
                }
            }
        }
    } else if (strstr(cond, ".indexOf(")) {
        const char *q1 = strchr(cond, '"');
        if (!q1) q1 = strchr(cond, '\'');
        if (q1) {
            char qc = *q1;
            const char *q2 = strchr(q1 + 1, qc);
            if (q2) {
                char *needle = strndup(q1 + 1, (size_t)(q2 - q1 - 1));
                if (needle) {
                    const char *hay = (strncasecmp(cond, "url", 3) == 0) ? url : host;
                    bool found = (strstr(hay, needle) != NULL);
                    if (strstr(q2, "== -1") || strstr(q2, "==-1") || strstr(q2, "< 0")) res = !found;
                    else res = found;
                    free(needle);
                }
            }
        }
    } else if (strncasecmp(cond, "true", 4) == 0) {
        res = true;
    } else if (strncasecmp(cond, "false", 5) == 0) {
        res = false;
    }
    return neg ? !res : res;
}

static bool _pac_eval_cond(const char *cond, const char *url, const char *host) {
    /* Split on || first, then && */
    const char *or_op = strstr(cond, "||");
    if (or_op) {
        char *lhs = strndup(cond, (size_t)(or_op - cond));
        bool r = (lhs && _pac_eval_cond(lhs, url, host)) || _pac_eval_cond(or_op + 2, url, host);
        free(lhs);
        return r;
    }
    const char *and_op = strstr(cond, "&&");
    if (and_op) {
        char *lhs = strndup(cond, (size_t)(and_op - cond));
        bool r = (lhs && _pac_eval_cond(lhs, url, host)) && _pac_eval_cond(and_op + 2, url, host);
        free(lhs);
        return r;
    }
    return _pac_eval_single_cond(cond, url, host);
}

static bool _extract_return_string(const char *p, const char *limit, char *out, size_t outsz) {
    const char *ret = strstr(p, "return");
    if (!ret || (limit && ret >= limit)) return false;
    const char *q1 = ret + 6;
    while (q1 < (limit ? limit : ret + strlen(ret)) && *q1 != '"' && *q1 != '\'') q1++;
    if (*q1 != '"' && *q1 != '\'') return false;
    char qc = *q1++;
    const char *q2 = strchr(q1, qc);
    if (!q2 || (limit && q2 > limit)) return false;
    size_t len = (size_t)(q2 - q1);
    if (len >= outsz) len = outsz - 1;
    memcpy(out, q1, len);
    out[len] = '\0';
    return true;
}

CFArrayRef CFNetworkCopyProxiesForAutoConfigurationScript(
    CFStringRef proxyAutoConfigurationScript,
    CFURLRef targetURL,
    CFErrorRef *error)
{
    if (error) *error = NULL;
    if (!proxyAutoConfigurationScript || !targetURL) {
        return _make_direct_proxy_array();
    }
    CFIndex slen = CFStringGetMaximumSizeForEncoding(CFStringGetLength(proxyAutoConfigurationScript), kCFStringEncodingUTF8) + 1;
    char *script = calloc(1, (size_t)slen);
    if (!script) return _make_direct_proxy_array();
    if (!CFStringGetCString(proxyAutoConfigurationScript, script, slen, kCFStringEncodingUTF8)) {
        free(script);
        return _make_direct_proxy_array();
    }

    CFURLRef absURL = CFURLCopyAbsoluteURL(targetURL);
    CFStringRef ustr = absURL ? CFURLGetString(absURL) : CFURLGetString(targetURL);
    CFStringRef hstr = CFURLCopyHostName(absURL ? absURL : targetURL);
    char urlbuf[2048] = {0}, hostbuf[512] = {0};
    if (ustr) CFStringGetCString(ustr, urlbuf, sizeof(urlbuf), kCFStringEncodingUTF8);
    if (hstr) {
        CFStringGetCString(hstr, hostbuf, sizeof(hostbuf), kCFStringEncodingUTF8);
        CFRelease(hstr);
    }
    if (absURL) CFRelease(absURL);

    /* Find FindProxyForURL body */
    const char *body = strstr(script, "FindProxyForURL");
    if (body) {
        const char *brace = strchr(body, '{');
        if (brace) body = brace + 1;
    } else {
        body = script;
    }

    char result[512] = {0};
    bool matched = false;
    const char *p = body;
    while (*p && !matched) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (strncmp(p, "//", 2) == 0) {
            const char *nl = strchr(p, '\n');
            p = nl ? nl + 1 : p + strlen(p);
            continue;
        }
        if (strncmp(p, "/*", 2) == 0) {
            const char *endc = strstr(p + 2, "*/");
            p = endc ? endc + 2 : p + strlen(p);
            continue;
        }
        if (strncmp(p, "if", 2) == 0 && (isspace((unsigned char)p[2]) || p[2] == '(')) {
            const char *lp = strchr(p + 2, '(');
            if (!lp) break;
            int depth = 1;
            const char *rp = lp + 1;
            while (*rp && depth > 0) {
                if (*rp == '(') depth++;
                else if (*rp == ')') depth--;
                if (depth > 0) rp++;
            }
            if (depth != 0) break;
            char *cond = strndup(lp + 1, (size_t)(rp - lp - 1));
            const char *stmt = rp + 1;
            while (*stmt && isspace((unsigned char)*stmt)) stmt++;
            const char *stmt_end = NULL;
            if (*stmt == '{') {
                int bdepth = 1;
                const char *q = stmt + 1;
                while (*q && bdepth > 0) {
                    if (*q == '{') bdepth++;
                    else if (*q == '}') bdepth--;
                    q++;
                }
                stmt_end = q;
            } else {
                const char *semi = strchr(stmt, ';');
                stmt_end = semi ? semi + 1 : stmt + strlen(stmt);
            }
            if (cond && _pac_eval_cond(cond, urlbuf, hostbuf)) {
                if (_extract_return_string(stmt, stmt_end, result, sizeof(result))) {
                    matched = true;
                }
            }
            free(cond);
            p = stmt_end;
            continue;
        }
        if (strncmp(p, "return", 6) == 0 && (isspace((unsigned char)p[6]) || p[6] == '"' || p[6] == '\'')) {
            if (_extract_return_string(p, NULL, result, sizeof(result))) {
                matched = true;
            }
            break;
        }
        /* Advance past token */
        p++;
    }
    free(script);
    return _parse_pac_result_string(matched ? result : "DIRECT");
}

CFDictionaryRef CFNetworkCopySystemProxySettings(void) {
    CFDictionaryRef sc = SCDynamicStoreCopyProxies(NULL);
    if (sc) return sc;
    return CFDictionaryCreate(kCFAllocatorDefault, NULL, NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

CFArrayRef CFNetworkCopyProxiesForURL(CFURLRef url, CFDictionaryRef proxySettings) {
    if (!url || !proxySettings) return _make_direct_proxy_array();

    CFURLRef absURL = CFURLCopyAbsoluteURL(url);
    CFURLRef useURL = absURL ? absURL : url;
    CFStringRef schemeCF = CFURLCopyScheme(useURL);
    CFStringRef hostCF = CFURLCopyHostName(useURL);
    char scheme[32] = {0}, host[512] = {0};
    if (schemeCF) {
        CFStringGetCString(schemeCF, scheme, sizeof(scheme), kCFStringEncodingUTF8);
        CFRelease(schemeCF);
    }
    if (hostCF) {
        CFStringGetCString(hostCF, host, sizeof(host), kCFStringEncodingUTF8);
        CFRelease(hostCF);
    }

    /* Check ExcludeSimpleHostnames */
    if (host[0] && _cfdict_get_bool_val(proxySettings, kCFNetworkProxiesExcludeSimpleHostnames)) {
        if (strchr(host, '.') == NULL) {
            if (absURL) CFRelease(absURL);
            return _make_direct_proxy_array();
        }
    }

    /* Check ExceptionsList */
    CFTypeRef exc = CFDictionaryGetValue(proxySettings, kCFNetworkProxiesExceptionsList);
    if (exc && CFGetTypeID(exc) == CFArrayGetTypeID() && host[0]) {
        CFArrayRef arr = (CFArrayRef)exc;
        CFIndex n = CFArrayGetCount(arr);
        for (CFIndex i = 0; i < n; i++) {
            CFTypeRef item = CFArrayGetValueAtIndex(arr, i);
            if (item && CFGetTypeID(item) == CFStringGetTypeID()) {
                char pat[256] = {0};
                if (CFStringGetCString((CFStringRef)item, pat, sizeof(pat), kCFStringEncodingUTF8)) {
                    if (_host_matches_pattern(host, pat)) {
                        if (absURL) CFRelease(absURL);
                        return _make_direct_proxy_array();
                    }
                }
            }
        }
    }

    /* Check PAC script / URL */
    if (_cfdict_get_bool_val(proxySettings, kCFNetworkProxiesProxyAutoConfigEnable)) {
        CFTypeRef js = CFDictionaryGetValue(proxySettings, kCFNetworkProxiesProxyAutoConfigJavaScript);
        if (js && CFGetTypeID(js) == CFStringGetTypeID()) {
            CFArrayRef pacRes = CFNetworkCopyProxiesForAutoConfigurationScript((CFStringRef)js, useURL, NULL);
            if (absURL) CFRelease(absURL);
            return pacRes ? pacRes : _make_direct_proxy_array();
        }
        CFTypeRef pacURL = CFDictionaryGetValue(proxySettings, kCFNetworkProxiesProxyAutoConfigURLString);
        if (pacURL && CFGetTypeID(pacURL) == CFStringGetTypeID()) {
            CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 1, &kCFTypeArrayCallBacks);
            CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 2,
                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CFDictionarySetValue(d, kCFProxyTypeKey, kCFProxyTypeAutoConfigurationURL);
            CFURLRef pu = CFURLCreateWithString(kCFAllocatorDefault, (CFStringRef)pacURL, NULL);
            if (pu) {
                CFDictionarySetValue(d, kCFProxyAutoConfigurationURLKey, pu);
                CFRelease(pu);
            }
            CFArrayAppendValue(out, d);
            CFRelease(d);
            if (absURL) CFRelease(absURL);
            return out;
        }
    }

    CFMutableArrayRef res = CFArrayCreateMutable(kCFAllocatorDefault, 2, &kCFTypeArrayCallBacks);

    if ((strcasecmp(scheme, "https") == 0 || strcasecmp(scheme, "wss") == 0) &&
        _cfdict_get_bool_val(proxySettings, kCFNetworkProxiesHTTPSEnable)) {
        CFTypeRef ph = CFDictionaryGetValue(proxySettings, kCFNetworkProxiesHTTPSProxy);
        if (ph && CFGetTypeID(ph) == CFStringGetTypeID()) {
            char phbuf[256] = {0};
            if (CFStringGetCString((CFStringRef)ph, phbuf, sizeof(phbuf), kCFStringEncodingUTF8) && phbuf[0]) {
                int port = _cfdict_get_int_val(proxySettings, kCFNetworkProxiesHTTPSPort, 443);
                CFDictionaryRef d = _make_proxy_dict(kCFProxyTypeHTTPS, phbuf, port);
                if (d) { CFArrayAppendValue(res, d); CFRelease(d); }
            }
        }
    } else if ((strcasecmp(scheme, "http") == 0 || strcasecmp(scheme, "ws") == 0) &&
               _cfdict_get_bool_val(proxySettings, kCFNetworkProxiesHTTPEnable)) {
        CFTypeRef ph = CFDictionaryGetValue(proxySettings, kCFNetworkProxiesHTTPProxy);
        if (ph && CFGetTypeID(ph) == CFStringGetTypeID()) {
            char phbuf[256] = {0};
            if (CFStringGetCString((CFStringRef)ph, phbuf, sizeof(phbuf), kCFStringEncodingUTF8) && phbuf[0]) {
                int port = _cfdict_get_int_val(proxySettings, kCFNetworkProxiesHTTPPort, 80);
                CFDictionaryRef d = _make_proxy_dict(kCFProxyTypeHTTP, phbuf, port);
                if (d) { CFArrayAppendValue(res, d); CFRelease(d); }
            }
        }
    }

    if (CFArrayGetCount(res) == 0 && _cfdict_get_bool_val(proxySettings, kCFNetworkProxiesSOCKSEnable)) {
        CFTypeRef ph = CFDictionaryGetValue(proxySettings, kCFNetworkProxiesSOCKSProxy);
        if (ph && CFGetTypeID(ph) == CFStringGetTypeID()) {
            char phbuf[256] = {0};
            if (CFStringGetCString((CFStringRef)ph, phbuf, sizeof(phbuf), kCFStringEncodingUTF8) && phbuf[0]) {
                int port = _cfdict_get_int_val(proxySettings, kCFNetworkProxiesSOCKSPort, 1080);
                CFDictionaryRef d = _make_proxy_dict(kCFProxyTypeSOCKS, phbuf, port);
                if (d) { CFArrayAppendValue(res, d); CFRelease(d); }
            }
        }
    }

    if (absURL) CFRelease(absURL);
    if (CFArrayGetCount(res) == 0) {
        CFDictionaryRef d = _make_proxy_dict(kCFProxyTypeNone, NULL, 0);
        if (d) { CFArrayAppendValue(res, d); CFRelease(d); }
    }
    return res;
}

/* ---- CFNetworkExecuteProxyAutoConfigurationURL ---- */

#define CFN_PAC_MAX_BYTES (1024u * 1024u)
#define CFN_PAC_ERROR_CODE 308

typedef struct {
    uint8_t *data;
    size_t len;
    size_t cap;
} cf_pac_buf_t;

static size_t _pac_curl_write_cb(char *ptr, size_t size, size_t nmemb, void *userdata) {
    cf_pac_buf_t *b = (cf_pac_buf_t *)userdata;
    size_t n = size * nmemb;
    if (n == 0) return 0;
    if (b->len + n > CFN_PAC_MAX_BYTES) return 0;
    if (b->len + n + 1 > b->cap) {
        size_t ncap = b->cap ? b->cap * 2 : 4096;
        while (ncap < b->len + n + 1) ncap *= 2;
        if (ncap > CFN_PAC_MAX_BYTES + 1) ncap = CFN_PAC_MAX_BYTES + 1;
        uint8_t *nb = realloc(b->data, ncap);
        if (!nb) return 0;
        b->data = nb;
        b->cap = ncap;
    }
    memcpy(b->data + b->len, ptr, n);
    b->len += n;
    b->data[b->len] = '\0';
    return n;
}

static Boolean _pac_fetch_url(CFURLRef pacURL, char **out_buf, size_t *out_len, CFErrorRef *out_err) {
    *out_buf = NULL;
    *out_len = 0;
    *out_err = NULL;

    CFURLRef absURL = CFURLCopyAbsoluteURL(pacURL);
    CFURLRef useURL = absURL ? absURL : pacURL;
    CFStringRef schemeCF = CFURLCopyScheme(useURL);
    char scheme[32] = {0};
    if (schemeCF) {
        CFStringGetCString(schemeCF, scheme, sizeof(scheme), kCFStringEncodingUTF8);
        CFRelease(schemeCF);
    }

    if (strcasecmp(scheme, "file") == 0) {
        CFStringRef pathCF = CFURLCopyFileSystemPath(useURL, kCFURLPOSIXPathStyle);
        char path[4096] = {0};
        Boolean gotPath = (pathCF && CFStringGetCString(pathCF, path, sizeof(path), kCFStringEncodingUTF8) && path[0]);
        if (pathCF) CFRelease(pathCF);
        if (absURL) CFRelease(absURL);
        if (!gotPath) {
            *out_err = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainCFNetwork, CFN_PAC_ERROR_CODE, NULL);
            return false;
        }
        struct stat st;
        if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0 || (size_t)st.st_size > CFN_PAC_MAX_BYTES) {
            *out_err = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainCFNetwork, CFN_PAC_ERROR_CODE, NULL);
            return false;
        }
        FILE *fp = fopen(path, "rb");
        if (!fp) {
            *out_err = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainCFNetwork, CFN_PAC_ERROR_CODE, NULL);
            return false;
        }
        size_t sz = (size_t)st.st_size;
        char *buf = malloc(sz + 1);
        if (!buf) {
            fclose(fp);
            *out_err = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainCFNetwork, CFN_PAC_ERROR_CODE, NULL);
            return false;
        }
        size_t nread = (sz > 0) ? fread(buf, 1, sz, fp) : 0;
        int ferr = ferror(fp);
        fclose(fp);
        if (ferr || nread != sz) {
            free(buf);
            *out_err = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainCFNetwork, CFN_PAC_ERROR_CODE, NULL);
            return false;
        }
        buf[nread] = '\0';
        *out_buf = buf;
        *out_len = nread;
        return true;
    }

    if (strcasecmp(scheme, "http") == 0 || strcasecmp(scheme, "https") == 0) {
        CFStringRef urlStr = CFURLGetString(useURL);
        char ubuf[4096] = {0};
        Boolean gotUrl = (urlStr && CFStringGetCString(urlStr, ubuf, sizeof(ubuf), kCFStringEncodingUTF8) && ubuf[0]);
        if (absURL) CFRelease(absURL);
        if (!gotUrl) {
            *out_err = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainCFNetwork, CFN_PAC_ERROR_CODE, NULL);
            return false;
        }
        pthread_once(&g_curl_init_once, _cfn_curl_global_init);
        CURL *curl = curl_easy_init();
        if (!curl) {
            *out_err = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainCFNetwork, CFN_PAC_ERROR_CODE, NULL);
            return false;
        }
        cf_pac_buf_t b = {0};
        curl_easy_setopt(curl, CURLOPT_URL, ubuf);
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, _pac_curl_write_cb);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &b);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
        curl_easy_setopt(curl, CURLOPT_CAINFO, _cfn_ca_file());
        CURLcode res = curl_easy_perform(curl);
        long http_code = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
        curl_easy_cleanup(curl);
        if (res != CURLE_OK || http_code < 200 || http_code >= 400) {
            free(b.data);
            *out_err = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainCFNetwork, CFN_PAC_ERROR_CODE, NULL);
            return false;
        }
        char *out = (char *)b.data;
        b.data = NULL;
        if (!out) {
            out = calloc(1, 1);
            if (!out) {
                *out_err = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainCFNetwork, CFN_PAC_ERROR_CODE, NULL);
                return false;
            }
        }
        *out_buf = out;
        *out_len = b.len;
        return true;
    }

    if (absURL) CFRelease(absURL);
    *out_err = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainCFNetwork, CFN_PAC_ERROR_CODE, NULL);
    return false;
}

typedef struct {
    pthread_mutex_t lock;
    int refcount;
    CFURLRef pacURL;
    CFURLRef targetURL;
    CFProxyAutoConfigurationResultCallback cb;
    CFStreamClientContext clientContext;
    Boolean hasClientContext;
    CFRunLoopSourceRef source;
    CFRunLoopSourceRef workerSource;
    CFRunLoopRef runLoop;
    Boolean started;
    Boolean cancelled;
    Boolean done;
    Boolean delivered;
    CFArrayRef resultProxies;
    CFErrorRef resultError;
} cf_pac_url_ctx_t;

static const void *_pac_ctx_retain(const void *info) {
    cf_pac_url_ctx_t *ctx = (cf_pac_url_ctx_t *)info;
    if (!ctx) return NULL;
    pthread_mutex_lock(&ctx->lock);
    ctx->refcount++;
    pthread_mutex_unlock(&ctx->lock);
    return ctx;
}

static void _pac_ctx_release(const void *info) {
    cf_pac_url_ctx_t *ctx = (cf_pac_url_ctx_t *)info;
    if (!ctx) return;
    pthread_mutex_lock(&ctx->lock);
    int rc = --ctx->refcount;
    pthread_mutex_unlock(&ctx->lock);
    if (rc != 0) return;

    if (ctx->pacURL) CFRelease(ctx->pacURL);
    if (ctx->targetURL) CFRelease(ctx->targetURL);
    if (ctx->runLoop) CFRelease(ctx->runLoop);
    if (ctx->resultProxies) CFRelease(ctx->resultProxies);
    if (ctx->resultError) CFRelease(ctx->resultError);
    if (ctx->hasClientContext && ctx->clientContext.release) {
        ctx->clientContext.release(ctx->clientContext.info);
    }
    pthread_mutex_destroy(&ctx->lock);
    free(ctx);
}

static void *_pac_url_worker(void *arg) {
    cf_pac_url_ctx_t *ctx = (cf_pac_url_ctx_t *)arg;
    CFArrayRef proxies = NULL;
    CFErrorRef err = NULL;

    pthread_mutex_lock(&ctx->lock);
    Boolean already_cancelled = ctx->cancelled;
    pthread_mutex_unlock(&ctx->lock);

    if (!already_cancelled) {
        char *script_buf = NULL;
        size_t script_len = 0;
        if (_pac_fetch_url(ctx->pacURL, &script_buf, &script_len, &err)) {
            CFStringRef scriptCF = CFStringCreateWithBytes(
                kCFAllocatorDefault, (const UInt8 *)script_buf, (CFIndex)script_len,
                kCFStringEncodingUTF8, false);
            if (!scriptCF) {
                scriptCF = CFStringCreateWithBytes(
                    kCFAllocatorDefault, (const UInt8 *)script_buf, (CFIndex)script_len,
                    kCFStringEncodingISOLatin1, false);
            }
            free(script_buf);
            if (scriptCF) {
                CFErrorRef evalErr = NULL;
                proxies = CFNetworkCopyProxiesForAutoConfigurationScript(scriptCF, ctx->targetURL, &evalErr);
                CFRelease(scriptCF);
                if (evalErr) {
                    if (proxies) { CFRelease(proxies); proxies = NULL; }
                    err = evalErr;
                }
            } else {
                err = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainCFNetwork, CFN_PAC_ERROR_CODE, NULL);
            }
        }
    }

    pthread_mutex_lock(&ctx->lock);
    CFRunLoopSourceRef src = ctx->workerSource;
    ctx->workerSource = NULL;
    CFRunLoopRef rl = (!ctx->cancelled && ctx->runLoop) ? (CFRunLoopRef)CFRetain(ctx->runLoop) : NULL;
    Boolean should_signal = false;
    if (!ctx->cancelled) {
        ctx->resultProxies = proxies;
        ctx->resultError = err;
        ctx->done = true;
        proxies = NULL;
        err = NULL;
        should_signal = (src != NULL && rl != NULL);
    }
    pthread_mutex_unlock(&ctx->lock);

    if (proxies) CFRelease(proxies);
    if (err) CFRelease(err);
    if (should_signal) {
        CFRunLoopSourceSignal(src);
        CFRunLoopWakeUp(rl);
    }
    if (rl) CFRelease(rl);
    if (src) CFRelease(src);
    _pac_ctx_release(ctx);
    return NULL;
}

static void _pac_rls_schedule(void *info, CFRunLoopRef rl, CFStringRef mode) {
    (void)mode;
    cf_pac_url_ctx_t *ctx = (cf_pac_url_ctx_t *)info;
    if (!ctx) return;

    Boolean spawn = false;
    Boolean signal_now = false;
    CFRunLoopSourceRef src_for_signal = NULL;
    CFRunLoopRef rl_for_signal = NULL;

    pthread_mutex_lock(&ctx->lock);
    if (!ctx->cancelled) {
        if (!ctx->runLoop && rl) {
            ctx->runLoop = (CFRunLoopRef)CFRetain(rl);
        }
        if (!ctx->started) {
            ctx->started = true;
            ctx->refcount++;
            ctx->workerSource = ctx->source ? (CFRunLoopSourceRef)CFRetain(ctx->source) : NULL;
            spawn = true;
        } else if (ctx->done && !ctx->delivered && ctx->source && ctx->runLoop) {
            src_for_signal = (CFRunLoopSourceRef)CFRetain(ctx->source);
            rl_for_signal = (CFRunLoopRef)CFRetain(ctx->runLoop);
            signal_now = true;
        }
    }
    pthread_mutex_unlock(&ctx->lock);

    if (spawn) {
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        pthread_t th;
        int rc = pthread_create(&th, &attr, _pac_url_worker, ctx);
        pthread_attr_destroy(&attr);
        if (rc != 0) {
            pthread_mutex_lock(&ctx->lock);
            CFRunLoopSourceRef wsrc = ctx->workerSource;
            ctx->workerSource = NULL;
            ctx->started = false;
            pthread_mutex_unlock(&ctx->lock);
            if (wsrc) CFRelease(wsrc);
            _pac_ctx_release(ctx);
        }
    } else if (signal_now) {
        CFRunLoopSourceSignal(src_for_signal);
        CFRunLoopWakeUp(rl_for_signal);
        CFRelease(src_for_signal);
        CFRelease(rl_for_signal);
    }
}

static void _pac_rls_cancel(void *info, CFRunLoopRef rl, CFStringRef mode) {
    (void)mode;
    cf_pac_url_ctx_t *ctx = (cf_pac_url_ctx_t *)info;
    if (!ctx) return;
    pthread_mutex_lock(&ctx->lock);
    if (ctx->source && !CFRunLoopSourceIsValid(ctx->source)) {
        ctx->cancelled = true;
    }
    if (ctx->runLoop == rl) {
        CFRelease(ctx->runLoop);
        ctx->runLoop = NULL;
    }
    pthread_mutex_unlock(&ctx->lock);
}

static void _pac_rls_perform(void *info) {
    cf_pac_url_ctx_t *ctx = (cf_pac_url_ctx_t *)info;
    if (!ctx) return;

    pthread_mutex_lock(&ctx->lock);
    if (ctx->cancelled || !ctx->done || ctx->delivered) {
        pthread_mutex_unlock(&ctx->lock);
        return;
    }
    ctx->delivered = true;
    ctx->refcount++; /* keep ctx & clientContext.info alive across callback */
    CFArrayRef proxies = ctx->resultProxies;
    ctx->resultProxies = NULL;
    CFErrorRef err = ctx->resultError;
    ctx->resultError = NULL;
    CFProxyAutoConfigurationResultCallback cb = ctx->cb;
    void *clientInfo = ctx->hasClientContext ? ctx->clientContext.info : NULL;
    pthread_mutex_unlock(&ctx->lock);

    if (cb) {
        cb(clientInfo, proxies, err);
    }
    if (proxies) CFRelease(proxies);
    if (err) CFRelease(err);
    _pac_ctx_release(ctx);
}

CFRunLoopSourceRef CFNetworkExecuteProxyAutoConfigurationURL(
    CFURLRef proxyAutoConfigURL,
    CFURLRef targetURL,
    CFProxyAutoConfigurationResultCallback cb,
    CFStreamClientContext *clientContext)
{
    if (!proxyAutoConfigURL || !targetURL || !cb) return NULL;
    cf_pac_url_ctx_t *ctx = calloc(1, sizeof(*ctx));
    if (!ctx) return NULL;
    if (pthread_mutex_init(&ctx->lock, NULL) != 0) {
        free(ctx);
        return NULL;
    }
    ctx->refcount = 1;
    ctx->pacURL = (CFURLRef)CFRetain(proxyAutoConfigURL);
    ctx->targetURL = (CFURLRef)CFRetain(targetURL);
    ctx->cb = cb;
    if (clientContext) {
        ctx->hasClientContext = true;
        ctx->clientContext = *clientContext;
        if (ctx->clientContext.retain) {
            ctx->clientContext.info = ctx->clientContext.retain(ctx->clientContext.info);
        }
    }

    CFRunLoopSourceContext srcCtx;
    memset(&srcCtx, 0, sizeof(srcCtx));
    srcCtx.version = 0;
    srcCtx.info = ctx;
    srcCtx.retain = _pac_ctx_retain;
    srcCtx.release = _pac_ctx_release;
    srcCtx.schedule = _pac_rls_schedule;
    srcCtx.cancel = _pac_rls_cancel;
    srcCtx.perform = _pac_rls_perform;

    CFRunLoopSourceRef source = CFRunLoopSourceCreate(kCFAllocatorDefault, 0, &srcCtx);
    if (!source) {
        _pac_ctx_release(ctx);
        return NULL;
    }
    pthread_mutex_lock(&ctx->lock);
    ctx->source = source;
    pthread_mutex_unlock(&ctx->lock);
    _pac_ctx_release(ctx);
    return source;
}

/* ---- CFReadStreamCreateForHTTPRequest (libcurl backed) ---- */

typedef struct {
    CFHTTPMessageRef request;
    CFHTTPMessageRef responseHeader;
    CFURLRef finalURL;
    CFDictionaryRef sslSettings;
    uint8_t *body;
    size_t body_len;
    size_t body_cap;
    size_t read_offset;
    bool performed;
    bool ok;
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
    if (ctx->finalURL) CFRelease(ctx->finalURL);
    if (ctx->sslSettings) CFRelease(ctx->sslSettings);
    free(ctx->body);
    free(ctx);
}

static size_t _cfhttp_write_cb(char *ptr, size_t size, size_t nmemb, void *userdata) {
    cf_http_stream_ctx_t *ctx = (cf_http_stream_ctx_t *)userdata;
    size_t n = size * nmemb;
    if (n == 0) return 0;
    if (ctx->body_len + n > ctx->body_cap) {
        size_t ncap = ctx->body_cap ? ctx->body_cap * 2 : 8192;
        while (ncap < ctx->body_len + n) ncap *= 2;
        uint8_t *nb = realloc(ctx->body, ncap);
        if (!nb) return 0;
        ctx->body = nb;
        ctx->body_cap = ncap;
    }
    memcpy(ctx->body + ctx->body_len, ptr, n);
    ctx->body_len += n;
    return n;
}

static size_t _cfhttp_header_cb(char *buffer, size_t size, size_t nitems, void *userdata) {
    cf_http_stream_ctx_t *ctx = (cf_http_stream_ctx_t *)userdata;
    size_t n = size * nitems;
    if (n == 0) return 0;

    size_t len = n;
    while (len > 0 && (buffer[len - 1] == '\r' || buffer[len - 1] == '\n')) len--;
    if (len == 0) return n;

    if (len >= 5 && strncasecmp(buffer, "HTTP/", 5) == 0) {
        /* New status line (initial or after redirect) -> reset responseHeader */
        if (ctx->responseHeader) {
            CFRelease(ctx->responseHeader);
            ctx->responseHeader = NULL;
        }
        char *line = strndup(buffer, len);
        if (line) {
            long code = 0;
            const char *sp = strchr(line, ' ');
            const char *desc = NULL;
            if (sp) {
                code = strtol(sp + 1, NULL, 10);
                const char *sp2 = strchr(sp + 1, ' ');
                if (sp2) desc = sp2 + 1;
            }
            CFStringRef ver = kCFHTTPVersion1_1;
            if (strncmp(line, "HTTP/2", 6) == 0) ver = kCFHTTPVersion2_0;
            else if (strncmp(line, "HTTP/1.0", 8) == 0) ver = kCFHTTPVersion1_0;
            CFStringRef descCF = desc ? CFStringCreateWithCString(kCFAllocatorDefault, desc, kCFStringEncodingUTF8) : NULL;
            ctx->responseHeader = CFHTTPMessageCreateResponse(kCFAllocatorDefault, (CFIndex)code, descCF, ver);
            if (descCF) CFRelease(descCF);
            free(line);
        }
        return n;
    }

    if (ctx->responseHeader) {
        const char *colon = memchr(buffer, ':', len);
        if (colon) {
            char *k = strndup(buffer, (size_t)(colon - buffer));
            const char *vs = colon + 1;
            while (vs < buffer + len && (*vs == ' ' || *vs == '\t')) vs++;
            char *v = strndup(vs, (size_t)((buffer + len) - vs));
            if (k && v) {
                CFStringRef ck = CFStringCreateWithCString(kCFAllocatorDefault, k, kCFStringEncodingUTF8);
                CFStringRef cv = CFStringCreateWithCString(kCFAllocatorDefault, v, kCFStringEncodingUTF8);
                if (ck && cv) CFHTTPMessageSetHeaderFieldValue(ctx->responseHeader, ck, cv);
                if (ck) CFRelease(ck);
                if (cv) CFRelease(cv);
            }
            free(k);
            free(v);
        }
    }
    return n;
}


/* kCFStreamSSL* policy: OpenSSL performs the chain verification and libcurl
 * still performs the host-name check. The verify callback tolerates only the
 * specific error classes the caller opted into, leaving all other checks on. */
typedef struct {
    bool allows_expired_certificates;
    bool allows_expired_roots;
    bool has_peer_name;
    const char *peer_name;
} eden_ssl_policy_t;

typedef struct {
    void *hssl;
    void *hcrypto;
    void (*set_verify)(void *ctx, int mode, int (*cb)(int, void *));
    int (*get_error)(void *store);
    int (*get_depth)(void *store);
    void (*set_error)(void *store, int err);
    void *(*get_current_cert)(void *store);
    int (*check_host)(void *cert, const char *host, size_t len, unsigned int flags, char **peername);
} eden_ssl_api_t;

static eden_ssl_api_t g_eden_ssl_api;
static pthread_once_t g_eden_ssl_api_once = PTHREAD_ONCE_INIT;
static int g_eden_ssl_api_ok = 0;
static __thread const eden_ssl_policy_t *g_eden_tls_policy = NULL;

static void eden_ssl_api_init(void) {
    const char *ssl_paths[] = {
        "/usr/lib/libssl.3.dylib", "/usr/lib/libssl.dylib", "libssl.3.dylib", NULL
    };
    const char *crypto_paths[] = {
        "/usr/lib/libcrypto.3.dylib", "/usr/lib/libcrypto.dylib", "libcrypto.3.dylib", NULL
    };
    void *hs = NULL, *hc = NULL;
    for (int i = 0; ssl_paths[i] && !hs; i++)
        hs = dlopen(ssl_paths[i], RTLD_LAZY | RTLD_LOCAL);
    for (int i = 0; crypto_paths[i] && !hc; i++)
        hc = dlopen(crypto_paths[i], RTLD_LAZY | RTLD_LOCAL);
    if (!hs || !hc) return;
    void *sym = NULL;
#define EDEN_SSL_SYM(field, handle, name) do { \
        sym = dlsym((handle), (name)); \
        if (!sym) return; \
        memcpy(&g_eden_ssl_api.field, &sym, sizeof(sym)); \
    } while (0)
    EDEN_SSL_SYM(set_verify, hs, "SSL_CTX_set_verify");
    EDEN_SSL_SYM(get_error, hc, "X509_STORE_CTX_get_error");
    EDEN_SSL_SYM(get_depth, hc, "X509_STORE_CTX_get_error_depth");
    EDEN_SSL_SYM(set_error, hc, "X509_STORE_CTX_set_error");
    EDEN_SSL_SYM(get_current_cert, hc, "X509_STORE_CTX_get_current_cert");
    EDEN_SSL_SYM(check_host, hc, "X509_check_host");
#undef EDEN_SSL_SYM
    g_eden_ssl_api.hssl = hs;
    g_eden_ssl_api.hcrypto = hc;
    g_eden_ssl_api_ok = 1;
}

static int eden_ssl_verify_callback(int preverify_ok, void *store_ctx) {
    const eden_ssl_policy_t *pol = g_eden_tls_policy;
    if (!pol || !store_ctx) return preverify_ok;
    int depth = g_eden_ssl_api.get_depth(store_ctx);
    if (!preverify_ok) {
        int err = g_eden_ssl_api.get_error(store_ctx);
        bool allow = false;
        switch (err) {
            case 9:  /* not yet valid */
            case 10: /* expired */
                allow = pol->allows_expired_certificates ||
                        (depth > 0 && pol->allows_expired_roots);
                break;
            case 13: /* malformed notBefore */
            case 14: /* malformed notAfter */
                allow = pol->allows_expired_certificates;
                break;
            default:
                break;
        }
        if (!allow) return 0;
        g_eden_ssl_api.set_error(store_ctx, 0);
    }
    if (pol->has_peer_name && depth == 0) {
        void *cert = g_eden_ssl_api.get_current_cert(store_ctx);
        const char *name = pol->peer_name ? pol->peer_name : "";
        if (!cert || !g_eden_ssl_api.check_host ||
            g_eden_ssl_api.check_host(cert, name, strlen(name), 0, NULL) != 1) {
            g_eden_ssl_api.set_error(store_ctx, 62); /* hostname mismatch */
            return 0;
        }
    }
    return 1;
}

static CURLcode eden_ssl_ctx_callback(CURL *curl, void *ssl_ctx, void *userp) {
    (void)curl;
    eden_ssl_policy_t *pol = (eden_ssl_policy_t *)userp;
    pthread_once(&g_eden_ssl_api_once, eden_ssl_api_init);
    if (!g_eden_ssl_api_ok || !g_eden_ssl_api.set_verify || !ssl_ctx || !pol)
        return CURLE_SSL_CONNECT_ERROR;
    g_eden_tls_policy = pol;
    g_eden_ssl_api.set_verify(ssl_ctx, 1 /* SSL_VERIFY_PEER */, eden_ssl_verify_callback);
    return CURLE_OK;
}

static Boolean _http_stream_open(CFReadStreamRef stream, CFErrorRef *error, Boolean *openComplete, void *info) {
    (void)stream;
    cf_http_stream_ctx_t *ctx = (cf_http_stream_ctx_t *)info;
    *openComplete = true;
    if (!ctx || !ctx->request || !ctx->request->url) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainCFNetwork, -1000, NULL);
        return false;
    }

    pthread_once(&g_curl_init_once, _cfn_curl_global_init);

    CFURLRef absURL = CFURLCopyAbsoluteURL(ctx->request->url);
    CFURLRef useURL = absURL ? absURL : ctx->request->url;
    CFStringRef urlStr = CFURLGetString(useURL);
    char ubuf[4096] = {0};
    if (urlStr) CFStringGetCString(urlStr, ubuf, sizeof(ubuf), kCFStringEncodingUTF8);

    CURL *curl = curl_easy_init();
    if (!curl) {
        if (absURL) CFRelease(absURL);
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainCFNetwork, -1000, NULL);
        return false;
    }

    curl_easy_setopt(curl, CURLOPT_URL, ubuf);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, _cfhttp_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, ctx);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, _cfhttp_header_cb);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, ctx);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, ctx->auto_redirect ? 1L : 0L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 20L);

    /* Method */
    char method[32] = "GET";
    if (ctx->request->method) {
        CFStringGetCString(ctx->request->method, method, sizeof(method), kCFStringEncodingUTF8);
    }
    if (strcasecmp(method, "HEAD") == 0) {
        curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    } else if (strcasecmp(method, "GET") != 0) {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method);
    }

    /* Body */
    if (ctx->request->body && CFDataGetLength(ctx->request->body) > 0) {
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, CFDataGetBytePtr(ctx->request->body));
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)CFDataGetLength(ctx->request->body));
    }

    /* Forward ALL custom request headers */
    struct curl_slist *hdr_list = NULL;
    if (ctx->request->headers) {
        CFIndex n = CFDictionaryGetCount(ctx->request->headers);
        if (n > 0) {
            const void **keys = malloc((size_t)n * sizeof(void *));
            const void **vals = malloc((size_t)n * sizeof(void *));
            if (keys && vals) {
                CFDictionaryGetKeysAndValues(ctx->request->headers, keys, vals);
                for (CFIndex i = 0; i < n; i++) {
                    char kbuf[256] = {0}, vbuf[4096] = {0};
                    if (CFStringGetCString((CFStringRef)keys[i], kbuf, sizeof(kbuf), kCFStringEncodingUTF8) &&
                        CFStringGetCString((CFStringRef)vals[i], vbuf, sizeof(vbuf), kCFStringEncodingUTF8)) {
                        size_t line_len = strlen(kbuf) + strlen(vbuf) + 4;
                        char *line = malloc(line_len);
                        if (line) {
                            snprintf(line, line_len, "%s: %s", kbuf, vbuf);
                            hdr_list = curl_slist_append(hdr_list, line);
                            free(line);
                        }
                    }
                }
            }
            free(keys);
            free(vals);
        }
    }
    if (hdr_list) {
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdr_list);
    }

    /* Honor kCFStreamPropertySSLSettings: each option relaxes only the check it names. */
    bool validates_chain = true;
    bool allows_any_root = false;
    bool allows_expired_certificates = false;
    bool allows_expired_roots = false;
    bool peer_is_null = false;
    bool has_peer_name = false;
    char peer_name[512] = {0};
    if (ctx->sslSettings) {
        CFTypeRef val = CFDictionaryGetValue(ctx->sslSettings, kCFStreamSSLValidatesCertificateChain);
        if (val == kCFBooleanFalse) validates_chain = false;
        allows_any_root = _cfdict_get_bool_val(ctx->sslSettings, kCFStreamSSLAllowsAnyRoot) ? true : false;
        allows_expired_certificates = _cfdict_get_bool_val(ctx->sslSettings, kCFStreamSSLAllowsExpiredCertificates) ? true : false;
        allows_expired_roots = _cfdict_get_bool_val(ctx->sslSettings, kCFStreamSSLAllowsExpiredRoots) ? true : false;
        CFTypeRef peer_val = CFDictionaryGetValue(ctx->sslSettings, kCFStreamSSLPeerName);
        if (peer_val == kCFNull) {
            peer_is_null = true;
        } else if (peer_val && CFGetTypeID(peer_val) == CFStringGetTypeID() &&
                   CFStringGetCString((CFStringRef)peer_val, peer_name, sizeof(peer_name), kCFStringEncodingUTF8)) {
            has_peer_name = true;
        }
        /* kCFStreamSSLCertificates and kCFStreamSSLIsServer are stored in ctx->sslSettings
         * and safely ignored for outbound HTTP client streams. */
        (void)CFDictionaryGetValue(ctx->sslSettings, kCFStreamSSLCertificates);
        (void)CFDictionaryGetValue(ctx->sslSettings, kCFStreamSSLIsServer);
    }
    bool bypass_all = !validates_chain || allows_any_root;
    eden_ssl_policy_t ssl_policy;
    memset(&ssl_policy, 0, sizeof(ssl_policy));
    ssl_policy.allows_expired_certificates = allows_expired_certificates;
    ssl_policy.allows_expired_roots = allows_expired_roots;
    ssl_policy.has_peer_name = has_peer_name;
    ssl_policy.peer_name = peer_name;

    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, bypass_all ? 0L : 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST,
                     (bypass_all || peer_is_null) ? 0L : has_peer_name ? 0L : 2L);
    if (!bypass_all) {
        curl_easy_setopt(curl, CURLOPT_CAINFO, _cfn_ca_file());
        if (allows_expired_certificates || allows_expired_roots || has_peer_name) {
            curl_easy_setopt(curl, CURLOPT_SSL_CTX_FUNCTION, eden_ssl_ctx_callback);
            curl_easy_setopt(curl, CURLOPT_SSL_CTX_DATA, &ssl_policy);
        }
    }

    /* Apply system proxy settings if configured */
    CFDictionaryRef sysProxy = CFNetworkCopySystemProxySettings();
    if (sysProxy) {
        CFArrayRef proxies = CFNetworkCopyProxiesForURL(useURL, sysProxy);
        if (proxies && CFArrayGetCount(proxies) > 0) {
            CFDictionaryRef p0 = (CFDictionaryRef)CFArrayGetValueAtIndex(proxies, 0);
            CFStringRef ptype = (CFStringRef)CFDictionaryGetValue(p0, kCFProxyTypeKey);
            if (ptype && !CFEqual(ptype, kCFProxyTypeNone)) {
                CFStringRef phost = (CFStringRef)CFDictionaryGetValue(p0, kCFProxyHostNameKey);
                CFNumberRef pport = (CFNumberRef)CFDictionaryGetValue(p0, kCFProxyPortNumberKey);
                if (phost) {
                    char hb[256] = {0};
                    int port = 80;
                    CFStringGetCString(phost, hb, sizeof(hb), kCFStringEncodingUTF8);
                    if (pport) CFNumberGetValue(pport, kCFNumberIntType, &port);
                    char purl[320] = {0};
                    if (CFEqual(ptype, kCFProxyTypeSOCKS)) {
                        snprintf(purl, sizeof(purl), "socks5h://%s:%d", hb, port);
                    } else {
                        snprintf(purl, sizeof(purl), "http://%s:%d", hb, port);
                    }
                    curl_easy_setopt(curl, CURLOPT_PROXY, purl);
                }
            }
        }
        if (proxies) CFRelease(proxies);
        CFRelease(sysProxy);
    }

    ctx->performed = true;
    CURLcode res = curl_easy_perform(curl);
    g_eden_tls_policy = NULL;

    if (res == CURLE_OK) {
        char *eff = NULL;
        if (curl_easy_getinfo(curl, CURLINFO_EFFECTIVE_URL, &eff) == CURLE_OK && eff && *eff) {
            CFStringRef es = CFStringCreateWithCString(kCFAllocatorDefault, eff, kCFStringEncodingUTF8);
            if (es) {
                if (ctx->finalURL) CFRelease(ctx->finalURL);
                ctx->finalURL = CFURLCreateWithString(kCFAllocatorDefault, es, NULL);
                CFRelease(es);
            }
        }
        if (!ctx->responseHeader) {
            long status = 200;
            curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
            ctx->responseHeader = CFHTTPMessageCreateResponse(kCFAllocatorDefault, (CFIndex)status, NULL, kCFHTTPVersion1_1);
        }
        ctx->ok = true;
        ctx->read_offset = 0;
    } else {
        ctx->ok = false;
        CFIndex code = -1000;
        switch (res) {
            case CURLE_COULDNT_RESOLVE_HOST: code = -1003; break;
            case CURLE_COULDNT_CONNECT: code = -1004; break;
            case CURLE_OPERATION_TIMEDOUT: code = -1001; break;
            case CURLE_PEER_FAILED_VERIFICATION:
            case CURLE_SSL_CERTPROBLEM:
            case CURLE_SSL_CACERT_BADFILE:
            case CURLE_SSL_CONNECT_ERROR: code = -1200; break;
            default: code = -1000; break;
        }
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainCFNetwork, code, NULL);
    }

    if (hdr_list) curl_slist_free_all(hdr_list);
    curl_easy_cleanup(curl);
    if (absURL) CFRelease(absURL);
    return ctx->ok;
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
    if (ctx->read_offset >= ctx->body_len) {
        *atEOF = true;
        return 0;
    }
    size_t rem = ctx->body_len - ctx->read_offset;
    size_t take = ((size_t)bufferLength < rem) ? (size_t)bufferLength : rem;
    memcpy(buffer, ctx->body + ctx->read_offset, take);
    ctx->read_offset += take;
    *atEOF = (ctx->read_offset >= ctx->body_len);
    return (CFIndex)take;
}

static Boolean _http_stream_canRead(CFReadStreamRef stream, CFErrorRef *error, void *info) {
    (void)stream; (void)error;
    cf_http_stream_ctx_t *ctx = (cf_http_stream_ctx_t *)info;
    return (ctx && ctx->ok && ctx->read_offset < ctx->body_len);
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
    if (CFEqual(propertyName, kCFStreamPropertyHTTPFinalURL)) {
        if (ctx->finalURL) return CFRetain(ctx->finalURL);
        if (ctx->request && ctx->request->url) return CFRetain(ctx->request->url);
    }
    if (CFEqual(propertyName, kCFStreamPropertySSLSettings) && ctx->sslSettings) {
        return CFRetain(ctx->sslSettings);
    }
    return NULL;
}

static Boolean _http_stream_setProperty(CFReadStreamRef stream, CFStringRef propertyName, CFTypeRef propertyValue, void *info) {
    (void)stream;
    cf_http_stream_ctx_t *ctx = (cf_http_stream_ctx_t *)info;
    if (!ctx || !propertyName) return false;
    if (CFEqual(propertyName, kCFStreamPropertyHTTPShouldAutoredirect)) {
        ctx->auto_redirect = (propertyValue == kCFBooleanTrue);
        return true;
    }
    if (CFEqual(propertyName, kCFStreamPropertySSLSettings)) {
        if (ctx->sslSettings) CFRelease(ctx->sslSettings);
        ctx->sslSettings = (propertyValue && CFGetTypeID(propertyValue) == CFDictionaryGetTypeID())
            ? CFDictionaryCreateCopy(kCFAllocatorDefault, (CFDictionaryRef)propertyValue) : NULL;
        return true;
    }
    /* Unsupported properties (including kCFStreamPropertyHTTPProxy,
     * kCFStreamPropertySocketSecurityLevel, kCFStreamPropertyNetworkServiceType,
     * kCFStreamPropertyHTTPAttemptPersistentConnection) must not report success
     * when ignored. */
    return false;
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

static CFHostRef _host_alloc(CFAllocatorRef alloc) {
    pthread_once(&g_cfn_once, _cfn_register_types);
    CFHostRef h = (CFHostRef)_CFRuntimeCreateInstance(
        alloc, g_host_type_id, sizeof(struct __CFHost) - sizeof(CFRuntimeBase), NULL);
    if (!h) return NULL;
    if (pthread_mutex_init(&h->lock, NULL) != 0) {
        CFRelease(h);
        return NULL;
    }
    h->lockInit = true;
    return h;
}

static void _host_rls_perform(void *info) {
    CFHostRef h = (CFHostRef)info;
    if (!h) return;

    pthread_mutex_lock(&h->lock);
    if (!h->hasPendingCallback) {
        pthread_mutex_unlock(&h->lock);
        return;
    }
    h->hasPendingCallback = false;
    CFHostInfoType typeInfo = h->pendingType;
    CFStreamError err = h->pendingError;
    CFHostClientCallBack cb = h->clientCB;
    void *clientInfo = h->hasClientContext ? h->clientContext.info : NULL;
    CFRetain(h);
    pthread_mutex_unlock(&h->lock);

    if (cb) {
        cb(h, typeInfo, &err, clientInfo);
    }
    CFRelease(h);
}

static Boolean _host_ensure_source_locked(CFHostRef h) {
    if (h->rlSource) return true;
    CFRunLoopSourceContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.version = 0;
    ctx.info = h;
    ctx.perform = _host_rls_perform;
    h->rlSource = CFRunLoopSourceCreate(kCFAllocatorDefault, 0, &ctx);
    return (h->rlSource != NULL);
}

static void _host_signal_runloops_unlocked(CFRunLoopSourceRef src, CFRunLoopRef *rls,
                                           size_t rlCount) {
    if (src) {
        CFRunLoopSourceSignal(src);
        for (size_t i = 0; i < rlCount; i++) {
            CFRunLoopWakeUp(rls[i]);
            CFRelease(rls[i]);
        }
        CFRelease(src);
    } else {
        for (size_t i = 0; i < rlCount; i++) {
            CFRelease(rls[i]);
        }
    }
    free(rls);
}

static void _host_snapshot_signal_locked(CFHostRef h, CFRunLoopSourceRef *outSrc,
                                         CFRunLoopRef **outRls, size_t *outCount) {
    *outSrc = NULL;
    *outRls = NULL;
    *outCount = 0;
    if (!h->rlSource || h->scheduleCount == 0) return;
    CFRunLoopRef *rls = malloc(h->scheduleCount * sizeof(CFRunLoopRef));
    if (!rls) return;
    for (size_t i = 0; i < h->scheduleCount; i++) {
        rls[i] = (CFRunLoopRef)CFRetain(h->schedules[i].rl);
    }
    *outSrc = (CFRunLoopSourceRef)CFRetain(h->rlSource);
    *outRls = rls;
    *outCount = h->scheduleCount;
}

static Boolean _host_is_rfc6761_invalid(const char *h) {
    if (!h || !*h) return true;
    size_t len = strlen(h);
    while (len > 0 && h[len - 1] == '.') len--;
    if (len == 0) return true;
    if (len == 7 && strncasecmp(h, "invalid", 7) == 0) return true;
    if (len > 8 && h[len - 8] == '.' && strncasecmp(h + len - 7, "invalid", 7) == 0) return true;
    return false;
}

static Boolean _host_do_resolve(CFHostInfoType info, CFStringRef hostname, CFDataRef initAddress,
                                CFMutableArrayRef *outAddrs, CFMutableArrayRef *outNames,
                                CFDataRef *outReach, CFStreamError *outErr) {
    *outAddrs = NULL;
    *outNames = NULL;
    *outReach = NULL;
    outErr->domain = 0;
    outErr->error = 0;

    if (info == kCFHostAddresses) {
        if (!hostname && initAddress) {
            CFMutableArrayRef arr =
                CFArrayCreateMutable(kCFAllocatorDefault, 1, &kCFTypeArrayCallBacks);
            if (!arr) {
                outErr->domain = kCFStreamErrorDomainNetDB;
                outErr->error = EAI_MEMORY;
                return false;
            }
            CFArrayAppendValue(arr, initAddress);
            *outAddrs = arr;
            return true;
        }
        if (!hostname) {
            outErr->domain = kCFStreamErrorDomainNetDB;
            outErr->error = EAI_NONAME;
            return false;
        }
        char hbuf[512] = {0};
        if (!CFStringGetCString(hostname, hbuf, sizeof(hbuf), kCFStringEncodingUTF8) ||
            _host_is_rfc6761_invalid(hbuf)) {
            outErr->domain = kCFStreamErrorDomainNetDB;
            outErr->error = EAI_NONAME;
            return false;
        }
        struct addrinfo hints;
        memset(&hints, 0, sizeof(hints));
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        struct addrinfo *res = NULL;
        int gai = getaddrinfo(hbuf, NULL, &hints, &res);
        if (gai != 0 || !res) {
            outErr->domain = kCFStreamErrorDomainNetDB;
            outErr->error = (gai != 0) ? gai : EAI_NONAME;
            return false;
        }
        CFMutableArrayRef arr =
            CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        if (!arr) {
            freeaddrinfo(res);
            outErr->domain = kCFStreamErrorDomainNetDB;
            outErr->error = EAI_MEMORY;
            return false;
        }
        for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
            CFDataRef d = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)ai->ai_addr,
                                       (CFIndex)ai->ai_addrlen);
            if (d) {
                CFArrayAppendValue(arr, d);
                CFRelease(d);
            }
        }
        freeaddrinfo(res);
        *outAddrs = arr;
        return true;
    }

    if (info == kCFHostNames) {
        if (hostname && !initAddress) {
            CFMutableArrayRef arr =
                CFArrayCreateMutable(kCFAllocatorDefault, 1, &kCFTypeArrayCallBacks);
            if (!arr) {
                outErr->domain = kCFStreamErrorDomainNetDB;
                outErr->error = EAI_MEMORY;
                return false;
            }
            CFArrayAppendValue(arr, hostname);
            *outNames = arr;
            return true;
        }
        if (!initAddress || CFDataGetLength(initAddress) < (CFIndex)sizeof(struct sockaddr)) {
            outErr->domain = kCFStreamErrorDomainNetDB;
            outErr->error = EAI_NONAME;
            return false;
        }
        const struct sockaddr *sa = (const struct sockaddr *)CFDataGetBytePtr(initAddress);
        socklen_t salen = (socklen_t)CFDataGetLength(initAddress);
        char hostbuf[NI_MAXHOST];
        memset(hostbuf, 0, sizeof(hostbuf));
        int gni = getnameinfo(sa, salen, hostbuf, sizeof(hostbuf), NULL, 0, NI_NAMEREQD);
        if (gni != 0 || !hostbuf[0]) {
            outErr->domain = kCFStreamErrorDomainNetDB;
            outErr->error = (gni != 0) ? gni : EAI_NONAME;
            return false;
        }
        CFStringRef nameCF =
            CFStringCreateWithCString(kCFAllocatorDefault, hostbuf, kCFStringEncodingUTF8);
        CFMutableArrayRef arr =
            CFArrayCreateMutable(kCFAllocatorDefault, 1, &kCFTypeArrayCallBacks);
        if (!nameCF || !arr) {
            if (nameCF) CFRelease(nameCF);
            if (arr) CFRelease(arr);
            outErr->domain = kCFStreamErrorDomainNetDB;
            outErr->error = EAI_MEMORY;
            return false;
        }
        CFArrayAppendValue(arr, nameCF);
        CFRelease(nameCF);
        *outNames = arr;
        return true;
    }

    if (info == kCFHostReachability) {
        SCNetworkReachabilityRef target = NULL;
        if (initAddress && CFDataGetLength(initAddress) >= (CFIndex)sizeof(struct sockaddr)) {
            target = SCNetworkReachabilityCreateWithAddress(
                kCFAllocatorDefault, (const struct sockaddr *)CFDataGetBytePtr(initAddress));
        } else if (hostname) {
            char hbuf[512] = {0};
            if (CFStringGetCString(hostname, hbuf, sizeof(hbuf), kCFStringEncodingUTF8) && hbuf[0]) {
                target = SCNetworkReachabilityCreateWithName(kCFAllocatorDefault, hbuf);
            }
        }
        if (!target) {
            outErr->domain = kCFStreamErrorDomainSystemConfiguration;
            outErr->error = EINVAL;
            return false;
        }
        SCNetworkReachabilityFlags scFlags = 0;
        Boolean got = SCNetworkReachabilityGetFlags(target, &scFlags);
        CFRelease(target);
        if (!got) {
            outErr->domain = kCFStreamErrorDomainSystemConfiguration;
            outErr->error = ENETUNREACH;
            return false;
        }
        SCNetworkConnectionFlags connFlags = (SCNetworkConnectionFlags)scFlags;
        CFDataRef rdata = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)&connFlags,
                                       (CFIndex)sizeof(connFlags));
        if (!rdata) {
            outErr->domain = kCFStreamErrorDomainSystemConfiguration;
            outErr->error = ENOMEM;
            return false;
        }
        *outReach = rdata;
        return true;
    }

    outErr->domain = kCFStreamErrorDomainNetDB;
    outErr->error = EAI_FAIL;
    return false;
}

static void _host_apply_result_locked(CFHostRef h, CFHostInfoType info, CFMutableArrayRef newAddrs,
                                      CFMutableArrayRef newNames, CFDataRef newReach) {
    if (info == kCFHostAddresses) {
        if (h->addresses) CFRelease(h->addresses);
        h->addresses = newAddrs;
        h->addressesResolved = true;
    } else if (info == kCFHostNames) {
        if (h->names) CFRelease(h->names);
        h->names = newNames;
        h->namesResolved = true;
    } else if (info == kCFHostReachability) {
        if (h->reachability) CFRelease(h->reachability);
        h->reachability = newReach;
        h->reachabilityResolved = true;
    }
}

typedef struct {
    CFHostRef host;
    uint64_t gen;
    CFHostInfoType info;
    CFStringRef hostname;
    CFDataRef initAddress;
} cf_host_worker_arg_t;

static void *_host_resolve_worker(void *arg) {
    cf_host_worker_arg_t *w = (cf_host_worker_arg_t *)arg;
    CFHostRef h = w->host;
    CFMutableArrayRef newAddrs = NULL;
    CFMutableArrayRef newNames = NULL;
    CFDataRef newReach = NULL;
    CFStreamError localErr = {0, 0};

    _host_do_resolve(w->info, w->hostname, w->initAddress, &newAddrs, &newNames, &newReach,
                     &localErr);

    CFRunLoopSourceRef sigSrc = NULL;
    CFRunLoopRef *sigRls = NULL;
    size_t sigCount = 0;

    pthread_mutex_lock(&h->lock);
    if (h->inFlight && h->activeGen == w->gen) {
        _host_apply_result_locked(h, w->info, newAddrs, newNames, newReach);
        newAddrs = NULL;
        newNames = NULL;
        newReach = NULL;
        h->inFlight = false;
        h->hasPendingCallback = true;
        h->pendingType = w->info;
        h->pendingError = localErr;
        _host_snapshot_signal_locked(h, &sigSrc, &sigRls, &sigCount);
    }
    pthread_mutex_unlock(&h->lock);

    if (newAddrs) CFRelease(newAddrs);
    if (newNames) CFRelease(newNames);
    if (newReach) CFRelease(newReach);
    _host_signal_runloops_unlocked(sigSrc, sigRls, sigCount);

    if (w->hostname) CFRelease(w->hostname);
    if (w->initAddress) CFRelease(w->initAddress);
    CFRelease(h);
    free(w);
    return NULL;
}

CFTypeID CFHostGetTypeID(void) {
    pthread_once(&g_cfn_once, _cfn_register_types);
    return g_host_type_id;
}

CFHostRef CFHostCreateWithName(CFAllocatorRef alloc, CFStringRef hostname) {
    if (!hostname) return NULL;
    CFHostRef h = _host_alloc(alloc);
    if (!h) return NULL;
    h->hostname = CFStringCreateCopy(alloc, hostname);
    if (!h->hostname) {
        CFRelease(h);
        return NULL;
    }
    h->names = CFArrayCreateMutable(alloc, 1, &kCFTypeArrayCallBacks);
    if (h->names) {
        CFArrayAppendValue(h->names, h->hostname);
        h->namesResolved = true;
    }
    return h;
}

CFHostRef CFHostCreateWithAddress(CFAllocatorRef alloc, CFDataRef addr) {
    if (!addr || CFDataGetLength(addr) < (CFIndex)sizeof(struct sockaddr)) return NULL;
    CFHostRef h = _host_alloc(alloc);
    if (!h) return NULL;
    h->initAddress = CFDataCreateCopy(alloc, addr);
    if (!h->initAddress) {
        CFRelease(h);
        return NULL;
    }
    h->addresses = CFArrayCreateMutable(alloc, 1, &kCFTypeArrayCallBacks);
    if (h->addresses) {
        CFArrayAppendValue(h->addresses, h->initAddress);
        h->addressesResolved = true;
    }
    return h;
}

CFHostRef CFHostCreateCopy(CFAllocatorRef alloc, CFHostRef host) {
    if (!host) return NULL;
    CFHostRef c = _host_alloc(alloc);
    if (!c) return NULL;
    pthread_mutex_lock(&host->lock);
    if (host->hostname) c->hostname = CFStringCreateCopy(alloc, host->hostname);
    if (host->initAddress) c->initAddress = CFDataCreateCopy(alloc, host->initAddress);
    if (host->addresses) c->addresses = CFArrayCreateMutableCopy(alloc, 0, host->addresses);
    c->addressesResolved = host->addressesResolved;
    if (host->names) c->names = CFArrayCreateMutableCopy(alloc, 0, host->names);
    c->namesResolved = host->namesResolved;
    if (host->reachability) c->reachability = CFDataCreateCopy(alloc, host->reachability);
    c->reachabilityResolved = host->reachabilityResolved;
    pthread_mutex_unlock(&host->lock);
    return c;
}

Boolean CFHostStartInfoResolution(CFHostRef theHost, CFHostInfoType info, CFStreamError *error) {
    if (error) {
        error->domain = 0;
        error->error = 0;
    }
    if (!theHost) return false;
    if (info != kCFHostAddresses && info != kCFHostNames && info != kCFHostReachability) {
        return false;
    }

    pthread_mutex_lock(&theHost->lock);
    if (theHost->inFlight) {
        pthread_mutex_unlock(&theHost->lock);
        return false;
    }
    /* Release previously cached info of the requested type */
    if (info == kCFHostAddresses) {
        if (theHost->addresses) {
            CFRelease(theHost->addresses);
            theHost->addresses = NULL;
        }
        theHost->addressesResolved = false;
    } else if (info == kCFHostNames) {
        if (theHost->names) {
            CFRelease(theHost->names);
            theHost->names = NULL;
        }
        theHost->namesResolved = false;
    } else if (info == kCFHostReachability) {
        if (theHost->reachability) {
            CFRelease(theHost->reachability);
            theHost->reachability = NULL;
        }
        theHost->reachabilityResolved = false;
    }

    Boolean isAsync = (theHost->clientCB != NULL);
    CFStringRef hn = theHost->hostname ? (CFStringRef)CFRetain(theHost->hostname) : NULL;
    CFDataRef ia = theHost->initAddress ? (CFDataRef)CFRetain(theHost->initAddress) : NULL;

    if (!isAsync) {
        pthread_mutex_unlock(&theHost->lock);
        CFMutableArrayRef newAddrs = NULL;
        CFMutableArrayRef newNames = NULL;
        CFDataRef newReach = NULL;
        CFStreamError localErr = {0, 0};
        Boolean ok =
            _host_do_resolve(info, hn, ia, &newAddrs, &newNames, &newReach, &localErr);
        pthread_mutex_lock(&theHost->lock);
        _host_apply_result_locked(theHost, info, newAddrs, newNames, newReach);
        pthread_mutex_unlock(&theHost->lock);
        if (hn) CFRelease(hn);
        if (ia) CFRelease(ia);
        if (error) *error = localErr;
        return ok;
    }

    cf_host_worker_arg_t *w = calloc(1, sizeof(*w));
    if (!w) {
        pthread_mutex_unlock(&theHost->lock);
        if (hn) CFRelease(hn);
        if (ia) CFRelease(ia);
        return false;
    }
    theHost->activeGen++;
    theHost->inFlight = true;
    theHost->activeType = info;
    theHost->hasPendingCallback = false;
    w->host = (CFHostRef)CFRetain(theHost);
    w->gen = theHost->activeGen;
    w->info = info;
    w->hostname = hn;
    w->initAddress = ia;
    pthread_mutex_unlock(&theHost->lock);

    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_t th;
    int rc = pthread_create(&th, &attr, _host_resolve_worker, w);
    pthread_attr_destroy(&attr);
    if (rc != 0) {
        pthread_mutex_lock(&theHost->lock);
        if (theHost->inFlight && theHost->activeGen == w->gen) {
            theHost->inFlight = false;
        }
        pthread_mutex_unlock(&theHost->lock);
        if (w->hostname) CFRelease(w->hostname);
        if (w->initAddress) CFRelease(w->initAddress);
        CFRelease(w->host);
        free(w);
        if (error) {
            error->domain = kCFStreamErrorDomainPOSIX;
            error->error = rc;
        }
        return false;
    }
    return true;
}

CFArrayRef CFHostGetAddressing(CFHostRef theHost, Boolean *hasBeenResolved) {
    if (!theHost) {
        if (hasBeenResolved) *hasBeenResolved = false;
        return NULL;
    }
    pthread_mutex_lock(&theHost->lock);
    CFArrayRef out = theHost->addresses;
    Boolean resolved = theHost->addressesResolved;
    pthread_mutex_unlock(&theHost->lock);
    if (hasBeenResolved) *hasBeenResolved = resolved;
    return out;
}

CFArrayRef CFHostGetNames(CFHostRef theHost, Boolean *hasBeenResolved) {
    if (!theHost) {
        if (hasBeenResolved) *hasBeenResolved = false;
        return NULL;
    }
    pthread_mutex_lock(&theHost->lock);
    CFArrayRef out = theHost->names;
    Boolean resolved = theHost->namesResolved;
    pthread_mutex_unlock(&theHost->lock);
    if (hasBeenResolved) *hasBeenResolved = resolved;
    return out;
}

CFDataRef CFHostGetReachability(CFHostRef theHost, Boolean *hasBeenResolved) {
    if (!theHost) {
        if (hasBeenResolved) *hasBeenResolved = false;
        return NULL;
    }
    pthread_mutex_lock(&theHost->lock);
    CFDataRef out = theHost->reachability;
    Boolean resolved = theHost->reachabilityResolved;
    pthread_mutex_unlock(&theHost->lock);
    if (hasBeenResolved) *hasBeenResolved = resolved;
    return out;
}

void CFHostCancelInfoResolution(CFHostRef theHost, CFHostInfoType info) {
    if (!theHost) return;
    CFRunLoopSourceRef sigSrc = NULL;
    CFRunLoopRef *sigRls = NULL;
    size_t sigCount = 0;

    pthread_mutex_lock(&theHost->lock);
    if (theHost->inFlight && theHost->activeType == info) {
        theHost->activeGen++;
        theHost->inFlight = false;
        if (theHost->clientCB != NULL) {
            theHost->hasPendingCallback = true;
            theHost->pendingType = info;
            theHost->pendingError.domain = 0;
            theHost->pendingError.error = 0;
            _host_snapshot_signal_locked(theHost, &sigSrc, &sigRls, &sigCount);
        }
    }
    pthread_mutex_unlock(&theHost->lock);

    _host_signal_runloops_unlocked(sigSrc, sigRls, sigCount);
}

Boolean CFHostSetClient(CFHostRef theHost, CFHostClientCallBack clientCB,
                        CFHostClientContext *clientContext) {
    if (!theHost) return false;
    if (clientCB != NULL && !clientContext) return false;
    if (clientContext != NULL && clientContext->version != 0) return false;

    CFHostClientContext newCtx;
    memset(&newCtx, 0, sizeof(newCtx));
    Boolean newHasCtx = false;
    if (clientCB != NULL) {
        newCtx = *clientContext;
        newHasCtx = true;
        if (newCtx.retain) {
            newCtx.info = (void *)newCtx.retain(newCtx.info);
        }
    }

    pthread_mutex_lock(&theHost->lock);
    Boolean oldHasCtx = theHost->hasClientContext;
    CFAllocatorReleaseCallBack oldRelease = theHost->clientContext.release;
    void *oldInfo = theHost->clientContext.info;
    theHost->clientCB = clientCB;
    theHost->clientContext = newCtx;
    theHost->hasClientContext = newHasCtx;
    pthread_mutex_unlock(&theHost->lock);

    if (oldHasCtx && oldRelease) {
        oldRelease(oldInfo);
    }
    return true;
}

void CFHostScheduleWithRunLoop(CFHostRef theHost, CFRunLoopRef runLoop, CFStringRef runLoopMode) {
    if (!theHost || !runLoop || !runLoopMode) return;
    pthread_mutex_lock(&theHost->lock);
    if (!_host_ensure_source_locked(theHost)) {
        pthread_mutex_unlock(&theHost->lock);
        return;
    }
    Boolean exists = false;
    for (size_t i = 0; i < theHost->scheduleCount; i++) {
        if (theHost->schedules[i].rl == runLoop &&
            CFEqual(theHost->schedules[i].mode, runLoopMode)) {
            exists = true;
            break;
        }
    }
    if (!exists) {
        if (theHost->scheduleCount == theHost->scheduleCap) {
            size_t ncap = theHost->scheduleCap ? theHost->scheduleCap * 2 : 4;
            cf_host_rl_entry_t *ns = realloc(theHost->schedules, ncap * sizeof(*ns));
            if (!ns) {
                pthread_mutex_unlock(&theHost->lock);
                return;
            }
            theHost->schedules = ns;
            theHost->scheduleCap = ncap;
        }
        theHost->schedules[theHost->scheduleCount].rl = (CFRunLoopRef)CFRetain(runLoop);
        theHost->schedules[theHost->scheduleCount].mode =
            CFStringCreateCopy(kCFAllocatorDefault, runLoopMode);
        theHost->scheduleCount++;
    }
    CFRunLoopSourceRef src = (CFRunLoopSourceRef)CFRetain(theHost->rlSource);
    Boolean hasPending = theHost->hasPendingCallback;
    pthread_mutex_unlock(&theHost->lock);

    CFRunLoopAddSource(runLoop, src, runLoopMode);
    if (hasPending) {
        CFRunLoopSourceSignal(src);
        CFRunLoopWakeUp(runLoop);
    }
    CFRelease(src);
}

void CFHostUnscheduleFromRunLoop(CFHostRef theHost, CFRunLoopRef runLoop,
                                  CFStringRef runLoopMode) {
    if (!theHost || !runLoop || !runLoopMode) return;
    CFRunLoopRef oldRl = NULL;
    CFStringRef oldMode = NULL;
    CFRunLoopSourceRef src = NULL;

    pthread_mutex_lock(&theHost->lock);
    for (size_t i = 0; i < theHost->scheduleCount; i++) {
        if (theHost->schedules[i].rl == runLoop &&
            CFEqual(theHost->schedules[i].mode, runLoopMode)) {
            oldRl = theHost->schedules[i].rl;
            oldMode = theHost->schedules[i].mode;
            theHost->scheduleCount--;
            if (i < theHost->scheduleCount) {
                theHost->schedules[i] = theHost->schedules[theHost->scheduleCount];
            }
            break;
        }
    }
    if (theHost->rlSource) {
        src = (CFRunLoopSourceRef)CFRetain(theHost->rlSource);
    }
    pthread_mutex_unlock(&theHost->lock);

    if (src) {
        CFRunLoopRemoveSource(runLoop, src, runLoopMode);
        CFRelease(src);
    }
    if (oldRl) CFRelease(oldRl);
    if (oldMode) CFRelease(oldMode);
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
