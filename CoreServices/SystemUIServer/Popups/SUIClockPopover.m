/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "SUIClockPopover.h"

#include <HarmonyShellUI/HSUIStyle.h>
#include <eden/HarmonyMetrics.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef HSUI_HOST_TEST
#include "SUIAppState.h"
#endif

struct SUIClockPopover {
    pthread_mutex_t lock;
    SUIClockBackendOps backend;

    SUIPopoverHost *host;
    bool open;

    struct tm currentTm;
    bool hasTm;
    SUIClockCalendarInfo calInfo;
    char timeStr[32];
    char dateStr[64];
    char tzStr[32];
    char monthYearStr[48];

    bool settingsHovered;
    bool settingsFocused;
    SUIClockLayout lastLayout;
};

static const char *const kClockMonthNames[12] = {
    "January", "February", "March",     "April",   "May",      "June",
    "July",    "August",   "September", "October", "November", "December",
};

static const char *const kClockWeekdayFull[7] = {
    "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday",
};

static const char *const kClockWeekdayShort[7] = {
    "Su", "Mo", "Tu", "We", "Th", "Fr", "Sa",
};

bool SUIClockIsLeapYear(int year) {
    return (year % 4 == 0) && ((year % 100 != 0) || (year % 400 == 0));
}

int SUIClockDaysInMonth(int year, int month) {
    static const int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12)
        return 30;
    if (month == 2 && SUIClockIsLeapYear(year))
        return 29;
    return kDays[month - 1];
}

int SUIClockFirstWeekdayOfMonth(int year, int month) {
    /* Sakamoto's algorithm: returns 0 = Sunday .. 6 = Saturday for day 1. */
    static const int kOffsets[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (month < 1 || month > 12)
        return 0;
    int y = year;
    if (month < 3)
        y -= 1;
    int w = (y + y / 4 - y / 100 + y / 400 + kOffsets[month - 1] + 1) % 7;
    if (w < 0)
        w += 7;
    return w;
}

static bool sui_clock_live_get_time(void *ctx, struct tm *outLocalTm) {
    (void)ctx;
    if (!outLocalTm)
        return false;
    time_t now = time(NULL);
    return localtime_r(&now, outLocalTm) != NULL;
}

static void sui_clock_live_open_settings(void *ctx) {
    (void)ctx;
#ifndef HSUI_HOST_TEST
    (void)sui_open_system_settings_page("about");
#endif
}

static void sui_clock_format_locked(SUIClockPopover *pop, const struct tm *tmVal) {
    int year = tmVal->tm_year + 1900;
    int month = tmVal->tm_mon + 1;
    if (month < 1)
        month = 1;
    if (month > 12)
        month = 12;
    int days = SUIClockDaysInMonth(year, month);
    int day = tmVal->tm_mday;
    if (day < 1)
        day = 1;
    if (day > days)
        day = days;
    int firstWday = SUIClockFirstWeekdayOfMonth(year, month);
    int totalSlots = firstWday + days;
    int numRows = (totalSlots + 6) / 7;
    if (numRows < 4)
        numRows = 4;
    if (numRows > 6)
        numRows = 6;

    pop->calInfo.year = year;
    pop->calInfo.month = month;
    pop->calInfo.today = day;
    pop->calInfo.daysInMonth = days;
    pop->calInfo.firstWeekday = firstWday;
    pop->calInfo.numRows = numRows;

    int hour = tmVal->tm_hour;
    if (hour < 0 || hour > 23)
        hour = 0;
    int min = tmVal->tm_min;
    if (min < 0 || min > 59)
        min = 0;
    int h12 = hour % 12;
    if (h12 == 0)
        h12 = 12;
    const char *ampm = (hour >= 12) ? "PM" : "AM";
    snprintf(pop->timeStr, sizeof(pop->timeStr), "%d:%02d %s", h12, min, ampm);

    int wday = (firstWday + (day - 1)) % 7;
    snprintf(pop->dateStr, sizeof(pop->dateStr), "%s, %s %d, %d", kClockWeekdayFull[wday],
             kClockMonthNames[month - 1], day, year);
    snprintf(pop->monthYearStr, sizeof(pop->monthYearStr), "%s %d", kClockMonthNames[month - 1],
             year);

    const char *tzn = (tmVal->tm_zone && tmVal->tm_zone[0]) ? tmVal->tm_zone : "UTC";
    snprintf(pop->tzStr, sizeof(pop->tzStr), "%.30s", tzn);
}

static bool sui_clock_refresh_locked(SUIClockPopover *pop) {
    struct tm tmVal;
    memset(&tmVal, 0, sizeof(tmVal));
    bool ok = false;
    if (pop->backend.getCurrentTime)
        ok = pop->backend.getCurrentTime(pop->backend.ctx, &tmVal);
    else
        ok = sui_clock_live_get_time(NULL, &tmVal);
    if (!ok) {
        if (pop->hasTm)
            return false;
        tmVal.tm_year = 2026 - 1900;
        tmVal.tm_mon = 0;
        tmVal.tm_mday = 1;
        tmVal.tm_hour = 12;
        tmVal.tm_min = 0;
        tmVal.tm_zone = "UTC";
    }

    char prevTime[32], prevDate[64], prevTz[32];
    memcpy(prevTime, pop->timeStr, sizeof(prevTime));
    memcpy(prevDate, pop->dateStr, sizeof(prevDate));
    memcpy(prevTz, pop->tzStr, sizeof(prevTz));

    pop->currentTm = tmVal;
    pop->hasTm = true;
    sui_clock_format_locked(pop, &tmVal);

    return (strcmp(prevTime, pop->timeStr) != 0 || strcmp(prevDate, pop->dateStr) != 0 ||
            strcmp(prevTz, pop->tzStr) != 0);
}

static void sui_clock_compute_layout(const HSUITheme *theme, const SUIClockCalendarInfo *cal,
                                     SUIClockLayout *out) {
    memset(out, 0, sizeof(*out));
    if (!theme || !cal)
        return;

    double padX = theme->metrics.cardInset > 0.0 ? theme->metrics.cardInset : HM_SPACING_MD_PT;
    double padY = HM_SPACING_SM_PT + 2.0;
    double gapS = theme->metrics.spacingUnit > 0.0 ? theme->metrics.spacingUnit : HM_SPACING_SM_PT;
    double width = SUI_CLOCK_POPOVER_WIDTH_PT;
    double innerW = width - 2.0 * padX;

    out->valid = true;
    out->widthPt = width;
    out->cornerRadiusPt = HSUIThemeCornerRadiusForSurface(theme, HM_SHELL_SURFACE_POPOVER);
    out->paddingXPt = padX;
    out->paddingYPt = padY;

    double y = padY;

    /* Header row: icon + "Date & Time" + timezone */
    out->headerRectPt = HSUIRectMake(padX, y, innerW, 22.0);
    y += 22.0 + HM_SPACING_XS_PT;

    /* Large current time + full date */
    out->timeRectPt = HSUIRectMake(padX, y, innerW, 26.0);
    y += 26.0 + 2.0;
    out->dateRectPt = HSUIRectMake(padX, y, innerW, 18.0);
    y += 18.0 + gapS;

    /* Divider before calendar */
    out->headerSepYPt = y;
    y += 1.0 + gapS;

    /* Month + Year header */
    out->monthHeaderRectPt = HSUIRectMake(padX, y, innerW, 20.0);
    y += 20.0 + HM_SPACING_XS_PT;

    /* 7-column weekday header */
    double colW = innerW / 7.0;
    double wdayH = 18.0;
    for (int c = 0; c < 7; c++) {
        out->weekdayRectsPt[c] = HSUIRectMake(padX + (double)c * colW, y, colW, wdayH);
    }
    y += wdayH + 2.0;

    /* Day grid (4..6 rows) */
    double cellH = 22.0;
    int days = cal->daysInMonth;
    if (days > SUI_CLOCK_MAX_DAYS)
        days = SUI_CLOCK_MAX_DAYS;
    if (days < 0)
        days = 0;
    out->dayCount = days;
    out->todayIndex = (cal->today >= 1 && cal->today <= days) ? (cal->today - 1) : -1;

    int numRows = cal->numRows;
    if (numRows < 4)
        numRows = 4;
    if (numRows > 6)
        numRows = 6;

    for (int d = 0; d < days; d++) {
        int slot = cal->firstWeekday + d;
        int row = slot / 7;
        int col = slot % 7;
        out->dayCellsPt[d] =
            HSUIRectMake(padX + (double)col * colW, y + (double)row * cellH, colW, cellH);
    }
    y += (double)numRows * cellH + gapS;

    /* Divider before footer */
    out->footerSepYPt = y;
    y += 1.0 + HM_SPACING_XS_PT;

    /* Interactive footer row: Date & Time Settings... */
    double rowH = 28.0;
    if (rowH < HM_MIN_HIT_TARGET_PT)
        rowH = HM_MIN_HIT_TARGET_PT;
    out->settingsRowRectPt = HSUIRectMake(padX - 4.0, y, innerW + 8.0, rowH);
    out->settingsHitRectPt = out->settingsRowRectPt;
    y += rowH + padY;

    out->totalHeightPt = ceil(y);
}

/* ==========================================================================
 * SUIPopoverProvider Callbacks
 * ========================================================================== */

static void sui_clock_on_open(void *ctx, SUIPopoverHost *host) {
    SUIClockPopover *pop = (SUIClockPopover *)ctx;
    if (!pop)
        return;
    pthread_mutex_lock(&pop->lock);
    pop->host = host;
    pop->open = true;
    pop->settingsHovered = false;
    pop->settingsFocused = false;
    (void)sui_clock_refresh_locked(pop);
    pthread_mutex_unlock(&pop->lock);
}

static void sui_clock_on_close(void *ctx) {
    SUIClockPopover *pop = (SUIClockPopover *)ctx;
    if (!pop)
        return;
    pthread_mutex_lock(&pop->lock);
    pop->open = false;
    pop->settingsHovered = false;
    pop->settingsFocused = false;
    pthread_mutex_unlock(&pop->lock);
}

static void sui_clock_measure(void *ctx, const HSUITheme *theme, int *outWidthPt,
                              int *outHeightPt) {
    SUIClockPopover *pop = (SUIClockPopover *)ctx;
    if (!pop || !theme)
        return;
    pthread_mutex_lock(&pop->lock);
    if (!pop->hasTm)
        (void)sui_clock_refresh_locked(pop);
    SUIClockLayout layout;
    sui_clock_compute_layout(theme, &pop->calInfo, &layout);
    pop->lastLayout = layout;
    int w = (int)ceil(layout.widthPt);
    int h = (int)ceil(layout.totalHeightPt);
    pthread_mutex_unlock(&pop->lock);
    if (outWidthPt)
        *outWidthPt = w;
    if (outHeightPt)
        *outHeightPt = h;
}

static void sui_clock_draw(void *ctx, HSUICanvas *canvas, const HSUITheme *theme, int widthPt,
                           int heightPt) {
    SUIClockPopover *pop = (SUIClockPopover *)ctx;
    if (!pop || !canvas || !theme || !theme->valid)
        return;
    (void)widthPt;
    (void)heightPt;

    SUIClockLayout layout;
    SUIClockCalendarInfo cal;
    char timeStr[32], dateStr[64], tzStr[32], monthYearStr[48];
    bool hovered = false;
    bool focused = false;

    pthread_mutex_lock(&pop->lock);
    if (!pop->hasTm)
        (void)sui_clock_refresh_locked(pop);
    cal = pop->calInfo;
    sui_clock_compute_layout(theme, &cal, &layout);
    pop->lastLayout = layout;
    memcpy(timeStr, pop->timeStr, sizeof(timeStr));
    memcpy(dateStr, pop->dateStr, sizeof(dateStr));
    memcpy(tzStr, pop->tzStr, sizeof(tzStr));
    memcpy(monthYearStr, pop->monthYearStr, sizeof(monthYearStr));
    hovered = pop->settingsHovered;
    focused = pop->settingsFocused;
    pthread_mutex_unlock(&pop->lock);

    HSUIRectPt bounds = HSUIRectMake(0.0, 0.0, layout.widthPt, layout.totalHeightPt);
    HSUICanvasClear(canvas, HSUIColorFromRGBA8(0, 0, 0, 0));

    bool opaqueFill = theme->highContrast || (theme->metrics.bevelStrength > 0.0) ||
                      (strcmp(theme->styles.popoverStyle, "classic") == 0);
    HSUIColor bg = theme->palette.menuBackground;
    if (opaqueFill) {
        if (bg.a < 0.96)
            bg = HSUIColorWithAlpha(bg, 1.0);
    } else {
        bg = HSUIColorWithAlpha(bg, 0.22);
    }
    HSUICanvasFillRoundedRectPt(canvas, bounds, layout.cornerRadiusPt, bg);

    HSUIStyleResolve(theme->styles.popoverStyle)
        ->drawSurfaceAccent(canvas, theme, bounds, layout.cornerRadiusPt);

    double borderW = theme->metrics.borderWidth > 0.0 ? theme->metrics.borderWidth : 1.0;
    HSUICanvasStrokeRoundedRectPt(canvas, bounds, layout.cornerRadiusPt, borderW,
                                  theme->palette.separator);

    /* Header: clock icon + "Date & Time" + timezone caption */
    double iconCy = layout.headerRectPt.y + layout.headerRectPt.height * 0.5;
    (void)HSUICanvasDrawSymbol(canvas, layout.headerRectPt.x + 8.0, iconCy, "clock", 14.0,
                               theme->palette.label);
    double tzW =
        HSUICanvasMeasureText(tzStr, HM_FONT_CAPTION_PT, HSUIFontStyleMedium, canvas->scale);
    if (tzW > 84.0)
        tzW = 84.0;
    HSUIRectPt titleBox =
        HSUIRectMake(layout.headerRectPt.x + 22.0, layout.headerRectPt.y,
                     layout.headerRectPt.width - 26.0 - tzW, layout.headerRectPt.height);
    HSUICanvasDrawText(canvas, titleBox, "Date & Time", HM_FONT_BODY_PT, HSUIFontStyleSemibold,
                       HSUITextAlignLeft, theme->palette.label, true, NULL, NULL);
    HSUIRectPt tzBox = HSUIRectMake(layout.headerRectPt.x + layout.headerRectPt.width - tzW,
                                    layout.headerRectPt.y, tzW, layout.headerRectPt.height);
    HSUICanvasDrawText(canvas, tzBox, tzStr, HM_FONT_CAPTION_PT, HSUIFontStyleMedium,
                       HSUITextAlignRight, theme->palette.secondaryLabel, true, NULL, NULL);

    /* Large formatted current time & full date */
    HSUICanvasDrawText(canvas, layout.timeRectPt, timeStr, HM_FONT_TITLE2_PT, HSUIFontStyleBold,
                       HSUITextAlignLeft, theme->palette.label, true, NULL, NULL);
    HSUICanvasDrawText(canvas, layout.dateRectPt, dateStr, HM_FONT_BODY_PT - 1.0,
                       HSUIFontStyleRegular, HSUITextAlignLeft, theme->palette.secondaryLabel, true,
                       NULL, NULL);

    HSUICanvasDrawHairlineH(canvas, layout.paddingXPt, layout.headerSepYPt,
                            layout.widthPt - 2.0 * layout.paddingXPt, theme->palette.separator);

    /* Month & Year heading */
    double mCy = layout.monthHeaderRectPt.y + layout.monthHeaderRectPt.height * 0.5;
    (void)HSUICanvasDrawSymbol(canvas, layout.monthHeaderRectPt.x + 7.0, mCy, "calendar", 12.5,
                               theme->palette.secondaryLabel);
    HSUIRectPt monthTextBox =
        HSUIRectMake(layout.monthHeaderRectPt.x + 20.0, layout.monthHeaderRectPt.y,
                     layout.monthHeaderRectPt.width - 20.0, layout.monthHeaderRectPt.height);
    HSUICanvasDrawText(canvas, monthTextBox, monthYearStr, HM_FONT_BODY_PT - 0.5,
                       HSUIFontStyleSemibold, HSUITextAlignLeft, theme->palette.label, true, NULL,
                       NULL);

    /* Weekday headers */
    for (int c = 0; c < 7; c++) {
        HSUICanvasDrawText(canvas, layout.weekdayRectsPt[c], kClockWeekdayShort[c],
                           HM_FONT_CAPTION_PT, HSUIFontStyleSemibold, HSUITextAlignCenter,
                           theme->palette.secondaryLabel, false, NULL, NULL);
    }

    /* Month day cells */
    HSUIColor todayInk = HSUIThemeContrastingInk(theme, theme->palette.accent);
    for (int d = 0; d < layout.dayCount; d++) {
        char numBuf[8];
        snprintf(numBuf, sizeof(numBuf), "%d", d + 1);
        HSUIRectPt cell = layout.dayCellsPt[d];
        bool isToday = (d == layout.todayIndex);
        int col = (cal.firstWeekday + d) % 7;
        bool isWeekend = (col == 0 || col == 6);

        if (isToday) {
            double pillSide = (cell.height < cell.width) ? cell.height : cell.width;
            double cx = cell.x + cell.width * 0.5;
            double cy = cell.y + cell.height * 0.5;
            HSUIRectPt pill =
                HSUIRectMake(cx - pillSide * 0.5, cy - pillSide * 0.5, pillSide, pillSide);
            double pillRad = HSUIStyleResolve(theme->styles.buttonStyle)
                                 ->pillBadgeRadiusPt(theme, pillSide);
            HSUICanvasFillRoundedRectPt(canvas, pill, pillRad, theme->palette.accent);
            HSUICanvasDrawText(canvas, cell, numBuf, HM_FONT_CAPTION_PT, HSUIFontStyleBold,
                               HSUITextAlignCenter, todayInk, false, NULL, NULL);
        } else {
            HSUIColor ink = isWeekend ? theme->palette.secondaryLabel : theme->palette.label;
            HSUICanvasDrawText(canvas, cell, numBuf, HM_FONT_CAPTION_PT, HSUIFontStyleRegular,
                               HSUITextAlignCenter, ink, false, NULL, NULL);
        }
    }

    /* Footer separator + Settings row */
    HSUICanvasDrawHairlineH(canvas, layout.paddingXPt, layout.footerSepYPt,
                            layout.widthPt - 2.0 * layout.paddingXPt, theme->palette.separator);

    double rowRad = theme->metrics.controlCornerRadius > 0.0 ? theme->metrics.controlCornerRadius
                                                             : HM_CORNER_RADIUS_CONTROL_PT;
    HSUIColor rowTextInk = theme->palette.label;
    HSUIColor rowIconInk = theme->palette.secondaryLabel;
    if (hovered) {
        HSUICanvasFillRoundedRectPt(canvas, layout.settingsRowRectPt, rowRad,
                                    theme->palette.selectedContentBackground);
        rowTextInk = HSUIThemeContrastingInk(theme, theme->palette.selectedContentBackground);
        rowIconInk = rowTextInk;
    }
    if (focused) {
        HSUICanvasStrokeRoundedRectPt(canvas, layout.settingsRowRectPt, rowRad, 1.5,
                                      theme->palette.keyboardFocusIndicator);
    }

    double sCy = layout.settingsRowRectPt.y + layout.settingsRowRectPt.height * 0.5;
    (void)HSUICanvasDrawSymbol(canvas, layout.settingsRowRectPt.x + 12.0, sCy, "gearshape", 13.5,
                               rowIconInk);
    HSUIRectPt settingsText =
        HSUIRectMake(layout.settingsRowRectPt.x + 26.0, layout.settingsRowRectPt.y,
                     layout.settingsRowRectPt.width - 32.0, layout.settingsRowRectPt.height);
    HSUICanvasDrawText(canvas, settingsText, "Date & Time Settings...", HM_FONT_BODY_PT,
                       HSUIFontStyleRegular, HSUITextAlignLeft, rowTextInk, true, NULL, NULL);
}

static void sui_clock_activate_settings(SUIClockPopover *pop) {
    SUIPopoverHost *host = NULL;
    void (*openFn)(void *) = NULL;
    void *openCtx = NULL;

    pthread_mutex_lock(&pop->lock);
    host = pop->host;
    openFn = pop->backend.openDateTimeSettings;
    openCtx = pop->backend.ctx;
    pthread_mutex_unlock(&pop->lock);

    if (host)
        SUIPopoverHostClose(host);
    if (openFn)
        openFn(openCtx);
    else
        sui_clock_live_open_settings(NULL);
}

static bool sui_clock_pointer_down(void *ctx, double lx, double ly, bool *outCaptured) {
    SUIClockPopover *pop = (SUIClockPopover *)ctx;
    if (!pop)
        return false;
    if (outCaptured)
        *outCaptured = false;

    HSUIPointPt pt = {lx, ly};
    bool hitSettings = false;
    pthread_mutex_lock(&pop->lock);
    if (pop->lastLayout.valid && HSUIRectContainsPoint(pop->lastLayout.settingsHitRectPt, pt)) {
        hitSettings = true;
        pop->settingsFocused = true;
    }
    pthread_mutex_unlock(&pop->lock);

    if (hitSettings) {
        sui_clock_activate_settings(pop);
        return false;
    }
    return false;
}

static bool sui_clock_pointer_move(void *ctx, double lx, double ly, bool dragging) {
    (void)dragging;
    SUIClockPopover *pop = (SUIClockPopover *)ctx;
    if (!pop)
        return false;

    HSUIPointPt pt = {lx, ly};
    bool changed = false;
    pthread_mutex_lock(&pop->lock);
    bool nowHovered =
        pop->lastLayout.valid && HSUIRectContainsPoint(pop->lastLayout.settingsHitRectPt, pt);
    if (nowHovered != pop->settingsHovered) {
        pop->settingsHovered = nowHovered;
        changed = true;
    }
    pthread_mutex_unlock(&pop->lock);
    return changed;
}

static bool sui_clock_key_down(void *ctx, uint32_t hidUsage, uint32_t modifiers) {
    (void)modifiers;
    SUIClockPopover *pop = (SUIClockPopover *)ctx;
    if (!pop)
        return false;

    /* Esc (0x29): return false so SUIPopoverHost dismisses the popover. */
    if (hidUsage == 0x29)
        return false;

    /* Up/Down/Tab focuses the Settings footer row. */
    if (hidUsage == 0x52 || hidUsage == 0x51 || hidUsage == 0x2B) {
        pthread_mutex_lock(&pop->lock);
        bool changed = !pop->settingsFocused;
        pop->settingsFocused = true;
        pthread_mutex_unlock(&pop->lock);
        return changed;
    }

    /* Return (0x28 / 0x58) or Space (0x2C) activates Settings when focused. */
    if (hidUsage == 0x28 || hidUsage == 0x58 || hidUsage == 0x2C) {
        bool focused = false;
        pthread_mutex_lock(&pop->lock);
        focused = pop->settingsFocused;
        pthread_mutex_unlock(&pop->lock);
        if (focused) {
            sui_clock_activate_settings(pop);
            return true;
        }
    }
    return false;
}

/* ==========================================================================
 * Public Lifecycle & Inspection API
 * ========================================================================== */

SUIClockPopover *SUIClockPopoverCreate(const SUIClockPopoverConfig *config) {
    SUIClockPopover *pop = (SUIClockPopover *)calloc(1, sizeof(SUIClockPopover));
    if (!pop)
        return NULL;
    pthread_mutex_init(&pop->lock, NULL);
    if (config && config->backend)
        pop->backend = *config->backend;
    (void)sui_clock_refresh_locked(pop);
    return pop;
}

void SUIClockPopoverDestroy(SUIClockPopover *popover) {
    if (!popover)
        return;
    pthread_mutex_destroy(&popover->lock);
    free(popover);
}

SUIPopoverProvider SUIClockPopoverMakeProvider(SUIClockPopover *popover) {
    SUIPopoverProvider p;
    memset(&p, 0, sizeof(p));
    p.ctx = popover;
    p.onOpen = sui_clock_on_open;
    p.onClose = sui_clock_on_close;
    p.measure = sui_clock_measure;
    p.draw = sui_clock_draw;
    p.pointerDown = sui_clock_pointer_down;
    p.pointerMove = sui_clock_pointer_move;
    p.keyDown = sui_clock_key_down;
    return p;
}

bool SUIClockPopoverRefreshTime(SUIClockPopover *popover, bool forceRedraw) {
    if (!popover)
        return false;
    SUIPopoverHost *host = NULL;
    bool open = false;
    pthread_mutex_lock(&popover->lock);
    bool changed = sui_clock_refresh_locked(popover);
    if (changed || forceRedraw) {
        open = popover->open;
        host = popover->host;
    }
    pthread_mutex_unlock(&popover->lock);

    if (open && host)
        SUIPopoverHostRequestRedrawAsync(host);
    return changed;
}

bool SUIClockPopoverGetLastLayout(const SUIClockPopover *popover, SUIClockLayout *outLayout) {
    if (!popover || !outLayout)
        return false;
    SUIClockPopover *mut = (SUIClockPopover *)popover;
    pthread_mutex_lock(&mut->lock);
    bool valid = mut->lastLayout.valid;
    if (valid)
        *outLayout = mut->lastLayout;
    pthread_mutex_unlock(&mut->lock);
    return valid;
}

bool SUIClockPopoverGetCalendarInfo(const SUIClockPopover *popover, SUIClockCalendarInfo *outInfo) {
    if (!popover || !outInfo)
        return false;
    SUIClockPopover *mut = (SUIClockPopover *)popover;
    pthread_mutex_lock(&mut->lock);
    bool valid = mut->hasTm;
    if (valid)
        *outInfo = mut->calInfo;
    pthread_mutex_unlock(&mut->lock);
    return valid;
}

void SUIClockPopoverGetTimeStrings(const SUIClockPopover *popover, char *outTime, size_t timeSz,
                                   char *outDate, size_t dateSz, char *outTz, size_t tzSz) {
    if (!popover)
        return;
    SUIClockPopover *mut = (SUIClockPopover *)popover;
    pthread_mutex_lock(&mut->lock);
    if (outTime && timeSz > 0) {
        strncpy(outTime, mut->timeStr, timeSz - 1);
        outTime[timeSz - 1] = '\0';
    }
    if (outDate && dateSz > 0) {
        strncpy(outDate, mut->dateStr, dateSz - 1);
        outDate[dateSz - 1] = '\0';
    }
    if (outTz && tzSz > 0) {
        strncpy(outTz, mut->tzStr, tzSz - 1);
        outTz[tzSz - 1] = '\0';
    }
    pthread_mutex_unlock(&mut->lock);
}
