// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// nscell_sendaction_test.m
// Found by ticket APP-TRANSMISSION-7.
// Differential parity probe for APPKIT-NSCELL-SENDACTION:
//   - NSCell / NSControl sendActionOn: selector presence across cell/control hierarchy
//   - Default mask (NSEventMaskLeftMouseUp = 0x4), previous-mask return semantics,
//     supported 4-bit mask filtering (LeftMouseDown | LeftMouseUp | LeftMouseDragged | Periodic)
//   - NSControl forwarding to cell and nil-cell fallback semantics
//   - isContinuous / setContinuous: coupling with NSEventMaskPeriodic
//   - NSKeyedArchiver / NSKeyedUnarchiver round-trip preservation on NSCell & NSButton

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *name, BOOL ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
}

static void check_hex(const char *name, long got, long expected) {
    g_checks++;
    if (got != expected) {
        g_fails++;
    }
    printf("CHECK %s: 0x%lx\n", name, got);
}

static void check_int(const char *name, long got, long expected) {
    g_checks++;
    if (got != expected) {
        g_fails++;
    }
    printf("CHECK %s: %ld\n", name, got);
}

int main(void) {
    @autoreleasepool {
        SEL selSendActionOn = @selector(sendActionOn:);

        // 1. Selector presence across hierarchy
        NSCell *cell = [[[NSCell alloc] init] autorelease];
        NSCell *textCell = [[[NSCell alloc] initTextCell:@"ok"] autorelease];
        NSActionCell *actionCell = [[[NSActionCell alloc] init] autorelease];
        NSButtonCell *btnCell = [[[NSButtonCell alloc] init] autorelease];
        NSControl *ctl = [[[NSControl alloc] initWithFrame:NSMakeRect(0, 0, 100, 24)] autorelease];
        NSButton *btn = [[[NSButton alloc] initWithFrame:NSMakeRect(0, 0, 100, 24)] autorelease];
        NSSegmentedControl *seg =
            [[[NSSegmentedControl alloc] initWithFrame:NSMakeRect(0, 0, 120, 24)] autorelease];

        BOOL rCell = [cell respondsToSelector:selSendActionOn];
        BOOL rActionCell = [actionCell respondsToSelector:selSendActionOn];
        BOOL rBtnCell = [btnCell respondsToSelector:selSendActionOn];
        BOOL rCtl = [ctl respondsToSelector:selSendActionOn];
        BOOL rBtn = [btn respondsToSelector:selSendActionOn];
        BOOL rSeg = [seg respondsToSelector:selSendActionOn];

        check_bool("cell_responds_sendActionOn", rCell);
        check_bool("actionCell_responds_sendActionOn", rActionCell);
        check_bool("btnCell_responds_sendActionOn", rBtnCell);
        check_bool("ctl_responds_sendActionOn", rCtl);
        check_bool("btn_responds_sendActionOn", rBtn);
        check_bool("seg_responds_sendActionOn", rSeg);

        if (!(rCell && rActionCell && rBtnCell && rCtl && rBtn && rSeg)) {
            printf("CHECKS=%d\nFAILS=%d\nAPPKIT-NSCELL-SENDACTION-PROBE-DONE\n", g_checks, g_fails);
            return g_fails ? 1 : 0;
        }

        // 2. Default mask on fresh instances (NSEventMaskLeftMouseUp = 0x4)
        const long kDefaultMask = (long)NSEventMaskLeftMouseUp;
        check_hex("default_cell", (long)[cell sendActionOn:NSEventMaskLeftMouseDown], kDefaultMask);
        check_hex("default_textCell", (long)[textCell sendActionOn:NSEventMaskLeftMouseDown],
                  kDefaultMask);
        check_hex("default_actionCell", (long)[actionCell sendActionOn:NSEventMaskLeftMouseDown],
                  kDefaultMask);
        check_hex("default_btnCell", (long)[btnCell sendActionOn:NSEventMaskLeftMouseDown],
                  kDefaultMask);
        check_hex("default_ctl", (long)[ctl sendActionOn:NSEventMaskLeftMouseDown], kDefaultMask);
        check_hex("default_btn", (long)[btn sendActionOn:NSEventMaskLeftMouseDown], kDefaultMask);
        check_hex("default_seg", (long)[seg sendActionOn:NSEventMaskLeftMouseDown], kDefaultMask);

        // 3. Previous-mask return value & supported mask filtering
        NSCell *m = [[[NSCell alloc] init] autorelease];
        check_hex("seq_1_prev_default", (long)[m sendActionOn:NSEventMaskLeftMouseDown],
                  (long)NSEventMaskLeftMouseUp);
        check_hex("seq_2_prev_ldown", (long)[m sendActionOn:NSEventMaskLeftMouseDragged],
                  (long)NSEventMaskLeftMouseDown);
        check_hex("seq_3_prev_ldrag", (long)[m sendActionOn:NSEventMaskPeriodic],
                  (long)NSEventMaskLeftMouseDragged);
        check_hex("seq_4_prev_periodic", (long)[m sendActionOn:0], (long)NSEventMaskPeriodic);
        check_hex("seq_5_prev_zero",
                  (long)[m sendActionOn:(NSEventMaskLeftMouseDown | NSEventMaskLeftMouseUp)], 0);
        check_hex("seq_6_prev_down_up",
                  (long)[m sendActionOn:(NSEventMaskLeftMouseDown | NSEventMaskLeftMouseDragged |
                                         NSEventMaskPeriodic)],
                  (long)(NSEventMaskLeftMouseDown | NSEventMaskLeftMouseUp));
        check_hex(
            "seq_7_prev_down_drag_per", (long)[m sendActionOn:NSEventMaskAny],
            (long)(NSEventMaskLeftMouseDown | NSEventMaskLeftMouseDragged | NSEventMaskPeriodic));
        const long kAllSupported = (long)(NSEventMaskLeftMouseDown | NSEventMaskLeftMouseUp |
                                          NSEventMaskLeftMouseDragged | NSEventMaskPeriodic);
        check_hex("seq_8_any_clamped", (long)[m sendActionOn:NSEventMaskRightMouseDown],
                  kAllSupported);
        check_hex("seq_9_rdown_ignored", (long)[m sendActionOn:NSEventMaskRightMouseUp], 0);
        check_hex("seq_10_rup_ignored", (long)[m sendActionOn:NSEventMaskLeftMouseUp], 0);

        // 4. NSControl forwarding to cell & nil-cell fallback
        NSButton *fwd = [[[NSButton alloc] initWithFrame:NSMakeRect(0, 0, 80, 24)] autorelease];
        check_hex("fwd_ctl_set_down", (long)[fwd sendActionOn:NSEventMaskLeftMouseDown],
                  kDefaultMask);
        check_hex("fwd_cell_sees_down", (long)[[fwd cell] sendActionOn:NSEventMaskLeftMouseDragged],
                  (long)NSEventMaskLeftMouseDown);
        check_hex("fwd_ctl_sees_drag", (long)[fwd sendActionOn:NSEventMaskLeftMouseUp],
                  (long)NSEventMaskLeftMouseDragged);

        NSControl *nilCtl =
            [[[NSControl alloc] initWithFrame:NSMakeRect(0, 0, 20, 20)] autorelease];
        [nilCtl setCell:nil];
        check_hex("nil_cell_r1", (long)[nilCtl sendActionOn:NSEventMaskLeftMouseDown],
                  kDefaultMask);
        check_hex("nil_cell_r2", (long)[nilCtl sendActionOn:NSEventMaskLeftMouseDragged],
                  (long)NSEventMaskLeftMouseDown);

        // 5. isContinuous / setContinuous: coupling with NSEventMaskPeriodic
        NSCell *cc = [[[NSCell alloc] init] autorelease];
        check_int("cont_fresh", [cc isContinuous] ? 1 : 0, 0);
        [cc setContinuous:YES];
        check_int("cont_after_yes", [cc isContinuous] ? 1 : 0, 1);
        check_hex("cont_yes_mask", (long)[cc sendActionOn:NSEventMaskLeftMouseUp],
                  (long)(NSEventMaskPeriodic | NSEventMaskLeftMouseUp));
        check_int("cont_after_lup", [cc isContinuous] ? 1 : 0, 0);
        [cc sendActionOn:(NSEventMaskLeftMouseDragged | NSEventMaskLeftMouseUp)];
        check_int("cont_after_drag_lup", [cc isContinuous] ? 1 : 0, 0);
        [cc sendActionOn:(NSEventMaskPeriodic | NSEventMaskLeftMouseUp)];
        check_int("cont_after_per_lup", [cc isContinuous] ? 1 : 0, 1);
        [cc sendActionOn:NSEventMaskLeftMouseDown];
        check_int("cont_after_ldown", [cc isContinuous] ? 1 : 0, 0);
        [cc setContinuous:YES];
        check_hex("cont_yes_from_ldown",
                  (long)[cc sendActionOn:(NSEventMaskLeftMouseDown | NSEventMaskPeriodic)],
                  (long)(NSEventMaskLeftMouseDown | NSEventMaskPeriodic));
        [cc setContinuous:NO];
        check_int("cont_after_no", [cc isContinuous] ? 1 : 0, 0);
        check_hex("cont_no_mask", (long)[cc sendActionOn:NSEventMaskLeftMouseUp],
                  (long)NSEventMaskLeftMouseDown);

        // 6. NSKeyedArchiver / NSKeyedUnarchiver round-trip
        NSCell *ca = [[[NSCell alloc] initTextCell:@"A"] autorelease];
        [ca sendActionOn:(NSEventMaskLeftMouseDown | NSEventMaskLeftMouseDragged)];
        NSData *da = [NSKeyedArchiver archivedDataWithRootObject:ca];
        check_bool("archive_cell_nonempty", da != nil && [da length] > 0);
        NSCell *ca2 = (da != nil) ? [NSKeyedUnarchiver unarchiveObjectWithData:da] : nil;
        check_bool("unarchive_cell_nonnull", ca2 != nil);
        check_int("unarchive_cell_cont", [ca2 isContinuous] ? 1 : 0, 0);
        check_hex("unarchive_cell_mask", (long)[ca2 sendActionOn:0],
                  (long)(NSEventMaskLeftMouseDown | NSEventMaskLeftMouseDragged));

        NSButton *ba = [[[NSButton alloc] initWithFrame:NSMakeRect(0, 0, 80, 24)] autorelease];
        [ba sendActionOn:(NSEventMaskLeftMouseDown | NSEventMaskPeriodic)];
        NSData *db = [NSKeyedArchiver archivedDataWithRootObject:ba];
        check_bool("archive_btn_nonempty", db != nil && [db length] > 0);
        NSButton *ba2 = (db != nil) ? [NSKeyedUnarchiver unarchiveObjectWithData:db] : nil;
        check_bool("unarchive_btn_nonnull", ba2 != nil);
        check_int("unarchive_btn_cont_before", [ba2 isContinuous] ? 1 : 0, 1);
        check_hex("unarchive_btn_mask", (long)[ba2 sendActionOn:0],
                  (long)(NSEventMaskLeftMouseDown | NSEventMaskPeriodic));
        check_int("unarchive_btn_cont_after", [ba2 isContinuous] ? 1 : 0, 0);

        NSButton *bz = [[[NSButton alloc] initWithFrame:NSMakeRect(0, 0, 80, 24)] autorelease];
        [bz sendActionOn:0];
        NSData *dz = [NSKeyedArchiver archivedDataWithRootObject:bz];
        NSButton *bz2 = (dz != nil) ? [NSKeyedUnarchiver unarchiveObjectWithData:dz] : nil;
        check_bool("unarchive_btn_zero_nonnull", bz2 != nil);
        check_hex("unarchive_btn_zero_mask", (long)[bz2 sendActionOn:NSEventMaskLeftMouseUp], 0);

        /* Mixed state must survive keyed archiving (flags2 bit 0x00800000). */
        NSButtonCell *cm = [[[NSButtonCell alloc] initTextCell:@"M"] autorelease];
        [cm setButtonType:NSButtonTypeSwitch];
        [cm setAllowsMixedState:YES];
        [cm setState:NSMixedState];
        check_int("mixed_state_before_archive", (long)[cm state], (long)NSMixedState);
        NSData *dm = [NSKeyedArchiver archivedDataWithRootObject:cm];
        check_bool("archive_cell_mixed_nonempty", dm != nil && [dm length] > 0);
        NSButtonCell *cm2 = (dm != nil) ? [NSKeyedUnarchiver unarchiveObjectWithData:dm] : nil;
        check_bool("unarchive_cell_mixed_nonnull", cm2 != nil);
        check_int("unarchive_cell_mixed_state", (long)[cm2 state], (long)NSMixedState);

        printf("CHECKS=%d\nFAILS=%d\nAPPKIT-NSCELL-SENDACTION-PROBE-DONE\n", g_checks, g_fails);
    }
    return g_fails ? 1 : 0;
}
