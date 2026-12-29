/*
 * eden W2: IOHIDEventSystemClient implementation over the hidd Mach
 * service (com.apple.iohideventsystem). See W2HIDWire.h and Docs/hid/W2.md.
 * API surface matches the Apple SPI used by IOHIDEventSystemMonitor and the
 * IOHIDFamily unit tests in this tree.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFRuntime.h>
#include <IOKit/hid/IOHIDEventTypes.h>
#include <IOKit/hidsystem/IOHIDServiceClient.h>
#include <mach/mach.h>
#include <mach/bootstrap.h>
#include <servers/bootstrap.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <Block.h>
#include "IOHIDEventSystemClientPrivate.h"
#include "IOHIDEvent.h"
#include "W2HIDWire.h"

extern IOHIDEventRef _IOHIDEventCreateWithQueueElement(CFAllocatorRef allocator, const void *bytes, uint32_t length);
extern IOHIDServiceClientRef _W2ServiceClientCreate(CFAllocatorRef allocator, uint64_t registryID,
    uint32_t usagePage, uint32_t usage, uint32_t vendorID, uint32_t productID, const char *product);
extern uint64_t IOHIDEventGetTimeStamp(IOHIDEventRef event);
extern uint64_t IOHIDEventGetSenderID(IOHIDEventRef event);
struct __IOHIDEventInternals;
struct IOHIDEvent;

struct __IOHIDEventSystemClient {
    CFRuntimeBase base;
    uint32_t clientType;
    mach_port_t serverPort;
    mach_port_t eventPort;
    CFMachPortRef machPort;
    CFRunLoopSourceRef source;
    IOHIDEventSystemClientEventCallback callback;
    void *cbTarget;
    void *cbRefcon;
    IOHIDEventBlock block;
    void *blkTarget;
    void *blkRefcon;
    IOHIDEventSystemClientEventFilterCallback filterCallback;
    void *filterTarget;
    void *filterRefcon;
    IOHIDEventFilterBlock filterBlock;
    void *filterBlkTarget;
    void *filterBlkRefcon;
    IOHIDEventSystemClientDeviceMatchingCallback deviceCallback;
    void *devTarget;
    void *devRefcon;
    IOHIDServiceClientBlock deviceBlock;
    void *devBlkTarget;
    void *devBlkRefcon;
    CFMutableDictionaryRef props;
    CFMutableArrayRef services;
    CFArrayRef matchingMultiple;
    CFDictionaryRef matching;
    dispatch_queue_t queue;
    volatile int queueThreadRun;
    pthread_t queueThread;
    void *data;
};

static void __clientRelease(CFTypeRef object);
static const CFRuntimeClass __clientClass = {
    0, "IOHIDEventSystemClient", NULL, NULL, __clientRelease, NULL, NULL, NULL, NULL, NULL, NULL
};
static CFTypeID __clientTypeID = _kCFRuntimeNotATypeID;
static pthread_once_t __clientInit = PTHREAD_ONCE_INIT;
static void __clientRegister(void) { __clientTypeID = _CFRuntimeRegisterClass(&__clientClass); }

CFTypeID IOHIDEventSystemClientGetTypeID(void)
{
    pthread_once(&__clientInit, __clientRegister);
    return __clientTypeID;
}

static void __logOnce(const char *msg)
{
    static int logged = 0;
    if (__sync_bool_compare_and_swap(&logged, 0, 1))
        fprintf(stderr, "[W2] %s\n", msg);
}

static mach_port_t __lookupService(void)
{
    mach_port_t bootstrap = MACH_PORT_NULL;
    mach_port_t port = MACH_PORT_NULL;
    if (task_get_bootstrap_port(mach_task_self(), &bootstrap) != KERN_SUCCESS)
        return MACH_PORT_NULL;
    if (bootstrap_look_up(bootstrap, W2_HID_SERVICE_NAME, &port) != BOOTSTRAP_SUCCESS)
        return MACH_PORT_NULL;
    return port;
}

static kern_return_t __sendPorts(mach_port_t remote, uint32_t kind, uint32_t clientType, mach_port_t portToSend)
{
    struct { W2MsgPorts base; uint32_t clientType; } msg;
    memset(&msg, 0, sizeof(msg));
    msg.base.header.msgh_bits = MACH_MSGH_BITS_REMOTE(MACH_MSG_TYPE_COPY_SEND) | MACH_MSGH_BITS_COMPLEX;
    msg.base.header.msgh_remote_port = remote;
    msg.base.header.msgh_local_port = MACH_PORT_NULL;
    msg.base.header.msgh_size = sizeof(msg);
    msg.base.header.msgh_id = kind;
    msg.base.body.msgh_descriptor_count = 1;
    msg.base.ports[0].name = portToSend;
    msg.base.ports[0].disposition = MACH_MSG_TYPE_COPY_SEND;
    msg.base.ports[0].type = MACH_MSG_PORT_DESCRIPTOR;
    msg.clientType = clientType;
    return mach_msg(&msg.base.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(msg), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
}

static kern_return_t __sendPlain(mach_port_t remote, uint32_t kind, const void *payload, uint32_t payloadLen)
{
    mach_msg_size_t size = (mach_msg_size_t)(sizeof(mach_msg_header_t) + 8 + payloadLen);
    char buf[sizeof(mach_msg_header_t) + 8 + W2_HID_MAX_EVENT_BYTES + W2_HID_MAX_SERVICES * sizeof(W2ServiceEntry)];
    mach_msg_header_t *h = (mach_msg_header_t *)buf;
    memset(buf, 0, sizeof(buf));
    h->msgh_bits = MACH_MSGH_BITS_REMOTE(MACH_MSG_TYPE_COPY_SEND);
    h->msgh_remote_port = remote;
    h->msgh_local_port = MACH_PORT_NULL;
    h->msgh_size = size;
    h->msgh_id = kind;
    uint32_t *words = (uint32_t *)(buf + sizeof(mach_msg_header_t));
    if (payloadLen >= 4) memcpy(words, payload, 4);
    if (payloadLen > 4) memcpy(words + 2, (const uint8_t *)payload + 4, payloadLen - 4);
    return mach_msg(h, MACH_SEND_MSG | MACH_SEND_TIMEOUT, size, 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
}

static void __clientRelease(CFTypeRef object)
{
    struct __IOHIDEventSystemClient *c = (struct __IOHIDEventSystemClient *)object;
    if (c->block) Block_release(c->block);
    if (c->filterBlock) Block_release(c->filterBlock);
    if (c->deviceBlock) Block_release(c->deviceBlock);
    if (c->source) CFRelease(c->source);
    if (c->machPort) CFRelease(c->machPort);
    if (c->props) CFRelease(c->props);
    if (c->services) CFRelease(c->services);
    if (c->matchingMultiple) CFRelease(c->matchingMultiple);
    if (c->matching) CFRelease(c->matching);
    if (c->serverPort != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), c->serverPort);
    if (c->eventPort != MACH_PORT_NULL) mach_port_destroy(mach_task_self(), c->eventPort);
    if (c->data) free(c->data);
}

static struct __IOHIDEventSystemClient *
__asClient(IOHIDEventSystemClientRef r)
{
    return (struct __IOHIDEventSystemClient *)r;
}

static void __fetchServices(struct __IOHIDEventSystemClient *c);
static Boolean __matchesSender(struct __IOHIDEventSystemClient *c, uint64_t senderID);

static bool __serviceMatchesDict(IOHIDServiceClientRef svc, CFDictionaryRef dict)
{
    if (!dict) return true;
    char buf[128];
    CFTypeRef page = IOHIDServiceClientCopyProperty(svc, CFSTR("DeviceUsagePage"));
    CFTypeRef usage = IOHIDServiceClientCopyProperty(svc, CFSTR("DeviceUsage"));
    bool ok = true;
    CFTypeRef wantPage = CFDictionaryGetValue(dict, CFSTR("DeviceUsagePage"));
    CFTypeRef wantUsage = CFDictionaryGetValue(dict, CFSTR("DeviceUsage"));
    if (wantPage && page) {
        int wp = 0, gp = 0;
        CFNumberGetValue(wantPage, kCFNumberIntType, &wp);
        CFNumberGetValue(page, kCFNumberIntType, &gp);
        ok = ok && (wp == gp);
    }
    if (wantUsage && usage) {
        int wu = 0, gu = 0;
        CFNumberGetValue(wantUsage, kCFNumberIntType, &wu);
        CFNumberGetValue(usage, kCFNumberIntType, &gu);
        ok = ok && (wu == gu);
    }
    if (page) CFRelease(page);
    if (usage) CFRelease(usage);
    (void)buf;
    return ok;
}

static Boolean __matchesSender(struct __IOHIDEventSystemClient *c, uint64_t senderID)
{
    if (!c->matching && !c->matchingMultiple) return true;
    if (!c->services) __fetchServices(c);
    IOHIDServiceClientRef found = NULL;
    if (c->services) {
        CFIndex i, n = CFArrayGetCount(c->services);
        for (i = 0; i < n; i++) {
            IOHIDServiceClientRef svc = (IOHIDServiceClientRef)CFArrayGetValueAtIndex(c->services, i);
            CFTypeRef rid = IOHIDServiceClientCopyProperty(svc, CFSTR("RegistryID"));
            uint64_t v = 0;
            if (rid) { CFNumberGetValue(rid, kCFNumberSInt64Type, &v); CFRelease(rid); }
            if (v == senderID) { found = svc; break; }
        }
    }
    if (!found) return true;
    if (c->matching) return __serviceMatchesDict(found, c->matching);
    if (!c->matchingMultiple) return true;
    CFIndex i, n = CFArrayGetCount(c->matchingMultiple);
    for (i = 0; i < n; i++) {
        CFDictionaryRef d = (CFDictionaryRef)CFArrayGetValueAtIndex(c->matchingMultiple, i);
        if (__serviceMatchesDict(found, d)) return true;
    }
    return false;
}

static void __deliver(struct __IOHIDEventSystemClient *c, IOHIDEventRef event)
{
    void *sender = NULL;
    if (c->filterCallback) {
        if (!c->filterCallback(c->filterTarget, c->filterRefcon, sender, event)) return;
    } else if (c->filterBlock) {
        if (!c->filterBlock(c->filterBlkTarget, c->filterBlkRefcon, sender, event)) return;
    }
    if (c->callback)
        c->callback(c->cbTarget, c->cbRefcon, sender, event);
    if (c->block)
        c->block(c->blkTarget, c->blkRefcon, sender, event);
}

static void __handleMessage(struct __IOHIDEventSystemClient *c, mach_msg_header_t *h)
{
    if (h->msgh_id == kW2MsgEvent) {
        uint8_t *payload = (uint8_t *)h + sizeof(mach_msg_header_t) + 8;
        uint32_t len = 0;
        memcpy(&len, (uint8_t *)h + sizeof(mach_msg_header_t) + 4, 4);
        if (len == 0 || len > W2_HID_MAX_EVENT_BYTES) return;
        uint64_t senderID = 0;
        if (len >= 16) memcpy(&senderID, payload + 8, 8);
        if (!__matchesSender(c, senderID)) return;
        IOHIDEventRef event = _IOHIDEventCreateWithQueueElement(kCFAllocatorDefault, payload, len);
        if (event) {
            __deliver(c, event);
            CFRelease(event);
        } else {
            fprintf(stderr, "W2IOHID-EVFAIL len=%u size=%u type=%u\n", len,
                len >= 32 ? *(uint32_t *)(payload + 28) : 0,
                len >= 36 ? *(uint32_t *)(payload + 32) : 0);
        }
    }
}

static void __drain(struct __IOHIDEventSystemClient *c)
{
    char buf[sizeof(mach_msg_header_t) + 8 + W2_HID_MAX_EVENT_BYTES + 64];
    for (;;) {
        mach_msg_header_t *h = (mach_msg_header_t *)buf;
        memset(buf, 0, sizeof(buf));
        h->msgh_local_port = c->eventPort;
        h->msgh_size = sizeof(buf);
        kern_return_t kr = mach_msg(h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(buf), c->eventPort, 0, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS) break;
        if (h->msgh_id == kW2MsgEvent) __handleMessage(c, h);
        else if (h->msgh_id == kW2MsgRegisterReply || h->msgh_id == kW2MsgServicesReply) {
            /* replies consumed synchronously by the requesting call */
        }
    }
}

static int __recvLogged = 0;
static void __machPortCallback(CFMachPortRef port, void *msg, CFIndex size, void *info)
{
    struct __IOHIDEventSystemClient *c = (struct __IOHIDEventSystemClient *)info;
    (void)port; (void)size;
    if (!__recvLogged) {
        __recvLogged = 1;
        fprintf(stderr, "W2IOHID-RECV id=%u\n", ((mach_msg_header_t *)msg)->msgh_id);
    }
    __handleMessage(c, (mach_msg_header_t *)msg);
    __drain(c);
}

static void *__queueThreadMain(void *arg)
{
    struct __IOHIDEventSystemClient *c = (struct __IOHIDEventSystemClient *)arg;
    char buf[sizeof(mach_msg_header_t) + 8 + W2_HID_MAX_EVENT_BYTES + 64];
    while (c->queueThreadRun) {
        mach_msg_header_t *h = (mach_msg_header_t *)buf;
        memset(buf, 0, sizeof(buf));
        h->msgh_local_port = c->eventPort;
        h->msgh_size = sizeof(buf);
        kern_return_t kr = mach_msg(h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(buf), c->eventPort, 50, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS) continue;
        if (h->msgh_id != kW2MsgEvent) continue;
        uint8_t *payload = (uint8_t *)h + sizeof(mach_msg_header_t) + 8;
        uint32_t len = 0;
        memcpy(&len, (uint8_t *)h + sizeof(mach_msg_header_t) + 4, 4);
        if (len == 0 || len > W2_HID_MAX_EVENT_BYTES) continue;
        uint8_t *copy = (uint8_t *)malloc(len);
        if (!copy) continue;
        memcpy(copy, payload, len);
        dispatch_queue_t q = c->queue;
        dispatch_async(q, ^{
            IOHIDEventRef event = _IOHIDEventCreateWithQueueElement(kCFAllocatorDefault, copy, len);
            if (event) {
                __deliver(c, event);
                CFRelease(event);
            }
            free(copy);
        });
    }
    return NULL;
}

static void __fetchServices(struct __IOHIDEventSystemClient *c)
{
    if (c->serverPort == MACH_PORT_NULL) return;
    mach_port_t replyPort = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &replyPort) != KERN_SUCCESS) return;
    mach_port_insert_right(mach_task_self(), replyPort, replyPort, MACH_MSG_TYPE_MAKE_SEND);
    kern_return_t skr = __sendPorts(c->serverPort, kW2MsgCopyServices, 0, replyPort);
    char buf[sizeof(mach_msg_header_t) + 8 + W2_HID_MAX_SERVICES * sizeof(W2ServiceEntry)];
    mach_msg_header_t *h = (mach_msg_header_t *)buf;
    memset(buf, 0, sizeof(buf));
    h->msgh_local_port = replyPort;
    h->msgh_size = sizeof(buf);
    kern_return_t kr = mach_msg(h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(buf), replyPort, 2000, MACH_PORT_NULL);
    fprintf(stderr, "W2IOHID-COPY send=0x%x rcv=0x%x id=%u\n", skr, kr, kr == KERN_SUCCESS ? h->msgh_id : 0);
    if (kr == KERN_SUCCESS && h->msgh_id == kW2MsgServicesReply) {
        uint32_t *words = (uint32_t *)((uint8_t *)h + sizeof(mach_msg_header_t));
        uint32_t count = words[0];
        W2ServiceEntry *entries = (W2ServiceEntry *)((uint8_t *)h + sizeof(mach_msg_header_t) + 8);
        if (c->services) CFRelease(c->services);
        c->services = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        uint32_t i;
        for (i = 0; i < count && i < W2_HID_MAX_SERVICES; i++) {
            IOHIDServiceClientRef svc = _W2ServiceClientCreate(kCFAllocatorDefault,
                entries[i].registryID, entries[i].usagePage, entries[i].usage,
                entries[i].vendorID, entries[i].productID, entries[i].product);
            if (svc) {
                CFArrayAppendValue(c->services, svc);
                CFRelease(svc);
            }
        }
        if (c->deviceCallback || c->deviceBlock) {
            CFIndex i2, n = CFArrayGetCount(c->services);
            for (i2 = 0; i2 < n; i2++) {
                IOHIDServiceClientRef svc = (IOHIDServiceClientRef)CFArrayGetValueAtIndex(c->services, i2);
                if (c->deviceCallback) c->deviceCallback(c->devTarget, c->devRefcon, svc);
                if (c->deviceBlock) c->deviceBlock(c->devBlkTarget, c->devBlkRefcon, svc);
            }
        }
    }
    mach_port_destroy(mach_task_self(), replyPort);
}

IOHIDEventSystemClientRef
IOHIDEventSystemClientCreateWithType(CFAllocatorRef allocator, IOHIDEventSystemClientType type, void *data)
{
    struct __IOHIDEventSystemClient *c = (struct __IOHIDEventSystemClient *)_CFRuntimeCreateInstance(
        allocator, IOHIDEventSystemClientGetTypeID(),
        sizeof(struct __IOHIDEventSystemClient) - sizeof(CFRuntimeBase), NULL);
    if (!c) return NULL;
    c->clientType = (uint32_t)type;
    c->serverPort = __lookupService();
    c->eventPort = MACH_PORT_NULL;
    c->props = CFDictionaryCreateMutable(allocator, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (data) c->data = data;
    if (c->serverPort == MACH_PORT_NULL) {
        __logOnce("hidd service com.apple.iohideventsystem not reachable; client created offline");
        return (IOHIDEventSystemClientRef)c;
    }
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &c->eventPort) == KERN_SUCCESS) {
        /* Raise the Mach port queue limit well above MACH_PORT_QLIMIT_DEFAULT (5)
         * so bursts of discrete key/button events are never dropped while an app
         * briefly stalls draining its event loop. */
        mach_port_limits_t limits;
        limits.mpl_qlimit = 512;
        (void)mach_port_set_attributes(mach_task_self(), c->eventPort,
            MACH_PORT_LIMITS_INFO, (mach_port_info_t)&limits, MACH_PORT_LIMITS_INFO_COUNT);
        mach_port_insert_right(mach_task_self(), c->eventPort, c->eventPort, MACH_MSG_TYPE_MAKE_SEND);
        __sendPorts(c->serverPort, kW2MsgRegister, c->clientType, c->eventPort);
    }
    __fetchServices(c);
    return (IOHIDEventSystemClientRef)c;
}

IOHIDEventSystemClientRef
IOHIDEventSystemClientCreateSimpleClient(CFAllocatorRef allocator)
{
    return IOHIDEventSystemClientCreateWithType(allocator, kIOHIDEventSystemClientTypePassive, NULL);
}

IOHIDEventSystemClientRef
IOHIDEventSystemClientCreate(CFAllocatorRef allocator)
{
    return IOHIDEventSystemClientCreateWithType(allocator, kIOHIDEventSystemClientTypePassive, NULL);
}

static bool __encodePropPayload(CFStringRef key, CFTypeRef property, W2PropPayload *out)
{
    memset(out, 0, sizeof(*out));
    if (!CFStringGetCString(key, out->key, sizeof(out->key), kCFStringEncodingUTF8))
        return false;
    if (!property) {
        out->valueType = kW2PropTypeNone;
        return true;
    }
    CFTypeID tid = CFGetTypeID(property);
    if (tid == CFBooleanGetTypeID()) {
        out->valueType = kW2PropTypeBool;
        out->intVal = CFBooleanGetValue((CFBooleanRef)property) ? 1 : 0;
        return true;
    }
    if (tid == CFNumberGetTypeID()) {
        if (CFNumberIsFloatType((CFNumberRef)property)) {
            double d = 0.0;
            CFNumberGetValue((CFNumberRef)property, kCFNumberDoubleType, &d);
            out->valueType = kW2PropTypeDouble;
            out->doubleVal = d;
        } else {
            int64_t v = 0;
            CFNumberGetValue((CFNumberRef)property, kCFNumberSInt64Type, &v);
            out->valueType = kW2PropTypeInt64;
            out->intVal = v;
        }
        return true;
    }
    if (tid == CFStringGetTypeID()) {
        char sbuf[W2_HID_MAX_PROP_DATA];
        if (CFStringGetCString((CFStringRef)property, sbuf, sizeof(sbuf), kCFStringEncodingUTF8)) {
            size_t slen = strlen(sbuf);
            if (slen > W2_HID_MAX_PROP_DATA) slen = W2_HID_MAX_PROP_DATA;
            out->valueType = kW2PropTypeString;
            out->dataLen = (uint32_t)slen;
            memcpy(out->data, sbuf, slen);
            return true;
        }
    }
    CFDataRef xml = CFPropertyListCreateData(kCFAllocatorDefault, property,
                                             kCFPropertyListXMLFormat_v1_0, 0, NULL);
    if (xml) {
        CFIndex n = CFDataGetLength(xml);
        if (n > 0 && (size_t)n <= W2_HID_MAX_PROP_DATA) {
            out->valueType = kW2PropTypePlist;
            out->dataLen = (uint32_t)n;
            memcpy(out->data, CFDataGetBytePtr(xml), (size_t)n);
            CFRelease(xml);
            return true;
        }
        CFRelease(xml);
    }
    return false;
}

static CFTypeRef __decodePropPayload(const W2PropPayload *in)
{
    if (!in || in->status != 0) return NULL;
    switch (in->valueType) {
    case kW2PropTypeBool:
        return in->intVal ? kCFBooleanTrue : kCFBooleanFalse;
    case kW2PropTypeInt64: {
        int64_t v = in->intVal;
        return CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &v);
    }
    case kW2PropTypeDouble: {
        double d = in->doubleVal;
        return CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &d);
    }
    case kW2PropTypeString: {
        uint32_t n = in->dataLen;
        if (n > W2_HID_MAX_PROP_DATA) n = W2_HID_MAX_PROP_DATA;
        return CFStringCreateWithBytes(kCFAllocatorDefault, in->data, (CFIndex)n,
                                       kCFStringEncodingUTF8, false);
    }
    case kW2PropTypePlist: {
        uint32_t n = in->dataLen;
        if (n == 0 || n > W2_HID_MAX_PROP_DATA) return NULL;
        CFDataRef d = CFDataCreate(kCFAllocatorDefault, in->data, (CFIndex)n);
        if (!d) return NULL;
        CFPropertyListRef pl = CFPropertyListCreateWithData(kCFAllocatorDefault, d,
                                                            kCFPropertyListImmutable, NULL, NULL);
        CFRelease(d);
        return pl;
    }
    default:
        return NULL;
    }
}

Boolean IOHIDEventSystemClientSetProperty(IOHIDEventSystemClientRef client, CFStringRef key, CFTypeRef property)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c || !key || !property) return false;
    if (!c->props)
        c->props = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(c->props, key, property);

    if (c->serverPort == MACH_PORT_NULL)
        c->serverPort = __lookupService();
    if (c->serverPort != MACH_PORT_NULL) {
        W2MsgPropReq req;
        memset(&req, 0, sizeof(req));
        if (!__encodePropPayload(key, property, &req.prop))
            return true;
        mach_port_t replyPort = MACH_PORT_NULL;
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &replyPort) == KERN_SUCCESS) {
            mach_port_insert_right(mach_task_self(), replyPort, replyPort, MACH_MSG_TYPE_MAKE_SEND);
            req.base.header.msgh_bits = MACH_MSGH_BITS_REMOTE(MACH_MSG_TYPE_COPY_SEND) | MACH_MSGH_BITS_COMPLEX;
            req.base.header.msgh_remote_port = c->serverPort;
            req.base.header.msgh_local_port = MACH_PORT_NULL;
            req.base.header.msgh_size = sizeof(req);
            req.base.header.msgh_id = kW2MsgSetProperty;
            req.base.body.msgh_descriptor_count = 1;
            req.base.ports[0].name = replyPort;
            req.base.ports[0].disposition = MACH_MSG_TYPE_COPY_SEND;
            req.base.ports[0].type = MACH_MSG_PORT_DESCRIPTOR;
            kern_return_t skr = mach_msg(&req.base.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                         sizeof(req), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
            bool ok = false;
            if (skr == KERN_SUCCESS) {
                struct { W2MsgPropReply msg; mach_msg_trailer_t trailer; char pad[64]; } rep;
                memset(&rep, 0, sizeof(rep));
                rep.msg.header.msgh_local_port = replyPort;
                rep.msg.header.msgh_size = sizeof(rep);
                kern_return_t rkr = mach_msg(&rep.msg.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                                             0, sizeof(rep), replyPort, 2000, MACH_PORT_NULL);
                if (rkr == KERN_SUCCESS && rep.msg.header.msgh_id == kW2MsgSetPropertyReply && rep.msg.prop.status == 0)
                    ok = true;
            }
            mach_port_destroy(mach_task_self(), replyPort);
            return ok;
        }
    }
    return true;
}

CFTypeRef IOHIDEventSystemClientCopyProperty(IOHIDEventSystemClientRef client, CFStringRef key)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c || !key) return NULL;
    char kbuf[W2_HID_MAX_PROP_KEY];
    if (CFStringGetCString(key, kbuf, sizeof(kbuf), kCFStringEncodingUTF8)) {
        if (!strcmp(kbuf, "IOHIDEventSystemClientIsUnresponsive"))
            return (CFTypeRef)kCFBooleanFalse;
        if (c->serverPort == MACH_PORT_NULL)
            c->serverPort = __lookupService();
        if (c->serverPort != MACH_PORT_NULL) {
            mach_port_t replyPort = MACH_PORT_NULL;
            if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &replyPort) == KERN_SUCCESS) {
                mach_port_insert_right(mach_task_self(), replyPort, replyPort, MACH_MSG_TYPE_MAKE_SEND);
                W2MsgPropReq req;
                memset(&req, 0, sizeof(req));
                req.base.header.msgh_bits = MACH_MSGH_BITS_REMOTE(MACH_MSG_TYPE_COPY_SEND) | MACH_MSGH_BITS_COMPLEX;
                req.base.header.msgh_remote_port = c->serverPort;
                req.base.header.msgh_local_port = MACH_PORT_NULL;
                req.base.header.msgh_size = sizeof(req);
                req.base.header.msgh_id = kW2MsgCopyProperty;
                req.base.body.msgh_descriptor_count = 1;
                req.base.ports[0].name = replyPort;
                req.base.ports[0].disposition = MACH_MSG_TYPE_COPY_SEND;
                req.base.ports[0].type = MACH_MSG_PORT_DESCRIPTOR;
                strlcpy(req.prop.key, kbuf, sizeof(req.prop.key));
                CFTypeRef result = NULL;
                kern_return_t skr = mach_msg(&req.base.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                             sizeof(req), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
                if (skr == KERN_SUCCESS) {
                    struct { W2MsgPropReply msg; mach_msg_trailer_t trailer; char pad[64]; } rep;
                    memset(&rep, 0, sizeof(rep));
                    rep.msg.header.msgh_local_port = replyPort;
                    rep.msg.header.msgh_size = sizeof(rep);
                    kern_return_t rkr = mach_msg(&rep.msg.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                                                 0, sizeof(rep), replyPort, 2000, MACH_PORT_NULL);
                    if (rkr == KERN_SUCCESS && rep.msg.header.msgh_id == kW2MsgCopyPropertyReply)
                        result = __decodePropPayload(&rep.msg.prop);
                }
                mach_port_destroy(mach_task_self(), replyPort);
                if (result) return result;
            }
        }
    }
    if (c->props) {
        CFTypeRef v = CFDictionaryGetValue(c->props, key);
        if (v) { CFRetain(v); return v; }
    }
    return NULL;
}

CFArrayRef IOHIDEventSystemClientCopyServices(IOHIDEventSystemClientRef client)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c) return NULL;
    __fetchServices(c);
    if (!c->services)
        return CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
    CFRetain(c->services);
    return c->services;
}

IOHIDServiceClientRef
IOHIDEventSystemClientCopyServiceForRegistryID(IOHIDEventSystemClientRef client, CFStringRef entryID)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c || !entryID) return NULL;
    __fetchServices(c);
    if (!c->services) return NULL;
    char buf[64];
    uint64_t want = 0;
    if (!CFStringGetCString(entryID, buf, sizeof(buf), kCFStringEncodingUTF8)) return NULL;
    want = strtoull(buf, NULL, 0);
    CFIndex i, n = CFArrayGetCount(c->services);
    for (i = 0; i < n; i++) {
        IOHIDServiceClientRef svc = (IOHIDServiceClientRef)CFArrayGetValueAtIndex(c->services, i);
        CFTypeRef rid = IOHIDServiceClientCopyProperty(svc, CFSTR("RegistryID"));
        uint64_t v = 0;
        if (rid) { CFNumberGetValue(rid, kCFNumberSInt64Type, &v); CFRelease(rid); }
        if (v == want) { CFRetain(svc); return svc; }
    }
    return NULL;
}

void IOHIDEventSystemClientRegisterEventCallback(IOHIDEventSystemClientRef client,
    IOHIDEventSystemClientEventCallback callback, void *target, void *refcon)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c) return;
    c->callback = callback; c->cbTarget = target; c->cbRefcon = refcon;
}

void IOHIDEventSystemClientUnregisterEventCallback(IOHIDEventSystemClientRef client,
    IOHIDEventSystemClientEventCallback callback, void *target, void *refcon)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c) return;
    if (c->callback == callback && c->cbTarget == target && c->cbRefcon == refcon) {
        c->callback = NULL; c->cbTarget = NULL; c->cbRefcon = NULL;
    }
}

void IOHIDEventSystemClientRegisterEventBlock(IOHIDEventSystemClientRef client,
    IOHIDEventBlock block, void *target, void *refcon)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c) return;
    if (c->block) Block_release(c->block);
    c->block = block ? Block_copy(block) : NULL;
    c->blkTarget = target; c->blkRefcon = refcon;
}

void IOHIDEventSystemClientUnregisterEventBlock(IOHIDEventSystemClientRef client,
    IOHIDEventBlock block, void *target, void *refcon)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c) return;
    (void)block;
    if (c->blkTarget == target && c->blkRefcon == refcon) {
        if (c->block) Block_release(c->block);
        c->block = NULL; c->blkTarget = NULL; c->blkRefcon = NULL;
    }
}

void IOHIDEventSystemClientRegisterEventFilterCallback(IOHIDEventSystemClientRef client,
    IOHIDEventSystemClientEventFilterCallback callback, void *target, void *refcon)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c) return;
    c->filterCallback = callback; c->filterTarget = target; c->filterRefcon = refcon;
}

void IOHIDEventSystemClientUnregisterEventFilterCallback(IOHIDEventSystemClientRef client,
    IOHIDEventSystemClientEventFilterCallback callback, void *target, void *refcon)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c) return;
    if (c->filterCallback == callback && c->filterTarget == target && c->filterRefcon == refcon) {
        c->filterCallback = NULL; c->filterTarget = NULL; c->filterRefcon = NULL;
    }
}

void IOHIDEventSystemClientRegisterEventFilterBlock(IOHIDEventSystemClientRef client,
    IOHIDEventFilterBlock block, void *target, void *refcon)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c) return;
    if (c->filterBlock) Block_release(c->filterBlock);
    c->filterBlock = block ? Block_copy(block) : NULL;
    c->filterBlkTarget = target; c->filterBlkRefcon = refcon;
}

void IOHIDEventSystemClientRegisterResetCallback(IOHIDEventSystemClientRef client,
    IOHIDEventSystemClientResetCallback callback, void *target, void *refcon)
{
    (void)client; (void)callback; (void)target; (void)refcon;
    __logOnce("RegisterResetCallback not used by hidd yet (reset never signalled)");
}

void IOHIDEventSystemClientRegisterDeviceMatchingCallback(IOHIDEventSystemClientRef client,
    IOHIDEventSystemClientDeviceMatchingCallback callback, void *target, void *refcon)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c) return;
    c->deviceCallback = callback; c->devTarget = target; c->devRefcon = refcon;
}

void IOHIDEventSystemClientRegisterDeviceMatchingBlock(IOHIDEventSystemClientRef client,
    IOHIDServiceClientBlock block, void *target, void *refcon)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c) return;
    if (c->deviceBlock) Block_release(c->deviceBlock);
    c->deviceBlock = block ? Block_copy(block) : NULL;
    c->devBlkTarget = target; c->devBlkRefcon = refcon;
}

void IOHIDEventSystemClientScheduleWithRunLoop(IOHIDEventSystemClientRef client, CFRunLoopRef runLoop, CFStringRef mode)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c || !runLoop || c->eventPort == MACH_PORT_NULL) return;
    CFMachPortContext ctx = { 0, c, NULL, NULL, NULL };
    Boolean shouldFree = false;
    c->machPort = CFMachPortCreateWithPort(kCFAllocatorDefault, c->eventPort, __machPortCallback, &ctx, &shouldFree);
    if (c->machPort) {
        c->source = CFMachPortCreateRunLoopSource(kCFAllocatorDefault, c->machPort, 0);
        if (c->source) CFRunLoopAddSource(runLoop, c->source, mode);
    }
    fprintf(stderr, "W2IOHID-SCHED port=%p source=%p\n", (void *)c->machPort, (void *)c->source);
}

void IOHIDEventSystemClientUnscheduleWithRunLoop(IOHIDEventSystemClientRef client, CFRunLoopRef runLoop, CFStringRef mode)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c) return;
    if (c->source && runLoop) CFRunLoopRemoveSource(runLoop, c->source, mode);
    if (c->source) { CFRelease(c->source); c->source = NULL; }
    if (c->machPort) { CFMachPortInvalidate(c->machPort); CFRelease(c->machPort); c->machPort = NULL; }
}

void IOHIDEventSystemClientScheduleWithDispatchQueue(IOHIDEventSystemClientRef client, dispatch_queue_t queue)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c || !queue || c->eventPort == MACH_PORT_NULL) return;
    c->queue = queue;
    c->queueThreadRun = 1;
    pthread_create(&c->queueThread, NULL, __queueThreadMain, c);
}

void IOHIDEventSystemClientUnscheduleFromDispatchQueue(IOHIDEventSystemClientRef client, dispatch_queue_t queue)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c || c->queue != queue) return;
    c->queueThreadRun = 0;
    pthread_join(c->queueThread, NULL);
    c->queue = NULL;
}

void IOHIDEventSystemClientSetMatching(IOHIDEventSystemClientRef client, CFDictionaryRef matching)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c) return;
    if (c->matching) CFRelease(c->matching);
    c->matching = matching ? (CFDictionaryRef)CFRetain(matching) : NULL;
}

void IOHIDEventSystemClientSetMatchingMultiple(IOHIDEventSystemClientRef client, CFArrayRef matching)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c) return;
    if (c->matchingMultiple) CFRelease(c->matchingMultiple);
    c->matchingMultiple = matching ? (CFArrayRef)CFRetain(matching) : NULL;
}

/* Serialize an IOHIDEvent back to queue-element bytes for DispatchEvent. */
extern uint64_t IOHIDEventGetTimeStamp(IOHIDEventRef event);
extern uint64_t IOHIDEventGetSenderID(IOHIDEventRef event);

Boolean IOHIDEventSystemClientDispatchEvent(IOHIDEventSystemClientRef client, IOHIDEventRef event)
{
    struct __IOHIDEventSystemClient *c = __asClient(client);
    if (!c || !event || c->serverPort == MACH_PORT_NULL) return false;
    struct IOHIDEvent *s = (struct IOHIDEvent *)event;
    if (!s->data) return false;
    uint8_t buf[28 + W2_HID_MAX_EVENT_BYTES];
    memset(buf, 0, sizeof(buf));
    uint64_t ts = IOHIDEventGetTimeStamp(event);
    uint64_t sender = IOHIDEventGetSenderID(event);
    uint32_t opts = (uint32_t)s->options;
    memcpy(buf + 0, &ts, 8);
    memcpy(buf + 8, &sender, 8);
    memcpy(buf + 16, &opts, 4);
    uint32_t count = 1;
    CFIndex i, n = s->children ? CFArrayGetCount(s->children) : 0;
    count += (uint32_t)n;
    memcpy(buf + 24, &count, 4);
    uint32_t off = 28;
    uint32_t size = ((uint32_t *)s->data)[0];
    if (off + size > sizeof(buf)) return false;
    memcpy(buf + off, s->data, size);
    off += size;
    for (i = 0; i < n; i++) {
        struct IOHIDEvent *ch = (struct IOHIDEvent *)CFArrayGetValueAtIndex(s->children, i);
        if (!ch || !ch->data) continue;
        if (off + ((uint32_t *)ch->data)[0] > sizeof(buf)) break;
        memcpy(buf + off, ch->data, ((uint32_t *)ch->data)[0]);
        off += ((uint32_t *)ch->data)[0];
    }
    uint32_t words[2];
    words[0] = c->clientType;
    words[1] = off;
    char msg[sizeof(mach_msg_header_t) + 8 + W2_HID_MAX_EVENT_BYTES];
    mach_msg_header_t *h = (mach_msg_header_t *)msg;
    memset(msg, 0, sizeof(msg));
    h->msgh_bits = MACH_MSGH_BITS_REMOTE(MACH_MSG_TYPE_COPY_SEND);
    h->msgh_remote_port = c->serverPort;
    h->msgh_local_port = MACH_PORT_NULL;
    h->msgh_size = (mach_msg_size_t)(sizeof(mach_msg_header_t) + 8 + off);
    h->msgh_id = kW2MsgDispatch;
    memcpy(msg + sizeof(mach_msg_header_t), words, 8);
    memcpy(msg + sizeof(mach_msg_header_t) + 8, buf, off);
    return mach_msg(h, MACH_SEND_MSG | MACH_SEND_TIMEOUT, h->msgh_size, 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL) == KERN_SUCCESS;
}
