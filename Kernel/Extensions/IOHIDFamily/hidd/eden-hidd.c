/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * eden W2: ravyn hidd daemon (CANON Phase 4A).
 *
 * Owns com.apple.iohideventsystem. For each IOHIDEventService in the
 * registry it opens the kernel IOHIDEventServiceUserClient, drains the
 * shared IOSharedDataQueue, and forwards serialized queue elements to
 * registered IOHIDEventSystemClient Mach clients. See W2HIDWire.h and
 * Docs/hid/W2.md. The Apple hidd.c (IOHIDEventSystem API) is not used:
 * that userspace API is an empty import in this tree.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/IODataQueueClient.h>
#include <mach/mach.h>
#include <mach/bootstrap.h>
#include <servers/bootstrap.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include "eden_hidd_coalesce.h"
#include "eden_hidd_fnkeys.h"
#include <sys/codesign.h>
#include "W2HIDWire.h"

/* Structured unified logging (libsystem_trace -> /var/run/logd.sock) */
typedef struct os_log_s *eden_os_log_t;
extern eden_os_log_t os_log_create(const char *subsystem, const char *category);
extern void _os_log_internal(void *dso, eden_os_log_t log, uint8_t type, const char *fmt, ...);
extern void _os_log_info(void *dso, eden_os_log_t log, const char *fmt, ...);
extern void _os_log_error(void *dso, eden_os_log_t log, const char *fmt, ...);
#define HIDD_LOG(fmt, ...)       _os_log_internal(NULL, g_oslog, 0x00, (fmt), ##__VA_ARGS__)
#define HIDD_LOG_INFO(fmt, ...)  _os_log_info(NULL, g_oslog, (fmt), ##__VA_ARGS__)
#define HIDD_LOG_ERROR(fmt, ...) _os_log_error(NULL, g_oslog, (fmt), ##__VA_ARGS__)

static eden_os_log_t g_oslog = NULL;

static void *hidd_ready_oslog_thread(void *arg) {
    char *msg = (char *)arg;
    for (int i = 0; i < 200; i++) {
        if (access("/var/run/logd.sock", F_OK) == 0) {
            usleep(20000);
            HIDD_LOG("%s", msg);
            free(msg);
            return NULL;
        }
        usleep(50000);
    }
    HIDD_LOG("%s", msg);
    free(msg);
    return NULL;
}

static void hidd_emit_ready_oslog(const char *msg) {
    if (access("/var/run/logd.sock", F_OK) == 0) {
        HIDD_LOG("%s", msg);
        return;
    }
    char *copy = strdup(msg);
    if (!copy) {
        HIDD_LOG("%s", msg);
        return;
    }
    pthread_t th;
    if (pthread_create(&th, NULL, hidd_ready_oslog_thread, copy) == 0) {
        pthread_detach(th);
    } else {
        HIDD_LOG("%s", copy);
        free(copy);
    }
}

#define kIOHIDEventServiceUserClientOpen 0
#define W2_ESUC_TYPE 'esuc'

typedef struct {
    io_service_t service;
    io_connect_t conn;
    void *queueBase;
    mach_port_t notifyPort;
    CFMachPortRef machPort;
    CFRunLoopSourceRef source;
    uint64_t registryID;
    uint32_t usagePage;
    uint32_t usage;
    uint32_t vendorID;
    uint32_t productID;
    uint32_t lastBtn;
    char product[64];
} W2Service;

typedef struct {
    mach_port_t eventPort;
    uint32_t clientType;
    eden_hidd_dqueue_t *dqueue;
} W2Client;

static W2Service gServices[32];
static int gServiceCount = 0; /* active slots are those with service != NULL */
static W2Client gClients[64];
static int gClientCount = 0;
static CFRunLoopTimerRef gFlushTimer = NULL;
static mach_port_t gServerPort = MACH_PORT_NULL;
static CFMachPortRef gServerMachPort = NULL;
static IONotificationPortRef gNotifyPort = NULL;
static int gEventLogCount = 0;

/* Live runtime HID settings (persisted to W2_HID_PREFS_PATH) */
typedef struct {
    int64_t keyRepeatNs;         /* HIDKeyRepeat (ns, default ~33.3ms) */
    int64_t initialKeyRepeatNs;  /* HIDInitialKeyRepeat (ns, default ~416.7ms) */
    double  mouseAccel;          /* HIDMouseAcceleration (clamped [0.125..8.0]) */
    double  pointerResolution;   /* HIDPointerResolution */
    bool    naturalScroll;       /* com.apple.swipescrolldirection */
    bool    fnStandardFKeys;     /* com.apple.keyboard.fnState */
    CFMutableDictionaryRef extra;
} W2HidSettings;

static W2HidSettings gHidSettings = {
    .keyRepeatNs        = 33333333LL,
    .initialKeyRepeatNs = 416666666LL,
    .mouseAccel         = 1.0,
    .pointerResolution  = 1.0,
    .naturalScroll      = true,
    .fnStandardFKeys    = false,
    .extra              = NULL,
};

static eden_hidd_fn_state_t gFnState = {
    .fn_held = false,
    .fn_standard_fkeys = false,
};

static double __clampPointerScale(double v)
{
    if (v < 0.125) return 0.125;
    if (v > 8.0)   return 8.0;
    return v;
}

static void __saveHidSettings(void)
{
    const char *path = getenv("EDEN_HID_PREFS_PATH");
    if (!path || !path[0]) path = W2_HID_PREFS_PATH;
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!dict) return;
    if (gHidSettings.extra) {
        CFIndex n = CFDictionaryGetCount(gHidSettings.extra);
        if (n > 0) {
            const void **keys = (const void **)malloc((size_t)n * sizeof(void *));
            const void **vals = (const void **)malloc((size_t)n * sizeof(void *));
            if (keys && vals) {
                CFDictionaryGetKeysAndValues(gHidSettings.extra, keys, vals);
                for (CFIndex i = 0; i < n; i++)
                    CFDictionarySetValue(dict, keys[i], vals[i]);
            }
            free(keys); free(vals);
        }
    }
    CFNumberRef nRep = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &gHidSettings.keyRepeatNs);
    CFNumberRef nInit = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &gHidSettings.initialKeyRepeatNs);
    CFNumberRef nAcc = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &gHidSettings.mouseAccel);
    CFNumberRef nRes = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &gHidSettings.pointerResolution);
    if (nRep)  { CFDictionarySetValue(dict, CFSTR("HIDKeyRepeat"), nRep); CFRelease(nRep); }
    if (nInit) { CFDictionarySetValue(dict, CFSTR("HIDInitialKeyRepeat"), nInit); CFRelease(nInit); }
    if (nAcc)  { CFDictionarySetValue(dict, CFSTR("HIDMouseAcceleration"), nAcc); CFRelease(nAcc); }
    if (nRes)  { CFDictionarySetValue(dict, CFSTR("HIDPointerResolution"), nRes); CFRelease(nRes); }
    CFDictionarySetValue(dict, CFSTR("com.apple.swipescrolldirection"),
                         gHidSettings.naturalScroll ? kCFBooleanTrue : kCFBooleanFalse);
    CFDictionarySetValue(dict, CFSTR("com.apple.keyboard.fnState"),
                         gHidSettings.fnStandardFKeys ? kCFBooleanTrue : kCFBooleanFalse);

    CFDataRef xml = CFPropertyListCreateData(kCFAllocatorDefault, dict,
                                             kCFPropertyListXMLFormat_v1_0, 0, NULL);
    CFRelease(dict);
    if (!xml) return;

    mkdir("/Library", 0755);
    mkdir("/Library/Preferences", 0755);
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s.tmp.%d", path, (int)getpid());
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        const UInt8 *p = CFDataGetBytePtr(xml);
        CFIndex rem = CFDataGetLength(xml);
        bool ok = true;
        while (rem > 0) {
            ssize_t w = write(fd, p, (size_t)rem);
            if (w <= 0) { ok = false; break; }
            p += w; rem -= w;
        }
        if (ok) (void)fsync(fd);
        close(fd);
        if (ok) (void)rename(tmp, path);
        else (void)unlink(tmp);
    }
    CFRelease(xml);
}

static void __loadHidSettings(void)
{
    const char *path = getenv("EDEN_HID_PREFS_PATH");
    if (!path || !path[0]) path = W2_HID_PREFS_PATH;
    int fd = open(path, O_RDONLY);
    if (fd < 0) return;
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size <= 0 || st.st_size > 1048576) { close(fd); return; }
    uint8_t *buf = (uint8_t *)malloc((size_t)st.st_size);
    if (!buf) { close(fd); return; }
    ssize_t n = read(fd, buf, (size_t)st.st_size);
    close(fd);
    if (n != st.st_size) { free(buf); return; }
    CFDataRef data = CFDataCreate(kCFAllocatorDefault, buf, (CFIndex)n);
    free(buf);
    if (!data) return;
    CFPropertyListRef pl = CFPropertyListCreateWithData(kCFAllocatorDefault, data,
                                                        kCFPropertyListImmutable, NULL, NULL);
    CFRelease(data);
    if (!pl || CFGetTypeID(pl) != CFDictionaryGetTypeID()) {
        if (pl) CFRelease(pl);
        return;
    }
    CFDictionaryRef dict = (CFDictionaryRef)pl;
    CFTypeRef v;
    if ((v = CFDictionaryGetValue(dict, CFSTR("HIDKeyRepeat"))) && CFGetTypeID(v) == CFNumberGetTypeID())
        CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &gHidSettings.keyRepeatNs);
    if ((v = CFDictionaryGetValue(dict, CFSTR("HIDInitialKeyRepeat"))) && CFGetTypeID(v) == CFNumberGetTypeID())
        CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &gHidSettings.initialKeyRepeatNs);
    if ((v = CFDictionaryGetValue(dict, CFSTR("HIDMouseAcceleration"))) && CFGetTypeID(v) == CFNumberGetTypeID()) {
        double d = 1.0;
        CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, &d);
        gHidSettings.mouseAccel = __clampPointerScale(d);
    }
    if ((v = CFDictionaryGetValue(dict, CFSTR("HIDPointerResolution"))) && CFGetTypeID(v) == CFNumberGetTypeID()) {
        double d = 1.0;
        CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, &d);
        gHidSettings.pointerResolution = d;
    }
    if ((v = CFDictionaryGetValue(dict, CFSTR("com.apple.swipescrolldirection"))) && CFGetTypeID(v) == CFBooleanGetTypeID())
        gHidSettings.naturalScroll = CFBooleanGetValue((CFBooleanRef)v);
    if ((v = CFDictionaryGetValue(dict, CFSTR("com.apple.keyboard.fnState"))) && CFGetTypeID(v) == CFBooleanGetTypeID()) {
        gHidSettings.fnStandardFKeys = CFBooleanGetValue((CFBooleanRef)v);
        gFnState.fn_standard_fkeys = gHidSettings.fnStandardFKeys;
    }
    CFRelease(pl);
}

static uint32_t __propNumber(io_service_t svc, const char *key, const char *fallback)
{
    CFStringRef k1 = CFStringCreateWithCString(kCFAllocatorDefault, key, kCFStringEncodingUTF8);
    CFTypeRef v = k1 ? IORegistryEntryCreateCFProperty(svc, k1, kCFAllocatorDefault, 0) : NULL;
    if (k1) CFRelease(k1);
    if (!v && fallback) {
        CFStringRef k2 = CFStringCreateWithCString(kCFAllocatorDefault, fallback, kCFStringEncodingUTF8);
        v = k2 ? IORegistryEntryCreateCFProperty(svc, k2, kCFAllocatorDefault, 0) : NULL;
        if (k2) CFRelease(k2);
    }
    uint32_t result = 0;
    if (v) {
        if (CFGetTypeID(v) == CFNumberGetTypeID())
            CFNumberGetValue(v, kCFNumberSInt32Type, &result);
        CFRelease(v);
    }
    return result;
}

static void __propString(io_service_t svc, const char *key, char *buf, size_t bufSize)
{
    buf[0] = 0;
    CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault, key, kCFStringEncodingUTF8);
    CFTypeRef v = k ? IORegistryEntryCreateCFProperty(svc, k, kCFAllocatorDefault, 0) : NULL;
    if (k) CFRelease(k);
    if (v) {
        if (CFGetTypeID(v) == CFStringGetTypeID())
            CFStringGetCString(v, buf, bufSize, kCFStringEncodingUTF8);
        CFRelease(v);
    }
}

/* Wire layout of single IOHIDPointerEventData inside W2QueueElement->payload */
typedef struct __attribute__((packed)) {
    uint32_t size;
    uint32_t type;       /* kIOHIDEventTypePointer == 11 */
    uint32_t options;
    int32_t  x;          /* IOFixed (16.16) */
    int32_t  y;          /* IOFixed (16.16) */
    int32_t  z;          /* IOFixed (16.16) */
    uint32_t buttonMask;
} W2PointerEventData;

#define W2_HID_EVENT_TYPE_POINTER 11u

static int __isPointerEvent(const uint8_t *bytes, uint32_t len,
                            uint64_t *outSender, uint32_t *outBtn,
                            uint32_t *outOpts, uint32_t *outPayloadOff)
{
    if (len < sizeof(W2QueueElement) + sizeof(W2PointerEventData))
        return 0;
    const W2QueueElement *qe = (const W2QueueElement *)bytes;
    if (qe->eventCount != 1)
        return 0;
    uint32_t off = (uint32_t)sizeof(W2QueueElement) + qe->attributeLength;
    if (off + sizeof(W2PointerEventData) > len)
        return 0;
    const W2PointerEventData *pe = (const W2PointerEventData *)(bytes + off);
    if (pe->type != W2_HID_EVENT_TYPE_POINTER)
        return 0;
    if (outSender) *outSender = qe->senderID;
    if (outBtn) *outBtn = pe->buttonMask;
    if (outOpts) *outOpts = pe->options;
    if (outPayloadOff) *outPayloadOff = off;
    return 1;
}

static kern_return_t __sendEventToClient(mach_port_t dest, const uint8_t *bytes,
                                         uint32_t len, mach_msg_timeout_t timeout_ms)
{
    char buf[sizeof(mach_msg_header_t) + 8 + W2_HID_MAX_EVENT_BYTES];
    mach_msg_header_t *h = (mach_msg_header_t *)buf;
    memset(buf, 0, sizeof(buf));
    h->msgh_bits = MACH_MSGH_BITS_REMOTE(MACH_MSG_TYPE_COPY_SEND);
    h->msgh_remote_port = dest;
    h->msgh_local_port = MACH_PORT_NULL;
    h->msgh_size = (mach_msg_size_t)(sizeof(mach_msg_header_t) + 8 + len);
    h->msgh_id = kW2MsgEvent;
    uint32_t *words = (uint32_t *)(buf + sizeof(mach_msg_header_t));
    words[0] = 0;
    words[1] = len;
    memcpy(buf + sizeof(mach_msg_header_t) + 8, bytes, len);
    return mach_msg(h, MACH_SEND_MSG | MACH_SEND_TIMEOUT, h->msgh_size, 0,
                    MACH_PORT_NULL, timeout_ms, MACH_PORT_NULL);
}

#define W2_HID_EVENT_TYPE_KEYBOARD     3u
#define W2_HID_EVENT_TYPE_SCROLL       6u
#define W2_HID_EVENT_TYPE_POINTER_REAL 17u

static void __applyFnKeysToEvent(uint32_t vendorID, uint8_t *buf, uint32_t len)
{
    if (len < sizeof(W2QueueElement) + 24u)
        return;
    W2QueueElement *qe = (W2QueueElement *)buf;
    uint32_t off = (uint32_t)sizeof(W2QueueElement) + qe->attributeLength;
    uint32_t count = qe->eventCount;
    for (uint32_t idx = 0; idx < count && off + 16u <= len; idx++) {
        uint32_t evSize = 0, evType = 0;
        memcpy(&evSize, buf + off + 0u, 4u);
        memcpy(&evType, buf + off + 4u, 4u);
        if (evSize < 16u || off + evSize > len)
            break;
        if (evType == W2_HID_EVENT_TYPE_KEYBOARD && evSize >= 24u && off + 24u <= len) {
            uint16_t usagePage = 0, usage = 0, outPage = 0, outUsage = 0;
            uint32_t down = 0;
            memcpy(&usagePage, buf + off + 16u, 2u);
            memcpy(&usage, buf + off + 18u, 2u);
            memcpy(&down, buf + off + 20u, 4u);
            gFnState.fn_standard_fkeys = gHidSettings.fnStandardFKeys;
            eden_hidd_media_action_t act = eden_hidd_fn_process_key(
                &gFnState, vendorID, usagePage, usage, down != 0u, &outPage, &outUsage);
            if (act != EDEN_MEDIA_NONE && act != EDEN_MEDIA_FN_MODIFIER) {
                memcpy(buf + off + 16u, &outPage, 2u);
                memcpy(buf + off + 18u, &outUsage, 2u);
            }
        }
        off += evSize;
    }
}

static void __applySettingsToEvent(uint8_t *buf, uint32_t len)
{
    if (len < sizeof(W2QueueElement) + 16) return;
    W2QueueElement *qe = (W2QueueElement *)buf;
    uint32_t off = (uint32_t)sizeof(W2QueueElement) + qe->attributeLength;
    uint32_t count = qe->eventCount;
    (void)eden_hidd_apply_scroll_settings(buf, len, off, count, gHidSettings.naturalScroll ? 1 : 0);
    for (uint32_t idx = 0; idx < count && off + 16 <= len; idx++) {
        uint32_t evSize = 0, evType = 0, evOpts = 0;
        memcpy(&evSize, buf + off + 0, 4);
        memcpy(&evType, buf + off + 4, 4);
        memcpy(&evOpts, buf + off + 8, 4);
        if (evSize < 16 || off + evSize > len) break;
        if ((evType == W2_HID_EVENT_TYPE_POINTER_REAL || evType == W2_HID_EVENT_TYPE_POINTER) &&
            evSize >= 32 && !(evOpts & 1u) && gHidSettings.mouseAccel != 1.0) {
            int32_t x = 0, y = 0;
            memcpy(&x, buf + off + 16, 4);
            memcpy(&y, buf + off + 20, 4);
            double sx = (double)x * gHidSettings.mouseAccel;
            double sy = (double)y * gHidSettings.mouseAccel;
            if (sx > 2147483647.0) sx = 2147483647.0;
            if (sx < -2147483648.0) sx = -2147483648.0;
            if (sy > 2147483647.0) sy = 2147483647.0;
            if (sy < -2147483648.0) sy = -2147483648.0;
            int32_t nx = (int32_t)sx;
            int32_t ny = (int32_t)sy;
            memcpy(buf + off + 16, &nx, 4);
            memcpy(buf + off + 20, &ny, 4);
        }
        off += evSize;
    }
}

static void __dropClient(W2Client *cl)
{
    if (cl->eventPort != MACH_PORT_NULL) {
        mach_port_deallocate(mach_task_self(), cl->eventPort);
        cl->eventPort = MACH_PORT_NULL;
    }
    cl->clientType = 0;
    if (cl->dqueue != NULL) {
        free(cl->dqueue);
        cl->dqueue = NULL;
    }
}

static int __sendNonblockingToClient(void *ctx, const uint8_t *bytes, uint32_t len)
{
    W2Client *cl = (W2Client *)ctx;
    kern_return_t kr = __sendEventToClient(cl->eventPort, bytes, len, 0);
    if (kr == KERN_SUCCESS)
        return EDEN_HIDD_SEND_OK;
    if (kr == MACH_SEND_INVALID_DEST || kr == MACH_SEND_INVALID_RIGHT)
        return EDEN_HIDD_SEND_DEAD;
    return EDEN_HIDD_SEND_FULL;
}

static void __flushTimerCallback(CFRunLoopTimerRef timer, void *info)
{
    (void)timer;
    (void)info;
    int anyPending = 0;
    for (int i = 0; i < gClientCount; i++) {
        W2Client *cl = &gClients[i];
        if (cl->eventPort == MACH_PORT_NULL || cl->dqueue == NULL)
            continue;
        int rc = eden_hidd_dqueue_flush(cl->dqueue, __sendNonblockingToClient, cl);
        if (rc == EDEN_HIDD_SEND_DEAD) {
            __dropClient(cl);
        } else if (cl->dqueue->count == 0u) {
            free(cl->dqueue);
            cl->dqueue = NULL;
        } else {
            anyPending = 1;
        }
    }
    if (!anyPending && gFlushTimer != NULL) {
        CFRunLoopTimerInvalidate(gFlushTimer);
        CFRelease(gFlushTimer);
        gFlushTimer = NULL;
    }
}

static void __armFlushTimer(void)
{
    if (gFlushTimer != NULL)
        return;
    gFlushTimer = CFRunLoopTimerCreate(kCFAllocatorDefault,
                                       CFAbsoluteTimeGetCurrent() + 0.015,
                                       0.015, 0, 0, __flushTimerCallback, NULL);
    if (gFlushTimer != NULL)
        CFRunLoopAddTimer(CFRunLoopGetCurrent(), gFlushTimer, kCFRunLoopCommonModes);
}

static void __forwardEvent(const uint8_t *bytes, uint32_t len, int isPureMotion)
{
    int i;
    if (len == 0 || len > W2_HID_MAX_EVENT_BYTES) return;
    uint8_t xform[W2_HID_MAX_EVENT_BYTES];
    memcpy(xform, bytes, len);
    __applySettingsToEvent(xform, len);
    if (!isPureMotion && gEventLogCount < 20) {
        printf("W2HIDD-EVENT len=%u\n", len);
        fflush(stdout);
        gEventLogCount++;
    }
    /* Never block hidd on any single client's Mach port: use 0ms non-blocking
     * sends for all clients. Pure pointer motion is dropped on MACH_SEND_TIMED_OUT;
     * discrete key/button/scroll events are buffered in a per-client FIFO queue
     * and flushed asynchronously via gFlushTimer so rapid keypresses are never
     * dropped during app stalls and a stalled app never delays other clients. */
    for (i = 0; i < gClientCount; i++) {
        W2Client *cl = &gClients[i];
        if (cl->eventPort == MACH_PORT_NULL)
            continue;
        if (cl->dqueue == NULL) {
            int rc = __sendNonblockingToClient(cl, xform, len);
            if (rc == EDEN_HIDD_SEND_DEAD) {
                __dropClient(cl);
            } else if (rc == EDEN_HIDD_SEND_FULL && !isPureMotion) {
                cl->dqueue = (eden_hidd_dqueue_t *)calloc(1u, sizeof(*cl->dqueue));
                if (cl->dqueue != NULL) {
                    eden_hidd_dqueue_init(cl->dqueue);
                    (void)eden_hidd_dqueue_push(cl->dqueue, xform, len);
                    __armFlushTimer();
                }
            }
        } else {
            int rc = eden_hidd_dqueue_deliver(cl->dqueue, xform, len, isPureMotion,
                                              __sendNonblockingToClient, cl);
            if (rc == EDEN_HIDD_SEND_DEAD) {
                __dropClient(cl);
            } else if (cl->dqueue->count == 0u) {
                free(cl->dqueue);
                cl->dqueue = NULL;
            } else {
                __armFlushTimer();
            }
        }
    }
}

#define W2_HID_BATCH_MAX      128u
#define W2_HID_PER_SVC_BATCH  32u

static int __serviceIsTablet(const W2Service *svc)
{
    return (strstr(svc->product, "Tablet") != NULL ||
            strstr(svc->product, "tablet") != NULL) ? 1 : 0;
}

static void __drainAllServices(void)
{
    static uint8_t batchBuf[W2_HID_BATCH_MAX][W2_HID_MAX_EVENT_BYTES];
    static uint32_t batchLen[W2_HID_BATCH_MAX];
    static eden_hidd_batch_meta_t batchMeta[W2_HID_BATCH_MAX];
    static uint32_t batchIdx[W2_HID_BATCH_MAX];
    static int batchIsPtr[W2_HID_BATCH_MAX];
    static eden_hidd_ptr_sample_t batchSample[W2_HID_BATCH_MAX];

    uint8_t pending[W2_HID_MAX_EVENT_BYTES];
    uint32_t pendingLen = 0;

    for (;;) {
        uint32_t count = 0;
        uint32_t seq = 0;

        for (int si = 0; si < 32 && count < W2_HID_BATCH_MAX; si++) {
            if (gServices[si].service == IO_OBJECT_NULL || gServices[si].queueBase == NULL)
                continue;
            int isTablet = __serviceIsTablet(&gServices[si]);
            uint32_t shadowBtn = gServices[si].lastBtn;

            for (uint32_t taken = 0; taken < W2_HID_PER_SVC_BATCH && count < W2_HID_BATCH_MAX; taken++) {
                uint32_t len = W2_HID_MAX_EVENT_BYTES;
                kern_return_t kr = IODataQueueDequeue(
                    (IODataQueueMemory *)gServices[si].queueBase, batchBuf[count], &len);
                if (kr != KERN_SUCCESS || len == 0)
                    break;
                if (len > W2_HID_MAX_EVENT_BYTES)
                    continue;

                uint64_t ts = 0;
                if (len >= sizeof(W2QueueElement))
                    ts = ((const W2QueueElement *)batchBuf[count])->timeStamp;

                uint64_t sid = 0;
                uint32_t btn = 0, opts = 0, off = 0;
                int isPtr = __isPointerEvent(batchBuf[count], len, &sid, &btn, &opts, &off);
                int isTabletMotion = 0;
                if (isPtr) {
                    const W2QueueElement *nqe = (const W2QueueElement *)batchBuf[count];
                    const W2PointerEventData *npe = (const W2PointerEventData *)(batchBuf[count] + off);
                    batchSample[count].sender_id = sid;
                    batchSample[count].timestamp = nqe->timeStamp;
                    batchSample[count].x = npe->x;
                    batchSample[count].y = npe->y;
                    batchSample[count].z = npe->z;
                    batchSample[count].btn = btn;
                    batchSample[count].opts = opts;
                    batchSample[count].off = off;
                    isTabletMotion = (isTablet && btn == shadowBtn) ? 1 : 0;
                    shadowBtn = btn;
                }

                batchLen[count] = len;
                batchIsPtr[count] = isPtr;
                batchMeta[count].timestamp = ts;
                batchMeta[count].service_idx = (uint32_t)si;
                batchMeta[count].seq = seq++;
                batchMeta[count].is_tablet_motion = isTabletMotion;
                batchIdx[count] = count;
                count++;
            }
        }

        if (count == 0)
            break;

        eden_hidd_sort_batch_indices(batchMeta, batchIdx, count);

        int activeSvc = -1;
        eden_hidd_coalescer_t coal;
        memset(&coal, 0, sizeof(coal));
        pendingLen = 0;

        for (uint32_t k = 0; k < count; k++) {
            uint32_t idx = batchIdx[k];
            int si = (int)batchMeta[idx].service_idx;
            if (activeSvc != si) {
                if (activeSvc >= 0) {
                    eden_hidd_ptr_sample_t flushed;
                    int flush_nb = 0;
                    if (eden_hidd_coalesce_finish(&coal, &flushed, &flush_nb))
                        __forwardEvent(pending, pendingLen, flush_nb);
                    gServices[activeSvc].lastBtn = coal.last_btn;
                }
                activeSvc = si;
                eden_hidd_coalesce_init(&coal, gServices[si].lastBtn,
                                        __serviceIsTablet(&gServices[si]));
                pendingLen = 0;
            }

            if (batchIsPtr[idx]) {
                eden_hidd_ptr_sample_t flushed;
                int flush_nb = 0;
                eden_hidd_action_t act =
                    eden_hidd_coalesce_step(&coal, &batchSample[idx], &flushed, &flush_nb);
                if (act == EDEN_HIDD_ACT_COALESCE) {
                    W2QueueElement *pqe = (W2QueueElement *)pending;
                    W2PointerEventData *ppe = (W2PointerEventData *)(pending + coal.pending.off);
                    pqe->timeStamp = coal.pending.timestamp;
                    ppe->x = coal.pending.x;
                    ppe->y = coal.pending.y;
                    ppe->z = coal.pending.z;
                    continue;
                }
                if (act == EDEN_HIDD_ACT_FLUSH_AND_BUFFER) {
                    __forwardEvent(pending, pendingLen, flush_nb);
                }
                memcpy(pending, batchBuf[idx], batchLen[idx]);
                pendingLen = batchLen[idx];
                continue;
            }

            eden_hidd_ptr_sample_t flushed;
            int flush_nb = 0;
            if (eden_hidd_coalesce_finish(&coal, &flushed, &flush_nb))
                __forwardEvent(pending, pendingLen, 0);
            __applyFnKeysToEvent(gServices[si].vendorID, batchBuf[idx], batchLen[idx]);
            __forwardEvent(batchBuf[idx], batchLen[idx], 0);
        }

        if (activeSvc >= 0) {
            eden_hidd_ptr_sample_t flushed;
            int flush_nb = 0;
            if (eden_hidd_coalesce_finish(&coal, &flushed, &flush_nb))
                __forwardEvent(pending, pendingLen, flush_nb);
            gServices[activeSvc].lastBtn = coal.last_btn;
        }
    }
}

static void __queueCallback(CFMachPortRef port, void *msg, CFIndex size, void *info)
{
    (void)port; (void)msg; (void)size; (void)info;
    __drainAllServices();
}

static void __closeService(W2Service *svc)
{
    int i;
    if (svc->source) {
        CFRunLoopRemoveSource(CFRunLoopGetCurrent(), svc->source, kCFRunLoopCommonModes);
        CFRelease(svc->source);
        svc->source = NULL;
    }
    if (svc->machPort) { CFMachPortInvalidate(svc->machPort); CFRelease(svc->machPort); svc->machPort = NULL; }
    if (svc->queueBase) {
        mach_vm_size_t qsize = 0;
        /* size recovered via ports teardown below; munmap with 0 is invalid,
           so unmap using the mapped size stored in the first queue word is
           unnecessary for daemon lifetime: leak the mapping on removal. */
        (void)qsize;
        svc->queueBase = NULL;
    }
    if (svc->notifyPort != MACH_PORT_NULL) { mach_port_destroy(mach_task_self(), svc->notifyPort); svc->notifyPort = MACH_PORT_NULL; }
    if (svc->conn != IO_OBJECT_NULL) { IOServiceClose(svc->conn); svc->conn = IO_OBJECT_NULL; }
    if (svc->service != IO_OBJECT_NULL) { IOObjectRelease(svc->service); svc->service = IO_OBJECT_NULL; }
    (void)i;
    memset(svc, 0, sizeof(*svc));
    gServiceCount--;
}

static bool __openService(io_service_t service)
{
    uint64_t existingID = 0;
    IORegistryEntryGetRegistryEntryID(service, &existingID);
    int ei;
    for (ei = 0; ei < 32; ei++) {
        if (gServices[ei].service != IO_OBJECT_NULL && gServices[ei].registryID == existingID) {
            IOObjectRelease(service);
            return true;
        }
    }
    W2Service svc;
    memset(&svc, 0, sizeof(svc));
    svc.service = service;
    svc.conn = IO_OBJECT_NULL;
    svc.notifyPort = MACH_PORT_NULL;
    svc.registryID = 0;
    IORegistryEntryGetRegistryEntryID(service, &svc.registryID);
    svc.usagePage = __propNumber(service, "DeviceUsagePage", "PrimaryUsagePage");
    svc.usage = __propNumber(service, "DeviceUsage", "PrimaryUsage");
    svc.vendorID = __propNumber(service, "VendorID", NULL);
    svc.productID = __propNumber(service, "ProductID", NULL);
    __propString(service, "Product", svc.product, sizeof(svc.product));

    kern_return_t kr = IOServiceOpen(service, mach_task_self(), W2_ESUC_TYPE, &svc.conn);
    if (kr != KERN_SUCCESS) {
        printf("W2HIDD-FAIL open service reg=%llu kr=0x%x\n", (unsigned long long)svc.registryID, kr);
        fflush(stdout);
        HIDD_LOG_ERROR("open service failed reg=%llu kr=0x%x", (unsigned long long)svc.registryID, kr);
        return false;
    }
    uint64_t scalars = 0;
    kr = IOConnectCallMethod(svc.conn, kIOHIDEventServiceUserClientOpen, &scalars, 1, NULL, 0, NULL, NULL, NULL, NULL);
    if (kr != KERN_SUCCESS) {
        printf("W2HIDD-FAIL userclient open reg=%llu kr=0x%x\n", (unsigned long long)svc.registryID, kr);
        fflush(stdout);
        HIDD_LOG_ERROR("userclient open failed reg=%llu kr=0x%x", (unsigned long long)svc.registryID, kr);
        IOServiceClose(svc.conn);
        return false;
    }
    mach_vm_address_t addr = 0;
    mach_vm_size_t size = 0;
    kr = IOConnectMapMemory(svc.conn, 0, mach_task_self(), &addr, &size, kIOMapAnywhere);
    if (kr != KERN_SUCCESS || addr == 0) {
        printf("W2HIDD-FAIL map queue reg=%llu kr=0x%x\n", (unsigned long long)svc.registryID, kr);
        fflush(stdout);
        HIDD_LOG_ERROR("map queue failed reg=%llu kr=0x%x", (unsigned long long)svc.registryID, kr);
        IOServiceClose(svc.conn);
        return false;
    }
    int slot = -1, si;
    for (si = 0; si < 32; si++) if (gServices[si].service == IO_OBJECT_NULL) { slot = si; break; }
    if (slot < 0) {
        fprintf(stderr, "W2HIDD-FAIL no free service slot\n");
        HIDD_LOG_ERROR("no free HID service slot");
        IOServiceClose(svc.conn);
        return false;
    }
    gServices[slot] = svc;
    svc.queueBase = (void *)addr;
    gServices[slot].queueBase = svc.queueBase;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &gServices[slot].notifyPort) == KERN_SUCCESS) {
        mach_port_insert_right(mach_task_self(), gServices[slot].notifyPort, gServices[slot].notifyPort, MACH_MSG_TYPE_MAKE_SEND);
        IOConnectSetNotificationPort(svc.conn, 0, gServices[slot].notifyPort, 0);
        CFMachPortContext ctx = { 0, &gServices[slot], NULL, NULL, NULL };
        Boolean shouldFree = false;
        gServices[slot].machPort = CFMachPortCreateWithPort(kCFAllocatorDefault, gServices[slot].notifyPort, __queueCallback, &ctx, &shouldFree);
        if (gServices[slot].machPort) {
            gServices[slot].source = CFMachPortCreateRunLoopSource(kCFAllocatorDefault, gServices[slot].machPort, 0);
            if (gServices[slot].source) CFRunLoopAddSource(CFRunLoopGetCurrent(), gServices[slot].source, kCFRunLoopCommonModes);
        }
    }
    gServiceCount++;
    printf("W2HIDD-SERVICE reg=%llu page=%u usage=%u product=%s\n",
        (unsigned long long)gServices[slot].registryID, gServices[slot].usagePage,
        gServices[slot].usage, gServices[slot].product);
    fflush(stdout);
    HIDD_LOG_INFO("hid service added reg=%llu page=%u usage=%u product=%s",
        (unsigned long long)gServices[slot].registryID, gServices[slot].usagePage,
        gServices[slot].usage, gServices[slot].product);
    __drainAllServices();
    return true;
}

static void __serviceAdded(void *refcon, io_iterator_t iterator)
{
    (void)refcon;
    io_service_t service;
    while ((service = IOIteratorNext(iterator)) != IO_OBJECT_NULL) {
        __openService(service);
    }
}

static void __serviceTerminated(void *refcon, io_iterator_t iterator)
{
    (void)refcon;
    io_service_t service;
    while ((service = IOIteratorNext(iterator)) != IO_OBJECT_NULL) {
        uint64_t regID = 0;
        IORegistryEntryGetRegistryEntryID(service, &regID);
        int i;
        for (i = 0; i < 32; i++) {
            if (gServices[i].service != IO_OBJECT_NULL && gServices[i].registryID == regID) {
                __closeService(&gServices[i]);
                break;
            }
        }
        IOObjectRelease(service);
    }
}

static void __handleServerMessage(void *msgBytes, mach_msg_size_t msgSize)
{
    mach_msg_header_t *h = (mach_msg_header_t *)msgBytes;
    (void)msgSize;
    if (h->msgh_id == kW2MsgRegister) {
        W2MsgPorts *m = (W2MsgPorts *)msgBytes;
        if (m->body.msgh_descriptor_count >= 1) {
            mach_port_t clientPort = m->ports[0].name;
            uint32_t clientType = 3;
            int slot = -1, ci;
            if (h->msgh_size >= sizeof(W2MsgPorts) + sizeof(uint32_t))
                memcpy(&clientType, (uint8_t *)msgBytes + sizeof(W2MsgPorts), sizeof(uint32_t));
            for (ci = 0; ci < gClientCount; ci++) {
                if (gClients[ci].eventPort == MACH_PORT_NULL) { slot = ci; break; }
            }
            if (slot < 0 && gClientCount < 64) slot = gClientCount++;
            if (slot >= 0) {
                gClients[slot].eventPort = clientPort;
                gClients[slot].clientType = clientType;
                char reply[sizeof(mach_msg_header_t) + 8];
                mach_msg_header_t *rh = (mach_msg_header_t *)reply;
                memset(reply, 0, sizeof(reply));
                rh->msgh_bits = MACH_MSGH_BITS_REMOTE(MACH_MSG_TYPE_COPY_SEND);
                rh->msgh_remote_port = clientPort;
                rh->msgh_local_port = MACH_PORT_NULL;
                rh->msgh_size = sizeof(reply);
                rh->msgh_id = kW2MsgRegisterReply;
                mach_msg(rh, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(reply), 0, MACH_PORT_NULL, 250, MACH_PORT_NULL);
                printf("W2HIDD-REGISTER type=%u slot=%d clients=%d\n", clientType, slot, gClientCount);
                fflush(stdout);
                HIDD_LOG_INFO("hid client registered type=%u slot=%d clients=%d", clientType, slot, gClientCount);
            } else {
                mach_port_deallocate(mach_task_self(), clientPort);
            }
        }
    } else if (h->msgh_id == kW2MsgCopyServices) {
        W2MsgPorts *m = (W2MsgPorts *)msgBytes;
        if (m->body.msgh_descriptor_count >= 1) {
            mach_port_t replyPort = m->ports[0].name;
            char reply[sizeof(mach_msg_header_t) + 8 + W2_HID_MAX_SERVICES * sizeof(W2ServiceEntry)];
            mach_msg_header_t *rh = (mach_msg_header_t *)reply;
            memset(reply, 0, sizeof(reply));
            uint32_t *words = (uint32_t *)(reply + sizeof(mach_msg_header_t));
            W2ServiceEntry *entries = (W2ServiceEntry *)(reply + sizeof(mach_msg_header_t) + 8);
            int i, count = 0;
            for (i = 0; i < 32 && count < W2_HID_MAX_SERVICES; i++) {
                if (gServices[i].service == IO_OBJECT_NULL) continue;
                entries[count].registryID = gServices[i].registryID;
                entries[count].usagePage = gServices[i].usagePage;
                entries[count].usage = gServices[i].usage;
                entries[count].vendorID = gServices[i].vendorID;
                entries[count].productID = gServices[i].productID;
                strncpy(entries[count].product, gServices[i].product, sizeof(entries[count].product) - 1);
                count++;
            }
            words[0] = (uint32_t)count;
            words[1] = 0;
            rh->msgh_bits = MACH_MSGH_BITS_REMOTE(MACH_MSG_TYPE_COPY_SEND);
            rh->msgh_remote_port = replyPort;
            rh->msgh_local_port = MACH_PORT_NULL;
            rh->msgh_size = (mach_msg_size_t)(sizeof(mach_msg_header_t) + 8 + count * sizeof(W2ServiceEntry));
            rh->msgh_id = kW2MsgServicesReply;
            kern_return_t rkr = mach_msg(rh, MACH_SEND_MSG | MACH_SEND_TIMEOUT, rh->msgh_size, 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
            printf("W2HIDD-REPLY count=%d kr=0x%x\n", count, rkr);
            fflush(stdout);
            mach_port_deallocate(mach_task_self(), replyPort);
        }
    } else if (h->msgh_id == kW2MsgDispatch) {
        uint32_t *words = (uint32_t *)((uint8_t *)msgBytes + sizeof(mach_msg_header_t));
        uint32_t len = words[1];
        if (len > 0 && len <= W2_HID_MAX_EVENT_BYTES &&
            sizeof(mach_msg_header_t) + 8 + len <= h->msgh_size) {
            printf("W2HIDD-DISPATCH type=%u len=%u\n", words[0], len);
            fflush(stdout);
            __forwardEvent((uint8_t *)msgBytes + sizeof(mach_msg_header_t) + 8, len, 0);
        }
    } else if (h->msgh_id == kW2MsgSetProperty && h->msgh_size >= sizeof(W2MsgPropReq)) {
        W2MsgPropReq *req = (W2MsgPropReq *)msgBytes;
        mach_port_t replyPort = (req->base.body.msgh_descriptor_count >= 1) ? req->base.ports[0].name : MACH_PORT_NULL;
        W2PropPayload *p = &req->prop;
        p->key[W2_HID_MAX_PROP_KEY - 1] = '\0';
        uint32_t status = 0;
        if (strcmp(p->key, "HIDKeyRepeat") == 0) {
            int64_t val = (p->valueType == kW2PropTypeDouble) ? (int64_t)p->doubleVal : p->intVal;
            if (val < 0) val = 0;
            gHidSettings.keyRepeatNs = val;
        } else if (strcmp(p->key, "HIDInitialKeyRepeat") == 0) {
            int64_t val = (p->valueType == kW2PropTypeDouble) ? (int64_t)p->doubleVal : p->intVal;
            if (val < 0) val = 0;
            gHidSettings.initialKeyRepeatNs = val;
        } else if (strcmp(p->key, "HIDMouseAcceleration") == 0) {
            double d = (p->valueType == kW2PropTypeDouble) ? p->doubleVal : (double)p->intVal;
            gHidSettings.mouseAccel = __clampPointerScale(d);
        } else if (strcmp(p->key, "HIDPointerResolution") == 0) {
            double d = (p->valueType == kW2PropTypeDouble) ? p->doubleVal : (double)p->intVal;
            gHidSettings.pointerResolution = d;
            if (d > 0.0 && d <= 8.0) gHidSettings.mouseAccel = __clampPointerScale(d);
        } else if (strcmp(p->key, "com.apple.swipescrolldirection") == 0) {
            gHidSettings.naturalScroll = (p->valueType == kW2PropTypeDouble) ? (p->doubleVal != 0.0) : (p->intVal != 0);
        } else if (strcmp(p->key, "com.apple.keyboard.fnState") == 0) {
            gHidSettings.fnStandardFKeys = (p->valueType == kW2PropTypeDouble) ? (p->doubleVal != 0.0) : (p->intVal != 0);
            gFnState.fn_standard_fkeys = gHidSettings.fnStandardFKeys;
        } else {
            if (!gHidSettings.extra)
                gHidSettings.extra = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
                    &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault, p->key, kCFStringEncodingUTF8);
            CFTypeRef val = NULL;
            if (p->valueType == kW2PropTypeBool) val = p->intVal ? kCFBooleanTrue : kCFBooleanFalse;
            else if (p->valueType == kW2PropTypeInt64) val = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &p->intVal);
            else if (p->valueType == kW2PropTypeDouble) val = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &p->doubleVal);
            else if (p->valueType == kW2PropTypeString) val = CFStringCreateWithBytes(kCFAllocatorDefault, p->data, p->dataLen <= W2_HID_MAX_PROP_DATA ? p->dataLen : W2_HID_MAX_PROP_DATA, kCFStringEncodingUTF8, false);
            if (k && val) {
                CFDictionarySetValue(gHidSettings.extra, k, val);
            }
            if (k) CFRelease(k);
            if (val && p->valueType != kW2PropTypeBool) CFRelease(val);
        }
        __saveHidSettings();
        if (replyPort != MACH_PORT_NULL) {
            W2MsgPropReply rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS_REMOTE(MACH_MSG_TYPE_COPY_SEND);
            rep.header.msgh_remote_port = replyPort;
            rep.header.msgh_local_port = MACH_PORT_NULL;
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_id = kW2MsgSetPropertyReply;
            rep.prop.status = status;
            (void)mach_msg(&rep.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(rep), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
            mach_port_deallocate(mach_task_self(), replyPort);
        }
    } else if (h->msgh_id == kW2MsgCopyProperty && h->msgh_size >= sizeof(W2MsgPropReq)) {
        W2MsgPropReq *req = (W2MsgPropReq *)msgBytes;
        mach_port_t replyPort = (req->base.body.msgh_descriptor_count >= 1) ? req->base.ports[0].name : MACH_PORT_NULL;
        req->prop.key[W2_HID_MAX_PROP_KEY - 1] = '\0';
        if (replyPort != MACH_PORT_NULL) {
            W2MsgPropReply rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS_REMOTE(MACH_MSG_TYPE_COPY_SEND);
            rep.header.msgh_remote_port = replyPort;
            rep.header.msgh_local_port = MACH_PORT_NULL;
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_id = kW2MsgCopyPropertyReply;
            strlcpy(rep.prop.key, req->prop.key, sizeof(rep.prop.key));
            if (strcmp(req->prop.key, "HIDKeyRepeat") == 0) {
                rep.prop.status = 0;
                rep.prop.valueType = kW2PropTypeInt64;
                rep.prop.intVal = gHidSettings.keyRepeatNs;
            } else if (strcmp(req->prop.key, "HIDInitialKeyRepeat") == 0) {
                rep.prop.status = 0;
                rep.prop.valueType = kW2PropTypeInt64;
                rep.prop.intVal = gHidSettings.initialKeyRepeatNs;
            } else if (strcmp(req->prop.key, "HIDMouseAcceleration") == 0) {
                rep.prop.status = 0;
                rep.prop.valueType = kW2PropTypeDouble;
                rep.prop.doubleVal = gHidSettings.mouseAccel;
            } else if (strcmp(req->prop.key, "HIDPointerResolution") == 0) {
                rep.prop.status = 0;
                rep.prop.valueType = kW2PropTypeDouble;
                rep.prop.doubleVal = gHidSettings.pointerResolution;
            } else if (strcmp(req->prop.key, "com.apple.swipescrolldirection") == 0) {
                rep.prop.status = 0;
                rep.prop.valueType = kW2PropTypeBool;
                rep.prop.intVal = gHidSettings.naturalScroll ? 1 : 0;
            } else if (strcmp(req->prop.key, "com.apple.keyboard.fnState") == 0) {
                rep.prop.status = 0;
                rep.prop.valueType = kW2PropTypeBool;
                rep.prop.intVal = gHidSettings.fnStandardFKeys ? 1 : 0;
            } else {
                rep.prop.status = 1;
                if (gHidSettings.extra) {
                    CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault, req->prop.key, kCFStringEncodingUTF8);
                    CFTypeRef v = k ? CFDictionaryGetValue(gHidSettings.extra, k) : NULL;
                    if (k) CFRelease(k);
                    if (v) {
                        CFTypeID tid = CFGetTypeID(v);
                        if (tid == CFBooleanGetTypeID()) {
                            rep.prop.status = 0; rep.prop.valueType = kW2PropTypeBool;
                            rep.prop.intVal = CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0;
                        } else if (tid == CFNumberGetTypeID()) {
                            rep.prop.status = 0;
                            if (CFNumberIsFloatType((CFNumberRef)v)) {
                                rep.prop.valueType = kW2PropTypeDouble;
                                CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, &rep.prop.doubleVal);
                            } else {
                                rep.prop.valueType = kW2PropTypeInt64;
                                CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &rep.prop.intVal);
                            }
                        } else if (tid == CFStringGetTypeID()) {
                            char sb[W2_HID_MAX_PROP_DATA];
                            if (CFStringGetCString((CFStringRef)v, sb, sizeof(sb), kCFStringEncodingUTF8)) {
                                rep.prop.status = 0; rep.prop.valueType = kW2PropTypeString;
                                rep.prop.dataLen = (uint32_t)strlen(sb);
                                memcpy(rep.prop.data, sb, rep.prop.dataLen);
                            }
                        }
                    }
                }
            }
            (void)mach_msg(&rep.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(rep), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
            mach_port_deallocate(mach_task_self(), replyPort);
        }
    }
}

static void __serverCallback(CFMachPortRef port, void *msg, CFIndex size, void *info)
{
    (void)port; (void)info;
    __handleServerMessage(msg, (mach_msg_size_t)size);
}

int main(int argc, char *argv[])
{
    g_oslog = os_log_create("com.apple.iohideventsystem", "hidd");
    (void)argc; (void)argv;
    setvbuf(stdout, NULL, _IOLBF, 0);
    __loadHidSettings();

    {
        uint32_t csflags = 0;
        char entBuf[4096];
        size_t entLen = 0;
        if (csops(getpid(), CS_OPS_STATUS, &csflags, sizeof(csflags)) == 0) {
            entLen = (size_t)csops(getpid(), CS_OPS_ENTITLEMENTS_BLOB, entBuf, sizeof(entBuf));
            printf("W2HIDD-CS flags=0x%x entitlements=%s\n", csflags,
                entLen > 0 && entLen != (size_t)-1 ? "present" : "absent");
            fflush(stdout);
        }
    }

    mach_port_t bootstrap = MACH_PORT_NULL;
    if (task_get_bootstrap_port(mach_task_self(), &bootstrap) != KERN_SUCCESS) {
        fprintf(stderr, "W2HIDD-FAIL bootstrap port\n");
        HIDD_LOG_ERROR("task_get_bootstrap_port failed");
        return 1;
    }
    /* launchd owns the name when the daemon plist is loaded: check in.
     * Started by hand (gate boot), register the name ourselves. */
    kern_return_t bkr = bootstrap_check_in(bootstrap, W2_HID_SERVICE_NAME, &gServerPort);
    if (bkr == BOOTSTRAP_SUCCESS) {
        printf("W2HIDD-CHECKIN ok service=%s\n", W2_HID_SERVICE_NAME);
        fflush(stdout);
        HIDD_LOG_INFO("bootstrap checkin ok service=%s", W2_HID_SERVICE_NAME);
    } else {
        printf("W2HIDD-CHECKIN fallback-register kr=0x%x service=%s\n", bkr, W2_HID_SERVICE_NAME);
        fflush(stdout);
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &gServerPort) != KERN_SUCCESS) {
            fprintf(stderr, "W2HIDD-FAIL allocate server port\n");
            HIDD_LOG_ERROR("allocate server port failed");
            return 1;
        }
        mach_port_insert_right(mach_task_self(), gServerPort, gServerPort, MACH_MSG_TYPE_MAKE_SEND);
        if (bootstrap_register(bootstrap, W2_HID_SERVICE_NAME, gServerPort) != BOOTSTRAP_SUCCESS) {
            fprintf(stderr, "W2HIDD-FAIL register %s\n", W2_HID_SERVICE_NAME);
            HIDD_LOG_ERROR("bootstrap_register failed service=%s", W2_HID_SERVICE_NAME);
            return 1;
        }
    }
    {
        CFMachPortContext ctx = { 0, NULL, NULL, NULL, NULL };
        Boolean shouldFree = false;
        gServerMachPort = CFMachPortCreateWithPort(kCFAllocatorDefault, gServerPort, __serverCallback, &ctx, &shouldFree);
        if (gServerMachPort) {
            CFRunLoopSourceRef src = CFMachPortCreateRunLoopSource(kCFAllocatorDefault, gServerMachPort, 0);
            if (src) CFRunLoopAddSource(CFRunLoopGetCurrent(), src, kCFRunLoopCommonModes);
        }
    }

    gNotifyPort = IONotificationPortCreate(kIOMasterPortDefault);
    if (!gNotifyPort) {
        fprintf(stderr, "W2HIDD-FAIL notification port\n");
        HIDD_LOG_ERROR("IONotificationPortCreate failed");
        return 1;
    }
    CFRunLoopAddSource(CFRunLoopGetCurrent(),
        IONotificationPortGetRunLoopSource(gNotifyPort), kCFRunLoopCommonModes);

    io_iterator_t added = IO_OBJECT_NULL, terminated = IO_OBJECT_NULL;
    CFMutableDictionaryRef matching = IOServiceMatching("IOHIDEventService");
    IOServiceAddMatchingNotification(gNotifyPort, kIOPublishNotification,
        matching, __serviceAdded, NULL, &added);
    IOServiceAddMatchingNotification(gNotifyPort, kIOTerminatedNotification,
        IOServiceMatching("IOHIDEventService"), __serviceTerminated, NULL, &terminated);
    if (added) __serviceAdded(NULL, added);

    printf("W2HIDD-READY services=%d\n", gServiceCount);
    fflush(stdout);
    {
        char ready_msg[192];
        snprintf(ready_msg, sizeof(ready_msg),
                 "hidd ready service=%s services=%d",
                 W2_HID_SERVICE_NAME, gServiceCount);
        hidd_emit_ready_oslog(ready_msg);
    }
    CFRunLoopRun();
    return 0;
}
