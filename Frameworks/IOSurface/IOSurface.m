/* SPDX-License-Identifier: MPL-2.0 */
/* IOSurface user-side framework (CANON Phase 3).
   IOSurfaceRef is a real CoreFoundation type (CFRuntime class "IOSurface"),
   as on Apple: CFRetain/CFRelease/CFEqual/CFGetTypeID work, and no Objective-C
   runtime is involved.
   Layout rules measured on the macOS host (host probe, 2026-12-12, same
   probe as tools/tests/diff-cg/iosurfprobe.c):
     bytesPerRow default = align_up(ceil(width/elementWidth)*bytesPerElement, 128)
     allocSize default    = align_up(bytesPerRow*height, 16384)
     explicit allocSize is reported verbatim
     dimensionless (allocSize only) surfaces: width/height 0, bytesPerElement 1
     seed starts 0; a write lock increments and returns it, unlock returns
     the current seed, read-only lock/unlock do not change it; NULL surface
     lock/unlock returns 0xE00002C2; unknown lookups return NULL.
   Mach ports: a real receive+send port is allocated when the kernel allows
   it and registered to the surface ID, so CreateMachPort ->
   LookupFromMachPort round-trips in-process (and carries a genuine send
   right).  If port allocation is unavailable a synthetic name is used.
   Cross-process (W8): when IOSurfaceRoot kext is present, surfaces live
   in the kernel (shared IOBufferMemoryDescriptor, global registry by ID,
   kernel seed/use counts); mach ports are resolved cross-process by a framework watcher-thread query that replies with the surface ID; XPC objects
   are dictionaries carrying the surface ID.  Without the kext the
   per-process fallback above is used. */
#import <IOSurface/IOSurface.h>
#import <CoreFoundation/CFRuntime.h>
#include <mach/mach.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <IOKit/IOKitLib.h>
#include "W8IOSurfaceABI.h"
#if __has_include(<xpc/xpc.h>)
#import <xpc/xpc.h>
#endif

const CFStringRef kIOSurfaceAllocSize = (CFStringRef)@"IOSurfaceAllocSize";
const CFStringRef kIOSurfaceWidth = (CFStringRef)@"IOSurfaceWidth";
const CFStringRef kIOSurfaceHeight = (CFStringRef)@"IOSurfaceHeight";
const CFStringRef kIOSurfaceBytesPerRow = (CFStringRef)@"IOSurfaceBytesPerRow";
const CFStringRef kIOSurfaceBytesPerElement = (CFStringRef)@"IOSurfaceBytesPerElement";
const CFStringRef kIOSurfaceElementWidth = (CFStringRef)@"IOSurfaceElementWidth";
const CFStringRef kIOSurfaceElementHeight = (CFStringRef)@"IOSurfaceElementHeight";
const CFStringRef kIOSurfaceOffset = (CFStringRef)@"IOSurfaceOffset";
const CFStringRef kIOSurfacePlaneInfo = (CFStringRef)@"IOSurfacePlaneInfo";
const CFStringRef kIOSurfacePlaneWidth = (CFStringRef)@"IOSurfacePlaneWidth";
const CFStringRef kIOSurfacePlaneHeight = (CFStringRef)@"IOSurfacePlaneHeight";
const CFStringRef kIOSurfacePlaneBytesPerRow = (CFStringRef)@"IOSurfacePlaneBytesPerRow";
const CFStringRef kIOSurfacePlaneOffset = (CFStringRef)@"IOSurfacePlaneOffset";
const CFStringRef kIOSurfacePlaneSize = (CFStringRef)@"IOSurfacePlaneSize";
const CFStringRef kIOSurfacePlaneBase = (CFStringRef)@"IOSurfacePlaneBase";
const CFStringRef kIOSurfacePlaneBitsPerElement = (CFStringRef)@"IOSurfacePlaneBitsPerElement";
const CFStringRef kIOSurfacePlaneBytesPerElement = (CFStringRef)@"IOSurfacePlaneBytesPerElement";
const CFStringRef kIOSurfacePlaneElementWidth = (CFStringRef)@"IOSurfacePlaneElementWidth";
const CFStringRef kIOSurfacePlaneElementHeight = (CFStringRef)@"IOSurfacePlaneElementHeight";
const CFStringRef kIOSurfaceCacheMode = (CFStringRef)@"IOSurfaceCacheMode";
const CFStringRef kIOSurfaceIsGlobal = (CFStringRef)@"IOSurfaceIsGlobal";
const CFStringRef kIOSurfacePixelFormat = (CFStringRef)@"IOSurfacePixelFormat";
const CFStringRef kIOSurfacePixelSizeCastingAllowed = (CFStringRef)@"IOSurfacePixelSizeCastingAllowed";
const CFStringRef kIOSurfacePlaneComponentBitDepths = (CFStringRef)@"IOSurfacePlaneComponentBitDepths";
const CFStringRef kIOSurfacePlaneComponentBitOffsets = (CFStringRef)@"IOSurfacePlaneComponentBitOffsets";
const CFStringRef kIOSurfaceName = (CFStringRef)@"IOSurfaceName";
const CFStringRef kIOSurfacePlaneComponentNames = (CFStringRef)@"IOSurfacePlaneComponentNames";
const CFStringRef kIOSurfacePlaneComponentTypes = (CFStringRef)@"IOSurfacePlaneComponentTypes";
const CFStringRef kIOSurfacePlaneComponentRanges = (CFStringRef)@"IOSurfacePlaneComponentRanges";
const CFStringRef kIOSurfaceSubsampling = (CFStringRef)@"IOSurfaceSubsampling";
const CFStringRef kIOSurfaceColorSpace = (CFStringRef)@"IOSurfaceColorSpace";
const CFStringRef kIOSurfaceICCProfile = (CFStringRef)@"IOSurfaceICCProfile";

#define Z2_ALIGN(v, a) (((size_t)(v) + (a) - 1) & ~((size_t)(a) - 1))
#define Z2_ERR_INVALID ((kern_return_t)0xE00002C2)

typedef struct __IOSurface {
    CFRuntimeBase _base;
    IOSurfaceID _id;
    size_t _width, _height, _bpe, _bpr, _elemW, _elemH, _offset, _alloc;
    uint32_t _pixfmt;
    uint32_t _seed;
    int32_t _useCount;
    unsigned char *_buf;
    CFMutableArrayRef _planeDicts;
    CFMutableDictionaryRef _values;
    uint64_t _kid;
    int _kernel;
    void *_map;
    size_t _mapSize;
    uint32_t _kplanes;
} __IOSurface;

static CFTypeID Z2TypeID(void);
static CFMutableArrayRef Z2Registry(void);
static CFMutableDictionaryRef Z2PortRegistry(void);

static void Z2RegistryRemove(__IOSurface *s);
static void Z2KernelReleaseRef(__IOSurface *s);

static void Z2Finalize(CFTypeRef cf) {
    __IOSurface *s = (__IOSurface *)cf;
    Z2RegistryRemove(s);
    if (s->_kernel) Z2KernelReleaseRef(s);
    else if (s->_buf) free(s->_buf);
    if (s->_planeDicts) CFRelease(s->_planeDicts);
    if (s->_values) CFRelease(s->_values);
}

static const CFRuntimeClass Z2SurfaceClass = {
    0, "IOSurface", NULL, NULL, Z2Finalize, NULL, NULL, NULL, NULL
};

static CFTypeID z2TypeID = _kCFRuntimeNotATypeID;
static pthread_once_t z2Once = PTHREAD_ONCE_INIT;
static void Z2InitType(void) { z2TypeID = _CFRuntimeRegisterClass(&Z2SurfaceClass); }
static CFTypeID Z2TypeID(void) { pthread_once(&z2Once, Z2InitType); return z2TypeID; }

static CFMutableArrayRef Z2Registry(void) {
    static CFMutableArrayRef a = NULL;
    if (!a) {
        static const CFArrayCallBacks kNoRetain = {0, NULL, NULL, NULL, NULL};
        a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kNoRetain);
    }
    return a;
}
static CFMutableDictionaryRef Z2PortRegistry(void) {
    static CFMutableDictionaryRef d = NULL;
    if (!d) d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    return d;
}
static IOSurfaceID Z2NextID(void) {
    static IOSurfaceID next = 1;
    return next++;
}
static long long Z2Num(CFDictionaryRef d, CFStringRef k, long long def) {
    CFTypeRef v = d ? CFDictionaryGetValue(d, k) : NULL;
    long long out = def;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue(v, kCFNumberLongLongType, &out);
    return out;
}
static int Z2Valid(IOSurfaceRef s) {
    if (s == NULL) return 0;
    CFIndex n = CFArrayGetCount(Z2Registry());
    for (CFIndex i = 0; i < n; i++) if ((IOSurfaceRef)CFArrayGetValueAtIndex(Z2Registry(), i) == s) return 1;
    return 0;
}

static io_connect_t z2Conn = 0;
static pid_t z2ConnPid = 0;
#ifndef kIOMainPortDefault
#define kIOMainPortDefault kIOMasterPortDefault
#endif
static io_connect_t Z2Conn(void) {
    pid_t pid = getpid();
    if (z2Conn && pid == z2ConnPid) return z2Conn;
    if (z2Conn) { mach_port_deallocate(mach_task_self(), z2Conn); z2Conn = 0; z2ConnPid = 0; }
    io_service_t svc = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("IOSurfaceRoot"));
    if (!svc) return 0;
    kern_return_t kr = IOServiceOpen(svc, mach_task_self(), 0, &z2Conn);
    IOObjectRelease(svc);
    if (kr != KERN_SUCCESS) { z2Conn = 0; return 0; }
    z2ConnPid = pid;
    return z2Conn;
}
static void Z2RegistryRemove(__IOSurface *s) {
    CFMutableArrayRef reg = Z2Registry();
    if (!reg) return;
    CFIndex n = CFArrayGetCount(reg);
    for (CFIndex i = 0; i < n; i++) {
        if ((__IOSurface *)CFArrayGetValueAtIndex(reg, i) == s) { CFArrayRemoveValueAtIndex(reg, i); return; }
    }
}
struct Z2MapEnt { uint64_t kid; void *addr; size_t size; int refs; };
static struct Z2MapEnt z2Maps[64];
static int z2MapCount = 0;
static struct Z2MapEnt *Z2MapFind(uint64_t kid) {
    for (int i = 0; i < z2MapCount; i++) if (z2Maps[i].kid == kid) return &z2Maps[i];
    return NULL;
}
static int Z2KernelMap(__IOSurface *s) {
    if (!s->_kid) return 0;
    struct Z2MapEnt *e = Z2MapFind(s->_kid);
    if (e) {
        e->refs++;
        s->_map = e->addr;
        s->_mapSize = e->size;
        s->_buf = (unsigned char *)e->addr;
        return 1;
    }
    io_connect_t c = Z2Conn();
    if (!c) return 0;
    mach_vm_address_t addr = 0;
    mach_vm_size_t sz = 0;
    kern_return_t kr = IOConnectMapMemory64(c, (uint32_t)s->_kid, mach_task_self(), &addr, &sz, kIOMapAnywhere);
    if (kr != KERN_SUCCESS) return 0;
    s->_map = (void *)addr;
    s->_mapSize = (size_t)sz;
    s->_buf = (unsigned char *)addr;
    if (z2MapCount < 64) {
        e = &z2Maps[z2MapCount++];
        e->kid = s->_kid; e->addr = (void *)addr; e->size = (size_t)sz; e->refs = 1;
    }
    return 1;
}
static void Z2KernelReleaseRef(__IOSurface *s) {
    io_connect_t c = (z2Conn && z2ConnPid == getpid()) ? z2Conn : 0;
    struct Z2MapEnt *e = Z2MapFind(s->_kid);
    int lastMap = 0;
    void *mapAddr = s->_map;
    if (e) {
        if (--e->refs <= 0) {
            lastMap = 1;
            mapAddr = e->addr;
            *e = z2Maps[--z2MapCount];
        }
    }
    if (c) {
        if (lastMap && mapAddr) IOConnectUnmapMemory64(c, (uint32_t)s->_kid, mach_task_self(), (mach_vm_address_t)mapAddr);
        uint64_t in = s->_kid;
        IOConnectCallScalarMethod(c, kW8SelRelease, &in, 1, NULL, NULL);
    }
    s->_map = NULL;
    s->_buf = NULL;
}
static IOSurfaceRef Z2NewKernel(const W8SurfaceInfo *info, uint64_t kid) {
    __IOSurface *s = (__IOSurface *)_CFRuntimeCreateInstance(kCFAllocatorDefault, Z2TypeID(),
        sizeof(__IOSurface) - sizeof(CFRuntimeBase), 0);
    if (s == NULL) return NULL;
    s->_values = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    s->_planeDicts = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    s->_kid = kid;
    s->_id = (IOSurfaceID)kid;
    s->_kernel = 1;
    s->_width = (size_t)info->width; s->_height = (size_t)info->height;
    s->_bpe = (size_t)info->bytesPerElement; s->_bpr = (size_t)info->bytesPerRow;
    s->_elemW = (size_t)info->elementWidth; s->_elemH = (size_t)info->elementHeight;
    s->_offset = (size_t)info->offset; s->_alloc = (size_t)info->allocSize;
    s->_pixfmt = info->pixelFormat; s->_seed = info->seed; s->_kplanes = info->planeCount;
    if (!Z2KernelMap(s)) { CFRelease(s); return NULL; }
    CFArrayAppendValue(Z2Registry(), s);
    return (IOSurfaceRef)s;
}
static CFMutableDictionaryRef Z2UseCounts(void) {
    static CFMutableDictionaryRef d = NULL;
    if (!d) d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    return d;
}
static int32_t Z2LocalUseGet(uint64_t kid) {
    CFNumberRef kn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &kid);
    CFTypeRef v = kn ? CFDictionaryGetValue(Z2UseCounts(), kn) : NULL;
    int32_t out = 0;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) { long long t = 0; CFNumberGetValue(v, kCFNumberLongLongType, &t); out = (int32_t)t; }
    if (kn) CFRelease(kn);
    return out;
}
static void Z2LocalUseSet(uint64_t kid, int32_t v) {
    long long tv = v;
    CFNumberRef kn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &kid);
    CFNumberRef vn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &tv);
    if (kn && vn) CFDictionarySetValue(Z2UseCounts(), kn, vn);
    if (kn) CFRelease(kn);
    if (vn) CFRelease(vn);
}
static kern_return_t Z2CallOut1(uint32_t sel, uint64_t in0, uint64_t *out0) {
    io_connect_t c = Z2Conn();
    if (!c) return KERN_FAILURE;
    uint64_t out = 0;
    uint32_t oc = out0 ? 1 : 0;
    kern_return_t kr = IOConnectCallScalarMethod(c, sel, &in0, 1, &out, &oc);
    if (out0) *out0 = out;
    return kr;
}

/* Cross-process mach-port identity (Eden-private): the creator framework
   runs a watcher thread on each port it created.
   A receiver holding a send right sends a simple query with a MAKE_SEND_ONCE
   reply right in msgh_local_port; the watcher answers on msgh_remote_port
   with the surface ID.  Only send-right operations are used, so this works
   for ports received via mach_msg or bootstrap. */
struct Z2QueryMsg { mach_msg_header_t h; };
struct Z2ReplyMsg { mach_msg_header_t h; uint64_t surfaceID; uint32_t pad; };
#define Z2_QUERY_ID 0x57384151u
#define Z2_REPLY_ID 0x57384251u
static CFMutableDictionaryRef Z2PortTable(void) {
    static CFMutableDictionaryRef d = NULL;
    if (!d) d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    return d;
}
static pthread_mutex_t z2PortTblLock = PTHREAD_MUTEX_INITIALIZER;
struct Z2WatchArg { mach_port_t port; uint64_t kid; };
static void Z2PortTableSet(mach_port_t port, uint64_t kid) {
    uint32_t pn = port;
    long long kv = (long long)kid;
    CFNumberRef kn = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &pn);
    CFNumberRef vn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &kv);
    pthread_mutex_lock(&z2PortTblLock);
    if (kn && vn) CFDictionarySetValue(Z2PortTable(), kn, vn);
    pthread_mutex_unlock(&z2PortTblLock);
    if (kn) CFRelease(kn);
    if (vn) CFRelease(vn);
}
static uint64_t Z2PortTableGet(mach_port_t port) {
    uint32_t pn = port;
    CFNumberRef kn = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &pn);
    uint64_t out = 0;
    pthread_mutex_lock(&z2PortTblLock);
    CFTypeRef v = kn ? CFDictionaryGetValue(Z2PortTable(), kn) : NULL;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) { long long t = 0; CFNumberGetValue(v, kCFNumberLongLongType, &t); out = (uint64_t)t; }
    pthread_mutex_unlock(&z2PortTblLock);
    if (kn) CFRelease(kn);
    return out;
}
static void *Z2PortWatcherThread(void *arg) {
    struct Z2WatchArg *wa = (struct Z2WatchArg *)arg;
    mach_port_t myport = wa->port;
    uint64_t kid = wa->kid;
    free(wa);
    for (;;) {
        union { struct Z2QueryMsg q; char raw[256]; } msg;
        memset(&msg, 0, sizeof(msg));
        msg.q.h.msgh_local_port = myport;
        msg.q.h.msgh_size = sizeof(msg);
        kern_return_t kr = mach_msg(&msg.q.h, MACH_RCV_MSG, 0, sizeof(msg), myport, 0, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS) {
            if (kr == MACH_RCV_PORT_DIED || kr == MACH_RCV_INVALID_NAME || kr == MACH_RCV_PORT_CHANGED)
                break;
            continue;
        }
        if (msg.q.h.msgh_id != Z2_QUERY_ID || !MACH_PORT_VALID(msg.q.h.msgh_remote_port)) {
            mach_msg_destroy(&msg.q.h);
            continue;
        }
        struct Z2ReplyMsg rep;
        memset(&rep, 0, sizeof(rep));
        rep.h.msgh_bits = MACH_MSGH_BITS_REMOTE(MACH_MSG_TYPE_MOVE_SEND_ONCE);
        rep.h.msgh_remote_port = msg.q.h.msgh_remote_port;
        rep.h.msgh_local_port = MACH_PORT_NULL;
        rep.h.msgh_id = Z2_REPLY_ID;
        rep.h.msgh_size = sizeof(rep);
        rep.surfaceID = kid;
        kern_return_t srk = mach_msg(&rep.h, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(rep), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
        if (srk != KERN_SUCCESS) {
            mach_port_deallocate(mach_task_self(), rep.h.msgh_remote_port);
        }
    }
    return NULL;
}
static void Z2StartWatcher(mach_port_t port, uint64_t kid) {
    struct Z2WatchArg *wa = (struct Z2WatchArg *)malloc(sizeof(*wa));
    if (!wa) return;
    wa->port = port;
    wa->kid = kid;
    pthread_t th;
    if (pthread_create(&th, NULL, Z2PortWatcherThread, wa) == 0) pthread_detach(th);
    else {
        static int wwarned = 0;
        if (!wwarned) { wwarned = 1; fprintf(stderr, "[W8] watcher pthread_create failed\n"); }
        free(wa);
    }
}
static uint64_t Z2QueryPortID(mach_port_t port) {
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) return 0;
    struct Z2QueryMsg q;
    memset(&q, 0, sizeof(q));
    q.h.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    q.h.msgh_remote_port = port;
    q.h.msgh_local_port = reply;
    q.h.msgh_id = Z2_QUERY_ID;
    q.h.msgh_size = sizeof(q);
    uint64_t out = 0;
    kern_return_t skr = mach_msg(&q.h, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(q), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (skr == KERN_SUCCESS) {
        union { struct Z2ReplyMsg r; char raw[256]; } rep;
        memset(&rep, 0, sizeof(rep));
        rep.r.h.msgh_local_port = reply;
        rep.r.h.msgh_size = sizeof(rep);
        kern_return_t rkr2 = mach_msg(&rep.r.h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rep), reply, 2000, MACH_PORT_NULL);
        if (rkr2 == KERN_SUCCESS && rep.r.h.msgh_id == Z2_REPLY_ID) {
            out = rep.r.surfaceID;
        }
    }
    mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);
    return out;
}

static size_t Z2DefaultBPR(size_t pixels, size_t elemW, size_t bpe) {
    if (elemW == 0) elemW = 1;
    size_t elems = (pixels + elemW - 1) / elemW;
    return Z2_ALIGN(elems * bpe, 128);
}

IOSurfaceRef IOSurfaceCreate(CFDictionaryRef properties) {
    __IOSurface *s = (__IOSurface *)_CFRuntimeCreateInstance(kCFAllocatorDefault, Z2TypeID(),
        sizeof(__IOSurface) - sizeof(CFRuntimeBase), 0);
    if (s == NULL) return NULL;
    s->_values = properties
        ? CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, properties)
        : CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    s->_planeDicts = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    s->_id = Z2NextID();
    CFTypeRef planeInfo = properties ? CFDictionaryGetValue(properties, kIOSurfacePlaneInfo) : NULL;
    long long allocExplicit = Z2Num(properties, kIOSurfaceAllocSize, -1);
    s->_width = (size_t)Z2Num(properties, kIOSurfaceWidth, 0);
    s->_height = (size_t)Z2Num(properties, kIOSurfaceHeight, 0);
    s->_bpe = (size_t)Z2Num(properties, kIOSurfaceBytesPerElement, 1);
    s->_elemW = (size_t)Z2Num(properties, kIOSurfaceElementWidth, 1);
    s->_elemH = (size_t)Z2Num(properties, kIOSurfaceElementHeight, 1);
    s->_offset = (size_t)Z2Num(properties, kIOSurfaceOffset, 0);
    s->_pixfmt = (uint32_t)Z2Num(properties, kIOSurfacePixelFormat, 0);
    size_t total = 0;
    if (planeInfo && CFGetTypeID(planeInfo) == CFArrayGetTypeID() && CFArrayGetCount((CFArrayRef)planeInfo) > 0) {
        size_t off = s->_offset;
        for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)planeInfo); i++) {
            CFDictionaryRef pd = CFArrayGetValueAtIndex((CFArrayRef)planeInfo, i);
            if (pd && CFGetTypeID(pd) != CFDictionaryGetTypeID()) pd = NULL;
            size_t w = (size_t)Z2Num(pd, kIOSurfacePlaneWidth, 0);
            size_t h = (size_t)Z2Num(pd, kIOSurfacePlaneHeight, 0);
            size_t bpe = (size_t)Z2Num(pd, kIOSurfacePlaneBytesPerElement, 1);
            size_t ew = (size_t)Z2Num(pd, kIOSurfacePlaneElementWidth, 1);
            long long bprv = Z2Num(pd, kIOSurfacePlaneBytesPerRow, -1);
            size_t bpr = bprv >= 0 ? (size_t)bprv : Z2DefaultBPR(w, ew, bpe);
            long long offv = Z2Num(pd, kIOSurfacePlaneOffset, -1);
            size_t poff = offv >= 0 ? (size_t)offv : off;
            long long sizev = Z2Num(pd, kIOSurfacePlaneSize, -1);
            size_t psize = sizev >= 0 ? (size_t)sizev : bpr * h;
            off = poff + psize;
            if (off > total) total = off;
            CFArrayAppendValue(s->_planeDicts, pd);
        }
        if (CFArrayGetCount(s->_planeDicts))
            s->_width = (size_t)Z2Num(CFArrayGetValueAtIndex(s->_planeDicts, 0), kIOSurfacePlaneWidth, 0);
    } else {
        if (s->_width == 0 && s->_height == 0 && allocExplicit < 0) { CFRelease(s); return NULL; }
        long long bprv = Z2Num(properties, kIOSurfaceBytesPerRow, -1);
        s->_bpr = bprv >= 0 ? (size_t)bprv : (s->_width ? Z2DefaultBPR(s->_width, s->_elemW, s->_bpe) : 0);
        total = s->_offset + s->_bpr * s->_height;
    }
    s->_alloc = allocExplicit >= 0 ? (size_t)allocExplicit : Z2_ALIGN(total ? total : 1, 16384);
    size_t bufSize = s->_alloc > total ? s->_alloc : total;
    if (bufSize == 0) bufSize = 1;
    int kernelOK = 0;
    {
        io_connect_t conn = Z2Conn();
        if (conn) {
            W8CreateArgs ca;
            memset(&ca, 0, sizeof(ca));
            ca.width = s->_width; ca.height = s->_height;
            ca.bytesPerElement = s->_bpe; ca.bytesPerRow = s->_bpr;
            ca.elementWidth = s->_elemW; ca.elementHeight = s->_elemH;
            ca.offset = s->_offset; ca.allocSize = bufSize;
            ca.pixelFormat = s->_pixfmt;
            CFTypeRef gv = properties ? CFDictionaryGetValue(properties, kIOSurfaceIsGlobal) : NULL;
            ca.isGlobal = (gv && CFGetTypeID(gv) == CFBooleanGetTypeID() && CFBooleanGetValue(gv)) ? 1 : 0;
            uint64_t outID = 0;
            uint32_t oc = 1;
            kern_return_t kr = IOConnectCallMethod(conn, kW8SelCreate, NULL, 0, &ca, sizeof(ca), &outID, &oc, NULL, NULL);
            if (kr == KERN_SUCCESS && outID) {
                s->_kid = outID; s->_id = (IOSurfaceID)outID; s->_kernel = 1;
                s->_kplanes = (uint32_t)CFArrayGetCount(s->_planeDicts);
                kernelOK = Z2KernelMap(s);
                if (!kernelOK) { uint64_t in = outID; IOConnectCallScalarMethod(conn, kW8SelRelease, &in, 1, NULL, NULL); s->_kernel = 0; s->_kid = 0; }
            }
        }
    }
    if (!kernelOK) {
        static int warned = 0;
        if (!warned) { warned = 1; fprintf(stderr, "[W8] IOSurfaceRoot unavailable, per-process fallback\n"); }
        s->_buf = (unsigned char *)calloc(1, bufSize);
        if (!s->_buf) { CFRelease(s); return NULL; }
    }
    CFArrayAppendValue(Z2Registry(), s);
    return (IOSurfaceRef)s;
}

CFTypeID IOSurfaceGetTypeID(void) { return Z2TypeID(); }
IOSurfaceRef IOSurfaceLookup(IOSurfaceID csid) {
    if (csid == 0) return NULL;
    {
        io_connect_t conn = Z2Conn();
        if (conn) {
            W8SurfaceInfo info;
            memset(&info, 0, sizeof(info));
            uint64_t in = csid;
            size_t osz = sizeof(info);
            kern_return_t kr = IOConnectCallMethod(conn, kW8SelLookup, &in, 1, NULL, 0, NULL, NULL, &info, &osz);
            if (kr == KERN_SUCCESS) return Z2NewKernel(&info, csid);
        }
    }
    CFIndex n = CFArrayGetCount(Z2Registry());
    for (CFIndex i = 0; i < n; i++) {
        IOSurfaceRef s = (IOSurfaceRef)CFArrayGetValueAtIndex(Z2Registry(), i);
        if (((__IOSurface *)s)->_id == csid) return (IOSurfaceRef)CFRetain(s);
    }
    return NULL;
}
IOSurfaceID IOSurfaceGetID(IOSurfaceRef buffer) { return Z2Valid(buffer) ? ((__IOSurface *)buffer)->_id : 0; }

kern_return_t IOSurfaceLock(IOSurfaceRef buffer, IOSurfaceLockOptions options, uint32_t *seed) {
    if (!Z2Valid(buffer)) return Z2_ERR_INVALID;
    __IOSurface *s = (__IOSurface *)buffer;
    if (s->_kernel) {
        io_connect_t c = Z2Conn();
        if (c) {
            uint64_t in[2] = {s->_kid, (options & kIOSurfaceLockReadOnly) ? 1 : 0};
            uint64_t out = 0; uint32_t oc = 1;
            if (IOConnectCallScalarMethod(c, kW8SelLock, in, 2, &out, &oc) == KERN_SUCCESS) {
                s->_seed = (uint32_t)out;
                if (seed) *seed = s->_seed;
                return KERN_SUCCESS;
            }
        }
    }
    if (!(options & kIOSurfaceLockReadOnly)) s->_seed++;
    if (seed) *seed = s->_seed;
    return KERN_SUCCESS;
}
kern_return_t IOSurfaceUnlock(IOSurfaceRef buffer, IOSurfaceLockOptions options, uint32_t *seed) {
    (void)options;
    if (!Z2Valid(buffer)) return Z2_ERR_INVALID;
    __IOSurface *s = (__IOSurface *)buffer;
    if (s->_kernel) {
        uint64_t out = 0;
        if (Z2CallOut1(kW8SelUnlock, s->_kid, &out) == KERN_SUCCESS) s->_seed = (uint32_t)out;
    }
    if (seed) *seed = s->_seed;
    return KERN_SUCCESS;
}
uint32_t IOSurfaceGetSeed(IOSurfaceRef buffer) {
    if (!Z2Valid(buffer)) return 0;
    __IOSurface *s = (__IOSurface *)buffer;
    if (s->_kernel) {
        uint64_t out = 0;
        if (Z2CallOut1(kW8SelGetSeed, s->_kid, &out) == KERN_SUCCESS) s->_seed = (uint32_t)out;
    }
    return s->_seed;
}
size_t IOSurfaceGetAllocSize(IOSurfaceRef b) { return Z2Valid(b) ? ((__IOSurface *)b)->_alloc : 0; }
size_t IOSurfaceGetWidth(IOSurfaceRef b) { return Z2Valid(b) ? ((__IOSurface *)b)->_width : 0; }
size_t IOSurfaceGetHeight(IOSurfaceRef b) { return Z2Valid(b) ? ((__IOSurface *)b)->_height : 0; }
size_t IOSurfaceGetBytesPerElement(IOSurfaceRef b) { return Z2Valid(b) ? ((__IOSurface *)b)->_bpe : 0; }
size_t IOSurfaceGetBytesPerRow(IOSurfaceRef b) { return Z2Valid(b) ? ((__IOSurface *)b)->_bpr : 0; }
size_t IOSurfaceGetElementWidth(IOSurfaceRef b) { return Z2Valid(b) ? ((__IOSurface *)b)->_elemW : 0; }
size_t IOSurfaceGetElementHeight(IOSurfaceRef b) { return Z2Valid(b) ? ((__IOSurface *)b)->_elemH : 0; }
OSType IOSurfaceGetPixelFormat(IOSurfaceRef b) { return Z2Valid(b) ? ((__IOSurface *)b)->_pixfmt : 0; }
void *IOSurfaceGetBaseAddress(IOSurfaceRef b) {
    if (!Z2Valid(b)) return NULL;
    __IOSurface *s = (__IOSurface *)b;
    return s->_buf ? s->_buf + s->_offset : NULL;
}
size_t IOSurfaceGetPlaneCount(IOSurfaceRef b) {
    if (!Z2Valid(b)) return 0;
    __IOSurface *s = (__IOSurface *)b;
    size_t n = CFArrayGetCount(s->_planeDicts);
    return (s->_kernel && s->_kplanes > n) ? s->_kplanes : n;
}

static CFDictionaryRef Z2Plane(IOSurfaceRef b, size_t i) {
    if (!Z2Valid(b)) return NULL;
    __IOSurface *s = (__IOSurface *)b;
    if (CFArrayGetCount(s->_planeDicts) == 0 || i >= (size_t)CFArrayGetCount(s->_planeDicts)) return NULL;
    return CFArrayGetValueAtIndex(s->_planeDicts, i);
}
size_t IOSurfaceGetWidthOfPlane(IOSurfaceRef b, size_t i) { CFDictionaryRef p = Z2Plane(b, i); return p ? (size_t)Z2Num(p, kIOSurfacePlaneWidth, 0) : (i == 0 ? IOSurfaceGetWidth(b) : 0); }
size_t IOSurfaceGetHeightOfPlane(IOSurfaceRef b, size_t i) { CFDictionaryRef p = Z2Plane(b, i); return p ? (size_t)Z2Num(p, kIOSurfacePlaneHeight, 0) : (i == 0 ? IOSurfaceGetHeight(b) : 0); }
size_t IOSurfaceGetBytesPerElementOfPlane(IOSurfaceRef b, size_t i) { CFDictionaryRef p = Z2Plane(b, i); return p ? (size_t)Z2Num(p, kIOSurfacePlaneBytesPerElement, 1) : (i == 0 ? IOSurfaceGetBytesPerElement(b) : 0); }
size_t IOSurfaceGetBytesPerRowOfPlane(IOSurfaceRef b, size_t i) {
    CFDictionaryRef p = Z2Plane(b, i);
    if (p) { long long v = Z2Num(p, kIOSurfacePlaneBytesPerRow, -1); return v >= 0 ? (size_t)v : Z2DefaultBPR((size_t)Z2Num(p, kIOSurfacePlaneWidth, 0), (size_t)Z2Num(p, kIOSurfacePlaneElementWidth, 1), (size_t)Z2Num(p, kIOSurfacePlaneBytesPerElement, 1)); }
    return i == 0 ? IOSurfaceGetBytesPerRow(b) : 0;
}
size_t IOSurfaceGetElementWidthOfPlane(IOSurfaceRef b, size_t i) { CFDictionaryRef p = Z2Plane(b, i); return p ? (size_t)Z2Num(p, kIOSurfacePlaneElementWidth, 1) : (i == 0 ? IOSurfaceGetElementWidth(b) : 0); }
size_t IOSurfaceGetElementHeightOfPlane(IOSurfaceRef b, size_t i) { CFDictionaryRef p = Z2Plane(b, i); return p ? (size_t)Z2Num(p, kIOSurfacePlaneElementHeight, 1) : (i == 0 ? IOSurfaceGetElementHeight(b) : 0); }
void *IOSurfaceGetBaseAddressOfPlane(IOSurfaceRef b, size_t i) {
    CFDictionaryRef p = Z2Plane(b, i);
    if (p) {
        __IOSurface *s = (__IOSurface *)b;
        long long basev = Z2Num(p, kIOSurfacePlaneBase, -1);
        size_t base = basev >= 0 ? (size_t)basev : (size_t)Z2Num(p, kIOSurfacePlaneOffset, 0);
        return s->_buf + base;
    }
    return i == 0 ? IOSurfaceGetBaseAddress(b) : NULL;
}
size_t IOSurfaceGetNumberOfComponentsOfPlane(IOSurfaceRef b, size_t i) {
    CFDictionaryRef p = Z2Plane(b, i);
    if (!p) return 0;
    CFArrayRef a = CFDictionaryGetValue(p, kIOSurfacePlaneComponentBitDepths);
    return (a && CFGetTypeID(a) == CFArrayGetTypeID()) ? CFArrayGetCount(a) : 0;
}
static long long Z2CompVal(CFArrayRef a, size_t i) {
    if (!a || i >= (size_t)CFArrayGetCount(a)) return 0;
    CFTypeRef v = CFArrayGetValueAtIndex(a, i);
    long long out = 0;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue(v, kCFNumberLongLongType, &out);
    return out;
}
static CFArrayRef Z2CompArray(IOSurfaceRef b, size_t pi, CFStringRef key) {
    CFDictionaryRef p = Z2Plane(b, pi);
    if (!p) return NULL;
    CFTypeRef v = CFDictionaryGetValue(p, key);
    return (v && CFGetTypeID(v) == CFArrayGetTypeID()) ? (CFArrayRef)v : NULL;
}
IOSurfaceComponentName IOSurfaceGetNameOfComponentOfPlane(IOSurfaceRef b, size_t pi, size_t ci) { return (IOSurfaceComponentName)Z2CompVal(Z2CompArray(b, pi, kIOSurfacePlaneComponentNames), ci); }
IOSurfaceComponentType IOSurfaceGetTypeOfComponentOfPlane(IOSurfaceRef b, size_t pi, size_t ci) { return (IOSurfaceComponentType)Z2CompVal(Z2CompArray(b, pi, kIOSurfacePlaneComponentTypes), ci); }
IOSurfaceComponentRange IOSurfaceGetRangeOfComponentOfPlane(IOSurfaceRef b, size_t pi, size_t ci) { return (IOSurfaceComponentRange)Z2CompVal(Z2CompArray(b, pi, kIOSurfacePlaneComponentRanges), ci); }
size_t IOSurfaceGetBitDepthOfComponentOfPlane(IOSurfaceRef b, size_t pi, size_t ci) { return (size_t)Z2CompVal(Z2CompArray(b, pi, kIOSurfacePlaneComponentBitDepths), ci); }
size_t IOSurfaceGetBitOffsetOfComponentOfPlane(IOSurfaceRef b, size_t pi, size_t ci) { return (size_t)Z2CompVal(Z2CompArray(b, pi, kIOSurfacePlaneComponentBitOffsets), ci); }
IOSurfaceSubsampling IOSurfaceGetSubsampling(IOSurfaceRef b) { return Z2Valid(b) ? (IOSurfaceSubsampling)Z2Num(((__IOSurface *)b)->_values, kIOSurfaceSubsampling, 0) : 0; }

void IOSurfaceSetValue(IOSurfaceRef b, CFStringRef key, CFTypeRef value) {
    if (!Z2Valid(b) || !key) return;
    __IOSurface *s = (__IOSurface *)b;
    if (value) CFDictionarySetValue(s->_values, key, value);
}
CFTypeRef IOSurfaceCopyValue(IOSurfaceRef b, CFStringRef key) {
    if (!Z2Valid(b) || !key) return NULL;
    CFTypeRef v = CFDictionaryGetValue(((__IOSurface *)b)->_values, key);
    return v ? CFRetain(v) : NULL;
}
void IOSurfaceRemoveValue(IOSurfaceRef b, CFStringRef key) {
    if (Z2Valid(b) && key) CFDictionaryRemoveValue(((__IOSurface *)b)->_values, key);
}
static void Z2SetOne(const void *key, const void *value, void *ctx) {
    CFDictionarySetValue((CFMutableDictionaryRef)ctx, key, value);
}
void IOSurfaceSetValues(IOSurfaceRef b, CFDictionaryRef kv) {
    if (!Z2Valid(b) || !kv) return;
    CFDictionaryApplyFunction(kv, Z2SetOne, ((__IOSurface *)b)->_values);
}
CFDictionaryRef IOSurfaceCopyAllValues(IOSurfaceRef b) {
    if (!Z2Valid(b)) return NULL;
    return CFDictionaryCreateCopy(kCFAllocatorDefault, ((__IOSurface *)b)->_values);
}
void IOSurfaceRemoveAllValues(IOSurfaceRef b) {
    if (!Z2Valid(b)) return;
    __IOSurface *s = (__IOSurface *)b;
    CFRelease(s->_values);
    s->_values = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

mach_port_t IOSurfaceCreateMachPort(IOSurfaceRef b) {
    if (!Z2Valid(b)) return MACH_PORT_NULL;
    __IOSurface *s = (__IOSurface *)b;
    if (s->_kernel) {
        io_connect_t c = Z2Conn();
        if (c) {
            uint64_t in = s->_kid;
            if (IOConnectCallScalarMethod(c, kW8SelMachPortRef, &in, 1, NULL, NULL) == KERN_SUCCESS) {
                mach_port_t port = MACH_PORT_NULL;
                kern_return_t kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port);
                if (kr == KERN_SUCCESS) kr = mach_port_insert_right(mach_task_self(), port, port, MACH_MSG_TYPE_MAKE_SEND);
                if (kr == KERN_SUCCESS) {
                    Z2PortTableSet(port, s->_kid);
                    Z2StartWatcher(port, s->_kid);
                    return port;
                }
                if (port != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), port);
            }
        }
    }
    mach_port_t port = MACH_PORT_NULL;
    kern_return_t kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port);
    if (kr == KERN_SUCCESS) {
        kr = mach_port_insert_right(mach_task_self(), port, port, MACH_MSG_TYPE_MAKE_SEND);
        if (kr != KERN_SUCCESS) { mach_port_deallocate(mach_task_self(), port); port = MACH_PORT_NULL; }
    }
    if (port == MACH_PORT_NULL) {
        static mach_port_t synth = 0x10000;
        port = synth++;
        fprintf(stderr, "[EDEN-UNIMPL] IOSurfaceCreateMachPort real port unavailable, synthetic %u\n", port);
    }
    CFNumberRef pn = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &port);
    CFNumberRef idn = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &s->_id);
    CFDictionarySetValue(Z2PortRegistry(), pn, idn);
    CFRelease(pn); CFRelease(idn);
    return port;
}
IOSurfaceRef IOSurfaceLookupFromMachPort(mach_port_t port) {
    if (port == MACH_PORT_NULL) return NULL;
    {
        io_connect_t c = Z2Conn();
        if (c) {
            uint64_t id = Z2PortTableGet(port);
            if (!id) id = Z2QueryPortID(port);
            if (id) {
                W8SurfaceInfo info;
                memset(&info, 0, sizeof(info));
                size_t osz = sizeof(info);
                kern_return_t k2 = IOConnectCallMethod(c, kW8SelLookupCapable, &id, 1, NULL, 0, NULL, NULL, &info, &osz);
                if (k2 == KERN_SUCCESS) return Z2NewKernel(&info, id);
                return NULL;
            }
        }
    }
    CFNumberRef pn = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &port);
    CFNumberRef idn = (CFNumberRef)CFDictionaryGetValue(Z2PortRegistry(), pn);
    IOSurfaceID id = 0;
    if (idn) CFNumberGetValue(idn, kCFNumberIntType, &id);
    CFRelease(pn);
    return id ? IOSurfaceLookup(id) : NULL;
}

/* Alignment/maximum values measured on the macOS host (2026-12-12):
   rows align 128 with max 32768; offsets/bases align 16384; width/height
   (incl. planes) max 16384; everything else aligns 1 with no maximum. */
size_t IOSurfaceGetPropertyAlignment(CFStringRef p) {
    if (!p) return 1;
    if (CFEqual(p, kIOSurfaceBytesPerRow) || CFEqual(p, kIOSurfacePlaneBytesPerRow)) return 128;
    if (CFEqual(p, kIOSurfaceOffset) || CFEqual(p, kIOSurfacePlaneOffset) || CFEqual(p, kIOSurfacePlaneBase)) return 16384;
    return 1;
}
size_t IOSurfaceAlignProperty(CFStringRef property, size_t value) {
    size_t a = IOSurfaceGetPropertyAlignment(property);
    return a > 1 ? Z2_ALIGN(value, a) : value;
}
size_t IOSurfaceGetPropertyMaximum(CFStringRef p) {
    if (!p) return 0;
    if (CFEqual(p, kIOSurfaceBytesPerRow) || CFEqual(p, kIOSurfacePlaneBytesPerRow)) return 32768;
    if (CFEqual(p, kIOSurfaceWidth) || CFEqual(p, kIOSurfaceHeight) ||
        CFEqual(p, kIOSurfacePlaneWidth) || CFEqual(p, kIOSurfacePlaneHeight)) return 16384;
    return 0;
}
void IOSurfaceIncrementUseCount(IOSurfaceRef b) {
    if (!Z2Valid(b)) return;
    __IOSurface *s = (__IOSurface *)b;
    if (s->_kernel) {
        int32_t cur = Z2LocalUseGet(s->_kid);
        Z2LocalUseSet(s->_kid, cur + 1);
        if (cur == 0) Z2CallOut1(kW8SelIncUse, s->_kid, NULL);
    } else s->_useCount++;
}
void IOSurfaceDecrementUseCount(IOSurfaceRef b) {
    if (!Z2Valid(b)) return;
    __IOSurface *s = (__IOSurface *)b;
    if (s->_kernel) {
        int32_t cur = Z2LocalUseGet(s->_kid);
        if (cur > 0) {
            Z2LocalUseSet(s->_kid, cur - 1);
            if (cur - 1 == 0) Z2CallOut1(kW8SelDecUse, s->_kid, NULL);
        }
    } else if (s->_useCount > 0) s->_useCount--;
}
int32_t IOSurfaceGetUseCount(IOSurfaceRef b) {
    if (!Z2Valid(b)) return 0;
    __IOSurface *s = (__IOSurface *)b;
    return s->_kernel ? Z2LocalUseGet(s->_kid) : s->_useCount;
}
Boolean IOSurfaceIsInUse(IOSurfaceRef b) {
    if (!Z2Valid(b)) return FALSE;
    __IOSurface *s = (__IOSurface *)b;
    if (s->_kernel) {
        uint64_t out = 0;
        if (Z2CallOut1(kW8SelGetGlobalUse, s->_kid, &out) == KERN_SUCCESS) return out > 0 ? TRUE : FALSE;
        return Z2LocalUseGet(s->_kid) > 0 ? TRUE : FALSE;
    }
    return s->_useCount > 0 ? TRUE : FALSE;
}
Boolean IOSurfaceAllowsPixelSizeCasting(IOSurfaceRef b) {
    if (!Z2Valid(b)) return FALSE;
    CFTypeRef v = CFDictionaryGetValue(((__IOSurface *)b)->_values, kIOSurfacePixelSizeCastingAllowed);
    if (v && CFGetTypeID(v) == CFBooleanGetTypeID()) return CFBooleanGetValue(v);
    return TRUE;
}
xpc_object_t IOSurfaceCreateXPCObject(IOSurfaceRef b) {
    if (!Z2Valid(b)) return NULL;
#if __has_include(<xpc/xpc.h>)
    __IOSurface *s = (__IOSurface *)b;
    xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
    if (!d) return NULL;
    xpc_dictionary_set_uint64(d, "w8.surfaceID", s->_kernel ? s->_kid : (uint64_t)s->_id);
    xpc_dictionary_set_int64(d, "w8.kernel", s->_kernel ? 1 : 0);
    return d;
#else
    static int warned = 0;
    if (!warned) { warned = 1; fprintf(stderr, "[EDEN-UNIMPL] IOSurfaceCreateXPCObject (no xpc headers)\n"); }
    return NULL;
#endif
}
IOSurfaceRef IOSurfaceLookupFromXPCObject(xpc_object_t xobj) {
    if (!xobj) return NULL;
#if __has_include(<xpc/xpc.h>)
    if (xpc_get_type(xobj) != XPC_TYPE_DICTIONARY) return NULL;
    uint64_t id = xpc_dictionary_get_uint64(xobj, "w8.surfaceID");
    if (!id) return NULL;
    if (xpc_dictionary_get_int64(xobj, "w8.kernel")) {
        io_connect_t c = Z2Conn();
        if (!c) return NULL;
        W8SurfaceInfo info;
        memset(&info, 0, sizeof(info));
        size_t osz = sizeof(info);
        kern_return_t kr = IOConnectCallMethod(c, kW8SelLookupCapable, &id, 1, NULL, 0, NULL, NULL, &info, &osz);
        if (kr == KERN_SUCCESS) return Z2NewKernel(&info, id);
        return NULL;
    }
    CFIndex n = CFArrayGetCount(Z2Registry());
    for (CFIndex i = 0; i < n; i++) {
        IOSurfaceRef s = (IOSurfaceRef)CFArrayGetValueAtIndex(Z2Registry(), i);
        if (((__IOSurface *)s)->_id == (IOSurfaceID)id) return (IOSurfaceRef)CFRetain(s);
    }
    return NULL;
#else
    (void)xobj;
    return NULL;
#endif
}
