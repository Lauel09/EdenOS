/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "SUIClockTimer.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#define SUI_CLOCK_MIN_DELAY_SEC 0.005
#define SUI_CLOCK_MINUTE_SEC 60.0

double SUIClockSecondsUntilNextMinute(double epochSec) {
    if (!isfinite(epochSec)) {
        return SUI_CLOCK_MINUTE_SEC;
    }
    double rem = fmod(epochSec, SUI_CLOCK_MINUTE_SEC);
    if (rem < 0.0) {
        rem += SUI_CLOCK_MINUTE_SEC;
    }
    /* Exact boundary (e.g. 120.000000): wait a full minute for the next boundary. */
    if (rem < 1e-6) {
        return SUI_CLOCK_MINUTE_SEC;
    }
    double delay = SUI_CLOCK_MINUTE_SEC - rem;
    if (!isfinite(delay) || delay > SUI_CLOCK_MINUTE_SEC) {
        return SUI_CLOCK_MINUTE_SEC;
    }
    /* If woken fractionally before the minute rolls over (e.g. 59.998s), wait
     * briefly so the next fire lands cleanly past :00 without skipping a minute. */
    if (delay < SUI_CLOCK_MIN_DELAY_SEC) {
        return SUI_CLOCK_MIN_DELAY_SEC;
    }
    return delay;
}

static void sui_clock_rearm_now(SUIClockScheduler *sched) {
    if (!sched || !sched->active || !sched->ops.nowEpochSec) {
        return;
    }
    double now = sched->ops.nowEpochSec(sched->ops.ctx);
    double delay = SUIClockSecondsUntilNextMinute(now);
    sched->lastArmedEpochSec = now;
    sched->lastArmedDelaySec = delay;
    sched->rearmCount++;
    if (sched->ops.rearmAfterSec) {
        sched->ops.rearmAfterSec(sched->ops.ctx, delay);
    }
}

void SUIClockSchedulerInit(SUIClockScheduler *sched, const SUIClockSchedulerOps *ops) {
    if (!sched) {
        return;
    }
    memset(sched, 0, sizeof(*sched));
    if (ops) {
        sched->ops = *ops;
    }
}

void SUIClockSchedulerStart(SUIClockScheduler *sched) {
    if (!sched) {
        return;
    }
    sched->active = true;
    sui_clock_rearm_now(sched);
}

void SUIClockSchedulerStop(SUIClockScheduler *sched) {
    if (!sched) {
        return;
    }
    sched->active = false;
}

void SUIClockSchedulerOnTimerFire(SUIClockScheduler *sched) {
    if (!sched || !sched->active) {
        return;
    }
    if (sched->ops.refreshClock) {
        sched->ops.refreshClock(sched->ops.ctx, SUI_CLOCK_EVENT_TIMER_FIRE);
    }
    sched->refreshCount++;
    sui_clock_rearm_now(sched);
}

void SUIClockSchedulerOnSystemEvent(SUIClockScheduler *sched, SUIClockEventKind reason) {
    if (!sched || !sched->active) {
        return;
    }
    if (sched->ops.refreshClock) {
        sched->ops.refreshClock(sched->ops.ctx, reason);
    }
    sched->refreshCount++;
    sui_clock_rearm_now(sched);
}
