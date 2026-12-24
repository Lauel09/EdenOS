/* SPDX-License-Identifier: MPL-2.0 */
/*
 * nstextcontainer_test.m
 *
 * Host macOS + EdenOS differential parity test for APP-TRANSMISSION-9:
 *   Verifies canonical single NSTextContainer class (owned by UIFoundation,
 *   re-exported by AppKit) and full macOS-parity NSTextContainer APIs:
 *   init, initWithSize:, initWithContainerSize:, size/containerSize aliasing,
 *   lineFragmentPadding, lineBreakMode, maximumNumberOfLines, exclusionPaths,
 *   isSimpleRectangularTextContainer, widthTracksTextView/heightTracksTextView,
 *   textView/layoutManager/replaceLayoutManager: wiring, containsPoint:,
 *   lineFragmentRectForProposedRect:atIndex:writingDirection:remainingRect:,
 *   and NSCoding keyed archiving round-trip.
 */

#import <AppKit/AppKit.h>
#include <math.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_eq_int(const char *name, long got, long expected) {
    g_checks++;
    if (got == expected) {
        printf("CHECK %s: PASS (%ld)\n", name, got);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL (got=%ld expected=%ld)\n", name, got, expected);
    }
    fflush(stdout);
}

static void check_near(const char *name, double got, double expected, double tol) {
    g_checks++;
    if (fabs(got - expected) <= tol) {
        printf("CHECK %s: PASS (%.1f)\n", name, expected);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL (got=%.2f expected=%.2f)\n", name, got, expected);
    }
    fflush(stdout);
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];

        /* 1. Single class identity and selector availability */
        Class tcCls = NSClassFromString(@"NSTextContainer");
        check_eq_int("t1_class_identity", tcCls == [NSTextContainer class] ? 1 : 0, 1);
        check_eq_int("t1_responds_containerSize",
                     [tcCls instancesRespondToSelector:@selector(containerSize)] ? 1 : 0, 1);
        check_eq_int("t1_responds_setContainerSize",
                     [tcCls instancesRespondToSelector:@selector(setContainerSize:)] ? 1 : 0, 1);
        check_eq_int("t1_responds_size", [tcCls instancesRespondToSelector:@selector(size)] ? 1 : 0,
                     1);
        check_eq_int("t1_responds_setSize",
                     [tcCls instancesRespondToSelector:@selector(setSize:)] ? 1 : 0, 1);
        check_eq_int("t1_responds_textView",
                     [tcCls instancesRespondToSelector:@selector(textView)] ? 1 : 0, 1);
        check_eq_int("t1_responds_initWithCoder",
                     [tcCls instancesRespondToSelector:@selector(initWithCoder:)] ? 1 : 0, 1);

        /* 2. Default init values */
        NSTextContainer *c0 = [[NSTextContainer alloc] init];
        check_near("t2_init_size_w", c0.size.width, 1e7, 1.0);
        check_near("t2_init_size_h", c0.size.height, 1e7, 1.0);
        check_near("t2_init_csize_w", c0.containerSize.width, 1e7, 1.0);
        check_near("t2_init_csize_h", c0.containerSize.height, 1e7, 1.0);
        check_near("t2_init_padding", c0.lineFragmentPadding, 5.0, 0.01);
        check_eq_int("t2_init_lineBreakMode", (long)c0.lineBreakMode,
                     (long)NSLineBreakByWordWrapping);
        check_eq_int("t2_init_maxLines", (long)c0.maximumNumberOfLines, 0);
        check_eq_int("t2_init_wTrack", c0.widthTracksTextView ? 1 : 0, 0);
        check_eq_int("t2_init_hTrack", c0.heightTracksTextView ? 1 : 0, 0);
        check_eq_int("t2_init_simpleRect", c0.isSimpleRectangularTextContainer ? 1 : 0, 1);
        check_eq_int("t2_init_exclCount", (long)c0.exclusionPaths.count, 0);

        /* 3. initWithSize: & initWithContainerSize: + size/containerSize aliasing */
        NSTextContainer *c1 = [[NSTextContainer alloc] initWithSize:NSMakeSize(240.0, 320.0)];
        check_near("t3_initWithSize_w", c1.size.width, 240.0, 0.01);
        check_near("t3_initWithSize_h", c1.size.height, 320.0, 0.01);
        check_near("t3_initWithSize_csize_w", c1.containerSize.width, 240.0, 0.01);
        check_near("t3_initWithSize_csize_h", c1.containerSize.height, 320.0, 0.01);

        [c1 setContainerSize:NSMakeSize(180.0, 260.0)];
        check_near("t3_setContainerSize_syncs_size_w", c1.size.width, 180.0, 0.01);
        check_near("t3_setContainerSize_syncs_size_h", c1.size.height, 260.0, 0.01);

        c1.size = NSMakeSize(300.0, 400.0);
        check_near("t3_setSize_syncs_csize_w", c1.containerSize.width, 300.0, 0.01);
        check_near("t3_setSize_syncs_csize_h", c1.containerSize.height, 400.0, 0.01);

        NSTextContainer *c2 =
            [[NSTextContainer alloc] initWithContainerSize:NSMakeSize(150.0, 220.0)];
        check_near("t3_initWithContainerSize_w", c2.size.width, 150.0, 0.01);
        check_near("t3_initWithContainerSize_h", c2.size.height, 220.0, 0.01);

        /* 4. lineFragmentPadding, lineBreakMode, maximumNumberOfLines, exclusionPaths,
         *    isSimpleRectangularTextContainer */
        c1.lineFragmentPadding = 8.0;
        check_near("t4_padding", c1.lineFragmentPadding, 8.0, 0.01);
        c1.lineBreakMode = NSLineBreakByTruncatingTail;
        check_eq_int("t4_lineBreakMode", (long)c1.lineBreakMode, (long)NSLineBreakByTruncatingTail);
        c1.maximumNumberOfLines = 3;
        check_eq_int("t4_maxLines", (long)c1.maximumNumberOfLines, 3);
        check_eq_int("t4_simple_with_maxLines", c1.isSimpleRectangularTextContainer ? 1 : 0, 0);
        c1.maximumNumberOfLines = 0;
        check_eq_int("t4_simple_reset", c1.isSimpleRectangularTextContainer ? 1 : 0, 1);

        NSBezierPath *path = [NSBezierPath bezierPathWithRect:NSMakeRect(10.0, 10.0, 20.0, 20.0)];
        c1.exclusionPaths = @[ path ];
        check_eq_int("t4_exclCount", (long)c1.exclusionPaths.count, 1);
        check_eq_int("t4_simple_with_excl", c1.isSimpleRectangularTextContainer ? 1 : 0, 0);
        c1.exclusionPaths = @[];
        check_eq_int("t4_simple_after_clear_excl", c1.isSimpleRectangularTextContainer ? 1 : 0, 1);

        /* 5. lineFragmentRectForProposedRect:atIndex:writingDirection:remainingRect: &
         *    containsPoint: */
        NSRect rem = NSMakeRect(1.0, 2.0, 3.0, 4.0);
        NSRect lf = [c1 lineFragmentRectForProposedRect:NSMakeRect(0.0, 0.0, 500.0, 20.0)
                                                atIndex:0
                                       writingDirection:NSWritingDirectionLeftToRight
                                          remainingRect:&rem];
        check_near("t5_lf_x", lf.origin.x, 0.0, 0.01);
        check_near("t5_lf_y", lf.origin.y, 0.0, 0.01);
        check_near("t5_lf_w", lf.size.width, 300.0, 0.01);
        check_near("t5_lf_h", lf.size.height, 20.0, 0.01);
        check_near("t5_rem_w", rem.size.width, 0.0, 0.01);
        check_eq_int("t5_contains_inside", [c1 containsPoint:NSMakePoint(50.0, 50.0)] ? 1 : 0, 1);
        check_eq_int("t5_contains_outside", [c1 containsPoint:NSMakePoint(350.0, 50.0)] ? 1 : 0, 0);

        /* 6. textView + widthTracksTextView / heightTracksTextView wiring */
        NSTextView *tv = [[NSTextView alloc] initWithFrame:NSMakeRect(0.0, 0.0, 200.0, 100.0)];
        NSTextContainer *tvc = [tv textContainer];
        check_eq_int("t6_tv_has_container", tvc != nil ? 1 : 0, 1);
        check_eq_int("t6_container_points_to_tv", tvc.textView == tv ? 1 : 0, 1);
        tvc.widthTracksTextView = YES;
        tvc.heightTracksTextView = NO;
        check_eq_int("t6_wTrack_set", tvc.widthTracksTextView ? 1 : 0, 1);
        check_eq_int("t6_hTrack_set", tvc.heightTracksTextView ? 1 : 0, 0);
        [tv setFrameSize:NSMakeSize(420.0, 160.0)];
        check_near("t6_tracked_width", tvc.containerSize.width, 420.0, 1.0);

        /* 7. layoutManager & replaceLayoutManager: wiring */
        NSTextStorage *ts = [[NSTextStorage alloc] initWithString:@"Hello Transmission"];
        NSLayoutManager *lm1 = [[NSLayoutManager alloc] init];
        NSLayoutManager *lm2 = [[NSLayoutManager alloc] init];
        NSTextContainer *tcLM = [[NSTextContainer alloc] initWithSize:NSMakeSize(200.0, 200.0)];
        [ts addLayoutManager:lm1];
        [lm1 addTextContainer:tcLM];
        check_eq_int("t7_lm1_attached", tcLM.layoutManager == lm1 ? 1 : 0, 1);
        [tcLM replaceLayoutManager:lm2];
        check_eq_int("t7_lm2_replaced", tcLM.layoutManager == lm2 ? 1 : 0, 1);
        check_eq_int("t7_lm2_has_tc", [lm2.textContainers containsObject:tcLM] ? 1 : 0, 1);
        check_eq_int("t7_lm1_removed_tc", [lm1.textContainers containsObject:tcLM] ? 1 : 0, 0);
        check_eq_int("t7_ts_has_lm2", [ts.layoutManagers containsObject:lm2] ? 1 : 0, 1);

        /* 8. Keyed coding round-trip (encodeWithCoder: / initWithCoder:) */
        NSTextContainer *src = [[NSTextContainer alloc] initWithSize:NSMakeSize(333.0, 444.0)];
        src.lineFragmentPadding = 7.5;
        src.widthTracksTextView = YES;
        src.heightTracksTextView = NO;
        src.maximumNumberOfLines = 4;
        src.lineBreakMode = NSLineBreakByCharWrapping;
        NSData *data = [NSKeyedArchiver archivedDataWithRootObject:src
                                             requiringSecureCoding:YES
                                                             error:nil];
        NSTextContainer *dec = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSTextContainer class]
                                                                 fromData:data
                                                                    error:nil];
        check_eq_int("t8_decoded_nonnil", dec != nil ? 1 : 0, 1);
        check_near("t8_decoded_w", dec.size.width, 333.0, 0.5);
        check_near("t8_decoded_h", dec.size.height, 444.0, 0.5);
        check_near("t8_decoded_csize_w", dec.containerSize.width, 333.0, 0.5);
        check_eq_int("t8_decoded_wTrack", dec.widthTracksTextView ? 1 : 0, 1);
        check_eq_int("t8_decoded_hTrack", dec.heightTracksTextView ? 1 : 0, 0);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("APP-TRANSMISSION-9-PROBE-DONE\n");
        fflush(stdout);
        return g_fails == 0 ? 0 : 1;
    }
}
