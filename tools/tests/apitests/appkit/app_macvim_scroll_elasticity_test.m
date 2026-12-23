/* SPDX-License-Identifier: MPL-2.0 */
/* app_macvim_scroll_elasticity_test.m
 * Differential AppKit oracle for APP-MACVIM-4:
 *   - NSScrollElasticity enum values match Apple MacOSX.sdk
 *   - NSScrollView verticalScrollElasticity / horizontalScrollElasticity and adjacent
 *     macOS 10.7+ properties match host macOS defaults, round-trip mutations,
 *     and scroller style/knobStyle propagation without throwing.
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdio.h>

static int g_fails = 0;

static void check_int(const char *name, long got, long want) {
    int ok = (got == want);
    printf("CHECK %s: %ld\n", name, got);
    if (!ok) {
        printf("FAIL: %s got=%ld want=%ld\n", name, got, want);
        g_fails++;
    }
}

static void check_double(const char *name, double got, double want) {
    int ok = fabs(got - want) < 1e-6;
    printf("CHECK %s: %.2f\n", name, got);
    if (!ok) {
        printf("FAIL: %s got=%.6f want=%.6f\n", name, got, want);
        g_fails++;
    }
}

int main(void) {
    @autoreleasepool {
        /* 1. Enum values */
        check_int("enum_automatic", (long)NSScrollElasticityAutomatic, 0);
        check_int("enum_none", (long)NSScrollElasticityNone, 1);
        check_int("enum_allowed", (long)NSScrollElasticityAllowed, 2);

        /* 2. Selector responsiveness */
        Class cls = [NSScrollView class];
        check_int("resp_vElast_get",
                  [cls instancesRespondToSelector:@selector(verticalScrollElasticity)], 1);
        check_int("resp_vElast_set",
                  [cls instancesRespondToSelector:@selector(setVerticalScrollElasticity:)], 1);
        check_int("resp_hElast_get",
                  [cls instancesRespondToSelector:@selector(horizontalScrollElasticity)], 1);
        check_int("resp_hElast_set",
                  [cls instancesRespondToSelector:@selector(setHorizontalScrollElasticity:)], 1);
        check_int("resp_predom_get",
                  [cls instancesRespondToSelector:@selector(usesPredominantAxisScrolling)], 1);
        check_int("resp_predom_set",
                  [cls instancesRespondToSelector:@selector(setUsesPredominantAxisScrolling:)], 1);
        check_int("resp_scrollerStyle_get",
                  [cls instancesRespondToSelector:@selector(scrollerStyle)], 1);
        check_int("resp_scrollerStyle_set",
                  [cls instancesRespondToSelector:@selector(setScrollerStyle:)], 1);
        check_int("resp_knobStyle_get",
                  [cls instancesRespondToSelector:@selector(scrollerKnobStyle)], 1);
        check_int("resp_knobStyle_set",
                  [cls instancesRespondToSelector:@selector(setScrollerKnobStyle:)], 1);
        check_int("resp_allowsMag_get",
                  [cls instancesRespondToSelector:@selector(allowsMagnification)], 1);
        check_int("resp_allowsMag_set",
                  [cls instancesRespondToSelector:@selector(setAllowsMagnification:)], 1);
        check_int("resp_mag_get", [cls instancesRespondToSelector:@selector(magnification)], 1);
        check_int("resp_mag_set", [cls instancesRespondToSelector:@selector(setMagnification:)], 1);
        check_int("resp_minMag_get", [cls instancesRespondToSelector:@selector(minMagnification)],
                  1);
        check_int("resp_maxMag_get", [cls instancesRespondToSelector:@selector(maxMagnification)],
                  1);
        check_int("resp_magCentered",
                  [cls instancesRespondToSelector:@selector(setMagnification:centeredAtPoint:)], 1);
        check_int("resp_magToFit", [cls instancesRespondToSelector:@selector(magnifyToFitRect:)],
                  1);
        check_int("resp_autoInsets_get",
                  [cls instancesRespondToSelector:@selector(automaticallyAdjustsContentInsets)], 1);
        check_int("resp_autoInsets_set",
                  [cls instancesRespondToSelector:@selector(setAutomaticallyAdjustsContentInsets:)],
                  1);
        check_int("resp_contentInsets_get",
                  [cls instancesRespondToSelector:@selector(contentInsets)], 1);
        check_int("resp_contentInsets_set",
                  [cls instancesRespondToSelector:@selector(setContentInsets:)], 1);
        check_int("resp_scrollerInsets_get",
                  [cls instancesRespondToSelector:@selector(scrollerInsets)], 1);
        check_int("resp_scrollerInsets_set",
                  [cls instancesRespondToSelector:@selector(setScrollerInsets:)], 1);
        check_int("resp_flashScrollers", [cls instancesRespondToSelector:@selector(flashScrollers)],
                  1);

        /* 3. Defaults */
        NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 320, 240)];
        check_int("default_vElast", (long)[sv verticalScrollElasticity],
                  (long)NSScrollElasticityAutomatic);
        check_int("default_hElast", (long)[sv horizontalScrollElasticity],
                  (long)NSScrollElasticityAutomatic);
        check_int("default_predom", [sv usesPredominantAxisScrolling] ? 1 : 0, 1);
        check_int("default_scrollerStyle_matches_pref",
                  ([sv scrollerStyle] == [NSScroller preferredScrollerStyle]) ? 1 : 0, 1);
        check_int("default_knobStyle", (long)[sv scrollerKnobStyle],
                  (long)NSScrollerKnobStyleDefault);
        check_int("default_allowsMag", [sv allowsMagnification] ? 1 : 0, 0);
        check_double("default_mag", (double)[sv magnification], 1.0);
        check_double("default_minMag", (double)[sv minMagnification], 0.25);
        check_double("default_maxMag", (double)[sv maxMagnification], 4.0);
        check_int("default_autoInsets", [sv automaticallyAdjustsContentInsets] ? 1 : 0, 1);
        NSEdgeInsets defCI = [sv contentInsets];
        check_double("default_ci_top", (double)defCI.top, 0.0);
        check_double("default_ci_left", (double)defCI.left, 0.0);
        check_double("default_ci_bottom", (double)defCI.bottom, 0.0);
        check_double("default_ci_right", (double)defCI.right, 0.0);

        /* 4. Independent elasticity mutations (MacVim calls setVerticalScrollElasticity:NSScrollElasticityNone) */
        [sv setVerticalScrollElasticity:NSScrollElasticityNone];
        check_int("after_setVNone_v", (long)[sv verticalScrollElasticity],
                  (long)NSScrollElasticityNone);
        check_int("after_setVNone_h", (long)[sv horizontalScrollElasticity],
                  (long)NSScrollElasticityAutomatic);

        [sv setHorizontalScrollElasticity:NSScrollElasticityAllowed];
        check_int("after_setHAllowed_v", (long)[sv verticalScrollElasticity],
                  (long)NSScrollElasticityNone);
        check_int("after_setHAllowed_h", (long)[sv horizontalScrollElasticity],
                  (long)NSScrollElasticityAllowed);

        [sv setVerticalScrollElasticity:NSScrollElasticityAllowed];
        check_int("after_setVAllowed_v", (long)[sv verticalScrollElasticity],
                  (long)NSScrollElasticityAllowed);

        [sv setVerticalScrollElasticity:NSScrollElasticityAutomatic];
        check_int("after_setVAuto_v", (long)[sv verticalScrollElasticity],
                  (long)NSScrollElasticityAutomatic);

        /* 5. Adjacent 10.7+ properties */
        [sv setUsesPredominantAxisScrolling:NO];
        check_int("predom_no", [sv usesPredominantAxisScrolling] ? 1 : 0, 0);
        [sv setUsesPredominantAxisScrolling:YES];
        check_int("predom_yes", [sv usesPredominantAxisScrolling] ? 1 : 0, 1);

        [sv setAllowsMagnification:YES];
        [sv setMinMagnification:0.5];
        [sv setMaxMagnification:6.0];
        [sv setMagnification:2.5];
        check_int("allowsMag_yes", [sv allowsMagnification] ? 1 : 0, 1);
        check_double("mag_set", (double)[sv magnification], 2.5);
        check_double("minMag_set", (double)[sv minMagnification], 0.5);
        check_double("maxMag_set", (double)[sv maxMagnification], 6.0);

        [sv setMagnification:10.0 centeredAtPoint:NSZeroPoint];
        check_double("mag_clamp_hi", (double)[sv magnification], 6.0);
        [sv setMagnification:0.1 centeredAtPoint:NSZeroPoint];
        check_double("mag_clamp_lo", (double)[sv magnification], 0.5);

        [sv setAutomaticallyAdjustsContentInsets:NO];
        check_int("autoInsets_no", [sv automaticallyAdjustsContentInsets] ? 1 : 0, 0);
        [sv setContentInsets:NSEdgeInsetsMake(10.0, 20.0, 30.0, 40.0)];
        NSEdgeInsets ci = [sv contentInsets];
        check_double("ci_top", (double)ci.top, 10.0);
        check_double("ci_left", (double)ci.left, 20.0);
        check_double("ci_bottom", (double)ci.bottom, 30.0);
        check_double("ci_right", (double)ci.right, 40.0);

        [sv setScrollerInsets:NSEdgeInsetsMake(1.0, 2.0, 3.0, 4.0)];
        NSEdgeInsets si = [sv scrollerInsets];
        check_double("si_top", (double)si.top, 1.0);
        check_double("si_left", (double)si.left, 2.0);
        check_double("si_bottom", (double)si.bottom, 3.0);
        check_double("si_right", (double)si.right, 4.0);

        /* 6. Scroller style & knobStyle propagation */
        [sv setHasVerticalScroller:YES];
        [sv setHasHorizontalScroller:YES];
        [sv setScrollerKnobStyle:NSScrollerKnobStyleLight];
        [sv setScrollerStyle:NSScrollerStyleLegacy];
        check_int("vScroller_knobStyle", (long)[[sv verticalScroller] knobStyle],
                  (long)NSScrollerKnobStyleLight);
        check_int("hScroller_knobStyle", (long)[[sv horizontalScroller] knobStyle],
                  (long)NSScrollerKnobStyleLight);
        check_int("vScroller_style", (long)[[sv verticalScroller] scrollerStyle],
                  (long)NSScrollerStyleLegacy);
        check_int("hScroller_style", (long)[[sv horizontalScroller] scrollerStyle],
                  (long)NSScrollerStyleLegacy);

        NSScroller *replacement = [[NSScroller alloc] initWithFrame:NSMakeRect(0, 0, 15, 200)];
        [sv setVerticalScroller:replacement];
        check_int("repl_knobStyle", (long)[[sv verticalScroller] knobStyle],
                  (long)NSScrollerKnobStyleLight);
        check_int("repl_style", (long)[[sv verticalScroller] scrollerStyle],
                  (long)NSScrollerStyleLegacy);

        [sv flashScrollers];
        [replacement release];
        [sv release];

        /* 7. NSResponder NSTouchBarProvider */
        check_int("resp_responder_touchBar",
                  [[NSResponder class] instancesRespondToSelector:@selector(touchBar)], 1);
        check_int("resp_responder_setTouchBar",
                  [[NSResponder class] instancesRespondToSelector:@selector(setTouchBar:)], 1);
        check_int("resp_responder_makeTouchBar",
                  [[NSResponder class] instancesRespondToSelector:@selector(makeTouchBar)], 1);
        NSWindowController *wc = [[NSWindowController alloc] initWithWindow:nil];
        check_int("wc_touchBar_default_nil", [wc touchBar] == nil ? 1 : 0, 1);
        NSTouchBar *tb = [[NSTouchBar alloc] init];
        [wc setTouchBar:tb];
        check_int("wc_touchBar_roundtrip", [wc touchBar] == tb ? 1 : 0, 1);
        [wc setTouchBar:nil];
        check_int("wc_touchBar_cleared", [wc touchBar] == nil ? 1 : 0, 1);
        [tb release];
        [wc release];

        printf("FAILS=%d\n", g_fails);
        printf("APP-MACVIM-4-SCROLL-ELASTICITY-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
