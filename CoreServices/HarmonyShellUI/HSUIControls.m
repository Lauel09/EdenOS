/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Foundation/Foundation.h>

#include "HSUIControls.h"
#include "HSUIStyle.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ==========================================================================
 * Secure Memory Wipe & Allocator Helpers (Correction C: NEVER realloc)
 * ========================================================================== */

static void hsui_secure_zero(void *ptr, size_t len) {
    if (!ptr || len == 0) {
        return;
    }
    volatile unsigned char *p = (volatile unsigned char *)ptr;
    while (len--) {
        *p++ = 0u;
    }
}

static void *hsui_tf_alloc(const HSUITextFieldState *field, size_t size) {
    if (field && field->allocator.allocFn) {
        return field->allocator.allocFn(field->allocator.ctx, size);
    }
    return malloc(size);
}

static void hsui_tf_free(const HSUITextFieldState *field, void *ptr, size_t size) {
    if (!ptr) {
        return;
    }
    if (field && field->allocator.freeFn) {
        field->allocator.freeFn(field->allocator.ctx, ptr, size);
    } else {
        free(ptr);
    }
}

/* ==========================================================================
 * HSUITextFieldState Implementation (UTF-8 Caret + Zero-Realloc Wipe)
 * ========================================================================== */

bool HSUITextFieldInit(HSUITextFieldState *field, bool secure, size_t maxBytes,
                       const HSUITextFieldAllocator *allocator) {
    if (!field) {
        return false;
    }
    memset(field, 0, sizeof(*field));
    if (allocator) {
        field->allocator = *allocator;
    }
    field->secure = secure;
    field->maxBytes = (maxBytes > 0) ? maxBytes : HSUI_TEXTFIELD_DEFAULT_MAX_BYTES;
    size_t initialCap = HSUI_TEXTFIELD_DEFAULT_INITIAL_CAP;
    if (initialCap > field->maxBytes + 1u) {
        initialCap = field->maxBytes + 1u;
    }
    if (initialCap < 2u) {
        initialCap = 2u;
    }
    char *buf = (char *)hsui_tf_alloc(field, initialCap);
    if (!buf) {
        return false;
    }
    hsui_secure_zero(buf, initialCap);
    field->buffer = buf;
    field->capacity = initialCap;
    field->byteLen = 0;
    field->caretByteOffset = 0;
    return true;
}

void HSUITextFieldDestroy(HSUITextFieldState *field) {
    if (!field) {
        return;
    }
    if (field->buffer) {
        hsui_secure_zero(field->buffer, field->capacity);
        hsui_tf_free(field, field->buffer, field->capacity);
        field->buffer = NULL;
    }
    field->byteLen = 0;
    field->capacity = 0;
    field->caretByteOffset = 0;
}

void HSUITextFieldClear(HSUITextFieldState *field) {
    if (!field) {
        return;
    }
    if (field->buffer && field->capacity > 0) {
        hsui_secure_zero(field->buffer, field->capacity);
    }
    field->byteLen = 0;
    field->caretByteOffset = 0;
}

static bool hsui_tf_grow(HSUITextFieldState *field, size_t minCapacity) {
    if (!field || minCapacity <= field->capacity) {
        return true;
    }
    size_t maxCap = field->maxBytes + 1u;
    if (minCapacity > maxCap) {
        return false;
    }
    size_t newCap = field->capacity ? field->capacity : HSUI_TEXTFIELD_DEFAULT_INITIAL_CAP;
    while (newCap < minCapacity) {
        if (newCap > maxCap / 2u) {
            newCap = maxCap;
            break;
        }
        newCap *= 2u;
    }
    if (newCap < minCapacity) {
        newCap = minCapacity;
    }

    /* Correction C: NEVER realloc(). Allocate new, copy, wipe old, free old. */
    char *newBuf = (char *)hsui_tf_alloc(field, newCap);
    if (!newBuf) {
        return false;
    }
    hsui_secure_zero(newBuf, newCap);
    if (field->buffer && field->byteLen > 0) {
        memcpy(newBuf, field->buffer, field->byteLen);
    }
    newBuf[field->byteLen] = '\0';

    char *oldBuf = field->buffer;
    size_t oldCap = field->capacity;
    field->buffer = newBuf;
    field->capacity = newCap;

    if (oldBuf) {
        hsui_secure_zero(oldBuf, oldCap);
        hsui_tf_free(field, oldBuf, oldCap);
    }
    return true;
}

static size_t hsui_utf8_prev_boundary(const char *s, size_t pos) {
    if (!s || pos == 0) {
        return 0;
    }
    size_t i = pos - 1u;
    while (i > 0 && (((unsigned char)s[i] & 0xC0u) == 0x80u)) {
        i--;
    }
    return i;
}

static size_t hsui_utf8_next_boundary(const char *s, size_t len, size_t pos) {
    if (!s || pos >= len) {
        return len;
    }
    size_t i = pos + 1u;
    while (i < len && (((unsigned char)s[i] & 0xC0u) == 0x80u)) {
        i++;
    }
    return i;
}

static size_t hsui_utf8_codepoint_count(const char *s, size_t byteLen) {
    size_t count = 0;
    for (size_t i = 0; i < byteLen; i++) {
        if (((unsigned char)s[i] & 0xC0u) != 0x80u) {
            count++;
        }
    }
    return count;
}

bool HSUITextFieldInsertText(HSUITextFieldState *field, const char *utf8, size_t byteLen) {
    if (!field || !field->buffer || !utf8) {
        return false;
    }
    if (byteLen == 0) {
        return true;
    }

    /* Strip CR/LF/NUL control characters so pasted text stays single-line clean. */
    size_t cleanLen = 0;
    for (size_t i = 0; i < byteLen; i++) {
        unsigned char ch = (unsigned char)utf8[i];
        if (ch == '\0' || ch == '\r' || ch == '\n') {
            continue;
        }
        cleanLen++;
    }
    if (cleanLen == 0) {
        return true;
    }
    if (cleanLen > field->maxBytes || field->byteLen > field->maxBytes - cleanLen) {
        return false;
    }

    size_t neededCap = field->byteLen + cleanLen + 1u;
    if (!hsui_tf_grow(field, neededCap)) {
        return false;
    }

    if (field->caretByteOffset > field->byteLen) {
        field->caretByteOffset = field->byteLen;
    }
    size_t tailLen = field->byteLen - field->caretByteOffset;
    if (tailLen > 0) {
        memmove(field->buffer + field->caretByteOffset + cleanLen,
                field->buffer + field->caretByteOffset, tailLen);
    }

    size_t writePos = field->caretByteOffset;
    for (size_t i = 0; i < byteLen; i++) {
        unsigned char ch = (unsigned char)utf8[i];
        if (ch == '\0' || ch == '\r' || ch == '\n') {
            continue;
        }
        field->buffer[writePos++] = (char)ch;
    }
    field->byteLen += cleanLen;
    field->caretByteOffset += cleanLen;
    field->buffer[field->byteLen] = '\0';
    return true;
}

void HSUITextFieldMoveCaretLeft(HSUITextFieldState *field) {
    if (!field || !field->buffer) {
        return;
    }
    field->caretByteOffset = hsui_utf8_prev_boundary(field->buffer, field->caretByteOffset);
}

void HSUITextFieldMoveCaretRight(HSUITextFieldState *field) {
    if (!field || !field->buffer) {
        return;
    }
    field->caretByteOffset =
        hsui_utf8_next_boundary(field->buffer, field->byteLen, field->caretByteOffset);
}

void HSUITextFieldMoveCaretHome(HSUITextFieldState *field) {
    if (!field) {
        return;
    }
    field->caretByteOffset = 0;
}

void HSUITextFieldMoveCaretEnd(HSUITextFieldState *field) {
    if (!field) {
        return;
    }
    field->caretByteOffset = field->byteLen;
}

bool HSUITextFieldDeleteBackward(HSUITextFieldState *field) {
    if (!field || !field->buffer || field->caretByteOffset == 0 || field->byteLen == 0) {
        return false;
    }
    size_t prev = hsui_utf8_prev_boundary(field->buffer, field->caretByteOffset);
    size_t delLen = field->caretByteOffset - prev;
    size_t tailLen = field->byteLen - field->caretByteOffset;
    if (tailLen > 0) {
        memmove(field->buffer + prev, field->buffer + field->caretByteOffset, tailLen);
    }
    field->byteLen -= delLen;
    field->caretByteOffset = prev;
    /* Wipe vacated tail bytes immediately (important for secure passwords). */
    hsui_secure_zero(field->buffer + field->byteLen, delLen + 1u);
    return true;
}

bool HSUITextFieldDeleteForward(HSUITextFieldState *field) {
    if (!field || !field->buffer || field->caretByteOffset >= field->byteLen) {
        return false;
    }
    size_t next = hsui_utf8_next_boundary(field->buffer, field->byteLen, field->caretByteOffset);
    size_t delLen = next - field->caretByteOffset;
    size_t tailLen = field->byteLen - next;
    if (tailLen > 0) {
        memmove(field->buffer + field->caretByteOffset, field->buffer + next, tailLen);
    }
    field->byteLen -= delLen;
    hsui_secure_zero(field->buffer + field->byteLen, delLen + 1u);
    return true;
}

const char *HSUITextFieldGetText(const HSUITextFieldState *field) {
    if (!field || !field->buffer) {
        return "";
    }
    return field->buffer;
}

/* ==========================================================================
 * Slider Value Helpers
 * ========================================================================== */

static void hsui_slider_bounds(const HSUIPopoverItem *item, double *outMin, double *outMax,
                               double *outStep) {
    double lo = (item && isfinite(item->sliderMin)) ? item->sliderMin : 0.0;
    double hi = (item && isfinite(item->sliderMax)) ? item->sliderMax : 1.0;
    if (hi <= lo) {
        lo = 0.0;
        hi = 1.0;
    }
    double step = (item && isfinite(item->sliderStep) && item->sliderStep > 0.0)
                      ? item->sliderStep
                      : ((hi - lo) * 0.05);
    *outMin = lo;
    *outMax = hi;
    *outStep = step;
}

static double hsui_slider_clamp(const HSUIPopoverItem *item, double v) {
    double lo = 0.0, hi = 1.0, step = 0.05;
    hsui_slider_bounds(item, &lo, &hi, &step);
    if (!isfinite(v) || v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

static double hsui_slider_fraction(const HSUIPopoverItem *item) {
    double lo = 0.0, hi = 1.0, step = 0.05;
    hsui_slider_bounds(item, &lo, &hi, &step);
    double v = hsui_slider_clamp(item, item ? item->sliderValue : lo);
    return (hi > lo) ? ((v - lo) / (hi - lo)) : 0.0;
}

static double hsui_slider_value_from_x(const HSUIPopoverItem *item, HSUIRectPt trackRect,
                                       double xPt) {
    double lo = 0.0, hi = 1.0, step = 0.05;
    hsui_slider_bounds(item, &lo, &hi, &step);
    if (trackRect.width <= 0.0) {
        return lo;
    }
    double frac = (xPt - trackRect.x) / trackRect.width;
    if (frac < 0.0) {
        frac = 0.0;
    }
    if (frac > 1.0) {
        frac = 1.0;
    }
    return lo + frac * (hi - lo);
}

/* ==========================================================================
 * Single-Pass Layout Engine (Shared by Drawing & Hit Testing)
 * ========================================================================== */

bool HSUIPopoverLayoutCompute(const HSUITheme *theme, uint32_t surfaceKind, double widthPt,
                              const HSUIPopoverItem *items, size_t itemCount,
                              HSUILayoutResult *outLayout) {
    if (!theme || !theme->valid || !outLayout || !isfinite(widthPt) || widthPt <= 0.0) {
        return false;
    }
    if (itemCount > HSUI_LAYOUT_MAX_ITEMS || (itemCount > 0 && !items)) {
        return false;
    }

    memset(outLayout, 0, sizeof(*outLayout));
    double unit =
        (theme->metrics.spacingUnit > 0.0) ? theme->metrics.spacingUnit : HM_SPACING_XS_PT;
    double padX = (surfaceKind == HM_SHELL_SURFACE_MENU) ? (unit * 1.5) : HM_SPACING_MD_PT;
    double padY = (surfaceKind == HM_SHELL_SURFACE_MENU) ? (unit * 1.5) : HM_SPACING_SM_PT;
    double gap = (surfaceKind == HM_SHELL_SURFACE_MENU) ? (unit * 0.5) : (unit * 1.0);
    double contentW = widthPt - 2.0 * padX;
    if (contentW < HM_MIN_HIT_TARGET_PT) {
        contentW = HM_MIN_HIT_TARGET_PT;
    }

    outLayout->valid = true;
    outLayout->surfaceKind = surfaceKind;
    outLayout->widthPt = widthPt;
    outLayout->cornerRadiusPt = HSUIThemeCornerRadiusForSurface(theme, surfaceKind);
    outLayout->paddingXPt = padX;
    outLayout->paddingYPt = padY;
    outLayout->itemCount = itemCount;

    bool hasMenuLeadingCol = false;
    for (size_t i = 0; i < itemCount; i++) {
        if (items[i].kind == HSUIControlKindMenuRow &&
            (items[i].checked || (items[i].symbolName && items[i].symbolName[0] != '\0'))) {
            hasMenuLeadingCol = true;
            break;
        }
    }

    double y = padY;
    for (size_t i = 0; i < itemCount; i++) {
        const HSUIPopoverItem *src = &items[i];
        HSUILayoutItem *dst = &outLayout->items[i];
        dst->kind = src->kind;
        dst->itemId = src->itemId;
        dst->enabled = src->enabled;

        switch (src->kind) {
        case HSUIControlKindHeader: {
            double rowH = HM_MIN_HIT_TARGET_PT + unit;
            dst->interactive = false;
            dst->framePt = HSUIRectMake(padX, y, contentW, rowH);
            dst->hitRectPt = HSUIRectMake(0, 0, 0, 0);

            double x = padX;
            double remW = contentW;
            if (src->symbolName && src->symbolName[0] != '\0') {
                double iconSz = theme->metrics.titlebarFontSize + unit;
                dst->iconRectPt = HSUIRectMake(x, y + (rowH - iconSz) * 0.5, iconSz, iconSz);
                x += iconSz + HM_SPACING_SM_PT;
                remW -= (iconSz + HM_SPACING_SM_PT);
            }
            if (src->secondaryText && src->secondaryText[0] != '\0') {
                double secW = contentW * 0.35;
                if (secW > remW * 0.45) {
                    secW = remW * 0.45;
                }
                dst->secondaryRectPt = HSUIRectMake(padX + contentW - secW, y, secW, rowH);
                remW -= (secW + HM_SPACING_SM_PT);
            }
            dst->primaryRectPt = HSUIRectMake(x, y, remW > 0.0 ? remW : 0.0, rowH);
            y += rowH + gap;
            break;
        }

        case HSUIControlKindSeparator: {
            double lineH = 1.0;
            double rowH = HM_SPACING_SM_PT + lineH;
            dst->interactive = false;
            dst->framePt = HSUIRectMake(padX, y, contentW, rowH);
            dst->primaryRectPt = HSUIRectMake(padX, y + (rowH - lineH) * 0.5, contentW, lineH);
            dst->hitRectPt = HSUIRectMake(0, 0, 0, 0);
            y += rowH + gap;
            break;
        }

        case HSUIControlKindSwitch: {
            double rowH = HM_MIN_HIT_TARGET_PT + HM_SPACING_SM_PT;
            dst->interactive = true;
            dst->framePt = HSUIRectMake(padX, y, contentW, rowH);
            dst->hitRectPt = dst->framePt; /* >= HM_MIN_HIT_TARGET_PT */

            double switchW = HM_MIN_HIT_TARGET_PT * 1.75;
            double switchH = HM_MIN_HIT_TARGET_PT;
            dst->secondaryRectPt = HSUIRectMake(padX + contentW - switchW,
                                                y + (rowH - switchH) * 0.5, switchW, switchH);

            double x = padX + HM_SPACING_XS_PT;
            double labelRight = dst->secondaryRectPt.x - HM_SPACING_SM_PT;
            if (src->symbolName && src->symbolName[0] != '\0') {
                double iconSz = theme->metrics.bodyFontSize + unit;
                dst->iconRectPt = HSUIRectMake(x, y + (rowH - iconSz) * 0.5, iconSz, iconSz);
                x += iconSz + HM_SPACING_SM_PT;
            }
            double labelW = labelRight - x;
            dst->primaryRectPt = HSUIRectMake(x, y, labelW > 0.0 ? labelW : 0.0, rowH);
            y += rowH + gap;
            break;
        }

        case HSUIControlKindSlider: {
            bool hasHeaderRow = (src->label && src->label[0] != '\0') ||
                                (src->secondaryText && src->secondaryText[0] != '\0');
            double headerH =
                hasHeaderRow ? (theme->metrics.captionFontSize + HM_SPACING_SM_PT) : 0.0;
            double trackRowH = HM_MIN_HIT_TARGET_PT + HM_SPACING_XS_PT;
            double rowH = headerH + trackRowH;
            double knobR = HM_SPACING_SM_PT; /* 8pt radius -> 16pt thumb */
            double trackH = HM_SPACING_XS_PT;

            dst->interactive = true;
            dst->knobRadiusPt = knobR;
            dst->framePt = HSUIRectMake(padX, y, contentW, rowH);
            /* Hit rect covers the full interactive slider row (always >= HM_MIN_HIT_TARGET_PT). */
            dst->hitRectPt = HSUIRectMake(padX, y + headerH, contentW, trackRowH);

            if (hasHeaderRow) {
                double valW =
                    (src->secondaryText && src->secondaryText[0] != '\0') ? (contentW * 0.30) : 0.0;
                dst->secondaryRectPt = HSUIRectMake(padX, y, contentW - valW, headerH);
                if (valW > 0.0) {
                    dst->accessoryRectPt = HSUIRectMake(padX + contentW - valW, y, valW, headerH);
                }
            }

            double trackX = padX + knobR;
            double trackRight = padX + contentW - knobR;
            if (src->symbolName && src->symbolName[0] != '\0') {
                double iconSz = theme->metrics.bodyFontSize + unit;
                dst->iconRectPt =
                    HSUIRectMake(padX, y + headerH + (trackRowH - iconSz) * 0.5, iconSz, iconSz);
                trackX = padX + iconSz + HM_SPACING_SM_PT + knobR;
            }
            double trackW = trackRight - trackX;
            if (trackW < HM_MIN_HIT_TARGET_PT) {
                trackW = HM_MIN_HIT_TARGET_PT;
            }
            dst->primaryRectPt =
                HSUIRectMake(trackX, y + headerH + (trackRowH - trackH) * 0.5, trackW, trackH);
            y += rowH + gap;
            break;
        }

        case HSUIControlKindMenuRow: {
            double rowH = HM_MIN_HIT_TARGET_PT + HM_SPACING_XS_PT;
            dst->interactive = true;
            dst->framePt = HSUIRectMake(padX, y, contentW, rowH);
            dst->hitRectPt = dst->framePt; /* >= HM_MIN_HIT_TARGET_PT */

            double insetX = HM_SPACING_SM_PT;
            double leftX = padX + insetX;
            double rightX = padX + contentW - insetX;

            if (hasMenuLeadingCol) {
                double leadSlot = theme->metrics.bodyFontSize + unit;
                dst->iconRectPt =
                    HSUIRectMake(leftX, y + (rowH - leadSlot) * 0.5, leadSlot, leadSlot);
                leftX += leadSlot + HM_SPACING_SM_PT;
            }

            if (src->hasSubmenu) {
                double chevSz = theme->metrics.captionFontSize;
                dst->accessoryRectPt =
                    HSUIRectMake(rightX - chevSz, y + (rowH - chevSz) * 0.5, chevSz, chevSz);
                rightX -= (chevSz + HM_SPACING_XS_PT);
            }

            if (src->shortcutText && src->shortcutText[0] != '\0') {
                double scW =
                    HSUICanvasMeasureShortcut(src->shortcutText, theme->metrics.bodyFontSize, 2.0) +
                    HM_SPACING_XS_PT;
                if (scW > contentW * 0.35) {
                    scW = contentW * 0.35;
                }
                dst->secondaryRectPt = HSUIRectMake(rightX - scW, y, scW, rowH);
                rightX -= (scW + HM_SPACING_SM_PT);
            } else if (src->secondaryText && src->secondaryText[0] != '\0') {
                double bodyPt = (theme->metrics.bodyFontSize > 0.0) ? theme->metrics.bodyFontSize
                                                                    : HM_FONT_BODY_PT;
                double secW = HSUICanvasMeasureText(src->secondaryText, bodyPt - 1.0,
                                                    HSUIFontStyleRegular, 2.0) +
                              HM_SPACING_XS_PT;
                if (secW < 14.0) {
                    secW = 14.0;
                }
                if (secW > contentW * 0.35) {
                    secW = contentW * 0.35;
                }
                dst->secondaryRectPt = HSUIRectMake(rightX - secW, y, secW, rowH);
                rightX -= (secW + HM_SPACING_SM_PT);
            }

            double labelW = rightX - leftX;
            dst->primaryRectPt = HSUIRectMake(leftX, y, labelW > 0.0 ? labelW : 0.0, rowH);
            y += rowH + gap;
            break;
        }

        case HSUIControlKindTextField: {
            bool hasLabel = (src->label && src->label[0] != '\0');
            double labelH = hasLabel ? (theme->metrics.captionFontSize + HM_SPACING_SM_PT) : 0.0;
            double boxH = HM_MIN_HIT_TARGET_PT + HM_SPACING_SM_PT;
            double rowH = labelH + boxH;

            dst->interactive = true;
            dst->framePt = HSUIRectMake(padX, y, contentW, rowH);
            dst->primaryRectPt = HSUIRectMake(padX, y + labelH, contentW, boxH);
            dst->hitRectPt = dst->primaryRectPt; /* >= HM_MIN_HIT_TARGET_PT */
            if (hasLabel) {
                dst->secondaryRectPt = HSUIRectMake(padX, y, contentW, labelH);
            }
            if (src->symbolName && src->symbolName[0] != '\0') {
                double iconSz = theme->metrics.bodyFontSize + 2.0;
                dst->iconRectPt = HSUIRectMake(padX + HM_SPACING_SM_PT,
                                               y + labelH + (boxH - iconSz) * 0.5, iconSz, iconSz);
            }
            y += rowH + gap;
            break;
        }
        }
    }

    if (itemCount > 0) {
        y -= gap;
    }
    y += padY;
    outLayout->totalHeightPt = y;
    return true;
}

/* ==========================================================================
 * Interaction State & Hit Testing
 * ========================================================================== */

void HSUIControlsStateInit(HSUIControlsState *state) {
    if (!state) {
        return;
    }
    state->hoveredIndex = -1;
    state->focusedIndex = -1;
    state->capturedIndex = -1;
    state->pointerDown = false;
    state->caretVisible = true;
}

static void hsui_clear_event(HSUIControlEvent *ev) {
    if (!ev) {
        return;
    }
    ev->kind = HSUIControlEventNone;
    ev->itemIndex = -1;
    ev->itemId = 0;
    ev->boolValue = false;
    ev->doubleValue = 0.0;
}

int32_t HSUIControlsHitTest(const HSUILayoutResult *layout, HSUIPointPt pt) {
    if (!layout || !layout->valid) {
        return -1;
    }
    for (size_t i = 0; i < layout->itemCount; i++) {
        const HSUILayoutItem *li = &layout->items[i];
        if (!li->interactive) {
            continue;
        }
        if (HSUIRectContainsPoint(li->hitRectPt, pt)) {
            return (int32_t)i;
        }
    }
    return -1;
}

static size_t hsui_text_field_caret_for_click(const HSUITextFieldState *field, HSUIRectPt textBoxPt,
                                              double clickXPt) {
    if (!field || !field->buffer || field->byteLen == 0) {
        return 0;
    }
    double relX = clickXPt - textBoxPt.x;
    if (relX <= 0.0) {
        return 0;
    }

    /* For secure fields, hit-test uniformly over bullet glyphs (never real glyph widths). */
    if (field->secure) {
        size_t cpCount = hsui_utf8_codepoint_count(field->buffer, field->byteLen);
        double bulletW =
            HSUICanvasMeasureText("\xE2\x80\xA2", HM_FONT_BODY_PT, HSUIFontStyleRegular, 2.0);
        if (bulletW <= 0.0) {
            bulletW = HM_FONT_BODY_PT * 0.5;
        }
        size_t targetCp = (size_t)llround(relX / bulletW);
        if (targetCp >= cpCount) {
            return field->byteLen;
        }
        size_t pos = 0;
        for (size_t c = 0; c < targetCp && pos < field->byteLen; c++) {
            pos = hsui_utf8_next_boundary(field->buffer, field->byteLen, pos);
        }
        return pos;
    }

    size_t bestPos = 0;
    double bestDist = fabs(relX);
    size_t pos = 0;
    while (pos < field->byteLen) {
        pos = hsui_utf8_next_boundary(field->buffer, field->byteLen, pos);
        double w = HSUICanvasMeasureTextPrefix(field->buffer, pos, HM_FONT_BODY_PT,
                                               HSUIFontStyleRegular, 2.0);
        double d = fabs(relX - w);
        if (d < bestDist) {
            bestDist = d;
            bestPos = pos;
        }
    }
    return bestPos;
}

bool HSUIControlsHandlePointerDown(const HSUILayoutResult *layout, HSUIPopoverItem *items,
                                   HSUIControlsState *state, HSUIPointPt pt,
                                   HSUIControlEvent *outEvent) {
    hsui_clear_event(outEvent);
    if (!layout || !layout->valid || !items || !state) {
        return false;
    }

    int32_t hit = HSUIControlsHitTest(layout, pt);
    state->hoveredIndex = hit;
    state->pointerDown = true;

    if (hit < 0 || (size_t)hit >= layout->itemCount) {
        state->capturedIndex = -1;
        return false;
    }

    HSUIPopoverItem *item = &items[hit];
    const HSUILayoutItem *li = &layout->items[hit];
    if (!item->enabled) {
        state->capturedIndex = -1;
        return false;
    }

    state->focusedIndex = hit;
    state->capturedIndex = hit;

    if (item->kind == HSUIControlKindSlider) {
        double newVal = hsui_slider_value_from_x(item, li->primaryRectPt, pt.x);
        item->sliderValue = newVal;
        if (outEvent) {
            outEvent->kind = HSUIControlEventSliderChanged;
            outEvent->itemIndex = hit;
            outEvent->itemId = item->itemId;
            outEvent->doubleValue = newVal;
        }
        return true;
    }

    if (item->kind == HSUIControlKindTextField && item->textField) {
        double textPadX = HM_SPACING_SM_PT;
        double textLeft = li->primaryRectPt.x + textPadX;
        if (li->iconRectPt.width > 0.0) {
            textLeft = li->iconRectPt.x + li->iconRectPt.width + HM_SPACING_XS_PT;
        }
        HSUIRectPt inner =
            HSUIRectMake(textLeft, li->primaryRectPt.y,
                         li->primaryRectPt.x + li->primaryRectPt.width - textLeft - textPadX,
                         li->primaryRectPt.height);
        item->textField->caretByteOffset =
            hsui_text_field_caret_for_click(item->textField, inner, pt.x);
        if (outEvent) {
            outEvent->kind = HSUIControlEventFocusChanged;
            outEvent->itemIndex = hit;
            outEvent->itemId = item->itemId;
        }
        return true;
    }

    return true;
}

bool HSUIControlsHandlePointerMove(const HSUILayoutResult *layout, HSUIPopoverItem *items,
                                   HSUIControlsState *state, HSUIPointPt pt,
                                   HSUIControlEvent *outEvent) {
    hsui_clear_event(outEvent);
    if (!layout || !layout->valid || !items || !state) {
        return false;
    }

    int32_t hit = HSUIControlsHitTest(layout, pt);
    state->hoveredIndex = hit;

    /* Pointer capture: slider drag continues tracking even OUTSIDE its row until pointer up. */
    if (state->pointerDown && state->capturedIndex >= 0 &&
        (size_t)state->capturedIndex < layout->itemCount) {
        HSUIPopoverItem *cap = &items[state->capturedIndex];
        const HSUILayoutItem *li = &layout->items[state->capturedIndex];
        if (cap->enabled && cap->kind == HSUIControlKindSlider) {
            double newVal = hsui_slider_value_from_x(cap, li->primaryRectPt, pt.x);
            if (fabs(newVal - cap->sliderValue) > 1e-9) {
                cap->sliderValue = newVal;
                if (outEvent) {
                    outEvent->kind = HSUIControlEventSliderChanged;
                    outEvent->itemIndex = state->capturedIndex;
                    outEvent->itemId = cap->itemId;
                    outEvent->doubleValue = newVal;
                }
            }
            return true;
        }
    }

    return hit >= 0;
}

bool HSUIControlsHandlePointerUp(const HSUILayoutResult *layout, HSUIPopoverItem *items,
                                 HSUIControlsState *state, HSUIPointPt pt,
                                 HSUIControlEvent *outEvent) {
    hsui_clear_event(outEvent);
    if (!layout || !layout->valid || !items || !state) {
        return false;
    }

    int32_t hit = HSUIControlsHitTest(layout, pt);
    int32_t capIdx = state->capturedIndex;
    state->pointerDown = false;
    state->capturedIndex = -1;
    state->hoveredIndex = hit;

    if (capIdx < 0 || (size_t)capIdx >= layout->itemCount) {
        return false;
    }
    HSUIPopoverItem *cap = &items[capIdx];
    const HSUILayoutItem *li = &layout->items[capIdx];
    if (!cap->enabled) {
        return false;
    }

    if (cap->kind == HSUIControlKindSlider) {
        double newVal = hsui_slider_value_from_x(cap, li->primaryRectPt, pt.x);
        cap->sliderValue = newVal;
        if (outEvent) {
            outEvent->kind = HSUIControlEventSliderChanged;
            outEvent->itemIndex = capIdx;
            outEvent->itemId = cap->itemId;
            outEvent->doubleValue = newVal;
        }
        return true;
    }

    if (hit == capIdx && cap->kind == HSUIControlKindSwitch) {
        cap->checked = !cap->checked;
        if (outEvent) {
            outEvent->kind = HSUIControlEventSwitchToggled;
            outEvent->itemIndex = capIdx;
            outEvent->itemId = cap->itemId;
            outEvent->boolValue = cap->checked;
        }
        return true;
    }

    if (hit == capIdx && cap->kind == HSUIControlKindMenuRow) {
        if (outEvent) {
            outEvent->kind = HSUIControlEventMenuRowActivated;
            outEvent->itemIndex = capIdx;
            outEvent->itemId = cap->itemId;
        }
        return true;
    }

    return false;
}

bool HSUIControlsHandleScroll(const HSUILayoutResult *layout, HSUIPopoverItem *items,
                              HSUIControlsState *state, HSUIPointPt pt, double deltaX,
                              double deltaY, HSUIControlEvent *outEvent) {
    hsui_clear_event(outEvent);
    if (!layout || !layout->valid || !items || !state) {
        return false;
    }
    if (!isfinite(deltaX)) {
        deltaX = 0.0;
    }
    if (!isfinite(deltaY)) {
        deltaY = 0.0;
    }
    double delta = (fabs(deltaY) >= fabs(deltaX)) ? deltaY : deltaX;
    if (fabs(delta) < 1e-9) {
        return false;
    }

    int32_t target = HSUIControlsHitTest(layout, pt);
    if (target < 0 || (size_t)target >= layout->itemCount ||
        items[target].kind != HSUIControlKindSlider) {
        if (state->focusedIndex >= 0 && (size_t)state->focusedIndex < layout->itemCount &&
            items[state->focusedIndex].kind == HSUIControlKindSlider) {
            target = state->focusedIndex;
        } else {
            return false;
        }
    }

    HSUIPopoverItem *item = &items[target];
    if (!item->enabled) {
        return false;
    }

    double lo = 0.0, hi = 1.0, step = 0.05;
    hsui_slider_bounds(item, &lo, &hi, &step);
    double newVal = hsui_slider_clamp(item, item->sliderValue + delta * step);
    if (fabs(newVal - item->sliderValue) > 1e-9) {
        item->sliderValue = newVal;
        if (outEvent) {
            outEvent->kind = HSUIControlEventSliderChanged;
            outEvent->itemIndex = target;
            outEvent->itemId = item->itemId;
            outEvent->doubleValue = newVal;
        }
    }
    return true;
}

static int32_t hsui_next_enabled_index(const HSUILayoutResult *layout, const HSUIPopoverItem *items,
                                       int32_t start, int32_t dir, bool menuRowsOnly) {
    if (!layout || !items || layout->itemCount == 0) {
        return -1;
    }
    int32_t count = (int32_t)layout->itemCount;
    int32_t idx = start;
    for (int32_t step = 0; step < count; step++) {
        if (idx < 0) {
            idx = (dir > 0) ? 0 : (count - 1);
        } else {
            idx = (idx + dir + count) % count;
        }
        if (!layout->items[idx].interactive || !items[idx].enabled) {
            continue;
        }
        if (menuRowsOnly && items[idx].kind != HSUIControlKindMenuRow) {
            continue;
        }
        return idx;
    }
    return -1;
}

bool HSUIControlsHandleKeyDown(const HSUILayoutResult *layout, HSUIPopoverItem *items,
                               HSUIControlsState *state, HSUIKeyCode key,
                               HSUIControlEvent *outEvent) {
    hsui_clear_event(outEvent);
    if (!layout || !layout->valid || !items || !state || key == HSUIKeyNone) {
        return false;
    }

    /* Tab moves focus across all enabled interactive controls. */
    if (key == HSUIKeyTab) {
        int32_t next = hsui_next_enabled_index(layout, items, state->focusedIndex, +1, false);
        if (next >= 0) {
            state->focusedIndex = next;
            if (outEvent) {
                outEvent->kind = HSUIControlEventFocusChanged;
                outEvent->itemIndex = next;
                outEvent->itemId = items[next].itemId;
            }
            return true;
        }
        return false;
    }

    HSUIPopoverItem *focused =
        (state->focusedIndex >= 0 && (size_t)state->focusedIndex < layout->itemCount &&
         items[state->focusedIndex].enabled)
            ? &items[state->focusedIndex]
            : NULL;

    /* 1. TextField keyboard handling (Correction D): Left/Right/Home/End/Backspace/Delete/Return/Esc */
    if (focused && focused->kind == HSUIControlKindTextField && focused->textField) {
        HSUITextFieldState *tf = focused->textField;
        switch (key) {
        case HSUIKeyLeft:
            HSUITextFieldMoveCaretLeft(tf);
            return true;
        case HSUIKeyRight:
            HSUITextFieldMoveCaretRight(tf);
            return true;
        case HSUIKeyHome:
            HSUITextFieldMoveCaretHome(tf);
            return true;
        case HSUIKeyEnd:
            HSUITextFieldMoveCaretEnd(tf);
            return true;
        case HSUIKeyBackspace:
            if (HSUITextFieldDeleteBackward(tf) && outEvent) {
                outEvent->kind = HSUIControlEventTextFieldChanged;
                outEvent->itemIndex = state->focusedIndex;
                outEvent->itemId = focused->itemId;
            }
            return true;
        case HSUIKeyDelete:
            if (HSUITextFieldDeleteForward(tf) && outEvent) {
                outEvent->kind = HSUIControlEventTextFieldChanged;
                outEvent->itemIndex = state->focusedIndex;
                outEvent->itemId = focused->itemId;
            }
            return true;
        case HSUIKeyReturn:
            if (outEvent) {
                outEvent->kind = HSUIControlEventTextFieldSubmit;
                outEvent->itemIndex = state->focusedIndex;
                outEvent->itemId = focused->itemId;
            }
            return true;
        case HSUIKeyEscape:
            if (outEvent) {
                outEvent->kind = HSUIControlEventTextFieldCancel;
                outEvent->itemIndex = state->focusedIndex;
                outEvent->itemId = focused->itemId;
            }
            return true;
        default:
            break;
        }
    }

    /* 2. Slider keyboard handling (Correction D): Left/Right/Up/Down/Home/End */
    if (focused && focused->kind == HSUIControlKindSlider) {
        double lo = 0.0, hi = 1.0, step = 0.05;
        hsui_slider_bounds(focused, &lo, &hi, &step);
        double newVal = focused->sliderValue;
        bool handled = false;
        switch (key) {
        case HSUIKeyLeft:
        case HSUIKeyDown:
            newVal = hsui_slider_clamp(focused, focused->sliderValue - step);
            handled = true;
            break;
        case HSUIKeyRight:
        case HSUIKeyUp:
            newVal = hsui_slider_clamp(focused, focused->sliderValue + step);
            handled = true;
            break;
        case HSUIKeyHome:
            newVal = lo;
            handled = true;
            break;
        case HSUIKeyEnd:
            newVal = hi;
            handled = true;
            break;
        default:
            break;
        }
        if (handled) {
            focused->sliderValue = newVal;
            if (outEvent) {
                outEvent->kind = HSUIControlEventSliderChanged;
                outEvent->itemIndex = state->focusedIndex;
                outEvent->itemId = focused->itemId;
                outEvent->doubleValue = newVal;
            }
            return true;
        }
    }

    /* 3. Switch keyboard handling: Space / Return */
    if (focused && focused->kind == HSUIControlKindSwitch &&
        (key == HSUIKeySpace || key == HSUIKeyReturn)) {
        focused->checked = !focused->checked;
        if (outEvent) {
            outEvent->kind = HSUIControlEventSwitchToggled;
            outEvent->itemIndex = state->focusedIndex;
            outEvent->itemId = focused->itemId;
            outEvent->boolValue = focused->checked;
        }
        return true;
    }

    /* 4. Menu row keyboard navigation (Correction D): Up / Down / Return */
    if (key == HSUIKeyUp || key == HSUIKeyDown) {
        int32_t dir = (key == HSUIKeyDown) ? +1 : -1;
        int32_t cur = (state->focusedIndex >= 0) ? state->focusedIndex : state->hoveredIndex;
        int32_t next = hsui_next_enabled_index(layout, items, cur, dir, true);
        if (next < 0) {
            next = hsui_next_enabled_index(layout, items, cur, dir, false);
        }
        if (next >= 0) {
            state->focusedIndex = next;
            state->hoveredIndex = next;
            if (outEvent) {
                outEvent->kind = HSUIControlEventFocusChanged;
                outEvent->itemIndex = next;
                outEvent->itemId = items[next].itemId;
            }
            return true;
        }
        return false;
    }

    if (key == HSUIKeyReturn) {
        int32_t idx = (state->focusedIndex >= 0) ? state->focusedIndex : state->hoveredIndex;
        if (idx >= 0 && (size_t)idx < layout->itemCount && items[idx].enabled &&
            items[idx].kind == HSUIControlKindMenuRow) {
            if (outEvent) {
                outEvent->kind = HSUIControlEventMenuRowActivated;
                outEvent->itemIndex = idx;
                outEvent->itemId = items[idx].itemId;
            }
            return true;
        }
        return false;
    }

    if (key == HSUIKeyEscape) {
        if (outEvent) {
            outEvent->kind = HSUIControlEventDismissRequested;
            outEvent->itemIndex = -1;
        }
        return true;
    }

    return false;
}

bool HSUIControlsHandleTextInput(const HSUILayoutResult *layout, HSUIPopoverItem *items,
                                 HSUIControlsState *state, const char *utf8, size_t byteLen,
                                 HSUIControlEvent *outEvent) {
    hsui_clear_event(outEvent);
    if (!layout || !layout->valid || !items || !state || !utf8) {
        return false;
    }
    if (state->focusedIndex < 0 || (size_t)state->focusedIndex >= layout->itemCount) {
        return false;
    }
    HSUIPopoverItem *focused = &items[state->focusedIndex];
    if (!focused->enabled || focused->kind != HSUIControlKindTextField || !focused->textField) {
        return false;
    }
    if (!HSUITextFieldInsertText(focused->textField, utf8, byteLen)) {
        return false;
    }
    if (outEvent) {
        outEvent->kind = HSUIControlEventTextFieldChanged;
        outEvent->itemIndex = state->focusedIndex;
        outEvent->itemId = focused->itemId;
    }
    return true;
}

/* ==========================================================================
 * Drawing Engine (Live HSUITheme Tokens Only; Consumes HSUILayoutResult)
 * ========================================================================== */

static HSUIColor hsui_disabled_color(HSUIColor c, bool enabled) {
    return enabled ? c : HSUIColorScaleAlpha(c, 0.42);
}

static void hsui_draw_popover_chrome(HSUICanvas *canvas, const HSUITheme *theme,
                                     const HSUILayoutResult *layout) {
    const char *styleName = (layout->surfaceKind == HM_SHELL_SURFACE_MENU)
                                ? theme->styles.menuStyle
                                : theme->styles.popoverStyle;
    const HSUIStyleOps *style = HSUIStyleResolve(styleName);
    style->drawSurfaceChrome(canvas, theme, layout);
}

static void hsui_draw_switch(HSUICanvas *canvas, const HSUITheme *theme,
                             const HSUIPopoverItem *item, const HSUILayoutItem *li, bool focused) {
    double bodyPt =
        (theme->metrics.bodyFontSize > 0.0) ? theme->metrics.bodyFontSize : HM_FONT_BODY_PT;
    HSUIColor labelCol = hsui_disabled_color(theme->palette.label, item->enabled);

    if (item->symbolName && item->symbolName[0] != '\0' && li->iconRectPt.width > 0.0) {
        double cx = li->iconRectPt.x + li->iconRectPt.width * 0.5;
        double cy = li->iconRectPt.y + li->iconRectPt.height * 0.5;
        (void)HSUICanvasDrawSymbol(canvas, cx, cy, item->symbolName, bodyPt + 1.0,
                                   hsui_disabled_color(theme->palette.accentText, item->enabled));
    }

    if (item->label && item->label[0] != '\0') {
        HSUICanvasDrawText(canvas, li->primaryRectPt, item->label, bodyPt, HSUIFontStyleRegular,
                           HSUITextAlignLeft, labelCol, true, NULL, NULL);
    }

    HSUIRectPt pill = li->secondaryRectPt;
    double pillR = pill.height * 0.5;
    bool classicBtn = (strcmp(theme->styles.buttonStyle, "classic") == 0);
    HSUIColor trackCol;
    if (classicBtn) {
        trackCol = item->checked ? theme->palette.controlButtonAccentTop
                                 : theme->palette.controlSwitchOffTrackTop;
    } else {
        trackCol = item->checked
                       ? theme->palette.accent
                       : HSUIColorScaleAlpha(theme->palette.separator, theme->dark ? 0.90 : 0.75);
    }
    trackCol = hsui_disabled_color(trackCol, item->enabled);
    HSUICanvasFillRoundedRectPt(canvas, pill, pillR, trackCol);
    if (classicBtn) {
        HSUIColor borderCol =
            hsui_disabled_color(item->checked ? theme->palette.controlButtonAccentBorder
                                              : theme->palette.controlButtonBorder,
                                item->enabled);
        HSUICanvasStrokeRoundedRectPt(canvas, pill, pillR, 1.0, borderCol);
    }

    if (focused && item->enabled) {
        HSUIRectPt ring =
            HSUIRectMake(pill.x - 2.0, pill.y - 2.0, pill.width + 4.0, pill.height + 4.0);
        HSUICanvasStrokeRoundedRectPt(canvas, ring, pillR + 2.0, 2.0,
                                      classicBtn ? theme->palette.controlFocusGlowInner
                                                 : theme->palette.keyboardFocusIndicator);
    }

    double inset = 2.0;
    double knobR = (pill.height - 2.0 * inset) * 0.5;
    double knobCx =
        item->checked ? (pill.x + pill.width - inset - knobR) : (pill.x + inset + knobR);
    double knobCy = pill.y + pill.height * 0.5;
    HSUIColor knobCol = hsui_disabled_color(
        classicBtn ? theme->palette.controlSwitchThumbTop
                   : (theme->dark ? theme->palette.label : theme->palette.controlBackground),
        item->enabled);
    HSUICanvasFillCirclePt(canvas, knobCx, knobCy, knobR, knobCol);
}

static void hsui_draw_slider(HSUICanvas *canvas, const HSUITheme *theme,
                             const HSUIPopoverItem *item, const HSUILayoutItem *li, bool focused) {
    double capPt = (theme->metrics.captionFontSize > 0.0) ? theme->metrics.captionFontSize
                                                          : HM_FONT_CAPTION_PT;
    double bodyPt =
        (theme->metrics.bodyFontSize > 0.0) ? theme->metrics.bodyFontSize : HM_FONT_BODY_PT;

    if (item->label && item->label[0] != '\0' && li->secondaryRectPt.width > 0.0) {
        HSUICanvasDrawText(
            canvas, li->secondaryRectPt, item->label, capPt, HSUIFontStyleMedium, HSUITextAlignLeft,
            hsui_disabled_color(theme->palette.secondaryLabel, item->enabled), true, NULL, NULL);
    }
    if (item->secondaryText && item->secondaryText[0] != '\0' && li->accessoryRectPt.width > 0.0) {
        HSUICanvasDrawText(canvas, li->accessoryRectPt, item->secondaryText, capPt,
                           HSUIFontStyleMonospace, HSUITextAlignRight,
                           hsui_disabled_color(theme->palette.secondaryLabel, item->enabled), true,
                           NULL, NULL);
    }
    if (item->symbolName && item->symbolName[0] != '\0' && li->iconRectPt.width > 0.0) {
        double cx = li->iconRectPt.x + li->iconRectPt.width * 0.5;
        double cy = li->iconRectPt.y + li->iconRectPt.height * 0.5;
        (void)HSUICanvasDrawSymbol(
            canvas, cx, cy, item->symbolName, bodyPt,
            hsui_disabled_color(theme->palette.secondaryLabel, item->enabled));
    }

    HSUIRectPt track = li->primaryRectPt;
    double trackR = track.height * 0.5;
    HSUIColor bgTrack =
        hsui_disabled_color(HSUIColorScaleAlpha(theme->palette.separator, 0.85), item->enabled);
    HSUICanvasFillRoundedRectPt(canvas, track, trackR, bgTrack);

    double frac = hsui_slider_fraction(item);
    double fillW = track.width * frac;
    if (fillW > 0.5) {
        HSUIRectPt activeTrack = HSUIRectMake(track.x, track.y, fillW, track.height);
        HSUICanvasFillRoundedRectPt(canvas, activeTrack, trackR,
                                    hsui_disabled_color(theme->palette.accent, item->enabled));
    }

    double knobCx = track.x + fillW;
    double knobCy = track.y + track.height * 0.5;
    double knobR = li->knobRadiusPt > 0.0 ? li->knobRadiusPt : HM_SPACING_SM_PT;

    if (focused && item->enabled) {
        HSUICanvasFillCirclePt(canvas, knobCx, knobCy, knobR + 2.5,
                               HSUIColorScaleAlpha(theme->palette.keyboardFocusIndicator, 0.45));
    }
    /* Outer rim + crisp thumb fill from live theme palette */
    HSUICanvasFillCirclePt(canvas, knobCx, knobCy, knobR,
                           hsui_disabled_color(theme->palette.separator, item->enabled));
    HSUIColor thumbFill = theme->dark ? theme->palette.label : theme->palette.controlBackground;
    HSUICanvasFillCirclePt(canvas, knobCx, knobCy, knobR - 1.0,
                           hsui_disabled_color(thumbFill, item->enabled));
}

static void hsui_draw_menu_row(HSUICanvas *canvas, const HSUITheme *theme,
                               const HSUIPopoverItem *item, const HSUILayoutItem *li,
                               bool highlighted) {
    double bodyPt =
        (theme->metrics.bodyFontSize > 0.0) ? theme->metrics.bodyFontSize : HM_FONT_BODY_PT;
    double ctrlR = (theme->metrics.controlCornerRadius > 0.0) ? theme->metrics.controlCornerRadius
                                                              : HM_CORNER_RADIUS_CONTROL_PT;

    bool activeHighlight = highlighted && item->enabled;
    bool classicMenu = (strcmp(theme->styles.menuStyle, "classic") == 0);
    if (activeHighlight) {
        if (classicMenu) {
            HSUICanvasFillRoundedRectPt(canvas, li->hitRectPt, 0.0,
                                        theme->palette.menuSelectionTop);
        } else {
            HSUICanvasFillRoundedRectPt(canvas, li->hitRectPt, ctrlR,
                                        theme->palette.selectedContentBackground);
        }
    }

    HSUIColor fg = item->destructive ? theme->palette.systemRed : theme->palette.label;
    HSUIColor secFg = theme->palette.secondaryLabel;
    if (activeHighlight) {
        HSUIColor selBg = classicMenu ? theme->palette.menuSelectionTop
                                      : theme->palette.selectedContentBackground;
        fg = HSUIThemeContrastingInk(theme, selBg);
        secFg = HSUIColorScaleAlpha(fg, 0.80);
    } else {
        fg = hsui_disabled_color(fg, item->enabled);
        secFg = hsui_disabled_color(secFg, item->enabled);
    }

    if (li->iconRectPt.width > 0.0) {
        if (item->symbolName && item->symbolName[0] != '\0') {
            double cx = li->iconRectPt.x + li->iconRectPt.width * 0.5;
            double cy = li->iconRectPt.y + li->iconRectPt.height * 0.5;
            (void)HSUICanvasDrawSymbol(canvas, cx, cy, item->symbolName, bodyPt, fg);
        } else if (item->checked) {
            HSUICanvasDrawCheckmarkPt(canvas, li->iconRectPt, fg);
        }
    }

    if (item->label && item->label[0] != '\0') {
        HSUICanvasDrawText(canvas, li->primaryRectPt, item->label, bodyPt, HSUIFontStyleRegular,
                           HSUITextAlignLeft, fg, true, NULL, NULL);
    }

    if (item->shortcutText && item->shortcutText[0] != '\0' && li->secondaryRectPt.width > 0.0) {
        HSUICanvasDrawShortcut(canvas, li->secondaryRectPt, item->shortcutText, bodyPt,
                               HSUITextAlignRight, secFg);
    } else if (item->secondaryText && item->secondaryText[0] != '\0' &&
               li->secondaryRectPt.width > 0.0) {
        HSUICanvasDrawText(canvas, li->secondaryRectPt, item->secondaryText, bodyPt - 1.0,
                           HSUIFontStyleRegular, HSUITextAlignRight, secFg, true, NULL, NULL);
    }

    if (item->hasSubmenu && li->accessoryRectPt.width > 0.0) {
        HSUICanvasDrawChevronRightPt(canvas, li->accessoryRectPt, secFg);
    }
}

static void hsui_draw_text_field(HSUICanvas *canvas, const HSUITheme *theme,
                                 const HSUIPopoverItem *item, const HSUILayoutItem *li,
                                 bool focused, bool caretVisible) {
    double capPt = (theme->metrics.captionFontSize > 0.0) ? theme->metrics.captionFontSize
                                                          : HM_FONT_CAPTION_PT;
    double bodyPt =
        (theme->metrics.bodyFontSize > 0.0) ? theme->metrics.bodyFontSize : HM_FONT_BODY_PT;
    double ctrlR = (theme->metrics.controlCornerRadius > 0.0) ? theme->metrics.controlCornerRadius
                                                              : HM_CORNER_RADIUS_CONTROL_PT;

    if (item->label && item->label[0] != '\0' && li->secondaryRectPt.width > 0.0) {
        HSUICanvasDrawText(
            canvas, li->secondaryRectPt, item->label, capPt, HSUIFontStyleMedium, HSUITextAlignLeft,
            hsui_disabled_color(theme->palette.secondaryLabel, item->enabled), true, NULL, NULL);
    }

    HSUIRectPt box = li->primaryRectPt;
    bool classicBtn = (strcmp(theme->styles.buttonStyle, "classic") == 0);
    HSUICanvasFillRoundedRectPt(
        canvas, box, ctrlR, hsui_disabled_color(theme->palette.controlBackground, item->enabled));

    if (focused && item->enabled) {
        if (classicBtn) {
            HSUIRectPt halo =
                HSUIRectMake(box.x - 2.5, box.y - 2.5, box.width + 5.0, box.height + 5.0);
            HSUICanvasStrokeRoundedRectPt(canvas, halo, ctrlR + 2.5, 3.0,
                                          theme->palette.controlFocusGlowOuter);
            HSUIRectPt inner =
                HSUIRectMake(box.x - 0.5, box.y - 0.5, box.width + 1.0, box.height + 1.0);
            HSUICanvasStrokeRoundedRectPt(canvas, inner, ctrlR + 0.5, 1.25,
                                          theme->palette.controlFocusGlowInner);
        } else {
            HSUIRectPt ring =
                HSUIRectMake(box.x - 1.5, box.y - 1.5, box.width + 3.0, box.height + 3.0);
            HSUICanvasStrokeRoundedRectPt(canvas, ring, ctrlR + 1.5, 2.0,
                                          theme->palette.keyboardFocusIndicator);
        }
    } else {
        double bw = (theme->metrics.borderWidth > 0.0) ? theme->metrics.borderWidth : 1.0;
        HSUICanvasStrokeRoundedRectPt(canvas, box, ctrlR, bw,
                                      classicBtn ? theme->palette.controlButtonBorder
                                                 : theme->palette.separator);
    }

    const HSUIStyleOps *btnStyle = HSUIStyleResolve(theme->styles.buttonStyle);
    btnStyle->drawTextFieldAccent(canvas, theme, box, ctrlR);

    double textPadX = HM_SPACING_SM_PT;
    double textLeft = box.x + textPadX;
    if (item->symbolName && item->symbolName[0] != '\0' && li->iconRectPt.width > 0.0) {
        double cx = li->iconRectPt.x + li->iconRectPt.width * 0.5;
        double cy = li->iconRectPt.y + li->iconRectPt.height * 0.5;
        (void)HSUICanvasDrawSymbol(
            canvas, cx, cy, item->symbolName, bodyPt - 1.0,
            hsui_disabled_color(theme->palette.secondaryLabel, item->enabled));
        textLeft = li->iconRectPt.x + li->iconRectPt.width + HM_SPACING_XS_PT;
    }

    double textW = (box.x + box.width - textPadX) - textLeft;
    if (textW < 1.0) {
        textW = 1.0;
    }
    HSUIRectPt textBox = HSUIRectMake(textLeft, box.y, textW, box.height);

    const HSUITextFieldState *tf = item->textField;
    bool hasText = (tf && tf->buffer && tf->byteLen > 0);

    HSUICanvasSetClipRectPt(canvas, textBox);

    double caretOffsetPt = 0.0;
    if (hasText) {
        if (tf->secure) {
            /* Mask every UTF-8 codepoint with U+2022 bullet in a stack/temp buffer;
             * wipe temporary buffer immediately after drawing. */
            size_t totalCp = hsui_utf8_codepoint_count(tf->buffer, tf->byteLen);
            size_t caretCp = hsui_utf8_codepoint_count(tf->buffer, tf->caretByteOffset);
            size_t maskedBytes = totalCp * 3u;
            size_t caretMaskedBytes = caretCp * 3u;
            char stackMask[192];
            char *maskBuf = (maskedBytes + 1u <= sizeof(stackMask))
                                ? stackMask
                                : (char *)malloc(maskedBytes + 1u);
            if (maskBuf) {
                for (size_t c = 0; c < totalCp; c++) {
                    maskBuf[c * 3u + 0u] = (char)0xE2;
                    maskBuf[c * 3u + 1u] = (char)0x80;
                    maskBuf[c * 3u + 2u] = (char)0xA2;
                }
                maskBuf[maskedBytes] = '\0';
                HSUICanvasDrawText(
                    canvas, textBox, maskBuf, bodyPt, HSUIFontStyleRegular, HSUITextAlignLeft,
                    hsui_disabled_color(theme->palette.label, item->enabled), false, NULL, NULL);
                caretOffsetPt = HSUICanvasMeasureTextPrefix(maskBuf, caretMaskedBytes, bodyPt,
                                                            HSUIFontStyleRegular, canvas->scale);
                hsui_secure_zero(maskBuf, maskedBytes + 1u);
                if (maskBuf != stackMask) {
                    free(maskBuf);
                }
            }
        } else {
            HSUICanvasDrawText(
                canvas, textBox, tf->buffer, bodyPt, HSUIFontStyleRegular, HSUITextAlignLeft,
                hsui_disabled_color(theme->palette.label, item->enabled), false, NULL, NULL);
            caretOffsetPt = HSUICanvasMeasureTextPrefix(tf->buffer, tf->caretByteOffset, bodyPt,
                                                        HSUIFontStyleRegular, canvas->scale);
        }
    } else if (item->placeholder && item->placeholder[0] != '\0') {
        HSUICanvasDrawText(
            canvas, textBox, item->placeholder, bodyPt, HSUIFontStyleRegular, HSUITextAlignLeft,
            hsui_disabled_color(theme->palette.tertiaryLabel, item->enabled), true, NULL, NULL);
    }

    if (focused && item->enabled && caretVisible) {
        double caretX = textBox.x + caretOffsetPt;
        if (caretX > textBox.x + textBox.width - 1.5) {
            caretX = textBox.x + textBox.width - 1.5;
        }
        double caretH = bodyPt + 3.0;
        if (caretH > box.height - 6.0) {
            caretH = box.height - 6.0;
        }
        HSUIRectPt caretRect =
            HSUIRectMake(caretX, box.y + (box.height - caretH) * 0.5, 1.5, caretH);
        HSUICanvasFillRectPt(canvas, caretRect, theme->palette.accent);
    }

    HSUICanvasClearClip(canvas);
}

bool HSUIControlsDraw(HSUICanvas *canvas, const HSUITheme *theme, const HSUIPopoverItem *items,
                      const HSUILayoutResult *layout, const HSUIControlsState *state) {
    if (!canvas || !canvas->pixels || !theme || !theme->valid || !layout || !layout->valid) {
        return false;
    }
    if (layout->itemCount > 0 && !items) {
        return false;
    }

    hsui_draw_popover_chrome(canvas, theme, layout);

    int32_t hovered = state ? state->hoveredIndex : -1;
    int32_t focused = state ? state->focusedIndex : -1;
    bool caretVisible = state ? state->caretVisible : true;

    for (size_t i = 0; i < layout->itemCount; i++) {
        const HSUIPopoverItem *item = &items[i];
        const HSUILayoutItem *li = &layout->items[i];
        bool isFocused = ((int32_t)i == focused);
        bool isHighlighted = ((int32_t)i == hovered) || isFocused;

        switch (item->kind) {
        case HSUIControlKindHeader: {
            double titlePt = (theme->metrics.titlebarFontSize > 0.0)
                                 ? theme->metrics.titlebarFontSize
                                 : HM_FONT_SUBHEAD_PT;
            double capPt = (theme->metrics.captionFontSize > 0.0) ? theme->metrics.captionFontSize
                                                                  : HM_FONT_CAPTION_PT;
            if (item->symbolName && item->symbolName[0] != '\0' && li->iconRectPt.width > 0.0) {
                double cx = li->iconRectPt.x + li->iconRectPt.width * 0.5;
                double cy = li->iconRectPt.y + li->iconRectPt.height * 0.5;
                (void)HSUICanvasDrawSymbol(canvas, cx, cy, item->symbolName, titlePt + 1.0,
                                           theme->palette.accentText);
            }
            if (item->label && item->label[0] != '\0') {
                HSUICanvasDrawText(canvas, li->primaryRectPt, item->label, titlePt,
                                   HSUIFontStyleSemibold, HSUITextAlignLeft, theme->palette.label,
                                   true, NULL, NULL);
            }
            if (item->secondaryText && item->secondaryText[0] != '\0' &&
                li->secondaryRectPt.width > 0.0) {
                HSUICanvasDrawText(canvas, li->secondaryRectPt, item->secondaryText, capPt,
                                   HSUIFontStyleRegular, HSUITextAlignRight,
                                   theme->palette.secondaryLabel, true, NULL, NULL);
            }
            break;
        }

        case HSUIControlKindSeparator: {
            int32_t x0 = hm_pt_to_px(li->primaryRectPt.x, canvas->scale);
            int32_t x1 = hm_pt_to_px(li->primaryRectPt.x + li->primaryRectPt.width, canvas->scale);
            int32_t yTop = hm_pt_to_px(li->framePt.y, canvas->scale);
            int32_t yBot = hm_pt_to_px(li->framePt.y + li->framePt.height, canvas->scale);
            int32_t yLine = (yBot > yTop) ? ((yTop + yBot - 1) / 2)
                                          : hm_pt_to_px(li->primaryRectPt.y, canvas->scale);
            if (x1 > x0) {
                HSUICanvasFillRectPx(canvas, x0, yLine, x1 - x0, 1, theme->palette.separator);
            }
            break;
        }

        case HSUIControlKindSwitch:
            hsui_draw_switch(canvas, theme, item, li, isFocused);
            break;

        case HSUIControlKindSlider:
            hsui_draw_slider(canvas, theme, item, li, isFocused);
            break;

        case HSUIControlKindMenuRow:
            hsui_draw_menu_row(canvas, theme, item, li, isHighlighted);
            break;

        case HSUIControlKindTextField:
            hsui_draw_text_field(canvas, theme, item, li, isFocused, caretVisible);
            break;
        }
    }

    return true;
}
