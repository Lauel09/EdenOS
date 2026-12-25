/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "SUIClockTimer.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

typedef struct FakeClockEnv {
    double nowSec;
    double lastDelaySec;
    double nextFireEpochSec;
    int rearmCalls;
    int refreshCalls;
    SUIClockEventKind lastReason;
    double refreshTimestamps[16];
} FakeClockEnv;

static double fake_now(void *ctx) {
    return ((FakeClockEnv *)ctx)->nowSec;
}

static void fake_rearm(void *ctx, double delaySec) {
    FakeClockEnv *env = (FakeClockEnv *)ctx;
    env->rearmCalls++;
    env->lastDelaySec = delaySec;
    env->nextFireEpochSec = env->nowSec + delaySec;
}

static void fake_refresh(void *ctx, SUIClockEventKind reason) {
    FakeClockEnv *env = (FakeClockEnv *)ctx;
    if (env->refreshCalls < 16) {
        env->refreshTimestamps[env->refreshCalls] = env->nowSec;
    }
    env->refreshCalls++;
    env->lastReason = reason;
}

static bool approx_eq(double a, double b, double eps) {
    return fabs(a - b) <= eps;
}

static void test_seconds_until_next_minute(void) {
    /* Exact minute boundaries wait a full 60s. */
    assert(approx_eq(SUIClockSecondsUntilNextMinute(0.0), 60.0, 1e-9));
    assert(approx_eq(SUIClockSecondsUntilNextMinute(60.0), 60.0, 1e-9));
    assert(approx_eq(SUIClockSecondsUntilNextMinute(1766700000.0), 60.0, 1e-9));

    /* Mid-minute fractional timestamps land exactly on the next :00.000. */
    assert(approx_eq(SUIClockSecondsUntilNextMinute(12.25), 47.75, 1e-9));
    assert(approx_eq(SUIClockSecondsUntilNextMinute(120.5), 59.5, 1e-9));
    assert(approx_eq(SUIClockSecondsUntilNextMinute(179.9), 0.1, 1e-9));

    /* Sub-millisecond before boundary clamps to minimum 5ms step (never skips a minute). */
    assert(approx_eq(SUIClockSecondsUntilNextMinute(59.999), 0.005, 1e-9));

    /* Non-finite input falls back safely to 60s. */
    assert(approx_eq(SUIClockSecondsUntilNextMinute(NAN), 60.0, 1e-9));
    assert(approx_eq(SUIClockSecondsUntilNextMinute(INFINITY), 60.0, 1e-9));

    printf("PASS: test_seconds_until_next_minute\n");
}

static void test_minute_fire_rearms_to_boundary(void) {
    FakeClockEnv env;
    memset(&env, 0, sizeof(env));
    env.nowSec = 1766700017.5; /* :17.500 */

    SUIClockSchedulerOps ops = {
        .ctx = &env,
        .nowEpochSec = fake_now,
        .rearmAfterSec = fake_rearm,
        .refreshClock = fake_refresh,
    };
    SUIClockScheduler sched;
    SUIClockSchedulerInit(&sched, &ops);
    SUIClockSchedulerStart(&sched);

    assert(env.rearmCalls == 1);
    assert(env.refreshCalls == 0);
    assert(approx_eq(env.lastDelaySec, 42.5, 1e-9));
    assert(approx_eq(env.nextFireEpochSec, 1766700060.0, 1e-9));

    /* Simulate OS jitter: timer fires 0.35s late at :00.350. Must re-arm to 59.65s (:00.000). */
    env.nowSec = 1766700060.35;
    SUIClockSchedulerOnTimerFire(&sched);
    assert(env.refreshCalls == 1);
    assert(env.lastReason == SUI_CLOCK_EVENT_TIMER_FIRE);
    assert(env.rearmCalls == 2);
    assert(approx_eq(env.lastDelaySec, 59.65, 1e-5));
    assert(approx_eq(env.nextFireEpochSec, 1766700120.0, 1e-5));

    /* Simulate heavier stall: timer fires 3.2s late at :03.200. Must re-arm to 56.8s (:00.000). */
    env.nowSec = 1766700123.2;
    SUIClockSchedulerOnTimerFire(&sched);
    assert(env.refreshCalls == 2);
    assert(env.rearmCalls == 3);
    assert(approx_eq(env.lastDelaySec, 56.8, 1e-5));
    assert(approx_eq(env.nextFireEpochSec, 1766700180.0, 1e-5));

    printf("PASS: test_minute_fire_rearms_to_boundary\n");
}

static void test_clock_step_forward_backward_wake_and_tz(void) {
    FakeClockEnv env;
    memset(&env, 0, sizeof(env));
    env.nowSec = 1766700000.0; /* exact :00.000 */

    SUIClockSchedulerOps ops = {
        .ctx = &env,
        .nowEpochSec = fake_now,
        .rearmAfterSec = fake_rearm,
        .refreshClock = fake_refresh,
    };
    SUIClockScheduler sched;
    SUIClockSchedulerInit(&sched, &ops);
    SUIClockSchedulerStart(&sched);
    assert(approx_eq(env.lastDelaySec, 60.0, 1e-5));

    /* 1. Forward NTP / manual clock step (+23.4s -> :23.400).
     * Must refresh immediately and re-arm to 36.6s (next :00.000). */
    env.nowSec = 1766700023.4;
    SUIClockSchedulerOnSystemEvent(&sched, SUI_CLOCK_EVENT_CLOCK_CHANGE);
    assert(env.refreshCalls == 1);
    assert(env.lastReason == SUI_CLOCK_EVENT_CLOCK_CHANGE);
    assert(approx_eq(env.lastDelaySec, 36.6, 1e-5));
    assert(approx_eq(fmod(env.nextFireEpochSec, 60.0), 0.0, 1e-5));

    /* 2. Large forward clock step (+1h 2m 14.8s -> :38.200). */
    env.nowSec += 3734.8;
    SUIClockSchedulerOnSystemEvent(&sched, SUI_CLOCK_EVENT_CLOCK_CHANGE);
    assert(env.refreshCalls == 2);
    assert(approx_eq(env.lastDelaySec, 21.8, 1e-5));
    assert(approx_eq(fmod(env.nextFireEpochSec, 60.0), 0.0, 1e-5));

    /* 3. Backward clock step (-45.2s -> :53.000 of previous minute). */
    env.nowSec -= 45.2;
    SUIClockSchedulerOnSystemEvent(&sched, SUI_CLOCK_EVENT_CLOCK_CHANGE);
    assert(env.refreshCalls == 3);
    assert(approx_eq(env.lastDelaySec, 7.0, 1e-5));
    assert(approx_eq(fmod(env.nextFireEpochSec, 60.0), 0.0, 1e-5));

    /* 4. Wake from sleep after 37m 19.6s (now at :12.600).
     * Must refresh immediately and re-arm to 47.4s (next :00.000). */
    env.nowSec += (37.0 * 60.0) + 19.6;
    SUIClockSchedulerOnSystemEvent(&sched, SUI_CLOCK_EVENT_WAKE);
    assert(env.refreshCalls == 4);
    assert(env.lastReason == SUI_CLOCK_EVENT_WAKE);
    assert(approx_eq(env.lastDelaySec, 47.4, 1e-5));
    assert(approx_eq(fmod(env.nextFireEpochSec, 60.0), 0.0, 1e-5));

    /* 5. Time zone change at :41.250: must refresh with TZ reason and re-arm to 18.75s. */
    env.nowSec += 28.65;
    SUIClockSchedulerOnSystemEvent(&sched, SUI_CLOCK_EVENT_TIMEZONE_CHANGE);
    assert(env.refreshCalls == 5);
    assert(env.lastReason == SUI_CLOCK_EVENT_TIMEZONE_CHANGE);
    assert(approx_eq(env.lastDelaySec, 18.75, 1e-5));
    assert(approx_eq(fmod(env.nextFireEpochSec, 60.0), 0.0, 1e-5));

    /* 6. Stopped scheduler ignores late fires and notifications. */
    int prevRearm = env.rearmCalls;
    int prevRefresh = env.refreshCalls;
    SUIClockSchedulerStop(&sched);
    SUIClockSchedulerOnTimerFire(&sched);
    SUIClockSchedulerOnSystemEvent(&sched, SUI_CLOCK_EVENT_CLOCK_CHANGE);
    SUIClockSchedulerOnSystemEvent(&sched, SUI_CLOCK_EVENT_WAKE);
    assert(env.rearmCalls == prevRearm);
    assert(env.refreshCalls == prevRefresh);

    printf("PASS: test_clock_step_forward_backward_wake_and_tz\n");
}

int main(void) {
    test_seconds_until_next_minute();
    test_minute_fire_rearms_to_boundary();
    test_clock_step_forward_backward_wake_and_tz();
    printf("ALL SUI CLOCK TIMER TESTS PASSED\n");
    return 0;
}
