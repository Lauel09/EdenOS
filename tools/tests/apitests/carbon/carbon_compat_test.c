/* SPDX-License-Identifier: MPL-2.0
 * carbon_compat_test.c -- Differential parity test for FND-CARBON-1:
 *   GetThemeMetric, HIThemeDrawButton, KBGetLayoutType,
 *   LMGetKbdLast, ReceiveNextEvent, ReleaseEvent, AEProcessEvent.
 *
 * Compiles cleanly against stock macOS SDK and runs identically on both
 * host macOS (oracle) and EdenOS arm64 HVF.
 */
#include <Carbon/Carbon.h>
#include <CoreGraphics/CoreGraphics.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_eq_int(const char *name, int got, int want) {
    g_checks++;
    if (got == want) {
        printf("CHECK %s: %d\n", name, got);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL(got=%d,want=%d)\n", name, got, want);
    }
}

static void check_eq_u32(const char *name, uint32_t got, uint32_t want) {
    g_checks++;
    if (got == want) {
        printf("CHECK %s: 0x%08x\n", name, (unsigned)got);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL(got=0x%08x,want=0x%08x)\n", name, (unsigned)got, (unsigned)want);
    }
}

static void check_rect(const char *name, HIRect got, double x, double y, double w, double h) {
    g_checks++;
    int ok = (fabs(got.origin.x - x) < 0.01 && fabs(got.origin.y - y) < 0.01 &&
              fabs(got.size.width - w) < 0.01 && fabs(got.size.height - h) < 0.01);
    if (ok) {
        printf("CHECK %s: %.0f,%.0f,%.0f,%.0f\n", name, got.origin.x, got.origin.y, got.size.width,
               got.size.height);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL(got=%.1f,%.1f,%.1f,%.1f)\n", name, got.origin.x, got.origin.y,
               got.size.width, got.size.height);
    }
}

int main(void) {
    /* 1. LMGetKbdLast & KBGetLayoutType */
    UInt8 kbd_type = LMGetKbdType();
    UInt8 kbd_last = LMGetKbdLast();
    check_eq_int("lm_kbd_last_matches_type", (kbd_last == kbd_type) ? 1 : 0, 1);

    PhysicalKeyboardLayoutType cur_layout = KBGetLayoutType((SInt16)kbd_type);
    int cur_valid =
        (cur_layout == kKeyboardANSI || cur_layout == kKeyboardISO || cur_layout == kKeyboardJIS)
            ? 1
            : 0;
    check_eq_int("kb_layout_current_valid", cur_valid, 1);
    check_eq_u32("kb_layout_40_ansi", (uint32_t)KBGetLayoutType(40), (uint32_t)kKeyboardANSI);
    check_eq_u32("kb_layout_41_iso", (uint32_t)KBGetLayoutType(41), (uint32_t)kKeyboardISO);
    check_eq_u32("kb_layout_42_jis", (uint32_t)KBGetLayoutType(42), (uint32_t)kKeyboardJIS);
    check_eq_u32("kb_layout_1_ansi", (uint32_t)KBGetLayoutType(1), (uint32_t)kKeyboardANSI);
    check_eq_u32("kb_layout_4_iso", (uint32_t)KBGetLayoutType(4), (uint32_t)kKeyboardISO);
    check_eq_u32("kb_layout_18_jis", (uint32_t)KBGetLayoutType(18), (uint32_t)kKeyboardJIS);
    check_eq_u32("kb_layout_0_unknown", (uint32_t)KBGetLayoutType(0), (uint32_t)kKeyboardUnknown);
    check_eq_u32("kb_layout_neg1_unknown", (uint32_t)KBGetLayoutType(-1),
                 (uint32_t)kKeyboardUnknown);

    /* 2. GetThemeMetric */
    check_eq_int("theme_metric_null_out", (int)GetThemeMetric(kThemeMetricScrollBarWidth, NULL),
                 (int)paramErr);

    SInt32 val = -123;
    OSStatus st = GetThemeMetric(999999U, &val);
    check_eq_int("theme_metric_unknown_rc", (int)st, (int)paramErr);
    check_eq_int("theme_metric_unknown_val", (int)val, 0);

    static const struct {
        const char *name;
        ThemeMetric id;
        SInt32 want;
    } k_metrics[] = {
        {"metric_scrollbar_width", kThemeMetricScrollBarWidth, 15},
        {"metric_small_scrollbar_width", kThemeMetricSmallScrollBarWidth, 11},
        {"metric_checkbox_width", kThemeMetricCheckBoxWidth, 18},
        {"metric_checkbox_height", kThemeMetricCheckBoxHeight, 18},
        {"metric_radiobutton_width", kThemeMetricRadioButtonWidth, 18},
        {"metric_radiobutton_height", kThemeMetricRadioButtonHeight, 18},
        {"metric_pushbutton_height", kThemeMetricPushButtonHeight, 20},
        {"metric_small_pushbutton_height", kThemeMetricSmallPushButtonHeight, 17},
        {"metric_large_progress_thickness", kThemeMetricLargeProgressBarThickness, 16},
        {"metric_focus_rect_outset", kThemeMetricFocusRectOutset, 4},
    };
    for (size_t i = 0; i < sizeof(k_metrics) / sizeof(k_metrics[0]); i++) {
        val = -1;
        st = GetThemeMetric(k_metrics[i].id, &val);
        check_eq_int(k_metrics[i].name, (st == noErr) ? (int)val : -9999, (int)k_metrics[i].want);
    }

    /* 3. HIThemeDrawButton */
    HIRect bounds = CGRectMake(10.0, 20.0, 100.0, 32.0);
    HIRect label = CGRectMake(-1.0, -1.0, -1.0, -1.0);
    HIThemeButtonDrawInfo info;
    memset(&info, 0, sizeof(info));
    info.version = 0;
    info.state = kThemeStateActive;
    info.kind = kThemePushButton;
    info.value = kThemeButtonOff;
    info.adornment = kThemeAdornmentNone;

    check_eq_int("hitheme_btn_null_ctx",
                 (int)HIThemeDrawButton(&bounds, &info, NULL, kHIThemeOrientationNormal, &label),
                 (int)paramErr);

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    uint32_t pixels[128 * 64];
    memset(pixels, 0, sizeof(pixels));
    CGContextRef ctx =
        CGBitmapContextCreate(pixels, 128, 64, 8, 128 * 4, cs, kCGImageAlphaPremultipliedLast);
    check_eq_int("cg_bitmap_ctx_created", (ctx != NULL) ? 1 : 0, 1);

    if (ctx != NULL) {
        st = HIThemeDrawButton(&bounds, &info, ctx, kHIThemeOrientationNormal, &label);
        check_eq_int("hitheme_push_rc", (int)st, (int)noErr);
        check_rect("hitheme_push_label", label, 12.0, 22.0, 96.0, 28.0);

        int nonzero_px = 0;
        for (size_t i = 0; i < 128 * 64; i++) {
            if (pixels[i] != 0) {
                nonzero_px++;
            }
        }
        check_eq_int("hitheme_push_drew_pixels", (nonzero_px > 0) ? 1 : 0, 1);

        info.kind = kThemeCheckBox;
        st = HIThemeDrawButton(&bounds, &info, ctx, kHIThemeOrientationNormal, &label);
        check_eq_int("hitheme_checkbox_rc", (int)st, (int)noErr);
        check_rect("hitheme_checkbox_label", label, 30.0, 20.0, 80.0, 32.0);

        info.kind = kThemeRadioButton;
        st = HIThemeDrawButton(&bounds, &info, ctx, kHIThemeOrientationNormal, &label);
        check_eq_int("hitheme_radio_rc", (int)st, (int)noErr);
        check_rect("hitheme_radio_label", label, 30.0, 20.0, 80.0, 32.0);

        info.kind = kThemePushButton;
        st = HIThemeDrawButton(&bounds, &info, ctx, kHIThemeOrientationInverted, NULL);
        check_eq_int("hitheme_null_label_inverted_rc", (int)st, (int)noErr);

        CGContextRelease(ctx);
    }
    if (cs != NULL) {
        CGColorSpaceRelease(cs);
    }

    /* 4. ReceiveNextEvent, ReleaseEvent, AEProcessEvent */
    EventRef ev = (EventRef)(uintptr_t)0x1;
    EventTypeSpec spec = {kEventClassKeyboard, kEventRawKeyDown};

    check_eq_int("receive_next_event_null_out", (int)ReceiveNextEvent(0, NULL, 0.0, true, NULL),
                 (int)paramErr);

    st = ReceiveNextEvent(1, &spec, 0.0, true, &ev);
    check_eq_int("receive_next_event_timeout0_rc", (int)st, (int)eventLoopTimedOutErr);
    check_eq_int("receive_next_event_timeout0_ev_null", (ev == NULL) ? 1 : 0, 1);

    ev = (EventRef)(uintptr_t)0x1;
    st = ReceiveNextEvent(1, &spec, 0.005, true, &ev);
    check_eq_int("receive_next_event_short_timeout_rc", (int)st, (int)eventLoopTimedOutErr);
    check_eq_int("receive_next_event_short_timeout_ev_null", (ev == NULL) ? 1 : 0, 1);

    ReleaseEvent(NULL);
    check_eq_int("release_event_null_safe", 1, 1);

    check_eq_int("ae_process_event_null", (int)AEProcessEvent(NULL), (int)paramErr);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-FND-CARBON-COMPAT-PROBE-DONE\n");
    return (g_fails == 0) ? 0 : 1;
}
