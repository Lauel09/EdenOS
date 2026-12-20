/* SPDX-License-Identifier: MPL-2.0 */
#include "HIServices.h"

#include <CoreFoundation/CFRuntime.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

/* ============================================================================
 * FREEDOM Accessibility Trust APIs
 * Under EdenOS FREEDOM policy, accessibility is always enabled and every
 * process is trusted without TCC/consent dialogs.
 * ============================================================================ */

CFStringRef kAXTrustedCheckOptionPrompt = CFSTR("AXTrustedCheckOptionPrompt");

Boolean AXAPIEnabled(void) {
    return true;
}

Boolean AXIsProcessTrusted(void) {
    return true;
}

Boolean AXIsProcessTrustedWithOptions(CFDictionaryRef options) {
    (void)options;
    return true;
}

/* ============================================================================
 * ABI-compatible geometry structs (64-bit Darwin: CGFloat == double)
 * ============================================================================ */

typedef struct {
    double x;
    double y;
} ax_cgpoint_t;

typedef struct {
    double width;
    double height;
} ax_cgsize_t;

typedef struct {
    ax_cgpoint_t origin;
    ax_cgsize_t size;
} ax_cgrect_t;

/* ============================================================================
 * AXValueRef (CFRuntime class)
 * ============================================================================ */

struct __AXValue {
    CFRuntimeBase base;
    AXValueType type;
    union {
        ax_cgpoint_t point;
        ax_cgsize_t size;
        ax_cgrect_t rect;
        CFRange range;
        AXError err;
    } data;
};

static CFTypeID g_ax_value_type_id = _kCFRuntimeNotATypeID;
static pthread_once_t g_ax_value_once = PTHREAD_ONCE_INIT;

static Boolean ax_value_equal(CFTypeRef cf1, CFTypeRef cf2) {
    const struct __AXValue *a = (const struct __AXValue *)cf1;
    const struct __AXValue *b = (const struct __AXValue *)cf2;
    if (a->type != b->type) return false;
    switch (a->type) {
        case kAXValueCGPointType:
            return a->data.point.x == b->data.point.x && a->data.point.y == b->data.point.y;
        case kAXValueCGSizeType:
            return a->data.size.width == b->data.size.width && a->data.size.height == b->data.size.height;
        case kAXValueCGRectType:
            return a->data.rect.origin.x == b->data.rect.origin.x &&
                   a->data.rect.origin.y == b->data.rect.origin.y &&
                   a->data.rect.size.width == b->data.rect.size.width &&
                   a->data.rect.size.height == b->data.rect.size.height;
        case kAXValueCFRangeType:
            return a->data.range.location == b->data.range.location &&
                   a->data.range.length == b->data.range.length;
        case kAXValueAXErrorType:
            return a->data.err == b->data.err;
        default:
            return false;
    }
}

static CFHashCode ax_value_hash(CFTypeRef cf) {
    const struct __AXValue *v = (const struct __AXValue *)cf;
    return (CFHashCode)v->type ^ (CFHashCode)(uintptr_t)v->data.range.location;
}

static const CFRuntimeClass g_ax_value_class = {
    .version = 0,
    .className = "AXValue",
    .init = NULL,
    .copy = NULL,
    .finalize = NULL,
    .equal = ax_value_equal,
    .hash = ax_value_hash,
    .copyFormattingDesc = NULL,
    .copyDebugDesc = NULL,
};

static void ax_value_init_type(void) {
    g_ax_value_type_id = _CFRuntimeRegisterClass(&g_ax_value_class);
}

CFTypeID AXValueGetTypeID(void) {
    pthread_once(&g_ax_value_once, ax_value_init_type);
    return g_ax_value_type_id;
}

AXValueRef AXValueCreate(AXValueType theType, const void *valuePtr) {
    if (!valuePtr) return NULL;
    if (theType < kAXValueCGPointType || theType > kAXValueAXErrorType) return NULL;
    CFTypeID tid = AXValueGetTypeID();
    struct __AXValue *v = (struct __AXValue *)_CFRuntimeCreateInstance(
        kCFAllocatorDefault, tid, sizeof(struct __AXValue) - sizeof(CFRuntimeBase), NULL);
    if (!v) return NULL;
    v->type = theType;
    memset(&v->data, 0, sizeof(v->data));
    switch (theType) {
        case kAXValueCGPointType:
            memcpy(&v->data.point, valuePtr, sizeof(ax_cgpoint_t));
            break;
        case kAXValueCGSizeType:
            memcpy(&v->data.size, valuePtr, sizeof(ax_cgsize_t));
            break;
        case kAXValueCGRectType:
            memcpy(&v->data.rect, valuePtr, sizeof(ax_cgrect_t));
            break;
        case kAXValueCFRangeType:
            memcpy(&v->data.range, valuePtr, sizeof(CFRange));
            break;
        case kAXValueAXErrorType:
            memcpy(&v->data.err, valuePtr, sizeof(AXError));
            break;
        default:
            CFRelease(v);
            return NULL;
    }
    return (AXValueRef)v;
}

AXValueType AXValueGetType(AXValueRef value) {
    if (!value || CFGetTypeID(value) != AXValueGetTypeID()) return kAXValueIllegalType;
    return value->type;
}

Boolean AXValueGetValue(AXValueRef value, AXValueType theType, void *valuePtr) {
    if (!value || !valuePtr || CFGetTypeID(value) != AXValueGetTypeID()) return false;
    if (value->type != theType) return false;
    switch (theType) {
        case kAXValueCGPointType:
            memcpy(valuePtr, &value->data.point, sizeof(ax_cgpoint_t));
            return true;
        case kAXValueCGSizeType:
            memcpy(valuePtr, &value->data.size, sizeof(ax_cgsize_t));
            return true;
        case kAXValueCGRectType:
            memcpy(valuePtr, &value->data.rect, sizeof(ax_cgrect_t));
            return true;
        case kAXValueCFRangeType:
            memcpy(valuePtr, &value->data.range, sizeof(CFRange));
            return true;
        case kAXValueAXErrorType:
            memcpy(valuePtr, &value->data.err, sizeof(AXError));
            return true;
        default:
            return false;
    }
}

/* ============================================================================
 * AXUIElementRef (CFRuntime class)
 * ============================================================================ */

struct __AXUIElement {
    CFRuntimeBase base;
    pid_t pid;
    uint64_t token;
    float timeout;
};

static CFTypeID g_ax_elem_type_id = _kCFRuntimeNotATypeID;
static pthread_once_t g_ax_elem_once = PTHREAD_ONCE_INIT;

static Boolean ax_elem_equal(CFTypeRef cf1, CFTypeRef cf2) {
    const struct __AXUIElement *a = (const struct __AXUIElement *)cf1;
    const struct __AXUIElement *b = (const struct __AXUIElement *)cf2;
    return a->pid == b->pid && a->token == b->token;
}

static CFHashCode ax_elem_hash(CFTypeRef cf) {
    const struct __AXUIElement *e = (const struct __AXUIElement *)cf;
    return (CFHashCode)((uint64_t)e->pid * 2654435761ULL ^ e->token);
}

static const CFRuntimeClass g_ax_elem_class = {
    .version = 0,
    .className = "AXUIElement",
    .init = NULL,
    .copy = NULL,
    .finalize = NULL,
    .equal = ax_elem_equal,
    .hash = ax_elem_hash,
    .copyFormattingDesc = NULL,
    .copyDebugDesc = NULL,
};

static void ax_elem_init_type(void) {
    g_ax_elem_type_id = _CFRuntimeRegisterClass(&g_ax_elem_class);
}

CFTypeID AXUIElementGetTypeID(void) {
    pthread_once(&g_ax_elem_once, ax_elem_init_type);
    return g_ax_elem_type_id;
}

static AXUIElementRef ax_elem_create(pid_t pid, uint64_t token) {
    CFTypeID tid = AXUIElementGetTypeID();
    struct __AXUIElement *e = (struct __AXUIElement *)_CFRuntimeCreateInstance(
        kCFAllocatorDefault, tid, sizeof(struct __AXUIElement) - sizeof(CFRuntimeBase), NULL);
    if (!e) return NULL;
    e->pid = pid;
    e->token = token;
    e->timeout = 3.0f;
    return (AXUIElementRef)e;
}

AXUIElementRef AXUIElementCreateSystemWide(void) {
    return ax_elem_create(0, 0);
}

AXUIElementRef AXUIElementCreateApplication(pid_t pid) {
    if (pid <= 0) return NULL;
    return ax_elem_create(pid, 0);
}

AXError AXUIElementGetPid(AXUIElementRef element, pid_t *pid) {
    if (!element || !pid || CFGetTypeID(element) != AXUIElementGetTypeID()) {
        return kAXErrorIllegalArgument;
    }
    *pid = element->pid;
    return kAXErrorSuccess;
}

AXError AXUIElementSetMessagingTimeout(AXUIElementRef element, float timeoutInSeconds) {
    if (!element || CFGetTypeID(element) != AXUIElementGetTypeID()) {
        return kAXErrorIllegalArgument;
    }
    struct __AXUIElement *mut = (struct __AXUIElement *)element;
    mut->timeout = (timeoutInSeconds > 0.0f) ? timeoutInSeconds : 3.0f;
    return kAXErrorSuccess;
}

/* ============================================================================
 * Wire Codec (matches AppKit/NSAccessibilityServer.m)
 * ============================================================================ */

static CFNumberRef cfnum_i32(int32_t v) {
    return CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &v);
}

static CFNumberRef cfnum_i64(int64_t v) {
    return CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &v);
}

static CFNumberRef cfnum_f64(double v) {
    return CFNumberCreate(kCFAllocatorDefault, kCFNumberFloat64Type, &v);
}

static double cfdict_get_double(CFDictionaryRef d, CFStringRef key) {
    CFTypeRef v = CFDictionaryGetValue(d, key);
    double out = 0.0;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) {
        CFNumberGetValue((CFNumberRef)v, kCFNumberFloat64Type, &out);
    }
    return out;
}

static int64_t cfdict_get_i64(CFDictionaryRef d, CFStringRef key) {
    CFTypeRef v = CFDictionaryGetValue(d, key);
    int64_t out = 0;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) {
        CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &out);
    }
    return out;
}

static int32_t cfdict_get_i32(CFDictionaryRef d, CFStringRef key) {
    return (int32_t)cfdict_get_i64(d, key);
}

static CFTypeRef ax_wire_encode(CFTypeRef val) {
    if (!val) return NULL;
    CFTypeID tid = CFGetTypeID(val);
    if (tid == CFStringGetTypeID() || tid == CFNumberGetTypeID() ||
        tid == CFBooleanGetTypeID() || tid == CFDataGetTypeID()) {
        return CFRetain(val);
    }
    if (tid == AXUIElementGetTypeID()) {
        const struct __AXUIElement *e = (const struct __AXUIElement *)val;
        CFMutableDictionaryRef d = CFDictionaryCreateMutable(
            kCFAllocatorDefault, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFNumberRef npid = cfnum_i32((int32_t)e->pid);
        CFNumberRef ntok = cfnum_i64((int64_t)e->token);
        CFDictionarySetValue(d, CFSTR("__ax_type"), CFSTR("element"));
        CFDictionarySetValue(d, CFSTR("pid"), npid);
        CFDictionarySetValue(d, CFSTR("token"), ntok);
        CFRelease(npid);
        CFRelease(ntok);
        return d;
    }
    if (tid == AXValueGetTypeID()) {
        const struct __AXValue *v = (const struct __AXValue *)val;
        CFMutableDictionaryRef d = CFDictionaryCreateMutable(
            kCFAllocatorDefault, 5, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        switch (v->type) {
            case kAXValueCGPointType: {
                CFNumberRef nx = cfnum_f64(v->data.point.x);
                CFNumberRef ny = cfnum_f64(v->data.point.y);
                CFDictionarySetValue(d, CFSTR("__ax_type"), CFSTR("point"));
                CFDictionarySetValue(d, CFSTR("x"), nx);
                CFDictionarySetValue(d, CFSTR("y"), ny);
                CFRelease(nx); CFRelease(ny);
                return d;
            }
            case kAXValueCGSizeType: {
                CFNumberRef nw = cfnum_f64(v->data.size.width);
                CFNumberRef nh = cfnum_f64(v->data.size.height);
                CFDictionarySetValue(d, CFSTR("__ax_type"), CFSTR("size"));
                CFDictionarySetValue(d, CFSTR("w"), nw);
                CFDictionarySetValue(d, CFSTR("h"), nh);
                CFRelease(nw); CFRelease(nh);
                return d;
            }
            case kAXValueCGRectType: {
                CFNumberRef nx = cfnum_f64(v->data.rect.origin.x);
                CFNumberRef ny = cfnum_f64(v->data.rect.origin.y);
                CFNumberRef nw = cfnum_f64(v->data.rect.size.width);
                CFNumberRef nh = cfnum_f64(v->data.rect.size.height);
                CFDictionarySetValue(d, CFSTR("__ax_type"), CFSTR("rect"));
                CFDictionarySetValue(d, CFSTR("x"), nx);
                CFDictionarySetValue(d, CFSTR("y"), ny);
                CFDictionarySetValue(d, CFSTR("w"), nw);
                CFDictionarySetValue(d, CFSTR("h"), nh);
                CFRelease(nx); CFRelease(ny); CFRelease(nw); CFRelease(nh);
                return d;
            }
            case kAXValueCFRangeType: {
                CFNumberRef nloc = cfnum_i64((int64_t)v->data.range.location);
                CFNumberRef nlen = cfnum_i64((int64_t)v->data.range.length);
                CFDictionarySetValue(d, CFSTR("__ax_type"), CFSTR("range"));
                CFDictionarySetValue(d, CFSTR("loc"), nloc);
                CFDictionarySetValue(d, CFSTR("len"), nlen);
                CFRelease(nloc); CFRelease(nlen);
                return d;
            }
            case kAXValueAXErrorType: {
                CFNumberRef ncode = cfnum_i32((int32_t)v->data.err);
                CFDictionarySetValue(d, CFSTR("__ax_type"), CFSTR("error"));
                CFDictionarySetValue(d, CFSTR("code"), ncode);
                CFRelease(ncode);
                return d;
            }
            default:
                CFRelease(d);
                return NULL;
        }
    }
    if (tid == CFArrayGetTypeID()) {
        CFArrayRef arr = (CFArrayRef)val;
        CFIndex n = CFArrayGetCount(arr);
        CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, n, &kCFTypeArrayCallBacks);
        for (CFIndex i = 0; i < n; i++) {
            CFTypeRef enc = ax_wire_encode(CFArrayGetValueAtIndex(arr, i));
            if (enc) {
                CFArrayAppendValue(out, enc);
                CFRelease(enc);
            }
        }
        return out;
    }
    if (tid == CFDictionaryGetTypeID()) {
        CFDictionaryRef dict = (CFDictionaryRef)val;
        CFIndex n = CFDictionaryGetCount(dict);
        CFTypeRef *keys = (CFTypeRef *)calloc((size_t)n, sizeof(CFTypeRef));
        CFTypeRef *vals = (CFTypeRef *)calloc((size_t)n, sizeof(CFTypeRef));
        CFMutableDictionaryRef out = CFDictionaryCreateMutable(
            kCFAllocatorDefault, n, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (keys && vals) {
            CFDictionaryGetKeysAndValues(dict, (const void **)keys, (const void **)vals);
            for (CFIndex i = 0; i < n; i++) {
                if (CFGetTypeID(keys[i]) == CFStringGetTypeID()) {
                    CFTypeRef enc = ax_wire_encode(vals[i]);
                    if (enc) {
                        CFDictionarySetValue(out, keys[i], enc);
                        CFRelease(enc);
                    }
                }
            }
        }
        free(keys);
        free(vals);
        return out;
    }
    return NULL;
}

static CFTypeRef ax_wire_decode(CFTypeRef val) {
    if (!val) return NULL;
    CFTypeID tid = CFGetTypeID(val);
    if (tid == CFDictionaryGetTypeID()) {
        CFDictionaryRef d = (CFDictionaryRef)val;
        CFTypeRef axt = CFDictionaryGetValue(d, CFSTR("__ax_type"));
        if (axt && CFGetTypeID(axt) == CFStringGetTypeID()) {
            CFStringRef t = (CFStringRef)axt;
            if (CFEqual(t, CFSTR("element"))) {
                pid_t pid = (pid_t)cfdict_get_i32(d, CFSTR("pid"));
                uint64_t tok = (uint64_t)cfdict_get_i64(d, CFSTR("token"));
                return ax_elem_create(pid, tok);
            }
            if (CFEqual(t, CFSTR("point"))) {
                ax_cgpoint_t pt = { cfdict_get_double(d, CFSTR("x")), cfdict_get_double(d, CFSTR("y")) };
                return AXValueCreate(kAXValueCGPointType, &pt);
            }
            if (CFEqual(t, CFSTR("size"))) {
                ax_cgsize_t sz = { cfdict_get_double(d, CFSTR("w")), cfdict_get_double(d, CFSTR("h")) };
                return AXValueCreate(kAXValueCGSizeType, &sz);
            }
            if (CFEqual(t, CFSTR("rect"))) {
                ax_cgrect_t r = {
                    { cfdict_get_double(d, CFSTR("x")), cfdict_get_double(d, CFSTR("y")) },
                    { cfdict_get_double(d, CFSTR("w")), cfdict_get_double(d, CFSTR("h")) }
                };
                return AXValueCreate(kAXValueCGRectType, &r);
            }
            if (CFEqual(t, CFSTR("range"))) {
                CFRange rg = { (CFIndex)cfdict_get_i64(d, CFSTR("loc")), (CFIndex)cfdict_get_i64(d, CFSTR("len")) };
                return AXValueCreate(kAXValueCFRangeType, &rg);
            }
            if (CFEqual(t, CFSTR("error"))) {
                AXError err = (AXError)cfdict_get_i32(d, CFSTR("code"));
                return AXValueCreate(kAXValueAXErrorType, &err);
            }
        }
        CFIndex n = CFDictionaryGetCount(d);
        CFTypeRef *keys = (CFTypeRef *)calloc((size_t)n, sizeof(CFTypeRef));
        CFTypeRef *vals = (CFTypeRef *)calloc((size_t)n, sizeof(CFTypeRef));
        CFMutableDictionaryRef out = CFDictionaryCreateMutable(
            kCFAllocatorDefault, n, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (keys && vals) {
            CFDictionaryGetKeysAndValues(d, (const void **)keys, (const void **)vals);
            for (CFIndex i = 0; i < n; i++) {
                CFTypeRef dec = ax_wire_decode(vals[i]);
                if (dec) {
                    CFDictionarySetValue(out, keys[i], dec);
                    CFRelease(dec);
                }
            }
        }
        free(keys);
        free(vals);
        return out;
    }
    if (tid == CFArrayGetTypeID()) {
        CFArrayRef arr = (CFArrayRef)val;
        CFIndex n = CFArrayGetCount(arr);
        CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, n, &kCFTypeArrayCallBacks);
        for (CFIndex i = 0; i < n; i++) {
            CFTypeRef dec = ax_wire_decode(CFArrayGetValueAtIndex(arr, i));
            if (dec) {
                CFArrayAppendValue(out, dec);
                CFRelease(dec);
            }
        }
        return out;
    }
    return CFRetain(val);
}

/* ============================================================================
 * Socket I/O & RPC Transport
 * ============================================================================ */

static int ax_read_all(int fd, void *buf, size_t len) {
    uint8_t *p = (uint8_t *)buf;
    size_t got = 0;
    while (got < len) {
        ssize_t r = read(fd, p + got, len - got);
        if (r < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (r == 0) return -1;
        got += (size_t)r;
    }
    return 0;
}

static int ax_write_all(int fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t sent = 0;
    while (sent < len) {
        ssize_t w = write(fd, p + sent, len - sent);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        sent += (size_t)w;
    }
    return 0;
}

static pid_t ax_read_focused_pid(void) {
    int fd = open("/tmp/eden-ax-focused.pid", O_RDONLY);
    if (fd < 0) return 0;
    char buf[32];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return 0;
    buf[n] = '\0';
    long p = strtol(buf, NULL, 10);
    return (p > 0) ? (pid_t)p : 0;
}

static CFDictionaryRef ax_rpc(pid_t pid, float timeoutSec, CFDictionaryRef req, AXError *outNetErr) {
    if (outNetErr) *outNetErr = kAXErrorCannotComplete;
    if (pid <= 0 || !req) return NULL;

    CFDataRef payload = CFPropertyListCreateData(
        kCFAllocatorDefault, req, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
    if (!payload) return NULL;

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        CFRelease(payload);
        return NULL;
    }

    struct timeval tv;
    if (timeoutSec <= 0.0f) timeoutSec = 3.0f;
    tv.tv_sec = (time_t)timeoutSec;
    tv.tv_usec = (suseconds_t)((timeoutSec - (float)tv.tv_sec) * 1000000.0f);
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_un sun;
    memset(&sun, 0, sizeof(sun));
    sun.sun_family = AF_UNIX;
    snprintf(sun.sun_path, sizeof(sun.sun_path), "/tmp/eden-ax-%d.sock", (int)pid);

    if (connect(fd, (struct sockaddr *)&sun, sizeof(sun)) < 0) {
        close(fd);
        CFRelease(payload);
        return NULL;
    }

    uint32_t len = (uint32_t)CFDataGetLength(payload);
    uint32_t net_len = htonl(len);
    if (ax_write_all(fd, &net_len, 4) < 0 ||
        ax_write_all(fd, CFDataGetBytePtr(payload), len) < 0) {
        close(fd);
        CFRelease(payload);
        return NULL;
    }
    CFRelease(payload);

    uint32_t resp_net_len = 0;
    if (ax_read_all(fd, &resp_net_len, 4) < 0) {
        close(fd);
        return NULL;
    }
    uint32_t resp_len = ntohl(resp_net_len);
    if (resp_len == 0 || resp_len > 16 * 1024 * 1024) {
        close(fd);
        return NULL;
    }

    uint8_t *buf = (uint8_t *)malloc(resp_len);
    if (!buf) {
        close(fd);
        return NULL;
    }
    if (ax_read_all(fd, buf, resp_len) < 0) {
        free(buf);
        close(fd);
        return NULL;
    }
    close(fd);

    CFDataRef rdata = CFDataCreateWithBytesNoCopy(
        kCFAllocatorDefault, buf, (CFIndex)resp_len, kCFAllocatorNull);
    CFPropertyListRef plist = CFPropertyListCreateWithData(
        kCFAllocatorDefault, rdata, kCFPropertyListImmutable, NULL, NULL);
    CFRelease(rdata);
    free(buf);

    if (!plist || CFGetTypeID(plist) != CFDictionaryGetTypeID()) {
        if (plist) CFRelease(plist);
        return NULL;
    }
    if (outNetErr) *outNetErr = kAXErrorSuccess;
    return (CFDictionaryRef)plist;
}

static CFMutableDictionaryRef ax_make_req(CFStringRef op, uint64_t token) {
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 6, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNumberRef ntok = cfnum_i64((int64_t)token);
    CFDictionarySetValue(d, CFSTR("op"), op);
    CFDictionarySetValue(d, CFSTR("token"), ntok);
    CFRelease(ntok);
    return d;
}

/* ============================================================================
 * AXUIElement Operations
 * ============================================================================ */

AXError AXUIElementCopyAttributeNames(AXUIElementRef element, CFArrayRef *names) {
    if (!element || !names || CFGetTypeID(element) != AXUIElementGetTypeID()) {
        return kAXErrorIllegalArgument;
    }
    *names = NULL;
    if (element->pid == 0) {
        const void *arr[3] = {
            kAXRoleAttribute,
            kAXFocusedApplicationAttribute,
            kAXFocusedUIElementAttribute
        };
        *names = CFArrayCreate(kCFAllocatorDefault, arr, 3, &kCFTypeArrayCallBacks);
        return kAXErrorSuccess;
    }

    CFMutableDictionaryRef req = ax_make_req(CFSTR("copy_attr_names"), element->token);
    AXError netErr = kAXErrorCannotComplete;
    CFDictionaryRef resp = ax_rpc(element->pid, element->timeout, req, &netErr);
    CFRelease(req);
    if (!resp) return netErr;

    AXError err = (AXError)cfdict_get_i32(resp, CFSTR("err"));
    if (err == kAXErrorSuccess) {
        CFTypeRef v = CFDictionaryGetValue(resp, CFSTR("value"));
        if (v && CFGetTypeID(v) == CFArrayGetTypeID()) {
            *names = (CFArrayRef)CFRetain(v);
        } else {
            err = kAXErrorNoValue;
        }
    }
    CFRelease(resp);
    return err;
}

AXError AXUIElementCopyAttributeValue(AXUIElementRef element, CFStringRef attribute, CFTypeRef *value) {
    if (!element || !attribute || !value || CFGetTypeID(element) != AXUIElementGetTypeID()) {
        return kAXErrorIllegalArgument;
    }
    *value = NULL;

    /* SystemWide synthetic element (pid == 0) */
    if (element->pid == 0) {
        if (CFEqual(attribute, kAXRoleAttribute)) {
            *value = CFRetain(kAXSystemWideRole);
            return kAXErrorSuccess;
        }
        if (CFEqual(attribute, kAXFocusedApplicationAttribute)) {
            pid_t fpid = ax_read_focused_pid();
            if (fpid <= 0) return kAXErrorNoValue;
            *value = AXUIElementCreateApplication(fpid);
            return *value ? kAXErrorSuccess : kAXErrorFailure;
        }
        if (CFEqual(attribute, kAXFocusedUIElementAttribute)) {
            pid_t fpid = ax_read_focused_pid();
            if (fpid <= 0) return kAXErrorNoValue;
            AXUIElementRef app = AXUIElementCreateApplication(fpid);
            if (!app) return kAXErrorFailure;
            AXError e = AXUIElementCopyAttributeValue(app, kAXFocusedUIElementAttribute, value);
            CFRelease(app);
            return e;
        }
        return kAXErrorAttributeUnsupported;
    }

    CFMutableDictionaryRef req = ax_make_req(CFSTR("copy_attr_value"), element->token);
    CFDictionarySetValue(req, CFSTR("attr"), attribute);
    AXError netErr = kAXErrorCannotComplete;
    CFDictionaryRef resp = ax_rpc(element->pid, element->timeout, req, &netErr);
    CFRelease(req);
    if (!resp) return netErr;

    AXError err = (AXError)cfdict_get_i32(resp, CFSTR("err"));
    if (err == kAXErrorSuccess) {
        CFTypeRef raw = CFDictionaryGetValue(resp, CFSTR("value"));
        if (raw) {
            *value = ax_wire_decode(raw);
            if (!*value) err = kAXErrorNoValue;
        } else {
            err = kAXErrorNoValue;
        }
    }
    CFRelease(resp);
    return err;
}

AXError AXUIElementGetAttributeValueCount(AXUIElementRef element, CFStringRef attribute, CFIndex *count) {
    if (!element || !attribute || !count) return kAXErrorIllegalArgument;
    *count = 0;
    CFTypeRef val = NULL;
    AXError err = AXUIElementCopyAttributeValue(element, attribute, &val);
    if (err != kAXErrorSuccess) return err;
    if (val && CFGetTypeID(val) == CFArrayGetTypeID()) {
        *count = CFArrayGetCount((CFArrayRef)val);
    } else {
        err = kAXErrorIllegalArgument;
    }
    if (val) CFRelease(val);
    return err;
}

AXError AXUIElementCopyAttributeValues(AXUIElementRef element, CFStringRef attribute,
                                       CFIndex index, CFIndex maxValues, CFArrayRef *values) {
    if (!element || !attribute || !values || index < 0 || maxValues < 0) {
        return kAXErrorIllegalArgument;
    }
    *values = NULL;
    CFTypeRef val = NULL;
    AXError err = AXUIElementCopyAttributeValue(element, attribute, &val);
    if (err != kAXErrorSuccess) return err;
    if (!val || CFGetTypeID(val) != CFArrayGetTypeID()) {
        if (val) CFRelease(val);
        return kAXErrorIllegalArgument;
    }
    CFArrayRef arr = (CFArrayRef)val;
    CFIndex total = CFArrayGetCount(arr);
    CFMutableArrayRef sub = CFArrayCreateMutable(kCFAllocatorDefault, maxValues, &kCFTypeArrayCallBacks);
    for (CFIndex i = index; i < total && (i - index) < maxValues; i++) {
        CFArrayAppendValue(sub, CFArrayGetValueAtIndex(arr, i));
    }
    CFRelease(arr);
    *values = sub;
    return kAXErrorSuccess;
}

AXError AXUIElementIsAttributeSettable(AXUIElementRef element, CFStringRef attribute, Boolean *settable) {
    if (!element || !attribute || !settable || CFGetTypeID(element) != AXUIElementGetTypeID()) {
        return kAXErrorIllegalArgument;
    }
    *settable = false;
    if (element->pid == 0) return kAXErrorSuccess;

    CFMutableDictionaryRef req = ax_make_req(CFSTR("is_attr_settable"), element->token);
    CFDictionarySetValue(req, CFSTR("attr"), attribute);
    AXError netErr = kAXErrorCannotComplete;
    CFDictionaryRef resp = ax_rpc(element->pid, element->timeout, req, &netErr);
    CFRelease(req);
    if (!resp) return netErr;

    AXError err = (AXError)cfdict_get_i32(resp, CFSTR("err"));
    if (err == kAXErrorSuccess) {
        CFTypeRef s = CFDictionaryGetValue(resp, CFSTR("settable"));
        if (s && CFGetTypeID(s) == CFBooleanGetTypeID()) {
            *settable = CFBooleanGetValue((CFBooleanRef)s);
        } else if (s && CFGetTypeID(s) == CFNumberGetTypeID()) {
            int32_t v = 0;
            CFNumberGetValue((CFNumberRef)s, kCFNumberSInt32Type, &v);
            *settable = (v != 0);
        }
    }
    CFRelease(resp);
    return err;
}

AXError AXUIElementSetAttributeValue(AXUIElementRef element, CFStringRef attribute, CFTypeRef value) {
    if (!element || !attribute || !value || CFGetTypeID(element) != AXUIElementGetTypeID()) {
        return kAXErrorIllegalArgument;
    }
    if (element->pid == 0) return kAXErrorAttributeUnsupported;

    CFTypeRef enc = ax_wire_encode(value);
    if (!enc) return kAXErrorIllegalArgument;

    CFMutableDictionaryRef req = ax_make_req(CFSTR("set_attr_value"), element->token);
    CFDictionarySetValue(req, CFSTR("attr"), attribute);
    CFDictionarySetValue(req, CFSTR("value"), enc);
    CFRelease(enc);

    AXError netErr = kAXErrorCannotComplete;
    CFDictionaryRef resp = ax_rpc(element->pid, element->timeout, req, &netErr);
    CFRelease(req);
    if (!resp) return netErr;

    AXError err = (AXError)cfdict_get_i32(resp, CFSTR("err"));
    CFRelease(resp);
    return err;
}

AXError AXUIElementCopyMultipleAttributeValues(AXUIElementRef element, CFArrayRef attributes,
                                               AXCopyMultipleAttributeOptions options, CFArrayRef *values) {
    if (!element || !attributes || !values || CFGetTypeID(element) != AXUIElementGetTypeID()) {
        return kAXErrorIllegalArgument;
    }
    *values = NULL;
    if (element->pid == 0) {
        CFIndex n = CFArrayGetCount(attributes);
        CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, n, &kCFTypeArrayCallBacks);
        for (CFIndex i = 0; i < n; i++) {
            CFStringRef attr = (CFStringRef)CFArrayGetValueAtIndex(attributes, i);
            CFTypeRef v = NULL;
            AXError e = AXUIElementCopyAttributeValue(element, attr, &v);
            if (e == kAXErrorSuccess && v) {
                CFArrayAppendValue(out, v);
                CFRelease(v);
            } else {
                if (options & kAXCopyMultipleAttributeOptionStopOnError) {
                    CFRelease(out);
                    return e;
                }
                AXValueRef ev = AXValueCreate(kAXValueAXErrorType, &e);
                CFArrayAppendValue(out, ev);
                CFRelease(ev);
            }
        }
        *values = out;
        return kAXErrorSuccess;
    }

    CFMutableDictionaryRef req = ax_make_req(CFSTR("copy_multi_attr_values"), element->token);
    CFDictionarySetValue(req, CFSTR("attrs"), attributes);
    AXError netErr = kAXErrorCannotComplete;
    CFDictionaryRef resp = ax_rpc(element->pid, element->timeout, req, &netErr);
    CFRelease(req);
    if (!resp) return netErr;

    AXError err = (AXError)cfdict_get_i32(resp, CFSTR("err"));
    if (err == kAXErrorSuccess) {
        CFTypeRef raw = CFDictionaryGetValue(resp, CFSTR("value"));
        if (raw && CFGetTypeID(raw) == CFArrayGetTypeID()) {
            CFArrayRef dec = (CFArrayRef)ax_wire_decode(raw);
            if (options & kAXCopyMultipleAttributeOptionStopOnError) {
                CFIndex n = CFArrayGetCount(dec);
                for (CFIndex i = 0; i < n; i++) {
                    CFTypeRef item = CFArrayGetValueAtIndex(dec, i);
                    if (CFGetTypeID(item) == AXValueGetTypeID() &&
                        AXValueGetType((AXValueRef)item) == kAXValueAXErrorType) {
                        AXError itemErr = kAXErrorNoValue;
                        AXValueGetValue((AXValueRef)item, kAXValueAXErrorType, &itemErr);
                        CFRelease(dec);
                        CFRelease(resp);
                        return itemErr;
                    }
                }
            }
            *values = dec;
        } else {
            err = kAXErrorNoValue;
        }
    }
    CFRelease(resp);
    return err;
}

AXError AXUIElementCopyParameterizedAttributeNames(AXUIElementRef element, CFArrayRef *names) {
    if (!element || !names || CFGetTypeID(element) != AXUIElementGetTypeID()) {
        return kAXErrorIllegalArgument;
    }
    *names = CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
    return kAXErrorSuccess;
}

AXError AXUIElementCopyParameterizedAttributeValue(AXUIElementRef element,
                                                   CFStringRef parameterizedAttribute,
                                                   CFTypeRef parameter,
                                                   CFTypeRef *result) {
    (void)parameter;
    if (!element || !parameterizedAttribute || !result) return kAXErrorIllegalArgument;
    *result = NULL;
    return kAXErrorParameterizedAttributeUnsupported;
}

AXError AXUIElementCopyActionNames(AXUIElementRef element, CFArrayRef *names) {
    if (!element || !names || CFGetTypeID(element) != AXUIElementGetTypeID()) {
        return kAXErrorIllegalArgument;
    }
    *names = NULL;
    if (element->pid == 0) {
        *names = CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
        return kAXErrorSuccess;
    }

    CFMutableDictionaryRef req = ax_make_req(CFSTR("copy_action_names"), element->token);
    AXError netErr = kAXErrorCannotComplete;
    CFDictionaryRef resp = ax_rpc(element->pid, element->timeout, req, &netErr);
    CFRelease(req);
    if (!resp) return netErr;

    AXError err = (AXError)cfdict_get_i32(resp, CFSTR("err"));
    if (err == kAXErrorSuccess) {
        CFTypeRef v = CFDictionaryGetValue(resp, CFSTR("value"));
        if (v && CFGetTypeID(v) == CFArrayGetTypeID()) {
            *names = (CFArrayRef)CFRetain(v);
        } else {
            err = kAXErrorNoValue;
        }
    }
    CFRelease(resp);
    return err;
}

AXError AXUIElementCopyActionDescription(AXUIElementRef element, CFStringRef action, CFStringRef *description) {
    if (!element || !action || !description || CFGetTypeID(element) != AXUIElementGetTypeID()) {
        return kAXErrorIllegalArgument;
    }
    *description = NULL;
    if (element->pid == 0) return kAXErrorActionUnsupported;

    CFMutableDictionaryRef req = ax_make_req(CFSTR("copy_action_desc"), element->token);
    CFDictionarySetValue(req, CFSTR("action"), action);
    AXError netErr = kAXErrorCannotComplete;
    CFDictionaryRef resp = ax_rpc(element->pid, element->timeout, req, &netErr);
    CFRelease(req);
    if (!resp) return netErr;

    AXError err = (AXError)cfdict_get_i32(resp, CFSTR("err"));
    if (err == kAXErrorSuccess) {
        CFTypeRef v = CFDictionaryGetValue(resp, CFSTR("value"));
        if (v && CFGetTypeID(v) == CFStringGetTypeID()) {
            *description = (CFStringRef)CFRetain(v);
        } else {
            err = kAXErrorActionUnsupported;
        }
    }
    CFRelease(resp);
    return err;
}

AXError AXUIElementPerformAction(AXUIElementRef element, CFStringRef action) {
    if (!element || !action || CFGetTypeID(element) != AXUIElementGetTypeID()) {
        return kAXErrorIllegalArgument;
    }
    if (element->pid == 0) return kAXErrorActionUnsupported;

    CFMutableDictionaryRef req = ax_make_req(CFSTR("perform_action"), element->token);
    CFDictionarySetValue(req, CFSTR("action"), action);
    AXError netErr = kAXErrorCannotComplete;
    CFDictionaryRef resp = ax_rpc(element->pid, element->timeout, req, &netErr);
    CFRelease(req);
    if (!resp) return netErr;

    AXError err = (AXError)cfdict_get_i32(resp, CFSTR("err"));
    CFRelease(resp);
    return err;
}

AXError AXUIElementCopyElementAtPosition(AXUIElementRef application, float x, float y, AXUIElementRef *element) {
    if (!application || !element || CFGetTypeID(application) != AXUIElementGetTypeID()) {
        return kAXErrorIllegalArgument;
    }
    *element = NULL;
    pid_t targetPid = application->pid;
    if (targetPid == 0) {
        targetPid = ax_read_focused_pid();
        if (targetPid <= 0) return kAXErrorNoValue;
    }

    CFMutableDictionaryRef req = ax_make_req(CFSTR("element_at_pos"), application->token);
    CFNumberRef nx = cfnum_f64((double)x);
    CFNumberRef ny = cfnum_f64((double)y);
    CFDictionarySetValue(req, CFSTR("x"), nx);
    CFDictionarySetValue(req, CFSTR("y"), ny);
    CFRelease(nx);
    CFRelease(ny);

    AXError netErr = kAXErrorCannotComplete;
    CFDictionaryRef resp = ax_rpc(targetPid, application->timeout, req, &netErr);
    CFRelease(req);
    if (!resp) return netErr;

    AXError err = (AXError)cfdict_get_i32(resp, CFSTR("err"));
    if (err == kAXErrorSuccess) {
        CFTypeRef raw = CFDictionaryGetValue(resp, CFSTR("value"));
        CFTypeRef dec = raw ? ax_wire_decode(raw) : NULL;
        if (dec && CFGetTypeID(dec) == AXUIElementGetTypeID()) {
            *element = (AXUIElementRef)dec;
        } else {
            if (dec) CFRelease(dec);
            err = kAXErrorNoValue;
        }
    }
    CFRelease(resp);
    return err;
}

AXError AXUIElementPostKeyboardEvent(AXUIElementRef application, uint16_t keyChar,
                                     uint16_t virtualKey, Boolean keyDown) {
    (void)keyChar;
    (void)virtualKey;
    (void)keyDown;
    if (!application || CFGetTypeID(application) != AXUIElementGetTypeID()) {
        return kAXErrorIllegalArgument;
    }
    return kAXErrorSuccess;
}

/* ============================================================================
 * AXObserverRef (CFRuntime class + Unix socket push listener + CFRunLoopSource)
 * ============================================================================ */

typedef struct ax_obs_reg {
    pid_t pid;
    uint64_t token;
    CFStringRef notification;
    void *refcon;
    struct ax_obs_reg *next;
} ax_obs_reg_t;

typedef struct ax_obs_evt {
    pid_t pid;
    uint64_t token;
    CFStringRef notification;
    struct ax_obs_evt *next;
} ax_obs_evt_t;

typedef struct ax_obs_rl {
    CFRunLoopRef rl;
    struct ax_obs_rl *next;
} ax_obs_rl_t;

struct __AXObserver {
    CFRuntimeBase base;
    pid_t app_pid;
    AXObserverCallback callback;
    AXObserverCallbackWithInfo callback_with_info;
    int listen_fd;
    char sock_path[108];
    pthread_t thread;
    int thread_started;
    atomic_int stop_flag;
    pthread_mutex_t lock;
    ax_obs_reg_t *regs;
    ax_obs_evt_t *evts_head;
    ax_obs_evt_t *evts_tail;
    ax_obs_rl_t *runloops;
    CFRunLoopSourceRef source;
};

static CFTypeID g_ax_obs_type_id = _kCFRuntimeNotATypeID;
static pthread_once_t g_ax_obs_once = PTHREAD_ONCE_INIT;
static atomic_uint g_ax_obs_seq = 1;

static void ax_obs_schedule(void *info, CFRunLoopRef rl, CFStringRef mode) {
    (void)mode;
    struct __AXObserver *obs = (struct __AXObserver *)info;
    pthread_mutex_lock(&obs->lock);
    for (ax_obs_rl_t *r = obs->runloops; r; r = r->next) {
        if (r->rl == rl) {
            pthread_mutex_unlock(&obs->lock);
            return;
        }
    }
    ax_obs_rl_t *node = (ax_obs_rl_t *)calloc(1, sizeof(*node));
    if (node) {
        node->rl = rl;
        node->next = obs->runloops;
        obs->runloops = node;
    }
    pthread_mutex_unlock(&obs->lock);
}

static void ax_obs_cancel(void *info, CFRunLoopRef rl, CFStringRef mode) {
    (void)mode;
    struct __AXObserver *obs = (struct __AXObserver *)info;
    pthread_mutex_lock(&obs->lock);
    ax_obs_rl_t **pp = &obs->runloops;
    while (*pp) {
        if ((*pp)->rl == rl) {
            ax_obs_rl_t *dead = *pp;
            *pp = dead->next;
            free(dead);
            break;
        }
        pp = &(*pp)->next;
    }
    pthread_mutex_unlock(&obs->lock);
}

static void ax_obs_perform(void *info) {
    struct __AXObserver *obs = (struct __AXObserver *)info;
    for (;;) {
        pthread_mutex_lock(&obs->lock);
        ax_obs_evt_t *evt = obs->evts_head;
        if (!evt) {
            pthread_mutex_unlock(&obs->lock);
            break;
        }
        obs->evts_head = evt->next;
        if (!obs->evts_head) obs->evts_tail = NULL;

        void *refcon = NULL;
        int matched = 0;
        for (ax_obs_reg_t *r = obs->regs; r; r = r->next) {
            if (CFEqual(r->notification, evt->notification) &&
                (r->token == evt->token || r->token == 0)) {
                refcon = r->refcon;
                matched = 1;
                break;
            }
        }
        pthread_mutex_unlock(&obs->lock);

        if (matched) {
            AXUIElementRef elem = ax_elem_create(evt->pid, evt->token);
            if (elem) {
                if (obs->callback) {
                    obs->callback((AXObserverRef)obs, elem, evt->notification, refcon);
                } else if (obs->callback_with_info) {
                    obs->callback_with_info((AXObserverRef)obs, elem, evt->notification, NULL, refcon);
                }
                CFRelease(elem);
            }
        }
        CFRelease(evt->notification);
        free(evt);
    }
}

static void *ax_obs_thread(void *arg) {
    struct __AXObserver *obs = (struct __AXObserver *)arg;
    while (!atomic_load(&obs->stop_flag)) {
        int cfd = accept(obs->listen_fd, NULL, NULL);
        if (cfd < 0) {
            if (errno == EINTR) continue;
            break;
        }
        uint32_t net_len = 0;
        if (ax_read_all(cfd, &net_len, 4) == 0) {
            uint32_t len = ntohl(net_len);
            if (len > 0 && len <= 1024 * 1024) {
                uint8_t *buf = (uint8_t *)malloc(len);
                if (buf && ax_read_all(cfd, buf, len) == 0) {
                    CFDataRef data = CFDataCreateWithBytesNoCopy(
                        kCFAllocatorDefault, buf, (CFIndex)len, kCFAllocatorNull);
                    CFPropertyListRef pl = CFPropertyListCreateWithData(
                        kCFAllocatorDefault, data, kCFPropertyListImmutable, NULL, NULL);
                    CFRelease(data);
                    if (pl && CFGetTypeID(pl) == CFDictionaryGetTypeID()) {
                        CFDictionaryRef d = (CFDictionaryRef)pl;
                        CFTypeRef notif = CFDictionaryGetValue(d, CFSTR("notification"));
                        if (notif && CFGetTypeID(notif) == CFStringGetTypeID()) {
                            ax_obs_evt_t *evt = (ax_obs_evt_t *)calloc(1, sizeof(*evt));
                            if (evt) {
                                evt->pid = (pid_t)cfdict_get_i32(d, CFSTR("pid"));
                                evt->token = (uint64_t)cfdict_get_i64(d, CFSTR("token"));
                                evt->notification = (CFStringRef)CFRetain(notif);

                                pthread_mutex_lock(&obs->lock);
                                if (obs->evts_tail) {
                                    obs->evts_tail->next = evt;
                                    obs->evts_tail = evt;
                                } else {
                                    obs->evts_head = obs->evts_tail = evt;
                                }
                                if (obs->source) {
                                    CFRunLoopSourceSignal(obs->source);
                                    for (ax_obs_rl_t *r = obs->runloops; r; r = r->next) {
                                        CFRunLoopWakeUp(r->rl);
                                    }
                                }
                                pthread_mutex_unlock(&obs->lock);
                            }
                        }
                    }
                    if (pl) CFRelease(pl);
                }
                free(buf);
            }
        }
        close(cfd);
    }
    return NULL;
}

static void ax_obs_finalize(CFTypeRef cf) {
    struct __AXObserver *obs = (struct __AXObserver *)cf;
    atomic_store(&obs->stop_flag, 1);
    if (obs->listen_fd >= 0) {
        shutdown(obs->listen_fd, SHUT_RDWR);
        close(obs->listen_fd);
        obs->listen_fd = -1;
    }
    if (obs->sock_path[0]) {
        unlink(obs->sock_path);
        obs->sock_path[0] = '\0';
    }
    if (obs->thread_started) {
        pthread_join(obs->thread, NULL);
        obs->thread_started = 0;
    }
    if (obs->source) {
        CFRunLoopSourceInvalidate(obs->source);
        CFRelease(obs->source);
        obs->source = NULL;
    }
    pthread_mutex_lock(&obs->lock);
    while (obs->regs) {
        ax_obs_reg_t *r = obs->regs;
        obs->regs = r->next;
        CFRelease(r->notification);
        free(r);
    }
    while (obs->evts_head) {
        ax_obs_evt_t *e = obs->evts_head;
        obs->evts_head = e->next;
        CFRelease(e->notification);
        free(e);
    }
    obs->evts_tail = NULL;
    while (obs->runloops) {
        ax_obs_rl_t *rl = obs->runloops;
        obs->runloops = rl->next;
        free(rl);
    }
    pthread_mutex_unlock(&obs->lock);
    pthread_mutex_destroy(&obs->lock);
}

static const CFRuntimeClass g_ax_obs_class = {
    .version = 0,
    .className = "AXObserver",
    .init = NULL,
    .copy = NULL,
    .finalize = ax_obs_finalize,
    .equal = NULL,
    .hash = NULL,
    .copyFormattingDesc = NULL,
    .copyDebugDesc = NULL,
};

static void ax_obs_init_type(void) {
    g_ax_obs_type_id = _CFRuntimeRegisterClass(&g_ax_obs_class);
}

CFTypeID AXObserverGetTypeID(void) {
    pthread_once(&g_ax_obs_once, ax_obs_init_type);
    return g_ax_obs_type_id;
}

static AXError ax_obs_create_common(pid_t application, AXObserverCallback cb,
                                    AXObserverCallbackWithInfo cbInfo, AXObserverRef *outObserver) {
    if (application <= 0 || (!cb && !cbInfo) || !outObserver) {
        return kAXErrorIllegalArgument;
    }
    *outObserver = NULL;

    CFTypeID tid = AXObserverGetTypeID();
    struct __AXObserver *obs = (struct __AXObserver *)_CFRuntimeCreateInstance(
        kCFAllocatorDefault, tid, sizeof(struct __AXObserver) - sizeof(CFRuntimeBase), NULL);
    if (!obs) return kAXErrorFailure;

    obs->app_pid = application;
    obs->callback = cb;
    obs->callback_with_info = cbInfo;
    obs->listen_fd = -1;
    obs->sock_path[0] = '\0';
    obs->thread_started = 0;
    atomic_init(&obs->stop_flag, 0);
    pthread_mutex_init(&obs->lock, NULL);
    obs->regs = NULL;
    obs->evts_head = obs->evts_tail = NULL;
    obs->runloops = NULL;
    obs->source = NULL;

    unsigned int seq = atomic_fetch_add(&g_ax_obs_seq, 1);
    snprintf(obs->sock_path, sizeof(obs->sock_path), "/tmp/eden-ax-obs-%d-%u.sock", (int)getpid(), seq);
    unlink(obs->sock_path);

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        CFRelease(obs);
        return kAXErrorFailure;
    }
    struct sockaddr_un sun;
    memset(&sun, 0, sizeof(sun));
    sun.sun_family = AF_UNIX;
    strncpy(sun.sun_path, obs->sock_path, sizeof(sun.sun_path) - 1);
    if (bind(fd, (struct sockaddr *)&sun, sizeof(sun)) < 0 || listen(fd, 16) < 0) {
        close(fd);
        unlink(obs->sock_path);
        obs->sock_path[0] = '\0';
        CFRelease(obs);
        return kAXErrorFailure;
    }
    chmod(obs->sock_path, 0600);
    obs->listen_fd = fd;

    CFRunLoopSourceContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.version = 0;
    ctx.info = obs;
    ctx.schedule = ax_obs_schedule;
    ctx.cancel = ax_obs_cancel;
    ctx.perform = ax_obs_perform;
    obs->source = CFRunLoopSourceCreate(kCFAllocatorDefault, 0, &ctx);
    if (!obs->source) {
        CFRelease(obs);
        return kAXErrorFailure;
    }

    if (pthread_create(&obs->thread, NULL, ax_obs_thread, obs) != 0) {
        CFRelease(obs);
        return kAXErrorFailure;
    }
    obs->thread_started = 1;

    *outObserver = (AXObserverRef)obs;
    return kAXErrorSuccess;
}

AXError AXObserverCreate(pid_t application, AXObserverCallback callback, AXObserverRef *outObserver) {
    return ax_obs_create_common(application, callback, NULL, outObserver);
}

AXError AXObserverCreateWithInfoCallback(pid_t application, AXObserverCallbackWithInfo callback,
                                         AXObserverRef *outObserver) {
    return ax_obs_create_common(application, NULL, callback, outObserver);
}

AXError AXObserverAddNotification(AXObserverRef observer, AXUIElementRef element,
                                  CFStringRef notification, void *refcon) {
    if (!observer || !element || !notification ||
        CFGetTypeID(observer) != AXObserverGetTypeID() ||
        CFGetTypeID(element) != AXUIElementGetTypeID()) {
        return kAXErrorIllegalArgument;
    }

    pthread_mutex_lock(&observer->lock);
    for (ax_obs_reg_t *r = observer->regs; r; r = r->next) {
        if (r->token == element->token && CFEqual(r->notification, notification)) {
            pthread_mutex_unlock(&observer->lock);
            return kAXErrorNotificationAlreadyRegistered;
        }
    }
    ax_obs_reg_t *reg = (ax_obs_reg_t *)calloc(1, sizeof(*reg));
    if (!reg) {
        pthread_mutex_unlock(&observer->lock);
        return kAXErrorFailure;
    }
    reg->pid = element->pid;
    reg->token = element->token;
    reg->notification = (CFStringRef)CFRetain(notification);
    reg->refcon = refcon;
    reg->next = observer->regs;
    observer->regs = reg;
    pthread_mutex_unlock(&observer->lock);

    CFMutableDictionaryRef req = ax_make_req(CFSTR("add_observer"), element->token);
    CFStringRef obsPath = CFStringCreateWithCString(kCFAllocatorDefault, observer->sock_path, kCFStringEncodingUTF8);
    CFDictionarySetValue(req, CFSTR("notification"), notification);
    CFDictionarySetValue(req, CFSTR("obs_path"), obsPath);
    CFRelease(obsPath);

    AXError netErr = kAXErrorCannotComplete;
    CFDictionaryRef resp = ax_rpc(element->pid ? element->pid : observer->app_pid, 3.0f, req, &netErr);
    CFRelease(req);
    if (!resp) return netErr;
    AXError err = (AXError)cfdict_get_i32(resp, CFSTR("err"));
    CFRelease(resp);
    return err;
}

AXError AXObserverRemoveNotification(AXObserverRef observer, AXUIElementRef element, CFStringRef notification) {
    if (!observer || !element || !notification ||
        CFGetTypeID(observer) != AXObserverGetTypeID() ||
        CFGetTypeID(element) != AXUIElementGetTypeID()) {
        return kAXErrorIllegalArgument;
    }

    int found = 0;
    pthread_mutex_lock(&observer->lock);
    ax_obs_reg_t **pp = &observer->regs;
    while (*pp) {
        if ((*pp)->token == element->token && CFEqual((*pp)->notification, notification)) {
            ax_obs_reg_t *dead = *pp;
            *pp = dead->next;
            CFRelease(dead->notification);
            free(dead);
            found = 1;
            break;
        }
        pp = &(*pp)->next;
    }
    pthread_mutex_unlock(&observer->lock);

    if (!found) return kAXErrorNotificationNotRegistered;

    CFMutableDictionaryRef req = ax_make_req(CFSTR("remove_observer"), element->token);
    CFStringRef obsPath = CFStringCreateWithCString(kCFAllocatorDefault, observer->sock_path, kCFStringEncodingUTF8);
    CFDictionarySetValue(req, CFSTR("notification"), notification);
    CFDictionarySetValue(req, CFSTR("obs_path"), obsPath);
    CFRelease(obsPath);

    AXError netErr = kAXErrorCannotComplete;
    CFDictionaryRef resp = ax_rpc(element->pid ? element->pid : observer->app_pid, 3.0f, req, &netErr);
    CFRelease(req);
    if (resp) CFRelease(resp);
    return kAXErrorSuccess;
}

CFRunLoopSourceRef AXObserverGetRunLoopSource(AXObserverRef observer) {
    if (!observer || CFGetTypeID(observer) != AXObserverGetTypeID()) return NULL;
    return observer->source;
}
