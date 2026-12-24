/* SPDX-License-Identifier: MPL-2.0 */
/* CVPixelBufferPool: bounded IOSurface / heap backing recycler for CoreVideo. */
#import <CoreVideo/CVPixelBufferPool.h>
#import <CoreVideo/CVPixelBufferIOSurface.h>
#import <CoreFoundation/CFRuntime.h>
#import <IOSurface/IOSurface.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

const CFStringRef kCVPixelBufferPoolMinimumBufferCountKey = CFSTR("MinimumBufferCount");
const CFStringRef kCVPixelBufferPoolMaximumBufferAgeKey = CFSTR("MaximumBufferAge");
const CFStringRef kCVPixelBufferPoolAllocationThresholdKey = CFSTR("BufferPoolAllocationThreshold");
const CFStringRef kCVPixelBufferPoolFreeBufferNotification = CFSTR("BufferPoolFreeBufferNotification");

/* Internal hooks implemented in CVPixelBuffer.m */
typedef void (*CVPoolRecycleFn)(void *poolState, IOSurfaceRef surface, void *heapBuf, size_t dataSize);
extern CVReturn _CVPixelBufferCreateWithRecycledBacking(
    size_t width, size_t height, OSType pf, CFDictionaryRef attrs,
    int wantIOSurface, IOSurfaceRef recycledSurface, void *recycledHeap, size_t recycledHeapSize,
    void *poolState, CVPoolRecycleFn recycleFn, CVPixelBufferRef *out);

#define CV_POOL_MAX_CAPACITY 32

typedef struct {
    IOSurfaceRef surface;
    void *heapBuf;
    size_t heapSize;
} CVPoolSlot;

typedef struct CVPoolState {
    pthread_mutex_t lock;
    int refs;
    int alive;
    int wantIOSurface;
    size_t width;
    size_t height;
    OSType pixelFormat;
    size_t minCount;
    size_t maxCached;
    size_t liveOut;
    size_t freeCount;
    CVPoolSlot freeSlots[CV_POOL_MAX_CAPACITY];
} CVPoolState;

typedef struct __CVPixelBufferPool {
    CFRuntimeBase base;
    CFDictionaryRef poolAttributes;
    CFDictionaryRef pixelBufferAttributes;
    CVPoolState *state;
} CVPixelBufferPool;

static pthread_once_t poolOnce = PTHREAD_ONCE_INIT;
static CFTypeID poolTypeID = _kCFRuntimeNotATypeID;

static void poolStateRelease(CVPoolState *st) {
    if (!st) return;
    int drop = 0;
    pthread_mutex_lock(&st->lock);
    st->refs--;
    if (st->refs <= 0) drop = 1;
    pthread_mutex_unlock(&st->lock);
    if (drop) {
        pthread_mutex_destroy(&st->lock);
        free(st);
    }
}

static void poolFlushLocked(CVPoolState *st) {
    for (size_t i = 0; i < st->freeCount; i++) {
        if (st->freeSlots[i].surface) CFRelease(st->freeSlots[i].surface);
        if (st->freeSlots[i].heapBuf) free(st->freeSlots[i].heapBuf);
        st->freeSlots[i].surface = NULL;
        st->freeSlots[i].heapBuf = NULL;
        st->freeSlots[i].heapSize = 0;
    }
    st->freeCount = 0;
}

static void poolRecycleBacking(void *poolState, IOSurfaceRef surface, void *heapBuf, size_t dataSize) {
    CVPoolState *st = (CVPoolState *)poolState;
    if (!st) {
        if (surface) CFRelease(surface);
        if (heapBuf) free(heapBuf);
        return;
    }
    int cached = 0;
    pthread_mutex_lock(&st->lock);
    if (st->liveOut > 0) st->liveOut--;
    if (st->alive && st->freeCount < st->maxCached && st->freeCount < CV_POOL_MAX_CAPACITY) {
        CVPoolSlot *slot = &st->freeSlots[st->freeCount++];
        slot->surface = surface;
        slot->heapBuf = heapBuf;
        slot->heapSize = dataSize;
        cached = 1;
    }
    pthread_mutex_unlock(&st->lock);
    if (!cached) {
        if (surface) CFRelease(surface);
        if (heapBuf) free(heapBuf);
    }
    poolStateRelease(st);
}

static void poolFinalize(CFTypeRef cf) {
    CVPixelBufferPool *pool = (CVPixelBufferPool *)(uintptr_t)cf;
    if (pool->state) {
        pthread_mutex_lock(&pool->state->lock);
        pool->state->alive = 0;
        poolFlushLocked(pool->state);
        pthread_mutex_unlock(&pool->state->lock);
        poolStateRelease(pool->state);
        pool->state = NULL;
    }
    if (pool->poolAttributes) CFRelease(pool->poolAttributes);
    if (pool->pixelBufferAttributes) CFRelease(pool->pixelBufferAttributes);
}

static const CFRuntimeClass poolClass = {
    0, "CVPixelBufferPool", NULL, NULL, poolFinalize, NULL, NULL, NULL, NULL
};

static void poolInitType(void) {
    poolTypeID = _CFRuntimeRegisterClass(&poolClass);
}

CFTypeID CVPixelBufferPoolGetTypeID(void) {
    pthread_once(&poolOnce, poolInitType);
    return poolTypeID;
}

CVPixelBufferPoolRef CVPixelBufferPoolRetain(CVPixelBufferPoolRef pixelBufferPool) {
    if (!pixelBufferPool) return NULL;
    CFRetain(pixelBufferPool);
    return pixelBufferPool;
}

void CVPixelBufferPoolRelease(CVPixelBufferPoolRef pixelBufferPool) {
    if (pixelBufferPool) CFRelease(pixelBufferPool);
}

static int dictGetLongLong(CFDictionaryRef d, CFStringRef key, long long *out) {
    if (!d || !key) return 0;
    CFTypeRef v = CFDictionaryGetValue(d, key);
    if (!v || CFGetTypeID(v) != CFNumberGetTypeID()) return 0;
    return CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, out) ? 1 : 0;
}

CVReturn CVPixelBufferPoolCreate(
    CFAllocatorRef allocator,
    CFDictionaryRef poolAttributes,
    CFDictionaryRef pixelBufferAttributes,
    CVPixelBufferPoolRef *poolOut)
{
    if (!poolOut) return kCVReturnInvalidArgument;
    *poolOut = NULL;
    if (!pixelBufferAttributes) return kCVReturnInvalidPixelBufferAttributes;

    long long w = 0, h = 0, pf = 0;
    if (!dictGetLongLong(pixelBufferAttributes, kCVPixelBufferWidthKey, &w) ||
        !dictGetLongLong(pixelBufferAttributes, kCVPixelBufferHeightKey, &h) ||
        w <= 0 || h <= 0) {
        return kCVReturnInvalidPixelBufferAttributes;
    }
    if (!dictGetLongLong(pixelBufferAttributes, kCVPixelBufferPixelFormatTypeKey, &pf)) {
        pf = kCVPixelFormatType_32BGRA;
    }

    long long minCount = 4;
    if (poolAttributes) {
        long long mc = 0;
        if (dictGetLongLong(poolAttributes, kCVPixelBufferPoolMinimumBufferCountKey, &mc) && mc >= 0) {
            minCount = mc;
        }
    }
    size_t maxCached = (size_t)(minCount > 8 ? minCount * 2 : 16);
    if (maxCached > CV_POOL_MAX_CAPACITY) maxCached = CV_POOL_MAX_CAPACITY;

    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    CVPixelBufferPool *pool = (CVPixelBufferPool *)(uintptr_t)_CFRuntimeCreateInstance(
        alloc, CVPixelBufferPoolGetTypeID(),
        sizeof(CVPixelBufferPool) - sizeof(CFRuntimeBase), NULL);
    if (!pool) return kCVReturnAllocationFailed;

    CVPoolState *st = (CVPoolState *)calloc(1, sizeof(CVPoolState));
    if (!st) {
        CFRelease(pool);
        return kCVReturnAllocationFailed;
    }
    pthread_mutex_init(&st->lock, NULL);
    st->refs = 1;
    st->alive = 1;
    st->width = (size_t)w;
    st->height = (size_t)h;
    st->pixelFormat = (OSType)pf;
    st->minCount = (size_t)minCount;
    st->maxCached = maxCached;
    st->wantIOSurface = (CFDictionaryGetValue(pixelBufferAttributes, kCVPixelBufferIOSurfacePropertiesKey) != NULL) ? 1 : 0;

    pool->state = st;
    pool->poolAttributes = poolAttributes ? CFDictionaryCreateCopy(alloc, poolAttributes) : NULL;
    pool->pixelBufferAttributes = CFDictionaryCreateCopy(alloc, pixelBufferAttributes);

    *poolOut = (CVPixelBufferPoolRef)pool;
    return kCVReturnSuccess;
}

CFDictionaryRef CVPixelBufferPoolGetAttributes(CVPixelBufferPoolRef pool) {
    if (!pool) return NULL;
    return ((CVPixelBufferPool *)pool)->poolAttributes;
}

CFDictionaryRef CVPixelBufferPoolGetPixelBufferAttributes(CVPixelBufferPoolRef pool) {
    if (!pool) return NULL;
    return ((CVPixelBufferPool *)pool)->pixelBufferAttributes;
}

CVReturn CVPixelBufferPoolCreatePixelBufferWithAuxAttributes(
    CFAllocatorRef allocator,
    CVPixelBufferPoolRef pixelBufferPool,
    CFDictionaryRef auxAttributes,
    CVPixelBufferRef *pixelBufferOut)
{
    (void)allocator;
    if (!pixelBufferPool || !pixelBufferOut) return kCVReturnInvalidArgument;
    *pixelBufferOut = NULL;

    CVPixelBufferPool *pool = (CVPixelBufferPool *)pixelBufferPool;
    CVPoolState *st = pool->state;
    if (!st) return kCVReturnInvalidArgument;

    long long threshold = -1;
    if (auxAttributes) {
        long long tv = 0;
        if (dictGetLongLong(auxAttributes, kCVPixelBufferPoolAllocationThresholdKey, &tv) && tv >= 0) {
            threshold = tv;
        }
    }

    IOSurfaceRef surf = NULL;
    void *heapBuf = NULL;
    size_t heapSize = 0;

    pthread_mutex_lock(&st->lock);
    if (threshold >= 0 && (long long)st->liveOut >= threshold) {
        pthread_mutex_unlock(&st->lock);
        return kCVReturnWouldExceedAllocationThreshold;
    }
    if (st->freeCount > 0) {
        CVPoolSlot *slot = &st->freeSlots[--st->freeCount];
        surf = slot->surface;
        heapBuf = slot->heapBuf;
        heapSize = slot->heapSize;
        slot->surface = NULL;
        slot->heapBuf = NULL;
        slot->heapSize = 0;
    }
    st->liveOut++;
    st->refs++;
    pthread_mutex_unlock(&st->lock);

    CVReturn ret = _CVPixelBufferCreateWithRecycledBacking(
        st->width, st->height, st->pixelFormat, pool->pixelBufferAttributes,
        st->wantIOSurface, surf, heapBuf, heapSize,
        st, poolRecycleBacking, pixelBufferOut);
    if (ret != kCVReturnSuccess) {
        if (surf) CFRelease(surf);
        if (heapBuf) free(heapBuf);
        pthread_mutex_lock(&st->lock);
        if (st->liveOut > 0) st->liveOut--;
        pthread_mutex_unlock(&st->lock);
        poolStateRelease(st);
    }
    return ret;
}

CVReturn CVPixelBufferPoolCreatePixelBuffer(
    CFAllocatorRef allocator,
    CVPixelBufferPoolRef pixelBufferPool,
    CVPixelBufferRef *pixelBufferOut)
{
    return CVPixelBufferPoolCreatePixelBufferWithAuxAttributes(allocator, pixelBufferPool, NULL, pixelBufferOut);
}

void CVPixelBufferPoolFlush(CVPixelBufferPoolRef pool, CVPixelBufferPoolFlushFlags options) {
    if (!pool) return;
    CVPoolState *st = ((CVPixelBufferPool *)pool)->state;
    if (!st) return;
    if (options & kCVPixelBufferPoolFlushExcessBuffers) {
        pthread_mutex_lock(&st->lock);
        poolFlushLocked(st);
        pthread_mutex_unlock(&st->lock);
    }
}
