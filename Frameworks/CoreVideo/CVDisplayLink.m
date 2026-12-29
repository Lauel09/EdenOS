/* SPDX-License-Identifier: MPL-2.0 */
/* CVDisplayLink: a display-refresh dispatch timer that drives the output callback with
   CoreVideo timestamps.  A display link is a CF object; starting it creates a
   dispatch source timer on a private serial queue, so callbacks do not need a
   run loop and are serialized.  Screen phase and refresh period come from the
   shared vblank page published by SkyLightServer. */
#import <CoreFoundation/CFRuntime.h>
#import <CoreVideo/CVDisplayLink.h>
#include <dispatch/dispatch.h>
#include <eden/EdenDisplayVBlank.h>
#include <fcntl.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define DL_VIDEO_TIME_SCALE       24000000
#define DL_NOMINAL_PERIOD_NS      (1000000000ULL / 60ULL)
#define DL_TIMER_LEEWAY_NS        100000ULL
#define DL_PHASE_CORRECTION_DIV   16.0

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
            void *m = mmap(NULL, (size_t)EDEN_DISPLAY_VBLANK_PAGE_SIZE, PROT_READ, MAP_SHARED,
                           fd, 0);
            close(fd);
            if (m != MAP_FAILED) {
                const eden_vblank_page_t *cand = (const eden_vblank_page_t *)m;
                if (eden_vblank_page_valid(cand)) {
                    __atomic_store_n(&g_vblank_page, cand, __ATOMIC_RELEASE);
                    p = cand;
                } else {
                    munmap(m, (size_t)EDEN_DISPLAY_VBLANK_PAGE_SIZE);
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
    uint64_t refreshNs;
    int64_t refreshTicks;
    uint64_t phaseAnchorHost;
    uint64_t lastVblankSeq;
    uint64_t timerPeriodNs;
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

static uint64_t dlRefreshToHostTicks(uint64_t refresh_ns, mach_timebase_info_data_t tb) {
    double numer = (double)(tb.numer ? tb.numer : 1);
    double denom = (double)(tb.denom ? tb.denom : 1);
    int64_t ticks = dlRoundToInt64((double)refresh_ns * denom / numer);
    return ticks > 0 ? (uint64_t)ticks : 1ULL;
}

static uint64_t dlHostTicksToNs(uint64_t ticks, mach_timebase_info_data_t tb) {
    double numer = (double)(tb.numer ? tb.numer : 1);
    double denom = (double)(tb.denom ? tb.denom : 1);
    double ns = (double)ticks * numer / denom;
    return ns > 0.0 ? (uint64_t)(ns + 0.5) : 0ULL;
}

static int64_t dlRefreshPeriodTicks(uint64_t refresh_ns) {
    int64_t ticks = dlRoundToInt64((double)refresh_ns * (double)DL_VIDEO_TIME_SCALE / 1e9);
    return ticks > 0 ? ticks : 1;
}

static int64_t dlPhaseError(uint64_t sample_host, uint64_t nominal_host,
                            uint64_t period_ticks) {
    int64_t error = (sample_host >= nominal_host)
                        ? (int64_t)(sample_host - nominal_host)
                        : -(int64_t)(nominal_host - sample_host);
    int64_t period = (int64_t)period_ticks;
    if (period <= 0) {
        return 0;
    }
    int64_t turns = (error >= 0) ? (error + period / 2) / period
                                 : (error - period / 2) / period;
    return error - turns * period;
}

static int64_t dlHostToVideoTime(uint64_t host, uint64_t anchorHost,
                                 mach_timebase_info_data_t tb) {
    int64_t delta = (host >= anchorHost) ? (int64_t)(host - anchorHost)
                                         : -(int64_t)(anchorHost - host);
    double sec = dlHostTicksToSec(delta, tb);
    return dlRoundToInt64(sec * (double)DL_VIDEO_TIME_SCALE);
}

static int dlReadVBlank(const eden_vblank_page_t *vb, eden_vblank_sample_t *out) {
    if (vb == NULL || out == NULL) {
        return 0;
    }
    if (!eden_vblank_page_read(vb, out)) {
        return 0;
    }
    if (out->seq == 0 || out->host_time == 0 || !eden_vblank_refresh_valid(out->refresh_ns)) {
        return 0;
    }
    return 1;
}

static void dlScheduleTimerLocked(CVDisplayLink *dl, uint64_t now_host) {
    if (dl->timer == NULL) {
        return;
    }
    uint64_t refresh_ns = dl->refreshNs;
    if (!eden_vblank_refresh_valid(refresh_ns)) {
        refresh_ns = EDEN_DISPLAY_VBLANK_DEFAULT_REFRESH_NS;
        dl->refreshNs = refresh_ns;
    }
    uint64_t period_ticks = dlRefreshToHostTicks(refresh_ns, dl->timebase);
    uint64_t anchor = dl->phaseAnchorHost ? dl->phaseAnchorHost : now_host;
    uint64_t next;
    if (now_host < anchor) {
        next = anchor;
    } else {
        uint64_t rem = (now_host - anchor) % period_ticks;
        next = now_host + (period_ticks - rem);
    }
    uint64_t delay_ticks = next > now_host ? (next - now_host) : period_ticks;
    uint64_t delay_ns = dlHostTicksToNs(delay_ticks, dl->timebase);
    if (delay_ns == 0) {
        delay_ns = 1;
    }
    uint64_t leeway_ns = DL_TIMER_LEEWAY_NS;
    if (leeway_ns > refresh_ns / 16) {
        leeway_ns = refresh_ns / 16;
    }
    dispatch_source_set_timer(dl->timer, dispatch_time(DISPATCH_TIME_NOW, (int64_t)delay_ns),
                              refresh_ns, leeway_ns);
    dl->timerPeriodNs = refresh_ns;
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
    dl->refreshNs = EDEN_DISPLAY_VBLANK_DEFAULT_REFRESH_NS;
    dl->refreshTicks = dlRefreshPeriodTicks(dl->refreshNs);
    dl->phaseAnchorHost = 0;
    dl->lastVblankSeq = 0;
    dl->timerPeriodNs = 0;
    return dl;
}

static void dlTick(void *ctx) {
    CVDisplayLink *dl = (CVDisplayLink *)ctx;
    if (atomic_load_explicit(&dl->finalizing, memory_order_acquire)) {
        return;
    }

    const eden_vblank_page_t *vb = dlMapVBlank();
    uint64_t now_host = mach_absolute_time();
    eden_vblank_sample_t sample;
    int have_sample = dlReadVBlank(vb, &sample) && sample.host_time <= now_host;

    pthread_mutex_lock(&dl->lock);
    if (!dl->running || !dl->callback ||
        atomic_load_explicit(&dl->finalizing, memory_order_acquire)) {
        pthread_mutex_unlock(&dl->lock);
        return;
    }

    int reschedule = 0;
    int refresh_changed = 0;
    int new_sample = 0;
    int skip_callback = 0;
    if (!eden_vblank_refresh_valid(dl->refreshNs)) {
        dl->refreshNs = EDEN_DISPLAY_VBLANK_DEFAULT_REFRESH_NS;
        dl->refreshTicks = dlRefreshPeriodTicks(dl->refreshNs);
        refresh_changed = 1;
        reschedule = 1;
    }
    if (have_sample) {
        if (sample.seq != dl->lastVblankSeq) {
            dl->lastVblankSeq = sample.seq;
            new_sample = 1;
        }
        if (sample.refresh_ns != dl->refreshNs) {
            dl->refreshNs = sample.refresh_ns;
            dl->refreshTicks = dlRefreshPeriodTicks(sample.refresh_ns);
            refresh_changed = 1;
            reschedule = 1;
        }
    }
    if (!dl->phaseAnchorHost) {
        dl->phaseAnchorHost = dl->startHost ? dl->startHost : now_host;
    }
    uint64_t refresh_ns = dl->refreshNs;
    uint64_t period_ticks = dlRefreshToHostTicks(refresh_ns, dl->timebase);
    if (refresh_changed) {
        /* A refresh change is the only time the phase jumps. A link restart
         * takes a fresh phase in dlStart. */
        uint64_t jump = have_sample ? sample.host_time : dl->phaseAnchorHost;
        if (dl->lastHost != 0 && jump <= dl->lastHost) {
            jump = dl->lastHost + 1;
        }
        dl->phaseAnchorHost = jump;
    }

    uint64_t host;
    uint64_t anchor = dl->phaseAnchorHost;
    if (dl->lastHost == 0) {
        if (now_host <= anchor) {
            host = anchor;
        } else {
            uint64_t k = (now_host - anchor) / period_ticks;
            host = anchor + k * period_ticks;
        }
    } else if (refresh_changed) {
        host = anchor;
    } else {
        uint64_t nominal = dl->lastHost + period_ticks;
        /* If a callback ran long, dispatch coalesces the timer ticks that
         * expired meanwhile. Advance over the missed whole periods so inNow
         * returns to the current time while keeping the same phase. Ordinary
         * timer jitter stays below half a period and does not move the clock. */
        int64_t lag = (now_host >= nominal) ? (int64_t)(now_host - nominal)
                                            : -(int64_t)(nominal - now_host);
        int64_t half_period = (int64_t)(period_ticks / 2);
        if (lag < -half_period) {
            /* A queued timer event can still arrive shortly after the
             * catch-up callback. Drop that extra event instead of moving the
             * steady phase clock ahead by another period. */
            skip_callback = 1;
        } else {
            if (lag > half_period) {
                uint64_t missed = (uint64_t)((lag + half_period) /
                                             (int64_t)period_ticks);
                nominal += missed * period_ticks;
            }
            host = nominal;
            if (new_sample) {
                /* Present completion times cluster around the screen grid with
                 * 2-4 ms latency. Keep the clock steady and take a small part of
                 * the measured phase error per new sample. */
                int64_t error = dlPhaseError(sample.host_time, nominal, period_ticks);
                int64_t correction =
                    dlRoundToInt64((double)error / DL_PHASE_CORRECTION_DIV);
                if (correction >= 0) {
                    host = nominal + (uint64_t)correction;
                } else {
                    uint64_t dec = (uint64_t)(-correction);
                    host = (dec < nominal) ? (nominal - dec) : (dl->lastHost + 1);
                }
                if (host <= dl->lastHost) {
                    host = dl->lastHost + 1;
                }
            }
        }
    }
    if (reschedule) {
        dlScheduleTimerLocked(dl, now_host);
    }
    if (skip_callback) {
        pthread_mutex_unlock(&dl->lock);
        return;
    }

    uint64_t frame = dl->frames++;
    if (dl->firstHost == 0) {
        dl->firstHost = host;
    }
    dl->lastHost = host;
    dl->measuredPeriod = (double)refresh_ns / 1e9;

    int64_t refresh_ticks = dlRefreshPeriodTicks(refresh_ns);
    dl->refreshTicks = refresh_ticks;
    int64_t vtime = dlHostToVideoTime(host, dl->startHost, dl->timebase);
    if (frame > 0 && vtime <= dl->lastVideoTime) {
        vtime = dl->lastVideoTime + 1;
    }
    dl->lastVideoTime = vtime;

    CVDisplayLinkOutputCallback cb = dl->callback;
    void *info = dl->userInfo;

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
    now.videoRefreshPeriod = refresh_ticks;
    now.flags = kCVTimeStampVideoHostTimeValid | kCVTimeStampVideoRefreshPeriodValid |
                kCVTimeStampRateScalarValid;
    out = now;
    out.videoTime = vtime + refresh_ticks;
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

    uint64_t now = mach_absolute_time();
    dl->timer = t;
    dl->running = 1;
    dl->frames = 0;
    dl->startHost = now;
    dl->firstHost = 0;
    dl->lastHost = 0;
    dl->lastVideoTime = 0;
    dl->measuredPeriod = 0.0;
    dl->refreshNs = EDEN_DISPLAY_VBLANK_DEFAULT_REFRESH_NS;
    dl->refreshTicks = dlRefreshPeriodTicks(dl->refreshNs);
    dl->phaseAnchorHost = now;
    dl->lastVblankSeq = 0;
    dl->timerPeriodNs = 0;

    const eden_vblank_page_t *vb = dlMapVBlank();
    eden_vblank_sample_t sample;
    if (dlReadVBlank(vb, &sample)) {
        dl->refreshNs = sample.refresh_ns;
        dl->refreshTicks = dlRefreshPeriodTicks(sample.refresh_ns);
        dl->phaseAnchorHost = sample.host_time;
        dl->lastVblankSeq = sample.seq;
        dl->measuredPeriod = (double)sample.refresh_ns / 1e9;
    } else {
        dl->measuredPeriod = (double)dl->refreshNs / 1e9;
    }

    dispatch_set_context(t, dl);
    dispatch_source_set_event_handler_f(t, dlTick);
    dlScheduleTimerLocked(dl, now);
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
    uint64_t refresh_ns = EDEN_DISPLAY_VBLANK_DEFAULT_REFRESH_NS;
    const eden_vblank_page_t *vb = dlMapVBlank();
    eden_vblank_sample_t sample;
    if (vb != NULL && eden_vblank_page_read(vb, &sample) &&
        eden_vblank_refresh_valid(sample.refresh_ns)) {
        refresh_ns = sample.refresh_ns;
    }
    CVTime t = {dlRefreshPeriodTicks(refresh_ns), DL_VIDEO_TIME_SCALE, 0};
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
    int64_t refreshTicks = dl->refreshTicks;
    mach_timebase_info_data_t tb = dl->timebase;
    pthread_mutex_unlock(&dl->lock);

    if (refreshTicks <= 0) {
        refreshTicks = dlRefreshPeriodTicks(EDEN_DISPLAY_VBLANK_DEFAULT_REFRESH_NS);
    }
    uint64_t nowHost = mach_absolute_time();
    memset(outTime, 0, sizeof(*outTime));
    outTime->version = 0;
    outTime->hostTime = nowHost;
    outTime->flags = kCVTimeStampHostTimeValid;
    if (running) {
        outTime->videoTimeScale = DL_VIDEO_TIME_SCALE;
        outTime->videoTime = dlHostToVideoTime(nowHost, anchorHost, tb);
        outTime->rateScalar = 1.0;
        outTime->videoRefreshPeriod = refreshTicks;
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
    int64_t refreshTicks = dl->refreshTicks;
    mach_timebase_info_data_t tb = dl->timebase;
    pthread_mutex_unlock(&dl->lock);

    if (!running) {
        return kCVReturnDisplayLinkNotRunning;
    }
    if (refreshTicks <= 0) {
        refreshTicks = dlRefreshPeriodTicks(EDEN_DISPLAY_VBLANK_DEFAULT_REFRESH_NS);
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
    outTime->videoRefreshPeriod = refreshTicks;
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
