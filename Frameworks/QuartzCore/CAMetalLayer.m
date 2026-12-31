/*
 * CAMetalLayer.m - CoreAnimation Metal drawable & 3-surface IOSurface swapchain
 *                  ring, exported by QuartzCore.framework (matching macOS ABI).
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#import <QuartzCore/CAMetalLayer.h>
#import <QuartzCore/CATransaction.h>
#import <IOSurface/IOSurface.h>
#import <CoreFoundation/CoreFoundation.h>
#include <eden/EdenDisplayVBlank.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <mach/mach_time.h>
#include <objc/message.h>
#include <pthread.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

@interface CATransaction (EdenMetalPrivate)
+ (BOOL)_hasOpenTransaction;
@end

static pthread_mutex_t g_metal_vblank_map_lock = PTHREAD_MUTEX_INITIALIZER;
static const eden_vblank_page_t *g_metal_vblank_page = NULL;
static mach_timebase_info_data_t g_metal_tb = { 0, 0 };
static pthread_once_t g_metal_tb_once = PTHREAD_ONCE_INIT;

static void eden_qc_metal_init_tb(void) {
    mach_timebase_info_data_t tb = { 1, 1 };
    (void)mach_timebase_info(&tb);
    if (tb.numer == 0) tb.numer = 1;
    if (tb.denom == 0) tb.denom = 1;
    g_metal_tb = tb;
}

static uint64_t eden_qc_host_time_to_ns(uint64_t hostTime) {
    pthread_once(&g_metal_tb_once, eden_qc_metal_init_tb);
    __uint128_t v = ((__uint128_t)hostTime * (__uint128_t)g_metal_tb.numer) /
                    (__uint128_t)g_metal_tb.denom;
    return (uint64_t)v;
}

static uint64_t eden_qc_now_ns(void) {
    return eden_qc_host_time_to_ns(mach_absolute_time());
}

static const eden_vblank_page_t *eden_qc_vblank_page(void) {
    const eden_vblank_page_t *p = __atomic_load_n(&g_metal_vblank_page, __ATOMIC_ACQUIRE);
    if (p != NULL) {
        return p;
    }
    pthread_mutex_lock(&g_metal_vblank_map_lock);
    p = g_metal_vblank_page;
    if (p == NULL) {
        int fd = open(EDEN_DISPLAY_VBLANK_PATH, O_RDONLY | O_CLOEXEC);
        if (fd >= 0) {
            void *m = mmap(NULL, (size_t)EDEN_DISPLAY_VBLANK_PAGE_SIZE, PROT_READ, MAP_SHARED,
                           fd, 0);
            close(fd);
            if (m != MAP_FAILED) {
                const eden_vblank_page_t *vp = (const eden_vblank_page_t *)m;
                if (eden_vblank_page_valid(vp)) {
                    __atomic_store_n(&g_metal_vblank_page, vp, __ATOMIC_RELEASE);
                    p = vp;
                } else {
                    munmap(m, (size_t)EDEN_DISPLAY_VBLANK_PAGE_SIZE);
                }
            }
        }
    }
    p = g_metal_vblank_page;
    pthread_mutex_unlock(&g_metal_vblank_map_lock);
    return p;
}

static void eden_qc_sleep_ns(uint64_t ns) {
    if (ns == 0) return;
    struct timespec req, rem;
    req.tv_sec = (time_t)(ns / 1000000000ULL);
    req.tv_nsec = (long)(ns % 1000000000ULL);
    while (nanosleep(&req, &rem) == -1 && errno == EINTR) {
        req = rem;
    }
}

/* MTLPixelFormat constants (matching Metal/MTLPixelFormat.h) */
enum {
    kEdenMTLPixelFormatR8Unorm = 10,
    kEdenMTLPixelFormatR32Float = 55,
    kEdenMTLPixelFormatRGBA8Unorm = 70,
    kEdenMTLPixelFormatRGBA8Unorm_sRGB = 71,
    kEdenMTLPixelFormatBGRA8Unorm = 80,
    kEdenMTLPixelFormatBGRA8Unorm_sRGB = 81,
    kEdenMTLPixelFormatRGBA16Float = 115,
    kEdenMTLPixelFormatRGBA32Float = 125,
};

/* MTLTextureUsage / MTLStorageMode / MTLResourceOptions constants */
enum {
    kEdenMTLTextureUsageShaderRead = 0x0001,
    kEdenMTLTextureUsageRenderTarget = 0x0004,
    kEdenMTLStorageModeShared = 0,
    kEdenMTLResourceStorageModeShared = 0,
};

static size_t eden_qc_pixel_format_bpp(NSUInteger fmt) {
    switch (fmt) {
        case kEdenMTLPixelFormatR8Unorm:
            return 1;
        case kEdenMTLPixelFormatRGBA16Float:
            return 8;
        case kEdenMTLPixelFormatRGBA32Float:
            return 16;
        case kEdenMTLPixelFormatR32Float:
        case kEdenMTLPixelFormatRGBA8Unorm:
        case kEdenMTLPixelFormatRGBA8Unorm_sRGB:
        case kEdenMTLPixelFormatBGRA8Unorm:
        case kEdenMTLPixelFormatBGRA8Unorm_sRGB:
        default:
            return 4;
    }
}

typedef id (*PFN_MTLCreateSystemDefaultDevice)(void);

static id eden_qc_create_default_metal_device(void) {
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    static PFN_MTLCreateSystemDefaultDevice fn = NULL;
    static int probed = 0;

    pthread_mutex_lock(&lock);
    if (!probed) {
        probed = 1;
        void *h = dlopen("/System/Library/Frameworks/Metal.framework/Versions/A/Metal",
                         RTLD_LAZY | RTLD_LOCAL);
        if (h) {
            fn = (PFN_MTLCreateSystemDefaultDevice)dlsym(h, "MTLCreateSystemDefaultDevice");
        }
    }
    PFN_MTLCreateSystemDefaultDevice local_fn = fn;
    pthread_mutex_unlock(&lock);

    return local_fn ? local_fn() : nil;
}

#define EDEN_SWAPCHAIN_MAX_SLOTS 3

typedef struct {
    IOSurfaceRef surface;
    id texture;
    BOOL inUse;
} EdenSwapchainSlot;

@interface CAMetalLayer ()
- (void)_presentSlotIndex:(NSUInteger)slotIndex generation:(uint64_t)generation;
- (void)_retireSlotIndex:(NSUInteger)slotIndex generation:(uint64_t)generation;
- (void)_pacePresentationIfNeeded;
@end

@interface EdenCAMetalDrawable : NSObject <CAMetalDrawable> {
@public
    CAMetalLayer *_layer;
    id _texture;
    IOSurfaceRef _iosurface;
    id _pendingCommandBuffer;
    NSUInteger _slotIndex;
    uint64_t _ringGeneration;
    BOOL _presented;
}
- (void)_edenSetPendingCommandBuffer:(id)cmdBuf;
@end

@implementation EdenCAMetalDrawable
- (id<MTLTexture>)texture { return (id<MTLTexture>)_texture; }
- (CAMetalLayer *)layer { return _layer; }

- (void)_edenSetPendingCommandBuffer:(id)cmdBuf {
    if (_pendingCommandBuffer == cmdBuf) return;
    [_pendingCommandBuffer release];
    _pendingCommandBuffer = [cmdBuf retain];
}

- (void)_commitPresentation {
    if (_iosurface) {
        _layer.contents = (id)_iosurface;
    }
    [_layer _presentSlotIndex:_slotIndex generation:_ringGeneration];
}

- (void)present {
    if (_presented) return;
    _presented = YES;

    BOOL withTransaction = _layer ? _layer.presentsWithTransaction : NO;
    if (withTransaction) {
        id cb = _pendingCommandBuffer;
        _pendingCommandBuffer = nil;
        if (cb) {
            if ([cb respondsToSelector:@selector(waitUntilCompleted)]) {
                ((void (*)(id, SEL))objc_msgSend)(cb, @selector(waitUntilCompleted));
            }
            [cb release];
        }
        if (_texture && [_texture respondsToSelector:@selector(_edenWaitForPendingCommandBuffer)]) {
            ((void (*)(id, SEL))objc_msgSend)(_texture, @selector(_edenWaitForPendingCommandBuffer));
        }
    }

    if (_texture && [_texture respondsToSelector:@selector(syncToIOSurface)]) {
        ((void (*)(id, SEL))objc_msgSend)(_texture, @selector(syncToIOSurface));
    }

    if (_layer) {
        [_layer _pacePresentationIfNeeded];
    }

    if (withTransaction) {
        if ([CATransaction respondsToSelector:@selector(_hasOpenTransaction)] &&
            [CATransaction _hasOpenTransaction]) {
            EdenCAMetalDrawable *retainedSelf = [self retain];
            BOOL queued = [CATransaction addCommitHandler:^{
                [retainedSelf _commitPresentation];
                [retainedSelf release];
            } forPhase:kCATransactionPhasePreCommit];
            if (!queued) {
                [retainedSelf _commitPresentation];
                [retainedSelf release];
            }
        } else {
            [self _commitPresentation];
            [CATransaction flush];
        }
        return;
    }

    [self _commitPresentation];
}

- (void)dealloc {
    if (!_presented && _layer) {
        [_layer _retireSlotIndex:_slotIndex generation:_ringGeneration];
    }
    if (_iosurface) {
        CFRelease(_iosurface);
    }
    [_pendingCommandBuffer release];
    [_texture release];
    [_layer release];
    [super dealloc];
}
@end

@implementation CAMetalLayer {
    id<MTLDevice> _device;
    NSUInteger _pixelFormat;
    BOOL _framebufferOnly;
    CGSize _drawableSize;
    BOOL _presentsWithTransaction;
    NSUInteger _maximumDrawableCount;
    BOOL _displaySyncEnabled;
    BOOL _allowsNextDrawableTimeout;
    CGColorSpaceRef _colorspace;
    BOOL _wantsExtendedDynamicRangeContent;

    pthread_mutex_t _ringLock;
    pthread_cond_t _ringCond;
    EdenSwapchainSlot _slots[EDEN_SWAPCHAIN_MAX_SLOTS];
    NSUInteger _nextCursor;
    NSUInteger _displayedSlot;
    uint64_t _ringGeneration;
    uint32_t _ringWidth;
    uint32_t _ringHeight;
    NSUInteger _ringFormat;
    uint64_t _lastPresentNs;
}

@synthesize device = _device;
@synthesize pixelFormat = _pixelFormat;
@synthesize framebufferOnly = _framebufferOnly;
@synthesize drawableSize = _drawableSize;
@synthesize presentsWithTransaction = _presentsWithTransaction;
@synthesize displaySyncEnabled = _displaySyncEnabled;
@synthesize allowsNextDrawableTimeout = _allowsNextDrawableTimeout;
@synthesize wantsExtendedDynamicRangeContent = _wantsExtendedDynamicRangeContent;

- (instancetype)init {
    self = [super init];
    if (self) {
        _pixelFormat = kEdenMTLPixelFormatBGRA8Unorm;
        _framebufferOnly = YES;
        _maximumDrawableCount = 3;
        _displaySyncEnabled = YES;
        _allowsNextDrawableTimeout = YES;
        pthread_mutex_init(&_ringLock, NULL);
        pthread_cond_init(&_ringCond, NULL);
        memset(_slots, 0, sizeof(_slots));
        _displayedSlot = NSNotFound;
        _ringGeneration = 1;
    }
    return self;
}

- (id<MTLDevice>)preferredDevice {
    if (_device) return _device;
    return [eden_qc_create_default_metal_device() autorelease];
}

- (CGColorSpaceRef)colorspace {
    return _colorspace;
}

- (void)setColorspace:(CGColorSpaceRef)colorspace {
    if (_colorspace == colorspace) return;
    if (_colorspace) CFRelease(_colorspace);
    _colorspace = colorspace ? CGColorSpaceRetain(colorspace) : NULL;
}

- (NSUInteger)maximumDrawableCount {
    return _maximumDrawableCount;
}

- (void)setMaximumDrawableCount:(NSUInteger)count {
    if (count < 2) count = 2;
    if (count > EDEN_SWAPCHAIN_MAX_SLOTS) count = EDEN_SWAPCHAIN_MAX_SLOTS;
    pthread_mutex_lock(&_ringLock);
    _maximumDrawableCount = count;
    pthread_cond_broadcast(&_ringCond);
    pthread_mutex_unlock(&_ringLock);
}

- (void)_resetRingLocked {
    _ringGeneration++;
    for (NSUInteger i = 0; i < EDEN_SWAPCHAIN_MAX_SLOTS; i++) {
        [_slots[i].texture release];
        _slots[i].texture = nil;
        if (_slots[i].surface) {
            CFRelease(_slots[i].surface);
            _slots[i].surface = NULL;
        }
        _slots[i].inUse = NO;
    }
    _nextCursor = 0;
    _displayedSlot = NSNotFound;
    pthread_cond_broadcast(&_ringCond);
}

- (void)_pacePresentationIfNeeded {
    if (!_displaySyncEnabled) {
        return;
    }

    uint64_t nowNs = eden_qc_now_ns();
    uint64_t refreshNs = EDEN_DISPLAY_VBLANK_DEFAULT_REFRESH_NS;
    uint64_t anchorNs = 0;
    BOOL liveVblank = NO;

    const eden_vblank_page_t *vp = eden_qc_vblank_page();
    eden_vblank_sample_t sample;
    if (vp != NULL && eden_vblank_page_read(vp, &sample) &&
        eden_vblank_refresh_valid(sample.refresh_ns)) {
        refreshNs = sample.refresh_ns;
        if (sample.host_time != 0) {
            uint64_t sampleNs = eden_qc_host_time_to_ns(sample.host_time);
            if (nowNs >= sampleNs && (nowNs - sampleNs) <= 4ULL * refreshNs) {
                anchorNs = sampleNs;
                liveVblank = YES;
            }
        }
    }

    pthread_mutex_lock(&_ringLock);
    uint64_t lastNs = _lastPresentNs;
    pthread_mutex_unlock(&_ringLock);

    uint64_t waitNs = 0;
    if (liveVblank) {
        uint64_t baseNs = nowNs > lastNs ? nowNs : lastNs;
        uint64_t targetNs;
        if (baseNs < anchorNs) {
            targetNs = anchorNs;
        } else {
            uint64_t steps = ((baseNs - anchorNs) / refreshNs) + 1ULL;
            targetNs = anchorNs + steps * refreshNs;
        }
        if (targetNs > nowNs) {
            waitNs = targetNs - nowNs;
        }
    } else if (lastNs != 0 && nowNs < lastNs + refreshNs) {
        waitNs = (lastNs + refreshNs) - nowNs;
    }

    /* Clamp wait to at most 1 * refreshNs so stale/absent vblank pages never stall headless runs. */
    if (waitNs > refreshNs) {
        waitNs = refreshNs;
    }

    if (waitNs > 0) {
        eden_qc_sleep_ns(waitNs);
    }

    uint64_t doneNs = eden_qc_now_ns();
    pthread_mutex_lock(&_ringLock);
    _lastPresentNs = doneNs;
    pthread_mutex_unlock(&_ringLock);
}

- (void)_presentSlotIndex:(NSUInteger)slotIndex generation:(uint64_t)generation {
    pthread_mutex_lock(&_ringLock);
    if (generation == _ringGeneration && slotIndex < EDEN_SWAPCHAIN_MAX_SLOTS) {
        if (_displayedSlot != NSNotFound && _displayedSlot != slotIndex &&
            _displayedSlot < EDEN_SWAPCHAIN_MAX_SLOTS) {
            _slots[_displayedSlot].inUse = NO;
        }
        _displayedSlot = slotIndex;
        _slots[slotIndex].inUse = YES;
        pthread_cond_signal(&_ringCond);
    }
    pthread_mutex_unlock(&_ringLock);
}

- (void)_retireSlotIndex:(NSUInteger)slotIndex generation:(uint64_t)generation {
    pthread_mutex_lock(&_ringLock);
    if (generation == _ringGeneration && slotIndex < EDEN_SWAPCHAIN_MAX_SLOTS &&
        slotIndex != _displayedSlot) {
        _slots[slotIndex].inUse = NO;
        pthread_cond_signal(&_ringCond);
    }
    pthread_mutex_unlock(&_ringLock);
}

static IOSurfaceRef eden_qc_create_swapchain_iosurface(uint32_t w, uint32_t h, NSUInteger fmt) {
    uint32_t bpp = (uint32_t)eden_qc_pixel_format_bpp(fmt);
    if (bpp == 0) bpp = 4;
    uint32_t bpr = ((w * bpp) + 63u) & ~63u;
    uint32_t allocSize = bpr * h;
    uint32_t fourcc = (fmt == kEdenMTLPixelFormatRGBA8Unorm || fmt == kEdenMTLPixelFormatRGBA8Unorm_sRGB)
        ? 0x52474241u /* 'RGBA' */
        : 0x42475241u /* 'BGRA' */;

    NSDictionary *props = [NSDictionary dictionaryWithObjectsAndKeys:
        [NSNumber numberWithUnsignedInt:w],         (id)kIOSurfaceWidth,
        [NSNumber numberWithUnsignedInt:h],         (id)kIOSurfaceHeight,
        [NSNumber numberWithUnsignedInt:bpp],       (id)kIOSurfaceBytesPerElement,
        [NSNumber numberWithUnsignedInt:bpr],       (id)kIOSurfaceBytesPerRow,
        [NSNumber numberWithUnsignedInt:allocSize], (id)kIOSurfaceAllocSize,
        [NSNumber numberWithUnsignedInt:fourcc],    (id)kIOSurfacePixelFormat,
        nil];
    return IOSurfaceCreate((CFDictionaryRef)props);
}

- (id<CAMetalDrawable>)nextDrawable {
    id dev = _device;
    if (!dev) {
        dev = [eden_qc_create_default_metal_device() autorelease];
        self.device = (id<MTLDevice>)dev;
    }
    if (!dev) return nil;

    uint32_t w = (uint32_t)_drawableSize.width;
    uint32_t h = (uint32_t)_drawableSize.height;
    if (w == 0 || h == 0) {
        CGRect b = self.bounds;
        CGFloat scale = self.contentsScale > 0.0 ? self.contentsScale : 1.0;
        w = (uint32_t)(b.size.width * scale);
        h = (uint32_t)(b.size.height * scale);
    }
    if (w == 0) w = 1;
    if (h == 0) h = 1;

    NSUInteger fmt = _pixelFormat ? _pixelFormat : kEdenMTLPixelFormatBGRA8Unorm;
    NSUInteger ringCount = _maximumDrawableCount ? _maximumDrawableCount : 3;
    if (ringCount > EDEN_SWAPCHAIN_MAX_SLOTS) ringCount = EDEN_SWAPCHAIN_MAX_SLOTS;

    pthread_mutex_lock(&_ringLock);

    if (_ringWidth != w || _ringHeight != h || _ringFormat != fmt) {
        [self _resetRingLocked];
        _ringWidth = w;
        _ringHeight = h;
        _ringFormat = fmt;
    }

    struct timespec deadline;
    BOOL hasDeadline = NO;
    NSUInteger chosen = NSNotFound;
    while (chosen == NSNotFound) {
        if (_ringWidth != w || _ringHeight != h || _ringFormat != fmt) {
            [self _resetRingLocked];
            _ringWidth = w;
            _ringHeight = h;
            _ringFormat = fmt;
        }
        ringCount = _maximumDrawableCount ? _maximumDrawableCount : 3;
        if (ringCount > EDEN_SWAPCHAIN_MAX_SLOTS) ringCount = EDEN_SWAPCHAIN_MAX_SLOTS;

        for (NSUInteger i = 0; i < ringCount; i++) {
            NSUInteger idx = (_nextCursor + i) % ringCount;
            if (!_slots[idx].inUse && idx != _displayedSlot) {
                chosen = idx;
                break;
            }
        }
        if (chosen == NSNotFound) {
            if (_allowsNextDrawableTimeout) {
                if (!hasDeadline) {
                    clock_gettime(CLOCK_REALTIME, &deadline);
                    deadline.tv_sec += 1;
                    hasDeadline = YES;
                }
                int rc = pthread_cond_timedwait(&_ringCond, &_ringLock, &deadline);
                if (rc == ETIMEDOUT) {
                    pthread_mutex_unlock(&_ringLock);
                    return nil;
                }
            } else {
                pthread_cond_wait(&_ringCond, &_ringLock);
            }
        }
    }

    if (!_slots[chosen].surface) {
        IOSurfaceRef surf = eden_qc_create_swapchain_iosurface(w, h, fmt);
        if (!surf) {
            pthread_mutex_unlock(&_ringLock);
            return nil;
        }
        Class tdCls = NSClassFromString(@"MTLTextureDescriptor");
        if (!tdCls) {
            CFRelease(surf);
            pthread_mutex_unlock(&_ringLock);
            return nil;
        }
        id td = ((id (*)(id, SEL, NSUInteger, NSUInteger, NSUInteger, BOOL))objc_msgSend)(
            tdCls,
            @selector(texture2DDescriptorWithPixelFormat:width:height:mipmapped:),
            fmt, (NSUInteger)w, (NSUInteger)h, NO);
        ((void (*)(id, SEL, NSUInteger))objc_msgSend)(
            td, @selector(setUsage:),
            (NSUInteger)(kEdenMTLTextureUsageRenderTarget | kEdenMTLTextureUsageShaderRead));
        ((void (*)(id, SEL, NSUInteger))objc_msgSend)(
            td, @selector(setStorageMode:), (NSUInteger)kEdenMTLStorageModeShared);
        ((void (*)(id, SEL, NSUInteger))objc_msgSend)(
            td, @selector(setResourceOptions:), (NSUInteger)kEdenMTLResourceStorageModeShared);

        id tex = ((id (*)(id, SEL, id, IOSurfaceRef, NSUInteger))objc_msgSend)(
            dev, @selector(newTextureWithDescriptor:iosurface:plane:),
            td, surf, (NSUInteger)0);
        if (!tex) {
            CFRelease(surf);
            pthread_mutex_unlock(&_ringLock);
            return nil;
        }
        _slots[chosen].surface = surf;
        _slots[chosen].texture = tex;
    }

    _slots[chosen].inUse = YES;
    _nextCursor = (chosen + 1) % ringCount;
    uint64_t slotGen = _ringGeneration;
    id slotTex = [_slots[chosen].texture retain];
    IOSurfaceRef slotSurf = _slots[chosen].surface;
    if (slotSurf) CFRetain(slotSurf);

    pthread_mutex_unlock(&_ringLock);

    EdenCAMetalDrawable *drawable = [[[EdenCAMetalDrawable alloc] init] autorelease];
    drawable->_layer = [self retain];
    drawable->_texture = slotTex;
    drawable->_iosurface = slotSurf;
    drawable->_slotIndex = chosen;
    drawable->_ringGeneration = slotGen;
    drawable->_presented = NO;
    return drawable;
}

- (void)dealloc {
    pthread_mutex_lock(&_ringLock);
    [self _resetRingLocked];
    pthread_mutex_unlock(&_ringLock);
    pthread_cond_destroy(&_ringCond);
    pthread_mutex_destroy(&_ringLock);
    if (_colorspace) CFRelease(_colorspace);
    [_device release];
    [super dealloc];
}
@end
