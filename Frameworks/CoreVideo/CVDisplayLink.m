/* SPDX-License-Identifier: MPL-2.0 */
/* CVDisplayLink: a 60 Hz dispatch timer that drives the output callback with
   CoreVideo timestamps.  A display link is a CF object; starting it creates a
   dispatch source timer on a private serial queue, so callbacks do not need a
   run loop and are serialized. */
#import <CoreFoundation/CFRuntime.h>
#import <CoreVideo/CVDisplayLink.h>
#include <dispatch/dispatch.h>
#include <fcntl.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define EDEN_DISPLAY_VBLANK_PATH  "/tmp/.eden_display_vblank"
#define EDEN_DISPLAY_VBLANK_MAGIC 0x45445642564C4E4BULL

#define DL_VIDEO_TIME_SCALE       60000
#define DL_VIDEO_REFRESH_PERIOD   1000
#define DL_NOMINAL_PERIOD_NS      (1000000000ULL / 60ULL)

typedef struct eden_vblank_page {
    uint64_t magic;
    _Atomic uint64_t seq;
    _Atomic uint64_t host_time;
    _Atomic uint64_t refresh_ns;
} eden_vblank_page_t;

static const eden_vblank_page_t *g_vblank_page = NULL;
static pthread_mutex_t g_vblank_lock = PTHREAD_MUTEX_INITIALIZER;
static const char kDLQueueKey = 0;

static const eden_vblank_page_t *dlMapVBlank(void) {
    const eden_vblank_page_t *p = __atomic_load_n(&g_vblank_page, __ATOMIC_ACQUIRE);
    if (p != NULL) {
        return p;
    }
    pthread_mutex_lock(&g_vblank_lock);
    p = g_vblank_page;
    if (p == NULL) {
        int fd = open(EDEN_DISPLAY_VBLANK_PATH, O_RDONLY | O_CLOEXEC);
        if (fd >= 0) {
            void *m = mmap(NULL, 4096, PROT_READ, MAP_SHARED, fd, 0);
            close(fd);
            if (m != MAP_FAILED) {
                const eden_vblank_page_t *cand = (const eden_vblank_page_t *)m;
                if (cand->magic == EDEN_DISPLAY_VBLANK_MAGIC) {
                    __atomic_store_n(&g_vblank_page, cand, __ATOMIC_RELEASE);
                    p = cand;
                } else {
                    munmap(m, 4096);
                }
            }
        }
    }
    pthread_mutex_unlock(&g_vblank_lock);
    return p;
}

typedef struct __CVDisplayLink {
    CFRuntimeBase base;
    pthread_mutex_t lock;
    dispatch_queue_t queue;
    dispatch_source_t timer;
    CVDisplayLinkOutputCallback callback;
    void *userInfo;
    CGDirectDisplayID display;
    int running;
    _Atomic int finalizing;
    uint64_t frames;
    uint64_t startHost;
    uint64_t firstHost;
    uint64_t lastHost;
    int64_t lastVideoTime;
    double measuredPeriod;
    mach_timebase_info_data_t timebase;
} CVDisplayLink;

static pthread_once_t dlOnce = PTHREAD_ONCE_INIT;
static CFTypeID dlTypeID = _kCFRuntimeNotATypeID;

static void dlNoop(void *ctx) {
    (void)ctx;
}

static int dlOnOwnQueue(CVDisplayLink *dl) {
    return dispatch_get_specific(&kDLQueueKey) == (void *)dl;
}

static int64_t dlRoundToInt64(double x) {
    return (int64_t)(x >= 0.0 ? (x + 0.5) : (x - 0.5));
}

static double dlHostTicksToSec(int64_t deltaTicks, mach_timebase_info_data_t tb) {
    double numer = (double)(tb.numer ? tb.numer : 1);
    double denom = (double)(tb.denom ? tb.denom : 1);
    return ((double)deltaTicks * numer) / (denom * 1e9);
}

static int64_t dlSecToHostTicks(double sec, mach_timebase_info_data_t tb) {
    double numer = (double)(tb.numer ? tb.numer : 1);
    double denom = (double)(tb.denom ? tb.denom : 1);
    return dlRoundToInt64(sec * 1e9 * denom / numer);
}

static int64_t dlHostToVideoTime(uint64_t host, uint64_t anchorHost,
                                 mach_timebase_info_data_t tb) {
    int64_t delta = (int64_t)(host - anchorHost);
    double sec = dlHostTicksToSec(delta, tb);
    return dlRoundToInt64(sec * (double)DL_VIDEO_TIME_SCALE);
}

static int dlIsValidDisplay(CGDirectDisplayID displayID) {
    if (displayID == 0) {
        return 0;
    }
    if (CGDisplayIsActive(displayID)) {
        return 1;
    }
    CGDirectDisplayID active[16];
    uint32_t count = 0;
    if (CGGetActiveDisplayList(16, active, &count) == kCGErrorSuccess && count > 0) {
        for (uint32_t i = 0; i < count; i++) {
            if (active[i] == displayID) {
                return 1;
            }
        }
        return 0;
    }
    CGDirectDisplayID mainDisp = CGMainDisplayID();
    return (mainDisp != 0 && displayID == mainDisp);
}

static void dlFinalize(CFTypeRef cf) {
    CVDisplayLink *dl = (CVDisplayLink *)(uintptr_t)cf;
    atomic_store_explicit(&dl->finalizing, 1, memory_order_release);
    pthread_mutex_lock(&dl->lock);
    dispatch_source_t t = dl->timer;
    dl->timer = NULL;
    dl->running = 0;
    pthread_mutex_unlock(&dl->lock);
    if (t) {
        dispatch_source_cancel(t);
        if (dl->queue && !dlOnOwnQueue(dl)) {
            dispatch_sync_f(dl->queue, NULL, dlNoop);
        }
        dispatch_release(t);
    }
    if (dl->queue) {
        dispatch_release(dl->queue);
        dl->queue = NULL;
    }
    pthread_mutex_destroy(&dl->lock);
}

static const CFRuntimeClass dlClass = {0,    "CVDisplayLink", NULL, NULL, dlFinalize,
                                       NULL, NULL,            NULL, NULL};

static void dlInitType(void) {
    dlTypeID = _CFRuntimeRegisterClass(&dlClass);
}

CFTypeID CVDisplayLinkGetTypeID(void) {
    pthread_once(&dlOnce, dlInitType);
    return dlTypeID;
}

static CVDisplayLink *dlCreate(CGDirectDisplayID display) {
    CVDisplayLink *dl = (CVDisplayLink *)(uintptr_t)_CFRuntimeCreateInstance(
        kCFAllocatorDefault, CVDisplayLinkGetTypeID(),
        sizeof(CVDisplayLink) - sizeof(CFRuntimeBase), NULL);
    if (!dl) {
        return NULL;
    }
    pthread_mutex_init(&dl->lock, NULL);
    atomic_init(&dl->finalizing, 0);
    dl->queue = dispatch_queue_create("org.edenos.CVDisplayLink", DISPATCH_QUEUE_SERIAL);
    if (!dl->queue) {
        CFRelease(dl);
        return NULL;
    }
    dispatch_queue_set_specific(dl->queue, &kDLQueueKey, dl, NULL);
    mach_timebase_info(&dl->timebase);
    if (dl->timebase.numer == 0) {
        dl->timebase.numer = 1;
    }
    if (dl->timebase.denom == 0) {
        dl->timebase.denom = 1;
    }
    dl->display = display;
    return dl;
}

static void dlTick(void *ctx) {
    CVDisplayLink *dl = (CVDisplayLink *)ctx;
    if (atomic_load_explicit(&dl->finalizing, memory_order_acquire)) {
        return;
    }

    const eden_vblank_page_t *vb = dlMapVBlank();
    uint64_t now_host = mach_absolute_time();
    uint64_t host = now_host;
    uint64_t vb_ref_ns = 0;

    pthread_mutex_lock(&dl->lock);
    if (!dl->running || !dl->callback ||
        atomic_load_explicit(&dl->finalizing, memory_order_acquire)) {
        pthread_mutex_unlock(&dl->lock);
        return;
    }

    if (vb != NULL && vb->magic == EDEN_DISPLAY_VBLANK_MAGIC) {
        uint64_t seq = atomic_load_explicit(&vb->seq, memory_order_acquire);
        uint64_t vb_host = atomic_load_explicit(&vb->host_time, memory_order_acquire);
        uint64_t ref_ns = atomic_load_explicit(&vb->refresh_ns, memory_order_acquire);
        if (seq > 0 && vb_host > 0 && vb_host <= now_host) {
            uint64_t age_ticks = now_host - vb_host;
            uint64_t age_ns =
                (uint64_t)((double)age_ticks * (double)dl->timebase.numer /
                           (double)(dl->timebase.denom ? dl->timebase.denom : 1));
            /* Phase-lock to SkyLightServer's present-completion VBlank timestamp
             * when it is fresh (< 200 ms) and strictly monotonic. */
            if (age_ns < 200000000ULL && vb_host > dl->lastHost) {
                host = vb_host;
            }
            if (ref_ns >= 4000000ULL && ref_ns <= 100000000ULL) {
                vb_ref_ns = ref_ns;
            }
        }
    }
    if (host <= dl->lastHost && dl->lastHost != 0) {
        host = dl->lastHost + 1;
    }

    uint64_t frame = dl->frames++;
    if (dl->firstHost == 0) {
        dl->firstHost = host;
    }
    dl->lastHost = host;
    if (vb_ref_ns > 0) {
        dl->measuredPeriod = (double)vb_ref_ns / 1e9;
    } else if (frame > 0 && host > dl->firstHost) {
        uint64_t delta = host - dl->firstHost;
        double ns = (double)delta * (double)dl->timebase.numer / (double)dl->timebase.denom;
        dl->measuredPeriod = ns / 1e9 / (double)frame;
    }

    int64_t vtime = dlHostToVideoTime(host, dl->startHost, dl->timebase);
    if (frame > 0 && vtime <= dl->lastVideoTime) {
        vtime = dl->lastVideoTime + 1;
    }
    dl->lastVideoTime = vtime;

    CVDisplayLinkOutputCallback cb = dl->callback;
    void *info = dl->userInfo;
    mach_timebase_info_data_t tb = dl->timebase;

    /* Retain across callback execution to prevent UAF on concurrent release. */
    CFRetain(dl);
    pthread_mutex_unlock(&dl->lock);

    CVTimeStamp now = {0};
    CVTimeStamp out = {0};
    now.version = 0;
    now.videoTimeScale = DL_VIDEO_TIME_SCALE;
    now.videoTime = vtime;
    now.hostTime = host;
    now.rateScalar = 1.0;
    now.videoRefreshPeriod = DL_VIDEO_REFRESH_PERIOD;
    now.flags = kCVTimeStampVideoHostTimeValid | kCVTimeStampVideoRefreshPeriodValid |
                kCVTimeStampRateScalarValid;
    out = now;
    out.videoTime = vtime + DL_VIDEO_REFRESH_PERIOD;
    uint64_t period_ns = (vb_ref_ns > 0) ? vb_ref_ns : DL_NOMINAL_PERIOD_NS;
    uint64_t period_ticks = (uint64_t)((double)period_ns * (double)(tb.denom ? tb.denom : 1) /
                                       (double)(tb.numer ? tb.numer : 1));
    if (period_ticks == 0) {
        period_ticks = 1;
    }
    out.hostTime = host + period_ticks;
    CVOptionFlags flagsOut = 0;
    cb((CVDisplayLinkRef)dl, &now, &out, 0, &flagsOut, info);

    CFRelease(dl);
}

static CVReturn dlStart(CVDisplayLinkRef link) {
    if (!link) {
        return kCVReturnInvalidArgument;
    }
    CVDisplayLink *dl = (CVDisplayLink *)link;
    pthread_mutex_lock(&dl->lock);
    if (dl->running) {
        pthread_mutex_unlock(&dl->lock);
        return kCVReturnDisplayLinkAlreadyRunning;
    }
    if (!dl->callback) {
        pthread_mutex_unlock(&dl->lock);
        return kCVReturnDisplayLinkCallbacksNotSet;
    }
    dispatch_source_t t = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dl->queue);
    if (!t) {
        pthread_mutex_unlock(&dl->lock);
        return kCVReturnError;
    }
    dispatch_source_set_timer(t, dispatch_time(DISPATCH_TIME_NOW, 0), DL_NOMINAL_PERIOD_NS,
                              1000000ULL);
    dispatch_set_context(t, dl);
    dispatch_source_set_event_handler_f(t, dlTick);
    dl->timer = t;
    dl->running = 1;
    dl->frames = 0;
    dl->startHost = mach_absolute_time();
    dl->firstHost = 0;
    dl->lastHost = 0;
    dl->lastVideoTime = 0;
    dl->measuredPeriod = 0.0;
    dispatch_resume(t);
    pthread_mutex_unlock(&dl->lock);
    return kCVReturnSuccess;
}

static CVReturn dlStop(CVDisplayLinkRef link) {
    if (!link) {
        return kCVReturnInvalidArgument;
    }
    CVDisplayLink *dl = (CVDisplayLink *)link;
    pthread_mutex_lock(&dl->lock);
    if (!dl->running) {
        pthread_mutex_unlock(&dl->lock);
        return kCVReturnDisplayLinkNotRunning;
    }
    dispatch_source_t t = dl->timer;
    dl->timer = NULL;
    dl->running = 0;
    pthread_mutex_unlock(&dl->lock);
    if (t) {
        dispatch_source_cancel(t);
        if (!dlOnOwnQueue(dl)) {
            dispatch_sync_f(dl->queue, NULL, dlNoop);
        }
        dispatch_release(t);
    }
    return kCVReturnSuccess;
}

CVReturn CVDisplayLinkCreateWithActiveCGDisplays(CVDisplayLinkRef *displayLinkOut) {
    if (!displayLinkOut) {
        return kCVReturnInvalidArgument;
    }
    *displayLinkOut = NULL;
    CGDirectDisplayID disp = CGMainDisplayID();
    if (disp == 0) {
        CGDirectDisplayID active[1];
        uint32_t count = 0;
        if (CGGetActiveDisplayList(1, active, &count) == kCGErrorSuccess && count > 0) {
            disp = active[0];
        }
    }
    if (disp == 0) {
        return kCVReturnInvalidDisplay;
    }
    *displayLinkOut = (CVDisplayLinkRef)dlCreate(disp);
    return *displayLinkOut ? kCVReturnSuccess : kCVReturnAllocationFailed;
}

CVReturn CVDisplayLinkCreateWithCGDisplay(CGDirectDisplayID displayID,
                                          CVDisplayLinkRef *displayLinkOut) {
    if (!displayLinkOut) {
        return kCVReturnInvalidArgument;
    }
    *displayLinkOut = NULL;
    if (!dlIsValidDisplay(displayID)) {
        return kCVReturnInvalidDisplay;
    }
    *displayLinkOut = (CVDisplayLinkRef)dlCreate(displayID);
    return *displayLinkOut ? kCVReturnSuccess : kCVReturnAllocationFailed;
}

CVReturn CVDisplayLinkSetOutputCallback(CVDisplayLinkRef displayLink,
                                        CVDisplayLinkOutputCallback callback, void *userInfo) {
    if (!displayLink) {
        return kCVReturnInvalidArgument;
    }
    CVDisplayLink *dl = (CVDisplayLink *)displayLink;
    pthread_mutex_lock(&dl->lock);
    if (dl->running) {
        pthread_mutex_unlock(&dl->lock);
        return kCVReturnDisplayLinkAlreadyRunning;
    }
    dl->callback = callback;
    dl->userInfo = userInfo;
    pthread_mutex_unlock(&dl->lock);
    return kCVReturnSuccess;
}

CVReturn CVDisplayLinkSetCurrentCGDisplay(CVDisplayLinkRef displayLink,
                                          CGDirectDisplayID displayID) {
    if (!displayLink) {
        return kCVReturnInvalidArgument;
    }
    if (!dlIsValidDisplay(displayID)) {
        return kCVReturnInvalidDisplay;
    }
    CVDisplayLink *dl = (CVDisplayLink *)displayLink;
    pthread_mutex_lock(&dl->lock);
    dl->display = displayID;
    pthread_mutex_unlock(&dl->lock);
    return kCVReturnSuccess;
}

CGDirectDisplayID CVDisplayLinkGetCurrentCGDisplay(CVDisplayLinkRef displayLink) {
    if (!displayLink) {
        return 0;
    }
    CVDisplayLink *dl = (CVDisplayLink *)displayLink;
    pthread_mutex_lock(&dl->lock);
    CGDirectDisplayID disp = dl->display;
    pthread_mutex_unlock(&dl->lock);
    return disp;
}

CVReturn CVDisplayLinkSetCurrentCGDisplayFromOpenGLContext(CVDisplayLinkRef displayLink,
                                                           CGLContextObj cglContext,
                                                           CGLPixelFormatObj cglPixelFormat) {
    (void)cglContext;
    (void)cglPixelFormat;
    return displayLink ? kCVReturnSuccess : kCVReturnInvalidArgument;
}

CVReturn CVDisplayLinkStart(CVDisplayLinkRef displayLink) {
    return dlStart(displayLink);
}

CVReturn CVDisplayLinkStop(CVDisplayLinkRef displayLink) {
    return dlStop(displayLink);
}

Boolean CVDisplayLinkIsRunning(CVDisplayLinkRef displayLink) {
    if (!displayLink) {
        return false;
    }
    CVDisplayLink *dl = (CVDisplayLink *)displayLink;
    pthread_mutex_lock(&dl->lock);
    Boolean running = (dl->running != 0);
    pthread_mutex_unlock(&dl->lock);
    return running;
}

CVTime CVDisplayLinkGetNominalOutputVideoRefreshPeriod(CVDisplayLinkRef displayLink) {
    if (!displayLink) {
        return kCVIndefiniteTime;
    }
    CVTime t = {DL_VIDEO_REFRESH_PERIOD, DL_VIDEO_TIME_SCALE, 0};
    return t;
}

CVTime CVDisplayLinkGetOutputVideoLatency(CVDisplayLinkRef displayLink) {
    if (!displayLink) {
        return kCVIndefiniteTime;
    }
    return kCVZeroTime;
}

double CVDisplayLinkGetActualOutputVideoRefreshPeriod(CVDisplayLinkRef displayLink) {
    if (!displayLink) {
        return 0.0;
    }
    CVDisplayLink *dl = (CVDisplayLink *)displayLink;
    pthread_mutex_lock(&dl->lock);
    int running = dl->running;
    double p = dl->measuredPeriod;
    pthread_mutex_unlock(&dl->lock);
    if (!running) {
        return 0.0;
    }
    return p > 0.0 ? p : (1.0 / 60.0);
}

CVReturn CVDisplayLinkGetCurrentTime(CVDisplayLinkRef displayLink, CVTimeStamp *outTime) {
    if (!displayLink || !outTime) {
        return kCVReturnInvalidArgument;
    }
    CVDisplayLink *dl = (CVDisplayLink *)displayLink;
    pthread_mutex_lock(&dl->lock);
    int running = dl->running;
    uint64_t anchorHost = dl->startHost;
    mach_timebase_info_data_t tb = dl->timebase;
    pthread_mutex_unlock(&dl->lock);

    uint64_t nowHost = mach_absolute_time();
    memset(outTime, 0, sizeof(*outTime));
    outTime->version = 0;
    outTime->hostTime = nowHost;
    outTime->flags = kCVTimeStampHostTimeValid;
    if (running) {
        outTime->videoTimeScale = DL_VIDEO_TIME_SCALE;
        outTime->videoTime = dlHostToVideoTime(nowHost, anchorHost, tb);
        outTime->rateScalar = 1.0;
        outTime->videoRefreshPeriod = DL_VIDEO_REFRESH_PERIOD;
        outTime->flags |= kCVTimeStampVideoTimeValid | kCVTimeStampVideoRefreshPeriodValid |
                          kCVTimeStampRateScalarValid;
    }
    return kCVReturnSuccess;
}

CVReturn CVDisplayLinkTranslateTime(CVDisplayLinkRef displayLink, const CVTimeStamp *inTime,
                                    CVTimeStamp *outTime) {
    if (!displayLink || !inTime || !outTime) {
        return kCVReturnInvalidArgument;
    }
    CVDisplayLink *dl = (CVDisplayLink *)displayLink;
    pthread_mutex_lock(&dl->lock);
    int running = dl->running;
    uint64_t anchorHost = dl->startHost;
    mach_timebase_info_data_t tb = dl->timebase;
    pthread_mutex_unlock(&dl->lock);

    if (!running) {
        return kCVReturnDisplayLinkNotRunning;
    }
    int hasHost = (inTime->flags & kCVTimeStampHostTimeValid) != 0;
    int hasVideo = (inTime->flags & kCVTimeStampVideoTimeValid) != 0;
    if (!hasHost && !hasVideo) {
        return kCVReturnInvalidArgument;
    }

    uint64_t hostTime = 0;
    int64_t videoTime = 0;
    if (hasHost) {
        hostTime = inTime->hostTime;
        videoTime = dlHostToVideoTime(hostTime, anchorHost, tb);
    } else {
        int32_t inScale = (inTime->videoTimeScale > 0) ? inTime->videoTimeScale
                                                       : DL_VIDEO_TIME_SCALE;
        double sec = (double)inTime->videoTime / (double)inScale;
        videoTime = dlRoundToInt64(sec * (double)DL_VIDEO_TIME_SCALE);
        int64_t deltaTicks = dlSecToHostTicks(sec, tb);
        int64_t signedHost = (int64_t)anchorHost + deltaTicks;
        hostTime = (signedHost > 0) ? (uint64_t)signedHost : 0;
    }

    memset(outTime, 0, sizeof(*outTime));
    outTime->version = 0;
    outTime->videoTimeScale = DL_VIDEO_TIME_SCALE;
    outTime->videoTime = videoTime;
    outTime->hostTime = hostTime;
    outTime->rateScalar = 1.0;
    outTime->videoRefreshPeriod = DL_VIDEO_REFRESH_PERIOD;
    outTime->flags = kCVTimeStampVideoHostTimeValid | kCVTimeStampVideoRefreshPeriodValid |
                     kCVTimeStampRateScalarValid;
    return kCVReturnSuccess;
}

CVDisplayLinkRef CVDisplayLinkRetain(CVDisplayLinkRef displayLink) {
    if (!displayLink) {
        return NULL;
    }
    CFRetain(displayLink);
    return displayLink;
}

void CVDisplayLinkRelease(CVDisplayLinkRef displayLink) {
    if (displayLink) {
        CFRelease(displayLink);
    }
}
