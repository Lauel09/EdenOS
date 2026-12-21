/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreMedia/CMSync.h>
#include <CoreFoundation/CFRuntime.h>
#include <fcntl.h>
#include <mach/mach_time.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include "coreaudiod_proto.h"

struct OpaqueCMClock {
    CFRuntimeBase _base;
    int is_host_clock;
    int is_audio_clock;
    int invalidated;
    pthread_mutex_t lock;
    int shm_fd;
    const CoreAudioClockSnapshot *shm_snap;
    int64_t last_host_ns;
    int64_t last_clock_ns;
    int64_t hw_offset_ns;
    int hw_locked;
    double last_rate_scalar;
};

struct OpaqueCMTimebase {
    CFRuntimeBase _base;
    pthread_mutex_t lock;
    CMClockRef source_clock;       /* non-NULL if sourced directly from a CMClock */
    CMTimebaseRef source_timebase; /* non-NULL if sourced from another CMTimebase */
    Float64 rate;
    CMTime anchor_time;            /* timebase time at anchor */
    CMTime anchor_source_time;     /* source clock/timebase time at anchor */
};

static pthread_once_t g_sync_once = PTHREAD_ONCE_INIT;
static CFTypeID g_clk_type_id = _kCFRuntimeNotATypeID;
static CFTypeID g_tb_type_id = _kCFRuntimeNotATypeID;
static CMClockRef g_host_clock = NULL;

static mach_timebase_info_data_t g_mach_tb = { 0, 0 };
static pthread_once_t g_mach_tb_once = PTHREAD_ONCE_INIT;

static void mach_tb_init(void) {
    if (mach_timebase_info(&g_mach_tb) != KERN_SUCCESS || g_mach_tb.denom == 0) {
        g_mach_tb.numer = 1;
        g_mach_tb.denom = 1;
    }
}

static uint64_t host_now_ns(void) {
    pthread_once(&g_mach_tb_once, mach_tb_init);
    uint64_t ticks = mach_absolute_time();
    __uint128_t ns = ((__uint128_t)ticks * (__uint128_t)g_mach_tb.numer) / (__uint128_t)g_mach_tb.denom;
    if (ns > (uint64_t)INT64_MAX) ns = (uint64_t)INT64_MAX;
    return (uint64_t)ns;
}

static void clk_try_map_shm(struct OpaqueCMClock *c) {
    if (!c || !c->is_audio_clock || c->shm_snap) return;
    const char *dirs[2] = { COREAUDIOD_SHM_DIR, COREAUDIOD_SHM_DIR_FALLBACK };
    char path[256];
    for (int i = 0; i < 2; i++) {
        snprintf(path, sizeof(path), "%s%s", dirs[i], COREAUDIOD_CLOCK_SHM_NAME);
        int fd = open(path, O_RDONLY);
        if (fd < 0) continue;
        void *p = mmap(NULL, sizeof(CoreAudioClockSnapshot), PROT_READ, MAP_SHARED, fd, 0);
        if (p != MAP_FAILED) {
            const CoreAudioClockSnapshot *snap = (const CoreAudioClockSnapshot *)p;
            if (snap->magic == CA_CLOCK_MAGIC) {
                c->shm_fd = fd;
                c->shm_snap = snap;
                return;
            }
            munmap(p, sizeof(CoreAudioClockSnapshot));
        }
        close(fd);
    }
}

static void clk_finalize(CFTypeRef cf) {
    struct OpaqueCMClock *c = (struct OpaqueCMClock *)(uintptr_t)cf;
    if (c->shm_snap) {
        munmap((void *)(uintptr_t)c->shm_snap, sizeof(CoreAudioClockSnapshot));
        c->shm_snap = NULL;
    }
    if (c->shm_fd >= 0) {
        close(c->shm_fd);
        c->shm_fd = -1;
    }
    pthread_mutex_destroy(&c->lock);
}

static void tb_finalize(CFTypeRef cf) {
    struct OpaqueCMTimebase *tb = (struct OpaqueCMTimebase *)(uintptr_t)cf;
    if (tb->source_clock) CFRelease(tb->source_clock);
    if (tb->source_timebase) CFRelease(tb->source_timebase);
    pthread_mutex_destroy(&tb->lock);
}

static const CFRuntimeClass g_clk_class = {
    0, "CMClock", NULL, NULL, clk_finalize, NULL, NULL, NULL, NULL
};

static const CFRuntimeClass g_tb_class = {
    0, "CMTimebase", NULL, NULL, tb_finalize, NULL, NULL, NULL, NULL
};

static void sync_init_types(void) {
    g_clk_type_id = _CFRuntimeRegisterClass(&g_clk_class);
    g_tb_type_id = _CFRuntimeRegisterClass(&g_tb_class);
    struct OpaqueCMClock *c = (struct OpaqueCMClock *)(uintptr_t)_CFRuntimeCreateInstance(
        kCFAllocatorDefault, g_clk_type_id,
        sizeof(struct OpaqueCMClock) - sizeof(CFRuntimeBase), NULL);
    if (c) {
        c->is_host_clock = 1;
        c->is_audio_clock = 0;
        c->invalidated = 0;
        pthread_mutex_init(&c->lock, NULL);
        c->shm_fd = -1;
        c->shm_snap = NULL;
        c->last_host_ns = (int64_t)host_now_ns();
        c->last_clock_ns = c->last_host_ns;
        c->hw_offset_ns = 0;
        c->hw_locked = 0;
        c->last_rate_scalar = 1.0;
        g_host_clock = c;
    }
}

CFTypeID CMClockGetTypeID(void) {
    pthread_once(&g_sync_once, sync_init_types);
    return g_clk_type_id;
}

CFTypeID CMTimebaseGetTypeID(void) {
    pthread_once(&g_sync_once, sync_init_types);
    return g_tb_type_id;
}

CMClockRef CMClockGetHostTimeClock(void) {
    pthread_once(&g_sync_once, sync_init_types);
    return g_host_clock;
}

CMTime CMClockMakeHostTimeFromSystemUnits(uint64_t hostTime) {
    pthread_once(&g_mach_tb_once, mach_tb_init);
    __uint128_t ns = ((__uint128_t)hostTime * (__uint128_t)g_mach_tb.numer) / (__uint128_t)g_mach_tb.denom;
    if (ns > (uint64_t)INT64_MAX) ns = (uint64_t)INT64_MAX;
    return CMTimeMake((int64_t)ns, 1000000000);
}

uint64_t CMClockConvertHostTimeToSystemUnits(CMTime hostTime) {
    if (!CMTIME_IS_NUMERIC(hostTime) || hostTime.timescale <= 0 || hostTime.value <= 0) {
        return 0;
    }
    pthread_once(&g_mach_tb_once, mach_tb_init);
    CMTime ns_time = CMTimeConvertScale(hostTime, 1000000000, kCMTimeRoundingMethod_Default);
    if (!CMTIME_IS_NUMERIC(ns_time) || ns_time.value <= 0) return 0;
    __uint128_t units = ((__uint128_t)(uint64_t)ns_time.value * (__uint128_t)g_mach_tb.denom +
                         (__uint128_t)(g_mach_tb.numer / 2)) / (__uint128_t)g_mach_tb.numer;
    return (uint64_t)units;
}

OSStatus CMAudioClockCreate(CFAllocatorRef allocator, CMClockRef *clockOut) {
    if (!clockOut) return kCMClockError_MissingRequiredParameter;
    *clockOut = NULL;
    pthread_once(&g_sync_once, sync_init_types);

    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    struct OpaqueCMClock *c = (struct OpaqueCMClock *)(uintptr_t)_CFRuntimeCreateInstance(
        alloc, g_clk_type_id,
        sizeof(struct OpaqueCMClock) - sizeof(CFRuntimeBase), NULL);
    if (!c) return kCMClockError_AllocationFailed;

    c->is_host_clock = 0;
    c->is_audio_clock = 1;
    c->invalidated = 0;
    pthread_mutex_init(&c->lock, NULL);
    c->shm_fd = -1;
    c->shm_snap = NULL;
    c->last_host_ns = (int64_t)host_now_ns();
    c->last_clock_ns = c->last_host_ns;
    c->hw_offset_ns = 0;
    c->hw_locked = 0;
    c->last_rate_scalar = 1.0;

    clk_try_map_shm(c);
    *clockOut = c;
    return noErr;
}

static double clk_get_rate_vs_host(CMClockRef clock) {
    if (!clock || clock->is_host_clock) return 1.0;
    if (!clock->is_audio_clock) return 1.0;
    pthread_mutex_lock(&clock->lock);
    if (!clock->shm_snap) clk_try_map_shm(clock);
    CoreAudioClockSnapshot snap;
    double r = clock->last_rate_scalar;
    if (clock->shm_snap && ca_clock_snapshot_read(clock->shm_snap, &snap)) {
        if (snap.rate_scalar >= 0.90 && snap.rate_scalar <= 1.10) {
            r = snap.rate_scalar;
            clock->last_rate_scalar = r;
        }
    }
    pthread_mutex_unlock(&clock->lock);
    return r;
}

CMTime CMClockGetTime(CMClockRef clock) {
    if (!clock || clock->invalidated) return kCMTimeInvalid;
    int64_t now_ns = (int64_t)host_now_ns();
    if (clock->is_host_clock || !clock->is_audio_clock) {
        return CMTimeMake(now_ns, 1000000000);
    }

    pthread_mutex_lock(&clock->lock);
    if (!clock->shm_snap) clk_try_map_shm(clock);

    double rate_scalar = clock->last_rate_scalar;
    CoreAudioClockSnapshot snap;
    int64_t out_ns = clock->last_clock_ns;

    if (clock->shm_snap && ca_clock_snapshot_read(clock->shm_snap, &snap) &&
        snap.nominal_sample_rate > 0.0 && snap.host_time_ns > 0) {
        if (snap.rate_scalar >= 0.90 && snap.rate_scalar <= 1.10) {
            rate_scalar = snap.rate_scalar;
            clock->last_rate_scalar = rate_scalar;
        }
        if (snap.hw_running && snap.sample_time > 0) {
            double hw_base_ns = ((double)snap.sample_time * 1e9) / snap.nominal_sample_rate;
            double dt_ns = (double)(now_ns - (int64_t)snap.host_time_ns);
            /* Clamp extrapolation window so stale snapshots never jump wildly */
            if (dt_ns < -500000000.0) dt_ns = 0.0;
            if (dt_ns > 500000000.0) dt_ns = 500000000.0;
            int64_t raw_hw_ns = (int64_t)llround(hw_base_ns + dt_ns * rate_scalar);
            if (!clock->hw_locked) {
                clock->hw_offset_ns = clock->last_clock_ns - raw_hw_ns;
                clock->hw_locked = 1;
            }
            out_ns = raw_hw_ns + clock->hw_offset_ns;
        } else {
            clock->hw_locked = 0;
            int64_t dt_ns = now_ns - clock->last_host_ns;
            if (dt_ns > 0) {
                out_ns = clock->last_clock_ns + (int64_t)llround((double)dt_ns * rate_scalar);
            }
        }
    } else {
        clock->hw_locked = 0;
        int64_t dt_ns = now_ns - clock->last_host_ns;
        if (dt_ns > 0) {
            out_ns = clock->last_clock_ns + (int64_t)llround((double)dt_ns * rate_scalar);
        }
    }

    if (out_ns < clock->last_clock_ns) {
        out_ns = clock->last_clock_ns;
    }
    clock->last_host_ns = now_ns;
    clock->last_clock_ns = out_ns;
    pthread_mutex_unlock(&clock->lock);
    return CMTimeMake(out_ns, 1000000000);
}

OSStatus CMClockGetAnchorTime(CMClockRef clock, CMTime *clockTimeOut, CMTime *referenceClockTimeOut) {
    if (!clock || !clockTimeOut || !referenceClockTimeOut) {
        return kCMClockError_MissingRequiredParameter;
    }
    *referenceClockTimeOut = CMClockGetTime(CMClockGetHostTimeClock());
    *clockTimeOut = CMClockGetTime(clock);
    return noErr;
}

Boolean CMClockMightDrift(CMClockRef clock, CMClockRef otherClock) {
    if (!clock || !otherClock || clock == otherClock) return false;
    return (clock->is_audio_clock != otherClock->is_audio_clock) ? true : false;
}

void CMClockInvalidate(CMClockRef clock) {
    if (!clock || clock->is_host_clock) return;
    pthread_mutex_lock(&clock->lock);
    clock->invalidated = 1;
    pthread_mutex_unlock(&clock->lock);
}

/* ---- CMTimebase implementation ---- */

static CMTime tb_source_now_locked(struct OpaqueCMTimebase *tb) {
    if (tb->source_clock) {
        return CMClockGetTime(tb->source_clock);
    }
    if (tb->source_timebase) {
        return CMTimebaseGetTime(tb->source_timebase);
    }
    return CMClockGetTime(CMClockGetHostTimeClock());
}

static CMTime tb_eval_at_source_locked(struct OpaqueCMTimebase *tb, CMTime src_now) {
    if (!CMTIME_IS_NUMERIC(tb->anchor_time)) return tb->anchor_time;
    if (tb->rate == 0.0 || !CMTIME_IS_NUMERIC(src_now) || !CMTIME_IS_NUMERIC(tb->anchor_source_time)) {
        return tb->anchor_time;
    }
    double dt_s = CMTimeGetSeconds(CMTimeSubtract(src_now, tb->anchor_source_time));
    double delta_s = dt_s * tb->rate;
    int32_t scale = tb->anchor_time.timescale > 0 ? tb->anchor_time.timescale : 1000000000;
    CMTime delta = CMTimeMakeWithSeconds(delta_s, scale >= 1000000 ? scale : 1000000000);
    CMTime res = CMTimeAdd(tb->anchor_time, delta);
    if (tb->anchor_time.timescale >= 1000000 && res.timescale != tb->anchor_time.timescale) {
        res = CMTimeConvertScale(res, tb->anchor_time.timescale, kCMTimeRoundingMethod_Default);
    }
    return res;
}

OSStatus CMTimebaseCreateWithSourceClock(
    CFAllocatorRef allocator,
    CMClockRef sourceClock,
    CMTimebaseRef *timebaseOut)
{
    if (!sourceClock || !timebaseOut) return kCMTimebaseError_MissingRequiredParameter;
    *timebaseOut = NULL;
    pthread_once(&g_sync_once, sync_init_types);

    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    struct OpaqueCMTimebase *tb = (struct OpaqueCMTimebase *)(uintptr_t)_CFRuntimeCreateInstance(
        alloc, g_tb_type_id,
        sizeof(struct OpaqueCMTimebase) - sizeof(CFRuntimeBase), NULL);
    if (!tb) return kCMTimebaseError_AllocationFailed;

    pthread_mutex_init(&tb->lock, NULL);
    tb->source_clock = (CMClockRef)CFRetain(sourceClock);
    tb->source_timebase = NULL;
    tb->rate = 0.0;
    tb->anchor_time = CMTimeMake(0, 1000000000);
    tb->anchor_source_time = CMClockGetTime(sourceClock);

    *timebaseOut = tb;
    return noErr;
}

OSStatus CMTimebaseCreateWithMasterClock(
    CFAllocatorRef allocator,
    CMClockRef masterClock,
    CMTimebaseRef *timebaseOut)
{
    return CMTimebaseCreateWithSourceClock(allocator, masterClock, timebaseOut);
}

OSStatus CMTimebaseCreateWithSourceTimebase(
    CFAllocatorRef allocator,
    CMTimebaseRef sourceTimebase,
    CMTimebaseRef *timebaseOut)
{
    if (!sourceTimebase || !timebaseOut) return kCMTimebaseError_MissingRequiredParameter;
    *timebaseOut = NULL;
    pthread_once(&g_sync_once, sync_init_types);

    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    struct OpaqueCMTimebase *tb = (struct OpaqueCMTimebase *)(uintptr_t)_CFRuntimeCreateInstance(
        alloc, g_tb_type_id,
        sizeof(struct OpaqueCMTimebase) - sizeof(CFRuntimeBase), NULL);
    if (!tb) return kCMTimebaseError_AllocationFailed;

    pthread_mutex_init(&tb->lock, NULL);
    tb->source_clock = NULL;
    tb->source_timebase = (CMTimebaseRef)CFRetain(sourceTimebase);
    tb->rate = 0.0;
    tb->anchor_time = CMTimeMake(0, 1000000000);
    tb->anchor_source_time = CMTimebaseGetTime(sourceTimebase);

    *timebaseOut = tb;
    return noErr;
}

OSStatus CMTimebaseCreateWithMasterTimebase(
    CFAllocatorRef allocator,
    CMTimebaseRef masterTimebase,
    CMTimebaseRef *timebaseOut)
{
    return CMTimebaseCreateWithSourceTimebase(allocator, masterTimebase, timebaseOut);
}

CMClockRef CMTimebaseCopySourceClock(CMTimebaseRef timebase) {
    if (!timebase) return NULL;
    pthread_mutex_lock(&timebase->lock);
    CMClockRef c = timebase->source_clock ? (CMClockRef)CFRetain(timebase->source_clock) : NULL;
    pthread_mutex_unlock(&timebase->lock);
    return c;
}

CMClockRef CMTimebaseCopyMasterClock(CMTimebaseRef timebase) {
    return CMTimebaseCopySourceClock(timebase);
}

CMClockRef CMTimebaseGetMasterClock(CMTimebaseRef timebase) {
    if (!timebase) return NULL;
    return timebase->source_clock;
}

CMTimebaseRef CMTimebaseCopySourceTimebase(CMTimebaseRef timebase) {
    if (!timebase) return NULL;
    pthread_mutex_lock(&timebase->lock);
    CMTimebaseRef t = timebase->source_timebase ? (CMTimebaseRef)CFRetain(timebase->source_timebase) : NULL;
    pthread_mutex_unlock(&timebase->lock);
    return t;
}

CMTimebaseRef CMTimebaseCopyMasterTimebase(CMTimebaseRef timebase) {
    return CMTimebaseCopySourceTimebase(timebase);
}

CMTimebaseRef CMTimebaseGetMasterTimebase(CMTimebaseRef timebase) {
    if (!timebase) return NULL;
    return timebase->source_timebase;
}

CMClockOrTimebaseRef CMTimebaseCopySource(CMTimebaseRef timebase) {
    if (!timebase) return NULL;
    pthread_mutex_lock(&timebase->lock);
    CMClockOrTimebaseRef r = NULL;
    if (timebase->source_clock) r = CFRetain(timebase->source_clock);
    else if (timebase->source_timebase) r = CFRetain(timebase->source_timebase);
    pthread_mutex_unlock(&timebase->lock);
    return r;
}

CMClockOrTimebaseRef CMTimebaseCopyMaster(CMTimebaseRef timebase) {
    return CMTimebaseCopySource(timebase);
}

CMClockOrTimebaseRef CMTimebaseGetMaster(CMTimebaseRef timebase) {
    if (!timebase) return NULL;
    return timebase->source_clock ? (CMClockOrTimebaseRef)timebase->source_clock
                                  : (CMClockOrTimebaseRef)timebase->source_timebase;
}

CMClockRef CMTimebaseCopyUltimateSourceClock(CMTimebaseRef timebase) {
    CMTimebaseRef cur = timebase;
    int depth = 0;
    while (cur && depth < 16) {
        if (cur->source_clock) return (CMClockRef)CFRetain(cur->source_clock);
        cur = cur->source_timebase;
        depth++;
    }
    return NULL;
}

CMClockRef CMTimebaseCopyUltimateMasterClock(CMTimebaseRef timebase) {
    return CMTimebaseCopyUltimateSourceClock(timebase);
}

CMTime CMTimebaseGetTime(CMTimebaseRef timebase) {
    if (!timebase) return kCMTimeInvalid;
    pthread_mutex_lock(&timebase->lock);
    CMTime src_now = tb_source_now_locked(timebase);
    CMTime res = tb_eval_at_source_locked(timebase, src_now);
    pthread_mutex_unlock(&timebase->lock);
    return res;
}

CMTime CMTimebaseGetTimeWithTimeScale(
    CMTimebaseRef timebase,
    CMTimeScale timescale,
    CMTimeRoundingMethod method)
{
    CMTime t = CMTimebaseGetTime(timebase);
    if (!CMTIME_IS_NUMERIC(t) || timescale <= 0) return t;
    return CMTimeConvertScale(t, timescale, method);
}

OSStatus CMTimebaseSetTime(CMTimebaseRef timebase, CMTime time) {
    if (!timebase) return kCMTimebaseError_MissingRequiredParameter;
    if (!CMTIME_IS_NUMERIC(time)) return kCMTimebaseError_InvalidParameter;
    pthread_mutex_lock(&timebase->lock);
    timebase->anchor_source_time = tb_source_now_locked(timebase);
    timebase->anchor_time = time;
    pthread_mutex_unlock(&timebase->lock);
    return noErr;
}

OSStatus CMTimebaseSetAnchorTime(
    CMTimebaseRef timebase,
    CMTime timebaseTime,
    CMTime immediateSourceTime)
{
    if (!timebase) return kCMTimebaseError_MissingRequiredParameter;
    if (!CMTIME_IS_NUMERIC(timebaseTime) || !CMTIME_IS_NUMERIC(immediateSourceTime)) {
        return kCMTimebaseError_InvalidParameter;
    }
    pthread_mutex_lock(&timebase->lock);
    timebase->anchor_time = timebaseTime;
    timebase->anchor_source_time = immediateSourceTime;
    pthread_mutex_unlock(&timebase->lock);
    return noErr;
}

Float64 CMTimebaseGetRate(CMTimebaseRef timebase) {
    if (!timebase) return 0.0;
    pthread_mutex_lock(&timebase->lock);
    Float64 r = timebase->rate;
    pthread_mutex_unlock(&timebase->lock);
    return r;
}

Float64 CMTimebaseGetEffectiveRate(CMTimebaseRef timebase) {
    if (!timebase) return 0.0;
    pthread_mutex_lock(&timebase->lock);
    Float64 r = timebase->rate;
    CMTimebaseRef parent = timebase->source_timebase;
    pthread_mutex_unlock(&timebase->lock);
    if (parent) {
        r *= CMTimebaseGetEffectiveRate(parent);
    }
    return r;
}

OSStatus CMTimebaseSetRate(CMTimebaseRef timebase, Float64 rate) {
    if (!timebase) return kCMTimebaseError_MissingRequiredParameter;
    if (!isfinite(rate)) return kCMTimebaseError_InvalidParameter;
    pthread_mutex_lock(&timebase->lock);
    CMTime src_now = tb_source_now_locked(timebase);
    CMTime cur_time = tb_eval_at_source_locked(timebase, src_now);
    timebase->anchor_time = cur_time;
    timebase->anchor_source_time = src_now;
    timebase->rate = rate;
    pthread_mutex_unlock(&timebase->lock);
    return noErr;
}

OSStatus CMTimebaseSetRateAndAnchorTime(
    CMTimebaseRef timebase,
    Float64 rate,
    CMTime timebaseTime,
    CMTime immediateSourceTime)
{
    if (!timebase) return kCMTimebaseError_MissingRequiredParameter;
    if (!isfinite(rate) || !CMTIME_IS_NUMERIC(timebaseTime) || !CMTIME_IS_NUMERIC(immediateSourceTime)) {
        return kCMTimebaseError_InvalidParameter;
    }
    pthread_mutex_lock(&timebase->lock);
    timebase->rate = rate;
    timebase->anchor_time = timebaseTime;
    timebase->anchor_source_time = immediateSourceTime;
    pthread_mutex_unlock(&timebase->lock);
    return noErr;
}

/* ---- CMSync ---- */

static double sync_rate_vs_host(CMClockOrTimebaseRef obj) {
    if (!obj) return 0.0;
    CFTypeID tid = CFGetTypeID(obj);
    if (tid == CMClockGetTypeID()) {
        return clk_get_rate_vs_host((CMClockRef)obj);
    }
    if (tid == CMTimebaseGetTypeID()) {
        CMTimebaseRef tb = (CMTimebaseRef)obj;
        double eff = CMTimebaseGetEffectiveRate(tb);
        CMClockRef root = CMTimebaseCopyUltimateSourceClock(tb);
        double root_r = root ? clk_get_rate_vs_host(root) : 1.0;
        if (root) CFRelease(root);
        return eff * root_r;
    }
    return 1.0;
}

CMTime CMSyncGetTime(CMClockOrTimebaseRef clockOrTimebase) {
    if (!clockOrTimebase) return kCMTimeInvalid;
    CFTypeID tid = CFGetTypeID(clockOrTimebase);
    if (tid == CMTimebaseGetTypeID()) {
        return CMTimebaseGetTime((CMTimebaseRef)clockOrTimebase);
    }
    if (tid == CMClockGetTypeID()) {
        return CMClockGetTime((CMClockRef)clockOrTimebase);
    }
    return kCMTimeInvalid;
}

Float64 CMSyncGetRelativeRate(
    CMClockOrTimebaseRef ofClockOrTimebase,
    CMClockOrTimebaseRef relativeToClockOrTimebase)
{
    if (!ofClockOrTimebase || !relativeToClockOrTimebase) return 0.0;
    if (ofClockOrTimebase == relativeToClockOrTimebase) return 1.0;
    double r_of = sync_rate_vs_host(ofClockOrTimebase);
    double r_to = sync_rate_vs_host(relativeToClockOrTimebase);
    if (r_to == 0.0) return 0.0;
    return r_of / r_to;
}

OSStatus CMSyncGetRelativeRateAndAnchorTime(
    CMClockOrTimebaseRef ofClockOrTimebase,
    CMClockOrTimebaseRef relativeToClockOrTimebase,
    Float64 *outRelativeRate,
    CMTime *outOfClockOrTimebaseAnchorTime,
    CMTime *outRelativeToClockOrTimebaseAnchorTime)
{
    if (!ofClockOrTimebase || !relativeToClockOrTimebase) {
        return kCMSyncError_MissingRequiredParameter;
    }
    Float64 rel = CMSyncGetRelativeRate(ofClockOrTimebase, relativeToClockOrTimebase);
    if (outRelativeRate) *outRelativeRate = rel;
    if (outOfClockOrTimebaseAnchorTime) *outOfClockOrTimebaseAnchorTime = CMSyncGetTime(ofClockOrTimebase);
    if (outRelativeToClockOrTimebaseAnchorTime) *outRelativeToClockOrTimebaseAnchorTime = CMSyncGetTime(relativeToClockOrTimebase);
    return noErr;
}

CMTime CMSyncConvertTime(
    CMTime time,
    CMClockOrTimebaseRef fromClockOrTimebase,
    CMClockOrTimebaseRef toClockOrTimebase)
{
    if (!CMTIME_IS_NUMERIC(time) || !fromClockOrTimebase || !toClockOrTimebase) {
        return kCMTimeInvalid;
    }
    if (fromClockOrTimebase == toClockOrTimebase) return time;

    /* Exact algebraic conversion when converting directly between a CMTimebase
     * and its source clock/timebase, avoiding preemption skew between two
     * sequential clock reads. */
    CFTypeID from_tid = CFGetTypeID(fromClockOrTimebase);
    CFTypeID to_tid = CFGetTypeID(toClockOrTimebase);
    if (from_tid == CMTimebaseGetTypeID()) {
        struct OpaqueCMTimebase *tb = (struct OpaqueCMTimebase *)(uintptr_t)fromClockOrTimebase;
        pthread_mutex_lock(&tb->lock);
        if ((CMClockOrTimebaseRef)tb->source_clock == toClockOrTimebase ||
            (CMClockOrTimebaseRef)tb->source_timebase == toClockOrTimebase) {
            if (tb->rate == 0.0 || !CMTIME_IS_NUMERIC(tb->anchor_time) || !CMTIME_IS_NUMERIC(tb->anchor_source_time)) {
                pthread_mutex_unlock(&tb->lock);
                return kCMTimeInvalid;
            }
            double dt_s = CMTimeGetSeconds(CMTimeSubtract(time, tb->anchor_time)) / tb->rate;
            int32_t scale = tb->anchor_source_time.timescale > 0 ? tb->anchor_source_time.timescale : 1000000000;
            CMTime delta = CMTimeMakeWithSeconds(dt_s, scale >= 1000000 ? scale : 1000000000);
            CMTime res = CMTimeAdd(tb->anchor_source_time, delta);
            pthread_mutex_unlock(&tb->lock);
            return res;
        }
        pthread_mutex_unlock(&tb->lock);
    }
    if (to_tid == CMTimebaseGetTypeID()) {
        struct OpaqueCMTimebase *tb = (struct OpaqueCMTimebase *)(uintptr_t)toClockOrTimebase;
        pthread_mutex_lock(&tb->lock);
        if ((CMClockOrTimebaseRef)tb->source_clock == fromClockOrTimebase ||
            (CMClockOrTimebaseRef)tb->source_timebase == fromClockOrTimebase) {
            CMTime res = tb_eval_at_source_locked(tb, time);
            pthread_mutex_unlock(&tb->lock);
            return res;
        }
        pthread_mutex_unlock(&tb->lock);
    }

    Float64 rel = CMSyncGetRelativeRate(toClockOrTimebase, fromClockOrTimebase);
    if (rel == 0.0) return kCMTimeInvalid;
    CMTime from_now = CMSyncGetTime(fromClockOrTimebase);
    CMTime to_now = CMSyncGetTime(toClockOrTimebase);
    double dt_s = CMTimeGetSeconds(CMTimeSubtract(time, from_now));
    int32_t scale = time.timescale > 0 ? time.timescale : 1000000000;
    CMTime delta = CMTimeMakeWithSeconds(dt_s * rel, scale > 1000000 ? scale : 1000000000);
    return CMTimeAdd(to_now, delta);
}

Boolean CMSyncMightDrift(
    CMClockOrTimebaseRef clockOrTimebase1,
    CMClockOrTimebaseRef clockOrTimebase2)
{
    if (!clockOrTimebase1 || !clockOrTimebase2 || clockOrTimebase1 == clockOrTimebase2) {
        return false;
    }
    CMClockRef c1 = (CFGetTypeID(clockOrTimebase1) == CMTimebaseGetTypeID())
        ? CMTimebaseCopyUltimateSourceClock((CMTimebaseRef)clockOrTimebase1)
        : (CMClockRef)CFRetain(clockOrTimebase1);
    CMClockRef c2 = (CFGetTypeID(clockOrTimebase2) == CMTimebaseGetTypeID())
        ? CMTimebaseCopyUltimateSourceClock((CMTimebaseRef)clockOrTimebase2)
        : (CMClockRef)CFRetain(clockOrTimebase2);
    Boolean drift = CMClockMightDrift(c1, c2);
    if (c1) CFRelease(c1);
    if (c2) CFRelease(c2);
    return drift;
}
