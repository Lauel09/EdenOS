/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef SUI_CLOCK_TIMER_H
#define SUI_CLOCK_TIMER_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum SUIClockEventKind {
    SUI_CLOCK_EVENT_START = 0,
    SUI_CLOCK_EVENT_TIMER_FIRE = 1,
    SUI_CLOCK_EVENT_CLOCK_CHANGE = 2,
    SUI_CLOCK_EVENT_WAKE = 3,
    SUI_CLOCK_EVENT_TIMEZONE_CHANGE = 4
} SUIClockEventKind;

typedef struct SUIClockSchedulerOps {
    void *ctx;
    double (*nowEpochSec)(void *ctx);
    void (*rearmAfterSec)(void *ctx, double delaySec);
    void (*refreshClock)(void *ctx, SUIClockEventKind reason);
} SUIClockSchedulerOps;

typedef struct SUIClockScheduler {
    SUIClockSchedulerOps ops;
    bool active;
    double lastArmedEpochSec;
    double lastArmedDelaySec;
    uint64_t rearmCount;
    uint64_t refreshCount;
} SUIClockScheduler;

/*
 * Return seconds remaining until the next wall-clock minute boundary (:00.000)
 * given a POSIX epoch timestamp in seconds (fractional seconds supported).
 * Always returns a finite value in [0.005, 60.0].
 */
double SUIClockSecondsUntilNextMinute(double epochSec);

/* Initialize the scheduler (inactive until SUIClockSchedulerStart). */
void SUIClockSchedulerInit(SUIClockScheduler *sched, const SUIClockSchedulerOps *ops);

/* Arm the first minute-boundary timer without forcing a redundant refresh. */
void SUIClockSchedulerStart(SUIClockScheduler *sched);

/* Stop the scheduler so subsequent timer fires or notifications are ignored. */
void SUIClockSchedulerStop(SUIClockScheduler *sched);

/*
 * Handle a timer fire: refreshes clock display, then reads the current wall
 * clock and re-arms to the exact next minute boundary (eliminating drift from
 * scheduler jitter or missed ticks).
 */
void SUIClockSchedulerOnTimerFire(SUIClockScheduler *sched);

/*
 * Handle an external time discontinuity (clock step / NTP adjustment, system
 * wake from sleep, or time zone change): refreshes clock display immediately
 * and re-arms the timer to the exact next minute boundary.
 */
void SUIClockSchedulerOnSystemEvent(SUIClockScheduler *sched, SUIClockEventKind reason);

#ifdef __cplusplus
}
#endif

#endif /* SUI_CLOCK_TIMER_H */
