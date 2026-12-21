/* SPDX-License-Identifier: MPL-2.0 */
/* CVDisplayLink: a 60 Hz dispatch timer that drives the output callback with
   CoreVideo timestamps.  A display link is a CF object; starting it creates a
   dispatch source timer on a private serial queue, so callbacks do not need a
   run loop and are serialized.  There is no display hardware dependency:
   creation always succeeds and the link ticks at the nominal 60 Hz rate. */
#import <CoreVideo/CVDisplayLink.h>
#import <CoreFoundation/CFRuntime.h>
#include <dispatch/dispatch.h>
#include <fcntl.h>
#include <pthread.h>
#include <mach/mach_time.h>
#include <stdatomic.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define EDEN_DISPLAY_VBLANK_PATH  "/tmp/.eden_display_vblank"
#define EDEN_DISPLAY_VBLANK_MAGIC 0x45445642564C4E4BULL

typedef struct eden_vblank_page {
    uint64_t magic;
    _Atomic uint64_t seq;
    _Atomic uint64_t host_time;
    _Atomic uint64_t refresh_ns;
} eden_vblank_page_t;

static const eden_vblank_page_t *g_vblank_page = NULL;
static pthread_mutex_t g_vblank_lock = PTHREAD_MUTEX_INITIALIZER;

static const eden_vblank_page_t *dlMapVBlank(void) {
    const eden_vblank_page_t *p = __atomic_load_n(&g_vblank_page, __ATOMIC_ACQUIRE);
    if (p != NULL) return p;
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
    uint64_t frames;
    uint64_t firstHost;
    uint64_t lastHost;
    double measuredPeriod;
    mach_timebase_info_data_t timebase;
} CVDisplayLink;

static pthread_once_t dlOnce = PTHREAD_ONCE_INIT;
static CFTypeID dlTypeID = _kCFRuntimeNotATypeID;

static void dlNoop(void *ctx) { (void)ctx; }

static void dlFinalize(CFTypeRef cf) {
    CVDisplayLink *dl = (CVDisplayLink *)(uintptr_t)cf;
    pthread_mutex_lock(&dl->lock);
    dispatch_source_t t = dl->timer;
    dl->timer = NULL;
    dl->running = 0;
    pthread_mutex_unlock(&dl->lock);
    if (t) {
        dispatch_source_cancel(t);
        dispatch_sync_f(dl->queue, NULL, dlNoop);
        dispatch_release(t);
    }
    dispatch_release(dl->queue);
    pthread_mutex_destroy(&dl->lock);
}

static const CFRuntimeClass dlClass = {
    0, "CVDisplayLink", NULL, NULL, dlFinalize, NULL, NULL, NULL, NULL
};

static void dlInitType(void) {
    dlTypeID = _CFRuntimeRegisterClass(&dlClass);
}

CFTypeID CVDisplayLinkGetTypeID(void) {
    pthread_once(&dlOnce, dlInitType);
    return dlTypeID;
}

static CVDisplayLink *dlCreate(CGDirectDisplayID display) {
    CVDisplayLink *dl = (CVDisplayLink *)(uintptr_t)_CFRuntimeCreateInstance(kCFAllocatorDefault,
        CVDisplayLinkGetTypeID(), sizeof(CVDisplayLink) - sizeof(CFRuntimeBase), NULL);
    if (!dl) return NULL;
    pthread_mutex_init(&dl->lock, NULL);
    dl->queue = dispatch_queue_create("org.edenos.CVDisplayLink", DISPATCH_QUEUE_SERIAL);
    if (!dl->queue) {
        pthread_mutex_destroy(&dl->lock);
        CFRelease(dl);
        return NULL;
    }
    mach_timebase_info(&dl->timebase);
    dl->display = display;
    return dl;
}

static void dlTick(void *ctx) {
    CVDisplayLink *dl = (CVDisplayLink *)ctx;
    const eden_vblank_page_t *vb = dlMapVBlank();
    uint64_t now_host = mach_absolute_time();
    uint64_t host = now_host;
    uint64_t vb_ref_ns = 0;

    pthread_mutex_lock(&dl->lock);
    if (vb != NULL && vb->magic == EDEN_DISPLAY_VBLANK_MAGIC) {
        uint64_t seq = atomic_load_explicit(&vb->seq, memory_order_acquire);
        uint64_t vb_host = atomic_load_explicit(&vb->host_time, memory_order_acquire);
        uint64_t ref_ns = atomic_load_explicit(&vb->refresh_ns, memory_order_acquire);
        if (seq > 0 && vb_host > 0 && vb_host <= now_host) {
            uint64_t age_ticks = now_host - vb_host;
            uint64_t age_ns = (uint64_t)((double)age_ticks * (double)dl->timebase.numer /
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
    if (host <= dl->lastHost && dl->lastHost != 0)
        host = dl->lastHost + 1;

    uint64_t frame = dl->frames++;
    if (dl->firstHost == 0) dl->firstHost = host;
    dl->lastHost = host;
    if (vb_ref_ns > 0) {
        dl->measuredPeriod = (double)vb_ref_ns / 1e9;
    } else if (frame > 0 && host > dl->firstHost) {
        uint64_t delta = host - dl->firstHost;
        double ns = (double)delta * (double)dl->timebase.numer / (double)dl->timebase.denom;
        dl->measuredPeriod = ns / 1e9 / (double)frame;
    }
    CVDisplayLinkOutputCallback cb = dl->callback;
    void *info = dl->userInfo;
    int32_t scale = 600;
    int64_t period = 10;
    pthread_mutex_unlock(&dl->lock);

    if (cb) {
        CVTimeStamp now = {0}, out = {0};
        now.version = 0;
        now.videoTimeScale = scale;
        now.videoTime = (int64_t)frame * period;
        now.hostTime = host;
        now.rateScalar = 1.0;
        now.videoRefreshPeriod = period;
        now.flags = kCVTimeStampVideoHostTimeValid | kCVTimeStampVideoRefreshPeriodValid |
                    kCVTimeStampRateScalarValid;
        out = now;
        out.videoTime = (int64_t)(frame + 1) * period;
        uint64_t period_ns = (vb_ref_ns > 0) ? vb_ref_ns : (1000000000ULL / 60ULL);
        uint64_t period_ticks = (uint64_t)((double)period_ns *
            (double)(dl->timebase.denom ? dl->timebase.denom : 1) /
            (double)(dl->timebase.numer ? dl->timebase.numer : 1));
        if (period_ticks == 0) period_ticks = 1;
        out.hostTime = host + period_ticks;
        CVOptionFlags flagsOut = 0;
        cb((CVDisplayLinkRef)dl, &now, &out, 0, &flagsOut, info);
    }
}

static CVReturn dlStart(CVDisplayLinkRef link) {
    if (!link) return kCVReturnInvalidArgument;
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
    dispatch_source_set_timer(t, dispatch_time(DISPATCH_TIME_NOW, 0), 1000000000ull / 60, 1000000ull);
    dispatch_set_context(t, dl);
    dispatch_source_set_event_handler_f(t, dlTick);
    dl->timer = t;
    dl->running = 1;
    dl->frames = 0;
    dl->firstHost = 0;
    dl->lastHost = 0;
    dl->measuredPeriod = 0;
    dispatch_resume(t);
    pthread_mutex_unlock(&dl->lock);
    return kCVReturnSuccess;
}

static CVReturn dlStop(CVDisplayLinkRef link) {
    if (!link) return kCVReturnInvalidArgument;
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
        dispatch_sync_f(dl->queue, NULL, dlNoop);
        dispatch_release(t);
    }
    return kCVReturnSuccess;
}

CVReturn CVDisplayLinkCreateWithActiveCGDisplays(CVDisplayLinkRef *displayLinkOut) {
    if (!displayLinkOut) return kCVReturnInvalidArgument;
    *displayLinkOut = (CVDisplayLinkRef)dlCreate(CGMainDisplayID());
    return *displayLinkOut ? kCVReturnSuccess : kCVReturnAllocationFailed;
}

CVReturn CVDisplayLinkCreateWithCGDisplay(CGDirectDisplayID displayID, CVDisplayLinkRef *displayLinkOut) {
    if (!displayLinkOut) return kCVReturnInvalidArgument;
    *displayLinkOut = NULL;
    if (displayID == 0) return kCVReturnInvalidDisplay;
    *displayLinkOut = (CVDisplayLinkRef)dlCreate(displayID);
    return *displayLinkOut ? kCVReturnSuccess : kCVReturnAllocationFailed;
}

CVReturn CVDisplayLinkSetOutputCallback(CVDisplayLinkRef displayLink,
                                        CVDisplayLinkOutputCallback callback, void *userInfo) {
    if (!displayLink) return kCVReturnInvalidArgument;
    CVDisplayLink *dl = (CVDisplayLink *)displayLink;
    pthread_mutex_lock(&dl->lock);
    dl->callback = callback;
    dl->userInfo = userInfo;
    pthread_mutex_unlock(&dl->lock);
    return kCVReturnSuccess;
}

CVReturn CVDisplayLinkSetCurrentCGDisplay(CVDisplayLinkRef displayLink, CGDirectDisplayID displayID) {
    if (!displayLink) return kCVReturnInvalidArgument;
    ((CVDisplayLink *)displayLink)->display = displayID;
    return kCVReturnSuccess;
}

CGDirectDisplayID CVDisplayLinkGetCurrentCGDisplay(CVDisplayLinkRef displayLink) {
    return displayLink ? ((CVDisplayLink *)displayLink)->display : 0;
}

CVReturn CVDisplayLinkSetCurrentCGDisplayFromOpenGLContext(CVDisplayLinkRef displayLink,
                                                           CGLContextObj cglContext,
                                                           CGLPixelFormatObj cglPixelFormat) {
    (void)cglContext; (void)cglPixelFormat;
    return displayLink ? kCVReturnSuccess : kCVReturnInvalidArgument;
}

CVReturn CVDisplayLinkStart(CVDisplayLinkRef displayLink) {
    return dlStart(displayLink);
}

CVReturn CVDisplayLinkStop(CVDisplayLinkRef displayLink) {
    return dlStop(displayLink);
}

Boolean CVDisplayLinkIsRunning(CVDisplayLinkRef displayLink) {
    return displayLink ? (Boolean)(((CVDisplayLink *)displayLink)->running != 0) : false;
}

CVTime CVDisplayLinkGetNominalOutputVideoRefreshPeriod(CVDisplayLinkRef displayLink) {
    CVTime t = {10, 600, 0};
    (void)displayLink;
    return t;
}

CVTime CVDisplayLinkGetOutputVideoLatency(CVDisplayLinkRef displayLink) {
    (void)displayLink;
    return kCVZeroTime;
}

double CVDisplayLinkGetActualOutputVideoRefreshPeriod(CVDisplayLinkRef displayLink) {
    if (!displayLink) return 0.0;
    CVDisplayLink *dl = (CVDisplayLink *)displayLink;
    double p;
    pthread_mutex_lock(&dl->lock);
    p = dl->measuredPeriod;
    pthread_mutex_unlock(&dl->lock);
    return p > 0.0 ? p : 1.0 / 60.0;
}

CVReturn CVDisplayLinkGetCurrentTime(CVDisplayLinkRef displayLink, CVTimeStamp *outTime) {
    if (!displayLink || !outTime) return kCVReturnInvalidArgument;
    CVDisplayLink *dl = (CVDisplayLink *)displayLink;
    memset(outTime, 0, sizeof(*outTime));
    outTime->version = 0;
    outTime->videoTimeScale = 600;
    outTime->videoTime = (int64_t)dl->frames * 10;
    outTime->hostTime = mach_absolute_time();
    outTime->rateScalar = 1.0;
    outTime->videoRefreshPeriod = 10;
    outTime->flags = kCVTimeStampVideoHostTimeValid | kCVTimeStampVideoRefreshPeriodValid |
                     kCVTimeStampRateScalarValid;
    return kCVReturnSuccess;
}

CVReturn CVDisplayLinkTranslateTime(CVDisplayLinkRef displayLink, const CVTimeStamp *inTime,
                                   CVTimeStamp *outTime) {
    if (!displayLink || !inTime || !outTime) return kCVReturnInvalidArgument;
    *outTime = *inTime;
    return kCVReturnSuccess;
}

CVDisplayLinkRef CVDisplayLinkRetain(CVDisplayLinkRef displayLink) {
    if (!displayLink) return NULL;
    CFRetain(displayLink);
    return displayLink;
}

void CVDisplayLinkRelease(CVDisplayLinkRef displayLink) {
    if (displayLink) CFRelease(displayLink);
}
