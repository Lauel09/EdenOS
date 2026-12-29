/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * app_vblank_timing_test.m -- CVDisplayLink and CADisplayLink timing against
 * a published vblank page. On EdenOS a writer updates the shared page at
 * 120 Hz and then stops while both readers run; macOS uses its native links.
 */

#import <AppKit/AppKit.h>
#import <CoreVideo/CVDisplayLink.h>
#import <QuartzCore/QuartzCore.h>
#import <objc/message.h>
#import <mach/mach.h>
#import <mach/mach_time.h>
#import <pthread.h>
#import <stdatomic.h>
#import <stdio.h>
#import <stdlib.h>
#import <string.h>
#import <sys/mman.h>
#import <fcntl.h>
#import <unistd.h>
#include <eden/EdenDisplayVBlank.h>

#define TEST_REFRESH_NS 8333333ULL
#define MAX_CV_SAMPLES 1024
#define MAX_CAD_SAMPLES 1024

static int g_fails = 0;

static void check(const char *key, int ok) {
    if (!ok)
        g_fails++;
    printf("CHECK %s: %d\n", key, ok ? 1 : 0);
    fflush(stdout);
}

static double host_ticks_to_sec(uint64_t ticks, mach_timebase_info_data_t tb) {
    return (double)ticks * (double)(tb.numer ? tb.numer : 1) /
           ((double)(tb.denom ? tb.denom : 1) * 1e9);
}

static uint64_t ns_to_host_ticks(uint64_t ns, mach_timebase_info_data_t tb) {
    double ticks = (double)ns * (double)(tb.denom ? tb.denom : 1) /
                   (double)(tb.numer ? tb.numer : 1);
    uint64_t out = (uint64_t)(ticks + 0.5);
    return out ? out : 1ULL;
}

static uint64_t u64_abs_diff(uint64_t a, uint64_t b) {
    return a >= b ? a - b : b - a;
}

static double fabs_d(double v) { return v < 0.0 ? -v : v; }

/* ---- Shared-page sequence-lock stress ---- */
static eden_vblank_page_t g_seqlock_page;
static atomic_int g_seqlock_stop;
static atomic_int g_seqlock_errors;
static atomic_int g_seqlock_reads;

static uint64_t seqlock_refresh_for(uint64_t host_time) {
    return 8333333ULL + (host_time % 7ULL) * 1001ULL;
}

static void *seqlock_writer(void *arg) {
    (void)arg;
    uint64_t n = 0;
    while (!atomic_load_explicit(&g_seqlock_stop, memory_order_relaxed)) {
        n++;
        eden_vblank_page_publish(&g_seqlock_page, n, seqlock_refresh_for(n));
        usleep(20);
    }
    return NULL;
}

static void *seqlock_reader(void *arg) {
    (void)arg;
    uint64_t last = 0;
    while (!atomic_load_explicit(&g_seqlock_stop, memory_order_relaxed)) {
        eden_vblank_sample_t s;
        if (!eden_vblank_page_read(&g_seqlock_page, &s))
            continue;
        atomic_fetch_add_explicit(&g_seqlock_reads, 1, memory_order_relaxed);
        if (s.refresh_ns != seqlock_refresh_for(s.host_time) || s.host_time < last)
            atomic_fetch_add_explicit(&g_seqlock_errors, 1, memory_order_relaxed);
        last = s.host_time;
    }
    return NULL;
}

static int run_seqlock_test(void) {
    memset(&g_seqlock_page, 0, sizeof(g_seqlock_page));
    eden_vblank_page_init(&g_seqlock_page, TEST_REFRESH_NS);
    atomic_store(&g_seqlock_stop, 0);
    atomic_store(&g_seqlock_errors, 0);
    atomic_store(&g_seqlock_reads, 0);
    pthread_t writer, r1, r2;
    if (pthread_create(&writer, NULL, seqlock_writer, NULL) != 0)
        return 0;
    if (pthread_create(&r1, NULL, seqlock_reader, NULL) != 0) {
        atomic_store(&g_seqlock_stop, 1);
        pthread_join(writer, NULL);
        return 0;
    }
    if (pthread_create(&r2, NULL, seqlock_reader, NULL) != 0) {
        atomic_store(&g_seqlock_stop, 1);
        pthread_join(writer, NULL);
        pthread_join(r1, NULL);
        return 0;
    }
    usleep(250000);
    atomic_store_explicit(&g_seqlock_stop, 1, memory_order_relaxed);
    pthread_join(writer, NULL);
    pthread_join(r1, NULL);
    pthread_join(r2, NULL);
    if (atomic_load(&g_seqlock_errors) != 0 || atomic_load(&g_seqlock_reads) <= 100)
        fprintf(stderr, "seqlock errors=%d reads=%d\n",
                atomic_load(&g_seqlock_errors), atomic_load(&g_seqlock_reads));
    return atomic_load(&g_seqlock_errors) == 0 && atomic_load(&g_seqlock_reads) > 100;
}

/* ---- Shared vblank page writer for the guest display links ---- */
#ifdef EDENOS
static eden_vblank_page_t *g_shared_page;
static atomic_int g_page_writer_running;

static void *page_writer(void *arg) {
    (void)arg;
    mach_timebase_info_data_t tb;
    mach_timebase_info(&tb);
    uint64_t period_ticks = ns_to_host_ticks(TEST_REFRESH_NS, tb);
    uint64_t deadline = mach_absolute_time();
    uint32_t tick = 0;
    while (atomic_load_explicit(&g_page_writer_running, memory_order_relaxed)) {
        mach_wait_until(deadline);
        /* SkyLightServer publishes when a present finishes, not at the screen
         * tick: timestamp with mach_absolute_time() after 2-4 ms of varying
         * present latency. */
        uint32_t r = (tick * 2654435761u) >> 16;
        uint64_t latency_ns = 2000000ULL + (uint64_t)r * 2000000ULL / 65536ULL;
        mach_wait_until(deadline + ns_to_host_ticks(latency_ns, tb));
        eden_vblank_page_publish(g_shared_page, mach_absolute_time(), TEST_REFRESH_NS);
        deadline += period_ticks;
        tick++;
    }
    return NULL;
}
#endif

/* ---- CVDisplayLink sampler ---- */
typedef struct {
    uint64_t in_host;
    uint64_t out_host;
    uint64_t cb_now;
    int64_t in_video;
    int64_t out_video;
    int32_t in_scale;
    int64_t in_refresh;
    int32_t out_scale;
    int64_t out_refresh;
    int slept;
} cv_sample_t;

static cv_sample_t g_cv_samples[MAX_CV_SAMPLES];
static atomic_int g_cv_count;
static atomic_uint_fast64_t g_cv_period_ns;

static int cv_callback_sleeps(int idx) {
    return idx == 8 || idx == 12 || idx == 16;
}

static CVReturn cv_callback(CVDisplayLinkRef dl, const CVTimeStamp *inNow,
                            const CVTimeStamp *inOut, CVOptionFlags flagsIn,
                            CVOptionFlags *flagsOut, void *userInfo) {
    (void)dl;
    (void)flagsIn;
    (void)userInfo;
    if (flagsOut)
        *flagsOut = 0;
    uint64_t cb_now = mach_absolute_time();
    int idx = atomic_fetch_add_explicit(&g_cv_count, 1, memory_order_relaxed);
    if (inNow == NULL || inOut == NULL || idx < 0 || idx >= MAX_CV_SAMPLES)
        return kCVReturnSuccess;
    cv_sample_t *s = &g_cv_samples[idx];
    s->in_host = inNow->hostTime;
    s->out_host = inOut->hostTime;
    s->cb_now = cb_now;
    s->in_video = inNow->videoTime;
    s->out_video = inOut->videoTime;
    s->in_scale = inNow->videoTimeScale;
    s->in_refresh = inNow->videoRefreshPeriod;
    s->out_scale = inOut->videoTimeScale;
    s->out_refresh = inOut->videoRefreshPeriod;
    s->slept = cv_callback_sleeps(idx);
    if (s->slept) {
        uint64_t period_ns = atomic_load(&g_cv_period_ns);
        useconds_t us = (useconds_t)((period_ns * 3ULL + 500ULL) / 1000ULL);
        usleep(us);
    }
    return kCVReturnSuccess;
}

/* ---- CADisplayLink sampler ---- */
@interface VblankCadTarget : NSObject
- (void)tick:(CADisplayLink *)link;
@end

typedef struct {
    double timestamp;
    double duration;
    double target;
} cad_sample_t;

static cad_sample_t g_cad_samples[MAX_CAD_SAMPLES];
static int g_cad_count;

@implementation VblankCadTarget
- (void)tick:(CADisplayLink *)link {
    int idx = g_cad_count;
    if (idx < MAX_CAD_SAMPLES) {
        g_cad_samples[idx].timestamp = link.timestamp;
        g_cad_samples[idx].duration = link.duration;
        g_cad_samples[idx].target = link.targetTimestamp;
    }
    if (g_cad_count < MAX_CAD_SAMPLES)
        g_cad_count++;
}
@end

static void run_loop_for(double seconds) {
    NSDate *until = [NSDate dateWithTimeIntervalSinceNow:seconds];
    while ([until timeIntervalSinceNow] > 0.0) {
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                 beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.005]];
    }
}

static int within_percent(double value, double want, double percent) {
    if (want <= 0.0)
        return 0;
    return fabs_d(value - want) <= want * percent;
}

static double average_cv_interval(int first, int count, mach_timebase_info_data_t tb) {
    if (count < 2)
        return 0.0;
    double total = 0.0;
    int used = 0;
    for (int i = first + 1; i < first + count; i++) {
        if (g_cv_samples[i - 1].slept)
            continue;
        uint64_t a = g_cv_samples[i - 1].in_host;
        uint64_t b = g_cv_samples[i].in_host;
        if (b <= a)
            continue;
        total += host_ticks_to_sec(b - a, tb);
        used++;
    }
    return used > 0 ? total / (double)used : 0.0;
}

static int cv_intervals_within(int first, int count, double expected, double percent,
                               mach_timebase_info_data_t tb) {
    if (count < 2 || expected <= 0.0)
        return 0;
    for (int i = first + 1; i < first + count; i++) {
        if (g_cv_samples[i - 1].slept)
            continue;
        uint64_t a = g_cv_samples[i - 1].in_host;
        uint64_t b = g_cv_samples[i].in_host;
        if (b <= a)
            return 0;
        if (!within_percent(host_ticks_to_sec(b - a, tb), expected, percent))
            return 0;
    }
    return 1;
}

static double average_cad_interval(int first, int count) {
    if (count < 2)
        return 0.0;
    double a = g_cad_samples[first].timestamp;
    double b = g_cad_samples[first + count - 1].timestamp;
    return (b - a) / (double)(count - 1);
}

static int cad_intervals_within(int first, int count, double expected, double percent) {
    if (count < 2 || expected <= 0.0)
        return 0;
    for (int i = first + 1; i < first + count; i++) {
        double dt = g_cad_samples[i].timestamp - g_cad_samples[i - 1].timestamp;
        if (dt <= 0.0 || !within_percent(dt, expected, percent))
            return 0;
    }
    return 1;
}

static int cv_phase_aligned(int count, double period, mach_timebase_info_data_t tb) {
    if (count < 2 || period <= 0.0)
        return 0;
    double first = host_ticks_to_sec(g_cv_samples[0].in_host, tb);
    for (int i = 1; i < count; i++) {
        double delta = host_ticks_to_sec(g_cv_samples[i].in_host, tb) - first;
        double units = delta / period;
        double nearest = (double)((long long)(units + (units >= 0 ? 0.5 : -0.5)));
        if (fabs_d(delta - nearest * period) > period * 0.25)
            return 0;
    }
    return 1;
}

static int cad_phase_aligned(int count, double period) {
    if (count < 2 || period <= 0.0)
        return 0;
    double first = g_cad_samples[0].timestamp;
    for (int i = 1; i < count; i++) {
        double delta = g_cad_samples[i].timestamp - first;
        double units = delta / period;
        double nearest = (double)((long long)(units + (units >= 0 ? 0.5 : -0.5)));
        if (fabs_d(delta - nearest * period) > period * 0.25)
            return 0;
    }
    return 1;
}

int main(void) {
    @autoreleasepool {
        mach_timebase_info_data_t tb;
        mach_timebase_info(&tb);

        int seqlock_ok = run_seqlock_test();

        CVDisplayLinkRef dl = NULL;
        CVReturn rc = CVDisplayLinkCreateWithActiveCGDisplays(&dl);
        if (rc != kCVReturnSuccess || dl == NULL) {
            printf("FAIL: CVDisplayLinkCreateWithActiveCGDisplays rc=%d\n", (int)rc);
            return 1;
        }

        double expected_period;
#ifdef EDENOS
        expected_period = (double)TEST_REFRESH_NS / 1e9;
#else
        CVTime nominal = CVDisplayLinkGetNominalOutputVideoRefreshPeriod(dl);
        expected_period = (nominal.timeScale > 0)
                              ? (double)nominal.timeValue / (double)nominal.timeScale
                              : (1.0 / 60.0);
#endif

        atomic_store(&g_cv_count, 0);
        atomic_store(&g_cv_period_ns,
                     (uint64_t)(expected_period * 1e9 + 0.5));
        g_cad_count = 0;
        CVDisplayLinkSetOutputCallback(dl, cv_callback, NULL);

        pthread_t page_thread = (pthread_t)0;
        int page_thread_started = 0;
#ifdef EDENOS
        /* Use a private page inode so a running SkyLightServer cannot update
         * the page with its 60 Hz presents during this 120 Hz reader test. */
        unlink(EDEN_DISPLAY_VBLANK_PATH);
        int fd = open(EDEN_DISPLAY_VBLANK_PATH, O_CREAT | O_RDWR, 0644);
        if (fd >= 0) {
            if (ftruncate(fd, (off_t)EDEN_DISPLAY_VBLANK_PAGE_SIZE) == 0) {
                void *m = mmap(NULL, (size_t)EDEN_DISPLAY_VBLANK_PAGE_SIZE,
                               PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
                if (m != MAP_FAILED) {
                    g_shared_page = (eden_vblank_page_t *)m;
                    eden_vblank_page_init(g_shared_page, TEST_REFRESH_NS);
                    atomic_store(&g_page_writer_running, 1);
                    if (pthread_create(&page_thread, NULL, page_writer, NULL) == 0) {
                        page_thread_started = 1;
                        for (int i = 0; i < 1000; i++) {
                            if (eden_vblank_page_valid(g_shared_page) &&
                                atomic_load_explicit(&g_shared_page->seq,
                                                     memory_order_acquire) >= 4ULL)
                                break;
                            usleep(1000);
                        }
                    }
                }
            }
            close(fd);
        }
#endif

        VblankCadTarget *cad_target = [[VblankCadTarget alloc] init];
        CADisplayLink *cad = nil;
#ifdef EDENOS
        /* +displayLinkWithTarget:selector: is marked unavailable in the host
         * macOS SDK; call it dynamically so the same source builds for macOS
         * and EdenOS. */
        Class cadClass = NSClassFromString(@"CADisplayLink");
        SEL cadFactory = NSSelectorFromString(@"displayLinkWithTarget:selector:");
        if (cadClass != nil && [cadClass respondsToSelector:cadFactory]) {
            cad = ((id (*)(id, SEL, id, SEL))objc_msgSend)(
                cadClass, cadFactory, cad_target, @selector(tick:));
        }
#else
        NSScreen *screen = [NSScreen mainScreen];
        SEL cadSel = NSSelectorFromString(@"displayLinkWithTarget:selector:");
        if (screen != nil && [screen respondsToSelector:cadSel]) {
            cad = ((id (*)(id, SEL, id, SEL))objc_msgSend)(
                screen, cadSel, cad_target, @selector(tick:));
        }
#endif
        if (cad == nil) {
            printf("FAIL: CADisplayLink unavailable\n");
#ifdef EDENOS
            if (page_thread_started) {
                atomic_store(&g_page_writer_running, 0);
                pthread_join(page_thread, NULL);
            }
#else
            (void)page_thread;
            (void)page_thread_started;
#endif
            CVDisplayLinkRelease(dl);
            return 1;
        }
        [cad addToRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];
        CVDisplayLinkStart(dl);

        run_loop_for(0.35);
#ifdef EDENOS
        if (page_thread_started) {
            atomic_store_explicit(&g_page_writer_running, 0, memory_order_relaxed);
            pthread_join(page_thread, NULL);
        }
#endif
        run_loop_for(0.45);

        CVDisplayLinkStop(dl);
        [cad invalidate];

        int cv_count = atomic_load(&g_cv_count);
        if (cv_count > MAX_CV_SAMPLES)
            cv_count = MAX_CV_SAMPLES;
        int cad_count = g_cad_count > MAX_CAD_SAMPLES ? MAX_CAD_SAMPLES : g_cad_count;

        check("page_seqlock_consistent", seqlock_ok);

        int cv_mono = cv_count >= 2;
        int cv_video_period = cv_count >= 2;
        int cv_out_step = cv_count >= 2;
        for (int i = 0; i < cv_count; i++) {
            if (i > 0 && (g_cv_samples[i].in_host <= g_cv_samples[i - 1].in_host ||
                          g_cv_samples[i].in_video <= g_cv_samples[i - 1].in_video))
                cv_mono = 0;
            if (g_cv_samples[i].in_scale <= 0 || g_cv_samples[i].in_refresh <= 0 ||
                !within_percent((double)g_cv_samples[i].in_refresh /
                                    (double)g_cv_samples[i].in_scale,
                                expected_period, 0.10))
                cv_video_period = 0;
            int64_t step = g_cv_samples[i].out_video - g_cv_samples[i].in_video;
            if (step <= 0 || g_cv_samples[i].out_refresh <= 0 ||
                step % g_cv_samples[i].out_refresh != 0)
                cv_out_step = 0;
        }
        check("cv_callbacks_ok", cv_count >= 15);
        check("cv_monotonic", cv_mono);
        double cv_avg = average_cv_interval(0, cv_count, tb);
        check("cv_refresh_period",
              within_percent(cv_avg, expected_period, 0.10) &&
                  cv_intervals_within(0, cv_count, expected_period, 0.10, tb));
        check("cv_video_period", cv_video_period);
        check("cv_out_video_step", cv_out_step);
        int cv_tail = 10;
        if (cv_count < cv_tail)
            cv_tail = cv_count;
        double cv_idle_avg = average_cv_interval(cv_count - cv_tail, cv_tail, tb);
        check("cv_idle_steady",
              cv_tail >= 5 && within_percent(cv_idle_avg, expected_period, 0.10) &&
                  cv_intervals_within(cv_count - cv_tail, cv_tail, expected_period, 0.10, tb));
        uint64_t period_ticks =
            ns_to_host_ticks((uint64_t)(expected_period * 1e9 + 0.5), tb);
        int last_sleep = -1;
        for (int i = 0; i < cv_count; i++) {
            if (g_cv_samples[i].slept)
                last_sleep = i;
        }
        int cv_missed_recover = last_sleep >= 0 && last_sleep + 1 < cv_count;
        if (cv_missed_recover) {
            for (int i = 1; i < cv_count; i++) {
                if (!g_cv_samples[i - 1].slept)
                    continue;
                if (u64_abs_diff(g_cv_samples[i].in_host, g_cv_samples[i].cb_now) >
                    period_ticks) {
                    cv_missed_recover = 0;
                    break;
                }
            }
        }
        if (cv_missed_recover) {
            for (int i = last_sleep + 1; i < cv_count; i++) {
                if (u64_abs_diff(g_cv_samples[i].in_host, g_cv_samples[i].cb_now) >
                    period_ticks) {
                    cv_missed_recover = 0;
                    break;
                }
            }
        }
        check("cv_missed_ticks_recover", cv_missed_recover);
        int cv_later_steady =
            last_sleep >= 0 && last_sleep + 2 < cv_count &&
            cv_intervals_within(last_sleep + 1, cv_count - (last_sleep + 1),
                                expected_period, 0.10, tb);
        check("cv_later_steady", cv_later_steady);
        check("cv_phase_aligned", cv_phase_aligned(cv_count, expected_period, tb));

        int cad_mono = cad_count >= 2;
        int cad_duration = cad_count >= 2;
        for (int i = 0; i < cad_count; i++) {
            if (i > 0 && (g_cad_samples[i].timestamp <= g_cad_samples[i - 1].timestamp ||
                          g_cad_samples[i].target <= g_cad_samples[i].timestamp))
                cad_mono = 0;
            if (!within_percent(g_cad_samples[i].duration, expected_period, 0.10) ||
                !within_percent(g_cad_samples[i].target - g_cad_samples[i].timestamp,
                                g_cad_samples[i].duration, 0.05))
                cad_duration = 0;
        }
        check("cad_callbacks_ok", cad_count >= 15);
        check("cad_monotonic", cad_mono);
        double cad_avg = average_cad_interval(0, cad_count);
        check("cad_period",
              within_percent(cad_avg, expected_period, 0.10) &&
                  cad_intervals_within(0, cad_count, expected_period, 0.10));
        check("cad_duration", cad_duration);
        int cad_tail = 10;
        if (cad_count < cad_tail)
            cad_tail = cad_count;
        double cad_idle_avg = average_cad_interval(cad_count - cad_tail, cad_tail);
        check("cad_idle_steady",
              cad_tail >= 5 && within_percent(cad_idle_avg, expected_period, 0.10) &&
                  cad_intervals_within(cad_count - cad_tail, cad_tail, expected_period, 0.10));
        check("cad_phase_aligned", cad_phase_aligned(cad_count, expected_period));

        CVDisplayLinkRelease(dl);
#ifdef EDENOS
        if (g_shared_page != NULL)
            munmap(g_shared_page, (size_t)EDEN_DISPLAY_VBLANK_PAGE_SIZE);
#endif
        printf("FAILS=%d\n", g_fails);
        printf("VBANK-TIMING-PROBE-DONE\n");
        return g_fails == 0 ? 0 : 1;
    }
}
