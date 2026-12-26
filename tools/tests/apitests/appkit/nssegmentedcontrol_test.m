/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * APPKIT-NSSEGMENTEDCONTROL differential parity test:
 * Found by ticket APP-TRANSMISSION-6.
 *   NSSegmentedControl / NSSegmentedCell trackingMode & setTrackingMode:,
 *   NSSegmentSwitchTracking & NSSegmentStyle ABI/enum values,
 *   selection/toggling/clearing semantics across SelectOne, SelectAny,
 *   Momentary, and MomentaryAccelerator, convenience constructors,
 *   and NSKeyedArchiver/NSKeyedUnarchiver nib coding parity.
 *
 * Strictly macOS-clean: compiles and passes on stock host macOS SDK first,
 * then cross-compiled for EdenOS arm64 and compared via diff-oracle.
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *key, BOOL ok) {
    g_checks++;
    printf("CHECK %s: %s\n", key, ok ? "PASS" : "FAIL");
    if (!ok) {
        g_fails++;
    }
}

static void check_int(const char *key, long val) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, val);
}

static void check_str(const char *key, const char *val) {
    g_checks++;
    printf("CHECK %s: %s\n", key, val ? val : "(null)");
}

static long seg_mask(NSSegmentedControl *ctrl) {
    long mask = 0;
    NSInteger count = [ctrl segmentCount];
    for (NSInteger i = 0; i < count && i < 16; i++) {
        if ([ctrl isSelectedForSegment:i]) {
            mask |= (1L << i);
        }
    }
    return mask;
}

static void check_state(const char *prefix, NSSegmentedControl *ctrl) {
    char buf[128];
    snprintf(buf, sizeof(buf), "%s_state", prefix);
    char val[128];
    snprintf(val, sizeof(val), "mode=%lu,sel=%ld,idx=%ld,mask=%ld",
             (unsigned long)[ctrl trackingMode], (long)[ctrl selectedSegment],
             (long)[ctrl indexOfSelectedItem], seg_mask(ctrl));
    check_str(buf, val);
}

static double safe_double_val(NSSegmentedControl *ctrl, BOOL *threwOut, NSString **excNameOut) {
    if (threwOut)
        *threwOut = NO;
    if (excNameOut)
        *excNameOut = nil;
    @try {
        return [ctrl doubleValueForSelectedSegment];
    } @catch (NSException *e) {
        if (threwOut)
            *threwOut = YES;
        if (excNameOut)
            *excNameOut = [e name];
        return -999.0;
    }
}

@interface SegActionObserver : NSObject {
  @public
    int calls;
    NSInteger firstSel;
    NSInteger firstIdx;
    NSInteger firstTag;
    NSInteger firstCellSel;
    long firstMask;
    double firstDoubleVal;
    BOOL firstDoubleThrew;
    NSInteger lastSel;
    NSInteger lastIdx;
    NSInteger lastTag;
    NSInteger lastCellSel;
    long lastMask;
    double lastDoubleVal;
    BOOL lastDoubleThrew;
}
- (void)reset;
- (void)onSegAction:(id)sender;
@end

@implementation SegActionObserver
- (void)reset {
    calls = 0;
    firstSel = lastSel = -99;
    firstIdx = lastIdx = -99;
    firstTag = lastTag = -99;
    firstCellSel = lastCellSel = -99;
    firstMask = lastMask = -99;
    firstDoubleVal = lastDoubleVal = -999.0;
    firstDoubleThrew = lastDoubleThrew = NO;
}

- (void)onSegAction:(id)sender {
    NSSegmentedControl *ctrl = (NSSegmentedControl *)sender;
    NSSegmentedCell *cell = (NSSegmentedCell *)[ctrl cell];
    calls++;
    BOOL threw = NO;
    double d = safe_double_val(ctrl, &threw, NULL);
    NSInteger sel = [ctrl selectedSegment];
    NSInteger idx = [ctrl indexOfSelectedItem];
    NSInteger tag = [ctrl selectedTag];
    NSInteger cellSel = [cell selectedSegment];
    long mask = seg_mask(ctrl);
    if (calls == 1) {
        firstSel = sel;
        firstIdx = idx;
        firstTag = tag;
        firstCellSel = cellSel;
        firstMask = mask;
        firstDoubleVal = d;
        firstDoubleThrew = threw;
    }
    lastSel = sel;
    lastIdx = idx;
    lastTag = tag;
    lastCellSel = cellSel;
    lastMask = mask;
    lastDoubleVal = d;
    lastDoubleThrew = threw;
}
@end

@interface SegDeallocTarget : NSObject {
  @public
    NSSegmentedControl *_ctrl;
    int calls;
    BOOL released;
}
- (void)onDeallocAction:(id)sender;
@end

@implementation SegDeallocTarget
- (void)onDeallocAction:(id)sender {
    (void)sender;
    calls++;
    [_ctrl removeFromSuperview];
    [_ctrl release];
    _ctrl = nil;
    released = YES;
}
@end

static void drive_segment_click(NSWindow *win, NSSegmentedControl *ctrl, NSInteger segIdx,
                                BOOL dragOut) {
    static NSInteger sEventNum = 100;
    NSRect b = [ctrl bounds];
    CGFloat segW = b.size.width / (CGFloat)[ctrl segmentCount];
    NSPoint localPt = NSMakePoint(((CGFloat)segIdx + 0.5) * segW, b.size.height * 0.5);
    NSPoint winPt = [ctrl convertPoint:localPt toView:nil];
    NSPoint winOut = [ctrl convertPoint:NSMakePoint(localPt.x, localPt.y + 100.0) toView:nil];
    NSEvent *downEv = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                                         location:winPt
                                    modifierFlags:0
                                        timestamp:1.0
                                     windowNumber:[win windowNumber]
                                          context:nil
                                      eventNumber:sEventNum++
                                       clickCount:1
                                         pressure:1.0f];
    NSEvent *upEv = [NSEvent mouseEventWithType:NSEventTypeLeftMouseUp
                                       location:(dragOut ? winOut : winPt)modifierFlags:0
                                      timestamp:1.1
                                   windowNumber:[win windowNumber]
                                        context:nil
                                    eventNumber:sEventNum++
                                     clickCount:1
                                       pressure:0.0f];
    [NSApp postEvent:upEv atStart:YES];
    if (dragOut) {
        NSEvent *dragEv = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDragged
                                             location:winOut
                                        modifierFlags:0
                                            timestamp:1.05
                                         windowNumber:[win windowNumber]
                                              context:nil
                                          eventNumber:sEventNum++
                                           clickCount:1
                                             pressure:1.0f];
        [NSApp postEvent:dragEv atStart:YES];
    }
    [[ctrl cell] trackMouse:downEv inRect:b ofView:ctrl untilMouseUp:YES];
}

int main(void) {
    @autoreleasepool {
        (void)[NSApplication sharedApplication];

        /* 1. Enum constants & backing types (verified against MacOSX.sdk). */
        check_int("enum_select_one", (long)NSSegmentSwitchTrackingSelectOne);
        check_int("enum_select_any", (long)NSSegmentSwitchTrackingSelectAny);
        check_int("enum_momentary", (long)NSSegmentSwitchTrackingMomentary);
        check_int("enum_momentary_accel", (long)NSSegmentSwitchTrackingMomentaryAccelerator);
        check_bool("sizeof_tracking_is_nsuinteger",
                   sizeof(NSSegmentSwitchTracking) == sizeof(NSUInteger));
        check_int("enum_style_separated", (long)NSSegmentStyleSeparated);
        check_bool("sizeof_style_is_nsinteger", sizeof(NSSegmentStyle) == sizeof(NSInteger));

        /* 2. Selector presence on NSSegmentedControl & NSSegmentedCell. */
        NSSegmentedControl *ctrl =
            [[[NSSegmentedControl alloc] initWithFrame:NSMakeRect(0, 0, 240, 28)] autorelease];
        NSSegmentedCell *cell = (NSSegmentedCell *)[ctrl cell];

        check_bool("ctrl_responds_trackingMode", [ctrl respondsToSelector:@selector(trackingMode)]);
        check_bool("ctrl_responds_setTrackingMode",
                   [ctrl respondsToSelector:@selector(setTrackingMode:)]);
        check_bool("ctrl_responds_indexOfSelectedItem",
                   [ctrl respondsToSelector:@selector(indexOfSelectedItem)]);
        check_bool("ctrl_responds_doubleValueForSelectedSegment",
                   [ctrl respondsToSelector:@selector(doubleValueForSelectedSegment)]);
        check_bool("cell_responds_trackingMode", [cell respondsToSelector:@selector(trackingMode)]);
        check_bool("cell_responds_setTrackingMode",
                   [cell respondsToSelector:@selector(setTrackingMode:)]);

        if (![ctrl respondsToSelector:@selector(setTrackingMode:)] ||
            ![ctrl respondsToSelector:@selector(trackingMode)]) {
            printf("CHECKS=%d\n", g_checks);
            printf("FAILS=%d\n", g_fails);
            printf("APPKIT-NSSEGMENTEDCONTROL-PROBE-DONE\n");
            fflush(stdout);
            return 1;
        }

        /* 3. Initial state & Control <-> Cell forwarding. */
        check_state("fresh", ctrl);
        [ctrl setSegmentCount:3];
        check_state("count3", ctrl);

        [ctrl setTrackingMode:NSSegmentSwitchTrackingMomentary];
        check_int("ctrl_to_cell_mode", (long)[cell trackingMode]);
        [cell setTrackingMode:NSSegmentSwitchTrackingMomentaryAccelerator];
        check_int("cell_to_ctrl_mode", (long)[ctrl trackingMode]);

        /* 4. SelectOne semantics. */
        [ctrl setTrackingMode:NSSegmentSwitchTrackingSelectOne];
        [ctrl setSelected:YES forSegment:0];
        check_state("one_sel0", ctrl);
        [ctrl setSelected:YES forSegment:2];
        check_state("one_sel2", ctrl);
        [ctrl setSelected:NO forSegment:2];
        check_state("one_desel2", ctrl);
        [ctrl setSelectedSegment:1];
        check_state("one_setseg1", ctrl);
        [ctrl setSelected:NO forSegment:0];
        check_state("one_desel_other0", ctrl);
        [ctrl setSelectedSegment:-1];
        check_state("one_clear", ctrl);

        /* 5. SelectAny semantics. */
        [ctrl setTrackingMode:NSSegmentSwitchTrackingSelectAny];
        [ctrl setSelected:YES forSegment:0];
        check_state("any_sel0", ctrl);
        [ctrl setSelected:YES forSegment:2];
        check_state("any_sel2", ctrl);
        [ctrl setSelected:NO forSegment:2];
        check_state("any_desel2", ctrl);
        [ctrl setSelected:YES forSegment:1];
        check_state("any_sel1", ctrl);
        [ctrl setSelectedSegment:2];
        check_state("any_setseg2", ctrl);
        [ctrl setSelectedSegment:-1];
        check_state("any_clear", ctrl);

        /* 6. Mode transitions: Any->One, One->One, One->Any, Any->Momentary, Momentary->One, One->MomAccel. */
        [ctrl setTrackingMode:NSSegmentSwitchTrackingSelectAny];
        [ctrl setSelected:YES forSegment:0];
        [ctrl setSelected:YES forSegment:2];
        [ctrl setTrackingMode:NSSegmentSwitchTrackingSelectOne];
        check_state("trans_any02_to_one", ctrl);

        [ctrl setTrackingMode:NSSegmentSwitchTrackingSelectAny];
        [ctrl setSelectedSegment:-1];
        [ctrl setSelected:YES forSegment:1];
        [ctrl setSelected:YES forSegment:2];
        [ctrl setTrackingMode:NSSegmentSwitchTrackingSelectOne];
        check_state("trans_any12_to_one", ctrl);

        [ctrl setSelectedSegment:2];
        [ctrl setTrackingMode:NSSegmentSwitchTrackingSelectOne];
        check_state("trans_one2_to_one", ctrl);

        [ctrl setTrackingMode:NSSegmentSwitchTrackingSelectAny];
        check_state("trans_one2_to_any", ctrl);

        [ctrl setTrackingMode:NSSegmentSwitchTrackingMomentary];
        check_state("trans_any2_to_mom", ctrl);

        [ctrl setTrackingMode:NSSegmentSwitchTrackingSelectOne];
        check_state("trans_mom_to_one", ctrl);

        /* 7. Momentary & MomentaryAccelerator ignore programmatic selection. */
        [ctrl setSelectedSegment:1];
        [ctrl setTrackingMode:NSSegmentSwitchTrackingMomentary];
        [ctrl setSelected:YES forSegment:0];
        check_state("mom_setsel0", ctrl);
        [ctrl setSelectedSegment:2];
        check_state("mom_setseg2", ctrl);

        [ctrl setTrackingMode:NSSegmentSwitchTrackingSelectOne];
        [ctrl setSelectedSegment:1];
        [ctrl setTrackingMode:NSSegmentSwitchTrackingMomentaryAccelerator];
        check_state("trans_one1_to_momaccel", ctrl);
        [ctrl setSelected:YES forSegment:0];
        check_state("momaccel_setsel0", ctrl);
        [ctrl setSelectedSegment:2];
        check_state("momaccel_setseg2", ctrl);
        check_bool("momaccel_double_zero", [ctrl doubleValueForSelectedSegment] == 0.0);

        /* 8. selectSegmentWithTag: across modes. */
        [ctrl setTag:100 forSegment:0];
        [ctrl setTag:200 forSegment:1];
        [ctrl setTag:300 forSegment:2];
        [ctrl setTrackingMode:NSSegmentSwitchTrackingSelectOne];
        [ctrl setSelectedSegment:-1];
        check_bool("tag_one_200", [ctrl selectSegmentWithTag:200]);
        check_bool("tag_one_999_false", ![ctrl selectSegmentWithTag:999]);
        check_state("tag_one_after", ctrl);

        [ctrl setTrackingMode:NSSegmentSwitchTrackingSelectAny];
        check_bool("tag_any_300", [ctrl selectSegmentWithTag:300]);
        check_state("tag_any_after", ctrl);

        [ctrl setTrackingMode:NSSegmentSwitchTrackingMomentary];
        check_bool("tag_mom_100", [ctrl selectSegmentWithTag:100]);
        check_state("tag_mom_after", ctrl);

        /* 9. Shrinking segmentCount clears out-of-range selectedSegment. */
        [ctrl setTrackingMode:NSSegmentSwitchTrackingSelectOne];
        [ctrl setSelectedSegment:2];
        [ctrl setSegmentCount:2];
        check_state("shrink_3_to_2", ctrl);

        /* 10. Convenience constructors. */
        NSSegmentedControl *lblCtrl =
            [NSSegmentedControl segmentedControlWithLabels:@[ @"All", @"Active", @"Paused" ]
                                              trackingMode:NSSegmentSwitchTrackingMomentary
                                                    target:nil
                                                    action:NULL];
        check_bool("conv_labels_nonnull", lblCtrl != nil);
        check_int("conv_labels_count", (long)[lblCtrl segmentCount]);
        check_int("conv_labels_mode", (long)[lblCtrl trackingMode]);
        check_str("conv_labels_1", [[lblCtrl labelForSegment:1] UTF8String]);

        NSImage *img = [[[NSImage alloc] initWithSize:NSMakeSize(16, 16)] autorelease];
        NSSegmentedControl *imgCtrl =
            [NSSegmentedControl segmentedControlWithImages:@[ img, img ]
                                              trackingMode:NSSegmentSwitchTrackingSelectAny
                                                    target:nil
                                                    action:NULL];
        check_bool("conv_images_nonnull", imgCtrl != nil);
        check_int("conv_images_count", (long)[imgCtrl segmentCount]);
        check_int("conv_images_mode", (long)[imgCtrl trackingMode]);

        /* 11. Keyed archiver / nib coding round-trip for SelectAny + Separated. */
        NSSegmentedControl *archCtrl =
            [[[NSSegmentedControl alloc] initWithFrame:NSMakeRect(0, 0, 240, 28)] autorelease];
        [archCtrl setSegmentCount:3];
        [archCtrl setLabel:@"All" forSegment:0];
        [archCtrl setLabel:@"Down" forSegment:1];
        [archCtrl setLabel:@"Up" forSegment:2];
        [archCtrl setTag:11 forSegment:0];
        [archCtrl setTag:22 forSegment:1];
        [archCtrl setTag:33 forSegment:2];
        [archCtrl setEnabled:NO forSegment:1];
        [archCtrl setTrackingMode:NSSegmentSwitchTrackingSelectAny];
        [archCtrl setSegmentStyle:NSSegmentStyleSeparated];
        [archCtrl setSelected:YES forSegment:0];
        [archCtrl setSelected:YES forSegment:2];

        NSData *encoded = [NSKeyedArchiver archivedDataWithRootObject:archCtrl];
        check_bool("archive_data_nonempty", encoded != nil && [encoded length] > 0);
        NSSegmentedControl *decoded = [NSKeyedUnarchiver unarchiveObjectWithData:encoded];
        check_bool("unarchive_nonnull", decoded != nil);
        check_state("unarchive_any", decoded);
        check_int("unarchive_style", (long)[decoded segmentStyle]);
        check_str("unarchive_label0", [[decoded labelForSegment:0] UTF8String]);
        check_str("unarchive_label2", [[decoded labelForSegment:2] UTF8String]);
        check_int("unarchive_tag1", (long)[decoded tagForSegment:1]);
        check_bool("unarchive_enabled0", [decoded isEnabledForSegment:0]);
        check_bool("unarchive_disabled1", ![decoded isEnabledForSegment:1]);

        /* 12. Keyed archiver round-trip for MomentaryAccelerator. */
        NSSegmentedControl *momCtrl =
            [[[NSSegmentedControl alloc] initWithFrame:NSMakeRect(0, 0, 180, 28)] autorelease];
        [momCtrl setSegmentCount:2];
        [momCtrl setTrackingMode:NSSegmentSwitchTrackingMomentaryAccelerator];
        NSData *momData = [NSKeyedArchiver archivedDataWithRootObject:momCtrl];
        NSSegmentedControl *momDecoded = [NSKeyedUnarchiver unarchiveObjectWithData:momData];
        check_state("unarchive_momaccel", momDecoded);

        /* 13. Action callback selection visibility in Momentary / MomentaryAccelerator
         *     and doubleValueForSelectedSegment tracking & mode validation. */
        {
            NSWindow *win = [[[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 300, 100)
                                                         styleMask:NSWindowStyleMaskTitled
                                                           backing:NSBackingStoreBuffered
                                                             defer:NO] autorelease];
            NSSegmentedControl *tctrl = [[[NSSegmentedControl alloc]
                initWithFrame:NSMakeRect(20, 20, 240, 28)] autorelease];
            [tctrl setSegmentCount:3];
            [tctrl setLabel:@"A" forSegment:0];
            [tctrl setLabel:@"B" forSegment:1];
            [tctrl setLabel:@"C" forSegment:2];
            [tctrl setWidth:80.0 forSegment:0];
            [tctrl setWidth:80.0 forSegment:1];
            [tctrl setWidth:80.0 forSegment:2];
            [tctrl setTag:100 forSegment:0];
            [tctrl setTag:200 forSegment:1];
            [tctrl setTag:300 forSegment:2];
            SegActionObserver *obs = [[[SegActionObserver alloc] init] autorelease];
            [tctrl setTarget:obs];
            [tctrl setAction:@selector(onSegAction:)];
            [[win contentView] addSubview:tctrl];
            [win layoutIfNeeded];

            /* 13a. doubleValueForSelectedSegment raises NSGenericException outside MomentaryAccelerator. */
            [tctrl setTrackingMode:NSSegmentSwitchTrackingSelectOne];
            BOOL threw = NO;
            NSString *excName = nil;
            (void)safe_double_val(tctrl, &threw, &excName);
            check_bool("dbl_selectone_throws",
                       threw && [excName isEqualToString:NSGenericException]);

            [tctrl setTrackingMode:NSSegmentSwitchTrackingSelectAny];
            (void)safe_double_val(tctrl, &threw, &excName);
            check_bool("dbl_selectany_throws",
                       threw && [excName isEqualToString:NSGenericException]);

            [tctrl setTrackingMode:NSSegmentSwitchTrackingMomentary];
            (void)safe_double_val(tctrl, &threw, &excName);
            check_bool("dbl_momentary_throws",
                       threw && [excName isEqualToString:NSGenericException]);

            [tctrl setTrackingMode:NSSegmentSwitchTrackingMomentaryAccelerator];
            double idleDbl = safe_double_val(tctrl, &threw, &excName);
            check_bool("dbl_momaccel_idle_ok", !threw && idleDbl == 0.0);

            /* 13b. Momentary click on segment 1 (tag 200). */
            [tctrl setTrackingMode:NSSegmentSwitchTrackingMomentary];
            [obs reset];
            drive_segment_click(win, tctrl, 1, NO);
            check_int("mom_click1_calls", obs->calls);
            check_int("mom_click1_action_sel", (long)obs->firstSel);
            check_int("mom_click1_action_idx", (long)obs->firstIdx);
            check_int("mom_click1_action_tag", (long)obs->firstTag);
            check_int("mom_click1_action_cell_sel", (long)obs->firstCellSel);
            check_int("mom_click1_action_mask", obs->firstMask);
            check_state("mom_click1_after", tctrl);
            check_int("mom_click1_after_tag", (long)[tctrl selectedTag]);

            /* 13c. Momentary click on segment 2 (tag 300). */
            [obs reset];
            drive_segment_click(win, tctrl, 2, NO);
            check_int("mom_click2_calls", obs->calls);
            check_int("mom_click2_action_sel", (long)obs->firstSel);
            check_int("mom_click2_action_idx", (long)obs->firstIdx);
            check_int("mom_click2_action_tag", (long)obs->firstTag);
            check_state("mom_click2_after", tctrl);

            /* 13d. Momentary drag-outside cancels without firing action. */
            [obs reset];
            drive_segment_click(win, tctrl, 1, YES);
            check_int("mom_dragout_calls", obs->calls);
            check_state("mom_dragout_after", tctrl);

            /* 13e. Momentary disabled segment click does not fire action. */
            [tctrl setEnabled:NO forSegment:1];
            [obs reset];
            drive_segment_click(win, tctrl, 1, NO);
            check_int("mom_disabled_calls", obs->calls);
            check_state("mom_disabled_after", tctrl);
            [tctrl setEnabled:YES forSegment:1];

            /* 13f. MomentaryAccelerator click on segment 1 (tag 200). */
            [tctrl setTrackingMode:NSSegmentSwitchTrackingMomentaryAccelerator];
            [obs reset];
            drive_segment_click(win, tctrl, 1, NO);
            check_int("momaccel_click1_calls", obs->calls);
            check_int("momaccel_click1_press_sel", (long)obs->firstSel);
            check_int("momaccel_click1_press_idx", (long)obs->firstIdx);
            check_int("momaccel_click1_press_tag", (long)obs->firstTag);
            check_int("momaccel_click1_press_cell_sel", (long)obs->firstCellSel);
            check_int("momaccel_click1_press_mask", obs->firstMask);
            check_bool("momaccel_click1_press_dbl_one",
                       !obs->firstDoubleThrew && obs->firstDoubleVal == 1.0);
            check_int("momaccel_click1_rel_sel", (long)obs->lastSel);
            check_int("momaccel_click1_rel_idx", (long)obs->lastIdx);
            check_int("momaccel_click1_rel_mask", obs->lastMask);
            check_bool("momaccel_click1_rel_dbl_zero",
                       !obs->lastDoubleThrew && obs->lastDoubleVal == 0.0);
            check_state("momaccel_click1_after", tctrl);
            double afterDbl = safe_double_val(tctrl, &threw, NULL);
            check_bool("momaccel_click1_after_dbl_zero", !threw && afterDbl == 0.0);

            /* 13g. SelectOne real click on segment 2 (tag 300). */
            [tctrl setTrackingMode:NSSegmentSwitchTrackingSelectOne];
            [obs reset];
            drive_segment_click(win, tctrl, 2, NO);
            check_int("one_click2_calls", obs->calls);
            check_int("one_click2_action_sel", (long)obs->firstSel);
            check_int("one_click2_action_tag", (long)obs->firstTag);
            check_int("one_click2_action_mask", obs->firstMask);
            check_state("one_click2_after", tctrl);

            /* 13h. SelectAny real click toggles segment 2 off and segment 0 on. */
            [tctrl setTrackingMode:NSSegmentSwitchTrackingSelectAny];
            [obs reset];
            drive_segment_click(win, tctrl, 2, NO);
            check_int("any_click2_calls", obs->calls);
            check_int("any_click2_action_sel", (long)obs->firstSel);
            check_int("any_click2_action_mask", obs->firstMask);
            check_state("any_click2_after", tctrl);

            [obs reset];
            drive_segment_click(win, tctrl, 0, NO);
            check_int("any_click0_calls", obs->calls);
            check_int("any_click0_action_sel", (long)obs->firstSel);
            check_int("any_click0_action_tag", (long)obs->firstTag);
            check_int("any_click0_action_mask", obs->firstMask);
            check_state("any_click0_after", tctrl);

            /* 13i. Momentary press whose action deallocates the control must not
             *      use the freed control/cell after the callback returns. */
            NSWindow *dwin = [[[NSWindow alloc] initWithContentRect:NSMakeRect(120, 120, 300, 100)
                                                          styleMask:NSWindowStyleMaskTitled
                                                            backing:NSBackingStoreBuffered
                                                              defer:NO] autorelease];
            NSSegmentedControl *dctrl =
                [[NSSegmentedControl alloc] initWithFrame:NSMakeRect(20, 20, 160, 28)];
            [dctrl setSegmentCount:2];
            [dctrl setLabel:@"One" forSegment:0];
            [dctrl setLabel:@"Two" forSegment:1];
            [dctrl setWidth:80.0 forSegment:0];
            [dctrl setWidth:80.0 forSegment:1];
            [dctrl setTrackingMode:NSSegmentSwitchTrackingMomentary];
            SegDeallocTarget *dtarget = [[[SegDeallocTarget alloc] init] autorelease];
            dtarget->_ctrl = dctrl;
            [dctrl setTarget:dtarget];
            [dctrl setAction:@selector(onDeallocAction:)];
            [[dwin contentView] addSubview:dctrl];
            [dwin layoutIfNeeded];
            [dctrl performClick:nil];
            check_int("mom_dealloc_action_calls", dtarget->calls);
            check_bool("mom_dealloc_action_released", dtarget->released);
        }

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("APPKIT-NSSEGMENTEDCONTROL-PROBE-DONE\n");
        fflush(stdout);
        return (g_fails == 0) ? 0 : 1;
    }
}
