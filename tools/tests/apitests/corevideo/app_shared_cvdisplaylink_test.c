/* SPDX-License-Identifier: MPL-2.0 */
/* app_shared_cvdisplaylink_test.c -- APP-SHARED-CVDISPLAYLINK-1
 * Differential macOS parity, concurrency, and self-stop deadlock test for
 * CoreVideo CVDisplayLink APIs shared by firefox, vscodium, iterm2, and
 * sublime-text.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <CoreVideo/CoreVideo.h>
#include <dispatch/dispatch.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *key, int cond) {
    g_checks++;
    if (!cond) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", key, cond ? 1 : 0);
    fflush(stdout);
}

typedef struct {
    atomic_int count;
    atomic_int bad_timestamps;
    atomic_uint_fast64_t last_host;
    atomic_int_fast64_t last_video;
} tick_ctx_t;

static CVReturn tick_cb(CVDisplayLinkRef dl, const CVTimeStamp *inNow, const CVTimeStamp *inOut,
                        CVOptionFlags flagsIn, CVOptionFlags *flagsOut, void *userInfo) {
    (void)dl;
    (void)flagsIn;
    if (flagsOut) {
        *flagsOut = 0;
    }
    tick_ctx_t *ctx = (tick_ctx_t *)userInfo;
    if (!ctx || !inNow || !inOut) {
        return kCVReturnSuccess;
    }

    int ok = 1;
    if ((inNow->flags & kCVTimeStampVideoHostTimeValid) != kCVTimeStampVideoHostTimeValid) {
        ok = 0;
    }
    if ((inOut->flags & kCVTimeStampVideoHostTimeValid) != kCVTimeStampVideoHostTimeValid) {
        ok = 0;
    }
    if (inNow->hostTime == 0 || inOut->hostTime <= inNow->hostTime) {
        ok = 0;
    }
    if (inOut->videoTime <= inNow->videoTime) {
        ok = 0;
    }
    if (inNow->videoTimeScale <= 0 || inNow->videoRefreshPeriod <= 0) {
        ok = 0;
    }

    uint64_t prev_host = atomic_exchange(&ctx->last_host, inNow->hostTime);
    int64_t prev_video = atomic_exchange(&ctx->last_video, inNow->videoTime);
    if (prev_host != 0 && inNow->hostTime <= prev_host) {
        ok = 0;
    }
    if (prev_host != 0 && inNow->videoTime <= prev_video) {
        ok = 0;
    }
    if (!ok) {
        atomic_fetch_add(&ctx->bad_timestamps, 1);
    }
    atomic_fetch_add(&ctx->count, 1);
    return kCVReturnSuccess;
}

typedef struct {
    dispatch_semaphore_t sem;
    atomic_int count;
    atomic_int stop_rc;
    int release_in_cb;
} self_stop_ctx_t;

static CVReturn self_stop_cb(CVDisplayLinkRef dl, const CVTimeStamp *inNow,
                             const CVTimeStamp *inOut, CVOptionFlags flagsIn,
                             CVOptionFlags *flagsOut, void *userInfo) {
    (void)inNow;
    (void)inOut;
    (void)flagsIn;
    if (flagsOut) {
        *flagsOut = 0;
    }
    self_stop_ctx_t *ctx = (self_stop_ctx_t *)userInfo;
    int n = atomic_fetch_add(&ctx->count, 1);
    if (n == 0) {
        CVReturn r = CVDisplayLinkStop(dl);
        atomic_store(&ctx->stop_rc, (int)r);
        if (ctx->release_in_cb) {
            CVDisplayLinkRelease(dl);
        }
        dispatch_semaphore_signal(ctx->sem);
    }
    return kCVReturnSuccess;
}

typedef struct {
    CVDisplayLinkRef dl;
    CGDirectDisplayID disp;
    atomic_int errors;
} stress_ctx_t;

static void *stress_worker(void *arg) {
    stress_ctx_t *ctx = (stress_ctx_t *)arg;
    for (int i = 0; i < 200; i++) {
        if (CVDisplayLinkSetCurrentCGDisplay(ctx->dl, ctx->disp) != kCVReturnSuccess) {
            atomic_fetch_add(&ctx->errors, 1);
        }
        if (CVDisplayLinkGetCurrentCGDisplay(ctx->dl) != ctx->disp) {
            atomic_fetch_add(&ctx->errors, 1);
        }
        (void)CVDisplayLinkIsRunning(ctx->dl);
        CVTimeStamp ts;
        memset(&ts, 0, sizeof(ts));
        if (CVDisplayLinkGetCurrentTime(ctx->dl, &ts) != kCVReturnSuccess) {
            atomic_fetch_add(&ctx->errors, 1);
        }
    }
    return NULL;
}

static uint64_t ns_to_host_ticks(uint64_t ns, mach_timebase_info_data_t tb) {
    double ticks =
        (double)ns * (double)(tb.denom ? tb.denom : 1) / (double)(tb.numer ? tb.numer : 1);
    return ticks > 1.0 ? (uint64_t)ticks : 1ULL;
}

static double host_ticks_to_ms(int64_t delta_ticks, mach_timebase_info_data_t tb) {
    double ns =
        (double)delta_ticks * (double)(tb.numer ? tb.numer : 1) / (double)(tb.denom ? tb.denom : 1);
    return ns / 1e6;
}

int main(void) {
    /* Use non-constant NULL variables so -Wnonnull does not fire under -Werror. */
    CVDisplayLinkRef null_dl = NULL;
    CVDisplayLinkRef *null_dl_out = NULL;
    CVTimeStamp *null_ts = NULL;
    const CVTimeStamp *null_cts = NULL;
    CVTimeStamp dummy_ts;
    memset(&dummy_ts, 0, sizeof(dummy_ts));

    /* --- Group A: Always-run checks (headless host macOS + EdenOS guest) --- */
    CFTypeID type_id = CVDisplayLinkGetTypeID();
    check("type_id_nonzero", type_id != 0);

    check("retain_null_returns_null", CVDisplayLinkRetain(null_dl) == NULL);
    CVDisplayLinkRelease(null_dl);
    check("release_null_safe", 1);

    check("create_active_null_out",
          CVDisplayLinkCreateWithActiveCGDisplays(null_dl_out) == kCVReturnInvalidArgument);
    check("create_cg_null_out",
          CVDisplayLinkCreateWithCGDisplay(0, null_dl_out) == kCVReturnInvalidArgument);

    CVDisplayLinkRef bad_dl = (CVDisplayLinkRef)(uintptr_t)0x1234;
    CVReturn r_zero = CVDisplayLinkCreateWithCGDisplay(0, &bad_dl);
    check("create_cg_zero_display", r_zero == kCVReturnInvalidDisplay && bad_dl == NULL);

    bad_dl = (CVDisplayLinkRef)(uintptr_t)0x1234;
    CVReturn r_invalid = CVDisplayLinkCreateWithCGDisplay(0xdeadbeefU, &bad_dl);
    check("create_cg_invalid_display", r_invalid == kCVReturnInvalidDisplay && bad_dl == NULL);

    check("get_current_display_null", CVDisplayLinkGetCurrentCGDisplay(null_dl) == 0);
    check("set_current_display_null",
          CVDisplayLinkSetCurrentCGDisplay(null_dl, 1) == kCVReturnInvalidArgument);
    check("is_running_null", CVDisplayLinkIsRunning(null_dl) == false);

    CVTime nom_null = CVDisplayLinkGetNominalOutputVideoRefreshPeriod(null_dl);
    check("nominal_period_null_indefinite", (nom_null.flags & kCVTimeIsIndefinite) != 0);

    CVTime lat_null = CVDisplayLinkGetOutputVideoLatency(null_dl);
    check("output_latency_null_indefinite", (lat_null.flags & kCVTimeIsIndefinite) != 0);

    check("actual_period_null_zero",
          CVDisplayLinkGetActualOutputVideoRefreshPeriod(null_dl) == 0.0);

    check("set_callback_null",
          CVDisplayLinkSetOutputCallback(null_dl, tick_cb, NULL) == kCVReturnInvalidArgument);
    check("start_null", CVDisplayLinkStart(null_dl) == kCVReturnInvalidArgument);
    check("stop_null", CVDisplayLinkStop(null_dl) == kCVReturnInvalidArgument);
    check("get_current_time_null_dl",
          CVDisplayLinkGetCurrentTime(null_dl, &dummy_ts) == kCVReturnInvalidArgument);
    check("translate_time_null_dl",
          CVDisplayLinkTranslateTime(null_dl, &dummy_ts, &dummy_ts) == kCVReturnInvalidArgument);

    /* --- Group B: Live-display checks (when CGMainDisplayID() != 0) --- */
    CGDirectDisplayID main_disp = CGMainDisplayID();
    if (main_disp != 0) {
        mach_timebase_info_data_t tb = {1, 1};
        mach_timebase_info(&tb);

        CVDisplayLinkRef dl = NULL;
        CVReturn rc = CVDisplayLinkCreateWithActiveCGDisplays(&dl);
        check("create_active_ok",
              rc == kCVReturnSuccess && dl != NULL && CFGetTypeID(dl) == type_id);

        CVDisplayLinkRef dl2 = NULL;
        rc = CVDisplayLinkCreateWithCGDisplay(main_disp, &dl2);
        check("create_cg_main_ok", rc == kCVReturnSuccess && dl2 != NULL &&
                                       CVDisplayLinkGetCurrentCGDisplay(dl2) == main_disp);
        if (dl2) {
            CVDisplayLinkRef retained = CVDisplayLinkRetain(dl2);
            check("retain_release_valid", retained == dl2);
            CVDisplayLinkRelease(retained);
            CVDisplayLinkRelease(dl2);
        } else {
            check("retain_release_valid", 0);
        }

        if (dl) {
            check("set_current_display_invalid",
                  CVDisplayLinkSetCurrentCGDisplay(dl, 0) == kCVReturnInvalidDisplay &&
                      CVDisplayLinkSetCurrentCGDisplay(dl, 0xdeadbeefU) == kCVReturnInvalidDisplay);
            check("set_current_display_valid",
                  CVDisplayLinkSetCurrentCGDisplay(dl, main_disp) == kCVReturnSuccess &&
                      CVDisplayLinkGetCurrentCGDisplay(dl) == main_disp);

            CVTime nom = CVDisplayLinkGetNominalOutputVideoRefreshPeriod(dl);
            check("nominal_period_valid",
                  nom.timeValue > 0 && nom.timeScale > 0 && (nom.flags & kCVTimeIsIndefinite) == 0);

            CVTime lat = CVDisplayLinkGetOutputVideoLatency(dl);
            check("output_latency_valid", (lat.flags & kCVTimeIsIndefinite) == 0);

            check("actual_period_stopped_zero",
                  CVDisplayLinkGetActualOutputVideoRefreshPeriod(dl) == 0.0);

            check("start_without_callback",
                  CVDisplayLinkStart(dl) == kCVReturnDisplayLinkCallbacksNotSet &&
                      !CVDisplayLinkIsRunning(dl));
            check("stop_when_stopped", CVDisplayLinkStop(dl) == kCVReturnDisplayLinkNotRunning);

            check("get_current_time_null_out",
                  CVDisplayLinkGetCurrentTime(dl, null_ts) == kCVReturnInvalidArgument);

            CVTimeStamp ts_stopped;
            memset(&ts_stopped, 0, sizeof(ts_stopped));
            rc = CVDisplayLinkGetCurrentTime(dl, &ts_stopped);
            check("get_current_time_stopped",
                  rc == kCVReturnSuccess && (ts_stopped.flags & kCVTimeStampHostTimeValid) != 0 &&
                      ts_stopped.hostTime > 0);

            CVTimeStamp in_t, out_t;
            memset(&in_t, 0, sizeof(in_t));
            memset(&out_t, 0, sizeof(out_t));
            in_t.flags = kCVTimeStampHostTimeValid;
            in_t.hostTime = mach_absolute_time();
            out_t.flags = kCVTimeStampVideoTimeValid;
            check("translate_time_null_args",
                  CVDisplayLinkTranslateTime(dl, null_cts, &out_t) == kCVReturnInvalidArgument &&
                      CVDisplayLinkTranslateTime(dl, &in_t, null_ts) == kCVReturnInvalidArgument);
            check("translate_time_stopped",
                  CVDisplayLinkTranslateTime(dl, &in_t, &out_t) == kCVReturnDisplayLinkNotRunning);

            tick_ctx_t tctx;
            atomic_init(&tctx.count, 0);
            atomic_init(&tctx.bad_timestamps, 0);
            atomic_init(&tctx.last_host, 0);
            atomic_init(&tctx.last_video, 0);

            CVReturn r_cb = CVDisplayLinkSetOutputCallback(dl, tick_cb, &tctx);
            CVReturn r_st = CVDisplayLinkStart(dl);
            check("set_callback_and_start", r_cb == kCVReturnSuccess && r_st == kCVReturnSuccess &&
                                                CVDisplayLinkIsRunning(dl) == true);

            check("start_already_running",
                  CVDisplayLinkStart(dl) == kCVReturnDisplayLinkAlreadyRunning);
            check("set_callback_while_running",
                  CVDisplayLinkSetOutputCallback(dl, tick_cb, &tctx) ==
                      kCVReturnDisplayLinkAlreadyRunning);

            usleep(110000);
            int cb_seen = atomic_load(&tctx.count);
            int cb_bad = atomic_load(&tctx.bad_timestamps);
            check("callbacks_fire_and_timestamps_valid", cb_seen >= 2 && cb_bad == 0);

            double actual_running = CVDisplayLinkGetActualOutputVideoRefreshPeriod(dl);
            check("actual_period_running_positive", actual_running > 0.001 && actual_running < 0.1);

            CVTimeStamp ts1, ts2;
            memset(&ts1, 0, sizeof(ts1));
            memset(&ts2, 0, sizeof(ts2));
            CVReturn rt1 = CVDisplayLinkGetCurrentTime(dl, &ts1);
            usleep(25000);
            CVReturn rt2 = CVDisplayLinkGetCurrentTime(dl, &ts2);
            check("get_current_time_running_monotonic",
                  rt1 == kCVReturnSuccess && rt2 == kCVReturnSuccess &&
                      (ts1.flags & kCVTimeStampVideoHostTimeValid) ==
                          kCVTimeStampVideoHostTimeValid &&
                      (ts2.flags & kCVTimeStampVideoHostTimeValid) ==
                          kCVTimeStampVideoHostTimeValid &&
                      ts2.hostTime > ts1.hostTime && ts2.videoTime > ts1.videoTime);

            /* TranslateTime: host -> video */
            memset(&in_t, 0, sizeof(in_t));
            memset(&out_t, 0, sizeof(out_t));
            uint64_t one_frame_ticks = ns_to_host_ticks(16666667ULL, tb);
            in_t.flags = kCVTimeStampHostTimeValid;
            in_t.hostTime = ts1.hostTime + one_frame_ticks;
            out_t.flags = kCVTimeStampVideoTimeValid;
            rc = CVDisplayLinkTranslateTime(dl, &in_t, &out_t);
            check("translate_time_host_to_video",
                  rc == kCVReturnSuccess && (out_t.flags & kCVTimeStampVideoTimeValid) != 0 &&
                      out_t.videoTime > ts1.videoTime && out_t.videoTimeScale > 0);

            /* TranslateTime: video -> host */
            CVTimeStamp in_v, out_h;
            memset(&in_v, 0, sizeof(in_v));
            memset(&out_h, 0, sizeof(out_h));
            in_v.flags = kCVTimeStampVideoTimeValid;
            in_v.videoTime = ts1.videoTime + ts1.videoRefreshPeriod;
            in_v.videoTimeScale = ts1.videoTimeScale;
            out_h.flags = kCVTimeStampHostTimeValid;
            rc = CVDisplayLinkTranslateTime(dl, &in_v, &out_h);
            check("translate_time_video_to_host",
                  rc == kCVReturnSuccess && (out_h.flags & kCVTimeStampHostTimeValid) != 0 &&
                      out_h.hostTime > ts1.hostTime);

            /* TranslateTime: host -> video -> host roundtrip within 2 ms */
            CVTimeStamp rt_back;
            memset(&rt_back, 0, sizeof(rt_back));
            rt_back.flags = kCVTimeStampHostTimeValid;
            CVReturn r_rt = CVDisplayLinkTranslateTime(dl, &out_t, &rt_back);
            double err_ms = host_ticks_to_ms((int64_t)(rt_back.hostTime - in_t.hostTime), tb);
            if (err_ms < 0.0) {
                err_ms = -err_ms;
            }
            check("translate_time_roundtrip",
                  r_rt == kCVReturnSuccess && (rt_back.flags & kCVTimeStampHostTimeValid) != 0 &&
                      err_ms < 2.0);

            /* Stop and verify zero post-stop callbacks */
            rc = CVDisplayLinkStop(dl);
            int count_at_stop = atomic_load(&tctx.count);
            usleep(80000);
            int count_after_wait = atomic_load(&tctx.count);
            check("stop_drains_and_zero_post_stop_callbacks",
                  rc == kCVReturnSuccess && !CVDisplayLinkIsRunning(dl) &&
                      count_after_wait == count_at_stop);

            /* Restart after stop */
            rc = CVDisplayLinkStart(dl);
            usleep(70000);
            int count_restarted = atomic_load(&tctx.count);
            CVReturn r_stop2 = CVDisplayLinkStop(dl);
            check("restart_after_stop", rc == kCVReturnSuccess && count_restarted > count_at_stop &&
                                            r_stop2 == kCVReturnSuccess &&
                                            !CVDisplayLinkIsRunning(dl));

            /* Clear callback after stop */
            check("clear_callback_after_stop",
                  CVDisplayLinkSetOutputCallback(dl, NULL, NULL) == kCVReturnSuccess &&
                      CVDisplayLinkStart(dl) == kCVReturnDisplayLinkCallbacksNotSet);

            /* Self-stop inside callback (must not deadlock) */
            self_stop_ctx_t sctx;
            sctx.sem = dispatch_semaphore_create(0);
            atomic_init(&sctx.count, 0);
            atomic_init(&sctx.stop_rc, -99999);
            sctx.release_in_cb = 0;

            CVDisplayLinkSetOutputCallback(dl, self_stop_cb, &sctx);
            CVDisplayLinkStart(dl);
            long wait_rc = dispatch_semaphore_wait(
                sctx.sem, dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC));
            if (wait_rc == 0) {
                usleep(80000);
            }
            int self_stop_ok = (wait_rc == 0 && atomic_load(&sctx.stop_rc) == kCVReturnSuccess &&
                                !CVDisplayLinkIsRunning(dl) && atomic_load(&sctx.count) == 1);
            check("self_stop_in_callback_no_deadlock", self_stop_ok);
            dispatch_release(sctx.sem);

            if (self_stop_ok) {
                /* Concurrent stress: display/running/time across threads */
                CVDisplayLinkSetOutputCallback(dl, tick_cb, &tctx);
                CVDisplayLinkStart(dl);
                stress_ctx_t stctx = {dl, main_disp, 0};
                pthread_t th;
                int p_ok = (pthread_create(&th, NULL, stress_worker, &stctx) == 0);
                for (int i = 0; i < 100; i++) {
                    CVTimeStamp cts;
                    memset(&cts, 0, sizeof(cts));
                    (void)CVDisplayLinkGetCurrentTime(dl, &cts);
                    (void)CVDisplayLinkGetCurrentCGDisplay(dl);
                }
                if (p_ok) {
                    pthread_join(th, NULL);
                }
                CVDisplayLinkStop(dl);
                check("concurrent_stress_display_and_time",
                      p_ok && atomic_load(&stctx.errors) == 0 && !CVDisplayLinkIsRunning(dl));

                CVDisplayLinkRelease(dl);

                /* Self-stop + release inside callback (must not deadlock or UAF) */
                CVDisplayLinkRef dl_rel = NULL;
                if (CVDisplayLinkCreateWithActiveCGDisplays(&dl_rel) == kCVReturnSuccess &&
                    dl_rel != NULL) {
                    self_stop_ctx_t rctx;
                    rctx.sem = dispatch_semaphore_create(0);
                    atomic_init(&rctx.count, 0);
                    atomic_init(&rctx.stop_rc, -99999);
                    rctx.release_in_cb = 1;

                    CVDisplayLinkSetOutputCallback(dl_rel, self_stop_cb, &rctx);
                    CVDisplayLinkStart(dl_rel);
                    long rwait = dispatch_semaphore_wait(
                        rctx.sem, dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC));
                    if (rwait == 0) {
                        usleep(60000);
                    }
                    check("self_stop_and_release_in_callback_no_deadlock",
                          rwait == 0 && atomic_load(&rctx.stop_rc) == kCVReturnSuccess &&
                              atomic_load(&rctx.count) == 1);
                    dispatch_release(rctx.sem);
                } else {
                    check("self_stop_and_release_in_callback_no_deadlock", 0);
                }
            } else {
                check("concurrent_stress_display_and_time", 0);
                check("self_stop_and_release_in_callback_no_deadlock", 0);
            }
        }

        check("live_display_suite_ok", g_fails == 0);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-SHARED-CVDISPLAYLINK-PROBE-DONE\n");
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
