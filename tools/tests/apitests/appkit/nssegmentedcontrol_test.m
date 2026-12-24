/* SPDX-License-Identifier: MPL-2.0 */
/*
 * APP-TRANSMISSION-6 differential parity test:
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
            printf("APP-TRANSMISSION-6-PROBE-DONE\n");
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

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("APP-TRANSMISSION-6-PROBE-DONE\n");
        fflush(stdout);
        return (g_fails == 0) ? 0 : 1;
    }
}
