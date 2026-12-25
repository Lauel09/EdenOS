// SPDX-License-Identifier: MPL-2.0
#import <AppKit/AppKit.h>
#import <math.h>
#import <stdio.h>

static int gFails = 0;
static unsigned long gOrderCounter = 0;

static void reportCheck(const char *name, BOOL ok, const char *detail) {
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
    if (!ok) {
        gFails++;
        if (detail != NULL) {
            fprintf(stderr, "FAIL %s: %s\n", name, detail);
        }
    }
}

static BOOL rectNear(NSRect a, NSRect b) {
    return fabs((double)a.origin.x - (double)b.origin.x) < 0.5 &&
           fabs((double)a.origin.y - (double)b.origin.y) < 0.5 &&
           fabs((double)a.size.width - (double)b.size.width) < 0.5 &&
           fabs((double)a.size.height - (double)b.size.height) < 0.5;
}

@interface ArrangeProbeWindow : NSWindow
@property (nonatomic, assign) int orderAboveCount;
@property (nonatomic, assign) unsigned long lastOrderSeq;
@property (nonatomic, assign) NSInteger lastRelativeTo;
@end

@implementation ArrangeProbeWindow

- (void)orderWindow:(NSWindowOrderingMode)place relativeTo:(NSInteger)otherWin {
    if (place == NSWindowAbove) {
        self.orderAboveCount++;
        self.lastOrderSeq = ++gOrderCounter;
        self.lastRelativeTo = otherWin;
    }
    [super orderWindow:place relativeTo:otherWin];
}

@end

static void resetCounters(NSArray *wins) {
    for (ArrangeProbeWindow *w in wins) {
        w.orderAboveCount = 0;
        w.lastRelativeTo = -1;
    }
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];

        ArrangeProbeWindow *w1 = [[ArrangeProbeWindow alloc]
            initWithContentRect:NSMakeRect(80, 180, 320, 220)
                      styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                 NSWindowStyleMaskResizable)
                        backing:NSBackingStoreBuffered
                          defer:NO];
        [w1 setTitle:@"Left Window"];

        ArrangeProbeWindow *w2 = [[ArrangeProbeWindow alloc]
            initWithContentRect:NSMakeRect(480, 200, 340, 240)
                      styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                 NSWindowStyleMaskResizable)
                        backing:NSBackingStoreBuffered
                          defer:NO];
        [w2 setTitle:@"Right Window"];

        ArrangeProbeWindow *wUnlisted = [[ArrangeProbeWindow alloc]
            initWithContentRect:NSMakeRect(220, 440, 280, 180)
                      styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                        backing:NSBackingStoreBuffered
                          defer:NO];
        [wUnlisted setTitle:@"Unlisted Window"];
        [wUnlisted setExcludedFromWindowsMenu:YES];

        NSArray *allWins = @[ w1, w2, wUnlisted ];

        /* Phase 1: No Window-menu items — arrangeInFront: must not move or order any window. */
        [NSApp setWindowsMenu:nil];
        [w1 orderFront:nil];
        [w2 orderFront:nil];
        [wUnlisted orderFront:nil];

        NSRect f1Before = [w1 frame];
        NSRect f2Before = [w2 frame];
        NSRect fUnBefore = [wUnlisted frame];
        resetCounters(allWins);

        [NSApp arrangeInFront:nil];

        char msg[256];
        snprintf(msg, sizeof(msg), "before=(%.1f,%.1f,%.1fx%.1f) after=(%.1f,%.1f,%.1fx%.1f)",
                 (double)f1Before.origin.x, (double)f1Before.origin.y, (double)f1Before.size.width,
                 (double)f1Before.size.height, (double)[w1 frame].origin.x,
                 (double)[w1 frame].origin.y, (double)[w1 frame].size.width,
                 (double)[w1 frame].size.height);
        reportCheck("nomenu_w1_frame_unchanged", rectNear([w1 frame], f1Before), msg);

        snprintf(msg, sizeof(msg), "before=(%.1f,%.1f,%.1fx%.1f) after=(%.1f,%.1f,%.1fx%.1f)",
                 (double)f2Before.origin.x, (double)f2Before.origin.y, (double)f2Before.size.width,
                 (double)f2Before.size.height, (double)[w2 frame].origin.x,
                 (double)[w2 frame].origin.y, (double)[w2 frame].size.width,
                 (double)[w2 frame].size.height);
        reportCheck("nomenu_w2_frame_unchanged", rectNear([w2 frame], f2Before), msg);

        reportCheck("nomenu_unlisted_frame_unchanged", rectNear([wUnlisted frame], fUnBefore),
                    "unlisted window frame changed");
        reportCheck("nomenu_w1_not_ordered", w1.orderAboveCount == 0,
                    "unlisted w1 was ordered front without windowsMenu");
        reportCheck("nomenu_w2_not_ordered", w2.orderAboveCount == 0,
                    "unlisted w2 was ordered front without windowsMenu");
        reportCheck("nomenu_unlisted_not_ordered", wUnlisted.orderAboveCount == 0,
                    "unlisted window was ordered front without windowsMenu");

        /* Phase 2: Window menu lists w1 then w2, while z-order is w2 (back) < w1 < wUnlisted (front). */
        NSMenu *winMenu = [[NSMenu alloc] initWithTitle:@"Window"];
        [NSApp setWindowsMenu:winMenu];
        [NSApp addWindowsItem:w1 title:@"Left Window" filename:NO];
        [NSApp addWindowsItem:w2 title:@"Right Window" filename:NO];

        [w2 orderFront:nil];
        [w1 orderFront:nil];
        [wUnlisted orderFront:nil];

        f1Before = [w1 frame];
        f2Before = [w2 frame];
        fUnBefore = [wUnlisted frame];
        unsigned long unSeqBefore = wUnlisted.lastOrderSeq;
        resetCounters(allWins);

        [NSApp arrangeInFront:nil];

        snprintf(msg, sizeof(msg), "before=(%.1f,%.1f,%.1fx%.1f) after=(%.1f,%.1f,%.1fx%.1f)",
                 (double)f1Before.origin.x, (double)f1Before.origin.y, (double)f1Before.size.width,
                 (double)f1Before.size.height, (double)[w1 frame].origin.x,
                 (double)[w1 frame].origin.y, (double)[w1 frame].size.width,
                 (double)[w1 frame].size.height);
        reportCheck("menu_w1_frame_unchanged", rectNear([w1 frame], f1Before), msg);

        snprintf(msg, sizeof(msg), "before=(%.1f,%.1f,%.1fx%.1f) after=(%.1f,%.1f,%.1fx%.1f)",
                 (double)f2Before.origin.x, (double)f2Before.origin.y, (double)f2Before.size.width,
                 (double)f2Before.size.height, (double)[w2 frame].origin.x,
                 (double)[w2 frame].origin.y, (double)[w2 frame].size.width,
                 (double)[w2 frame].size.height);
        reportCheck("menu_w2_frame_unchanged", rectNear([w2 frame], f2Before), msg);

        reportCheck("menu_unlisted_frame_unchanged", rectNear([wUnlisted frame], fUnBefore),
                    "unlisted window frame changed");
        reportCheck("menu_unlisted_not_ordered",
                    wUnlisted.orderAboveCount == 0 && wUnlisted.lastOrderSeq == unSeqBefore,
                    "unlisted window was ordered front");

        BOOL hasWindowServerIds =
            ([w1 windowNumber] > 0 && [w2 windowNumber] > 0 && [wUnlisted windowNumber] > 0);
        printf("INFO window_numbers: w1=%ld w2=%ld wUn=%ld\n", (long)[w1 windowNumber],
               (long)[w2 windowNumber], (long)[wUnlisted windowNumber]);
        if (hasWindowServerIds) {
            BOOL bothOrdered = (w1.orderAboveCount > 0 && w2.orderAboveCount > 0 &&
                                w1.lastOrderSeq > unSeqBefore && w2.lastOrderSeq > unSeqBefore);
            snprintf(msg, sizeof(msg), "w1_cnt=%d w2_cnt=%d w1_seq=%lu w2_seq=%lu un_seq=%lu",
                     w1.orderAboveCount, w2.orderAboveCount, w1.lastOrderSeq, w2.lastOrderSeq,
                     unSeqBefore);
            reportCheck("menu_listed_ordered_front", bothOrdered, msg);

            BOOL relPreserved = (w1.lastOrderSeq > w2.lastOrderSeq);
            snprintf(msg, sizeof(msg), "expected w1_seq(%lu) > w2_seq(%lu)", w1.lastOrderSeq,
                     w2.lastOrderSeq);
            reportCheck("menu_relative_order_w1_above_w2", relPreserved, msg);
        }

        /* Phase 3: Reverse z-order (w1 back < w2 < wUnlisted front) via sendAction: dispatch. */
        [w1 orderFront:nil];
        [w2 orderFront:nil];
        [wUnlisted orderFront:nil];

        f1Before = [w1 frame];
        f2Before = [w2 frame];
        unSeqBefore = wUnlisted.lastOrderSeq;
        resetCounters(allWins);

        BOOL dispatched = [NSApp sendAction:@selector(arrangeInFront:) to:nil from:nil];
        reportCheck("send_action_dispatch_ok", dispatched,
                    "sendAction:arrangeInFront: returned NO");
        reportCheck("menu_reverse_w1_frame_unchanged", rectNear([w1 frame], f1Before),
                    "w1 frame changed on reverse order");
        reportCheck("menu_reverse_w2_frame_unchanged", rectNear([w2 frame], f2Before),
                    "w2 frame changed on reverse order");
        reportCheck("menu_reverse_unlisted_not_ordered",
                    wUnlisted.orderAboveCount == 0 && wUnlisted.lastOrderSeq == unSeqBefore,
                    "unlisted window ordered on reverse order");

        if (hasWindowServerIds) {
            BOOL bothOrdered = (w1.orderAboveCount > 0 && w2.orderAboveCount > 0 &&
                                w1.lastOrderSeq > unSeqBefore && w2.lastOrderSeq > unSeqBefore);
            snprintf(msg, sizeof(msg), "w1_cnt=%d w2_cnt=%d w1_seq=%lu w2_seq=%lu un_seq=%lu",
                     w1.orderAboveCount, w2.orderAboveCount, w1.lastOrderSeq, w2.lastOrderSeq,
                     unSeqBefore);
            reportCheck("menu_reverse_listed_ordered_front", bothOrdered, msg);

            BOOL relPreserved = (w2.lastOrderSeq > w1.lastOrderSeq);
            snprintf(msg, sizeof(msg), "expected w2_seq(%lu) > w1_seq(%lu)", w2.lastOrderSeq,
                     w1.lastOrderSeq);
            reportCheck("menu_reverse_relative_order_w2_above_w1", relPreserved, msg);
        }

        printf("SUMMARY: FAILS=%d\n", gFails);
        return gFails ? 1 : 0;
    }
}
