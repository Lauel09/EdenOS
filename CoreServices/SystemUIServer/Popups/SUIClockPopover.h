/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef SUI_CLOCK_POPOVER_H
#define SUI_CLOCK_POPOVER_H

#include "SUIPopoverHost.h"

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SUI_CLOCK_POPOVER_WIDTH_PT 272.0
#define SUI_CLOCK_MAX_DAYS 31

typedef struct SUIClockBackendOps {
    void *ctx;
    /* Populate local time. NULL = live time(NULL) + localtime_r(). */
    bool (*getCurrentTime)(void *ctx, struct tm *outLocalTm);
    /* Launch/focus Date & Time settings. NULL = live sui_open_system_settings(). */
    void (*openDateTimeSettings)(void *ctx);
} SUIClockBackendOps;

typedef struct SUIClockPopoverConfig {
    const SUIClockBackendOps *backend; /* NULL = live system clock + Settings */
} SUIClockPopoverConfig;

typedef struct SUIClockCalendarInfo {
    int year;         /* e.g. 2026 */
    int month;        /* 1..12 */
    int today;        /* 1..31 */
    int daysInMonth;  /* 28..31 */
    int firstWeekday; /* 0 = Sunday .. 6 = Saturday */
    int numRows;      /* 4..6 calendar rows */
} SUIClockCalendarInfo;

/*
 * Single-pass layout result shared between drawing and hit-testing.
 * Every drawn region and interactive target comes from this struct.
 */
typedef struct SUIClockLayout {
    bool valid;
    double widthPt;
    double totalHeightPt;
    double cornerRadiusPt;
    double paddingXPt;
    double paddingYPt;

    HSUIRectPt headerRectPt;
    HSUIRectPt timeRectPt;
    HSUIRectPt dateRectPt;
    double headerSepYPt;

    HSUIRectPt monthHeaderRectPt;
    HSUIRectPt weekdayRectsPt[7];
    HSUIRectPt dayCellsPt[SUI_CLOCK_MAX_DAYS];
    int dayCount;
    int todayIndex; /* 0-based index into dayCellsPt, or -1 */

    double footerSepYPt;
    HSUIRectPt settingsRowRectPt;
    HSUIRectPt settingsHitRectPt;
} SUIClockLayout;

typedef struct SUIClockPopover SUIClockPopover;

SUIClockPopover *SUIClockPopoverCreate(const SUIClockPopoverConfig *config);
void SUIClockPopoverDestroy(SUIClockPopover *popover);

SUIPopoverProvider SUIClockPopoverMakeProvider(SUIClockPopover *popover);

/*
 * Re-read the clock from the backend. If the displayed minute, date, or
 * timezone changed (or if forceRedraw is true) and the popover is open,
 * requests an async redraw via SUIPopoverHostRequestRedrawAsync().
 * Returns true if the displayed clock/date state changed.
 */
bool SUIClockPopoverRefreshTime(SUIClockPopover *popover, bool forceRedraw);

/* Pure calendar helpers (exposed for unit tests). */
bool SUIClockIsLeapYear(int year);
int SUIClockDaysInMonth(int year, int month);
int SUIClockFirstWeekdayOfMonth(int year, int month);

/* State & layout inspection (for unit tests and offscreen render harness). */
bool SUIClockPopoverGetLastLayout(const SUIClockPopover *popover, SUIClockLayout *outLayout);
bool SUIClockPopoverGetCalendarInfo(const SUIClockPopover *popover, SUIClockCalendarInfo *outInfo);
void SUIClockPopoverGetTimeStrings(const SUIClockPopover *popover, char *outTime, size_t timeSz,
                                   char *outDate, size_t dateSz, char *outTz, size_t tzSz);

#ifdef __cplusplus
}
#endif

#endif /* SUI_CLOCK_POPOVER_H */
