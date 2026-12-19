/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreMedia/CMSync.h>
#include <CoreFoundation/CFRuntime.h>
#include <mach/mach_time.h>
#include <pthread.h>

struct OpaqueCMClock {
    CFRuntimeBase _base;
    int is_host_clock;
};

static pthread_once_t g_clk_once = PTHREAD_ONCE_INIT;
static CFTypeID g_clk_type_id = _kCFRuntimeNotATypeID;
static CMClockRef g_host_clock = NULL;

static mach_timebase_info_data_t g_tb = { 0, 0 };
static pthread_once_t g_tb_once = PTHREAD_ONCE_INIT;

static void tb_init(void) {
    if (mach_timebase_info(&g_tb) != KERN_SUCCESS || g_tb.denom == 0) {
        g_tb.numer = 1;
        g_tb.denom = 1;
    }
}

static const CFRuntimeClass g_clk_class = {
    0, "CMClock", NULL, NULL, NULL, NULL, NULL, NULL, NULL
};

static void clk_init_type(void) {
    g_clk_type_id = _CFRuntimeRegisterClass(&g_clk_class);
    struct OpaqueCMClock *c = (struct OpaqueCMClock *)(uintptr_t)_CFRuntimeCreateInstance(
        kCFAllocatorDefault, g_clk_type_id,
        sizeof(struct OpaqueCMClock) - sizeof(CFRuntimeBase), NULL);
    if (c) {
        c->is_host_clock = 1;
        g_host_clock = c;
    }
}

CFTypeID CMClockGetTypeID(void) {
    pthread_once(&g_clk_once, clk_init_type);
    return g_clk_type_id;
}

CMClockRef CMClockGetHostTimeClock(void) {
    pthread_once(&g_clk_once, clk_init_type);
    return g_host_clock;
}

CMTime CMClockMakeHostTimeFromSystemUnits(uint64_t hostTime) {
    pthread_once(&g_tb_once, tb_init);
    __uint128_t ns = ((__uint128_t)hostTime * (__uint128_t)g_tb.numer) / (__uint128_t)g_tb.denom;
    if (ns > (uint64_t)INT64_MAX) ns = (uint64_t)INT64_MAX;
    return CMTimeMake((int64_t)ns, 1000000000);
}

uint64_t CMClockConvertHostTimeToSystemUnits(CMTime hostTime) {
    if (!CMTIME_IS_NUMERIC(hostTime) || hostTime.timescale <= 0 || hostTime.value <= 0) {
        return 0;
    }
    pthread_once(&g_tb_once, tb_init);
    CMTime ns_time = CMTimeConvertScale(hostTime, 1000000000, kCMTimeRoundingMethod_Default);
    if (!CMTIME_IS_NUMERIC(ns_time) || ns_time.value <= 0) return 0;
    __uint128_t units = ((__uint128_t)(uint64_t)ns_time.value * (__uint128_t)g_tb.denom +
                         (__uint128_t)(g_tb.numer / 2)) / (__uint128_t)g_tb.numer;
    return (uint64_t)units;
}

CMTime CMClockGetTime(CMClockRef clock) {
    if (!clock) return kCMTimeInvalid;
    return CMClockMakeHostTimeFromSystemUnits(mach_absolute_time());
}

CMTime CMSyncGetTime(CMClockOrTimebaseRef clockOrTimebase) {
    if (!clockOrTimebase) return kCMTimeInvalid;
    return CMClockGetTime((CMClockRef)clockOrTimebase);
}
