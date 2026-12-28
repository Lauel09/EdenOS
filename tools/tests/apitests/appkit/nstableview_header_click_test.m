/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * nstableview_header_click_test.m -- Host + EdenOS parity test for issue #414:
 * clicking a table column header sorts both ways without an updateCell:
 * exception, and cells whose control view is not an NSControl redraw safely.
 */
#import <AppKit/AppKit.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, BOOL ok) {
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
}

@interface HeaderClickDS : NSObject <NSTableViewDataSource>
@property (nonatomic, assign) int sortChanges;
@property (nonatomic, assign) BOOL firstAscending;
@property (nonatomic, retain) NSTableView *tableView;
@end

@implementation HeaderClickDS
- (NSInteger)numberOfRowsInTableView:(NSTableView *)tv {
    (void)tv;
    return 2;
}
- (id)tableView:(NSTableView *)tv objectValueForTableColumn:(NSTableColumn *)c row:(NSInteger)r {
    (void)tv;
    (void)c;
    return @(r);
}
- (void)tableView:(NSTableView *)tv sortDescriptorsDidChange:(NSArray<NSSortDescriptor *> *)old {
    (void)old;
    self.sortChanges++;
    NSSortDescriptor *d = tv.sortDescriptors.firstObject;
    if (self.sortChanges == 1)
        self.firstAscending = d.ascending;
    for (NSTableColumn *col in tv.tableColumns) {
        if ([[col identifier] isEqualToString:d.key]) {
            NSString *title = [NSString stringWithFormat:@"Name %@", d.ascending ? @"▴" : @"▾"];
            [[col headerCell] setStringValue:title];
        }
    }
}
@end

static BOOL click_header(NSTableView *tv, NSTableHeaderView *hdr, NSInteger column, NSEvent *down,
                         NSEvent *up) {
    NSRect r = [hdr headerRectOfColumn:column];
    NSPoint pt = [hdr convertPoint:NSMakePoint(NSMidX(r), NSMidY(r)) toView:nil];
    NSWindow *win = tv.window;
    double ts = [[NSProcessInfo processInfo] systemUptime];
    down = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                              location:pt
                         modifierFlags:0
                             timestamp:ts
                          windowNumber:win.windowNumber
                               context:nil
                           eventNumber:1
                            clickCount:1
                              pressure:1.0];
    up = [NSEvent mouseEventWithType:NSEventTypeLeftMouseUp
                            location:pt
                       modifierFlags:0
                           timestamp:ts + 0.05
                        windowNumber:win.windowNumber
                             context:nil
                         eventNumber:2
                          clickCount:1
                            pressure:0.0];
    [NSApp postEvent:up atStart:YES];
    BOOL noRaise = YES;
    @try {
        [hdr mouseDown:down];
    } @catch (NSException *e) {
        noRaise = NO;
        fprintf(stderr, "INFO header click exception: %s: %s\n", [[e name] UTF8String],
                [[e reason] UTF8String]);
    }
    return noRaise;
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSTableColumn *c0 = [[NSTableColumn alloc] initWithIdentifier:@"a"];
        NSTableColumn *c1 = [[NSTableColumn alloc] initWithIdentifier:@"b"];
        c0.width = 120.0;
        c1.width = 120.0;
        c0.sortDescriptorPrototype = [NSSortDescriptor sortDescriptorWithKey:@"a" ascending:YES];
        c1.sortDescriptorPrototype = [NSSortDescriptor sortDescriptorWithKey:@"b" ascending:YES];

        NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(80, 80, 420, 200)
                                                    styleMask:NSWindowStyleMaskTitled
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
        NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 420, 200)];
        NSTableView *tv = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 420, 200)];
        [tv addTableColumn:c0];
        [tv addTableColumn:c1];
        HeaderClickDS *ds = [HeaderClickDS new];
        ds.tableView = tv;
        tv.dataSource = ds;
        sv.documentView = tv;
        [win.contentView addSubview:sv];
        [tv reloadData];
        [win orderFrontRegardless];
        [sv tile];
        [tv tile];

        NSTableHeaderView *hdr = tv.headerView;
        [[c0 headerCell] setControlView:hdr];
        [[c1 headerCell] setControlView:hdr];

        BOOL ok1 = click_header(tv, hdr, 0, nil, nil);
        check("header_click_first_no_exception", ok1);
        check("header_click_first_sorts_ascending",
              ds.sortChanges == 1 && ds.firstAscending &&
                  [[tv.sortDescriptors.firstObject key] isEqualToString:@"a"]);
        check("header_title_first_arrow",
              [[[c0 headerCell] stringValue] isEqualToString:@"Name ▴"]);

        BOOL ok2 = click_header(tv, hdr, 0, nil, nil);
        check("header_click_second_no_exception", ok2);
        check("header_click_second_sorts_descending",
              ds.sortChanges == 2 && [[tv.sortDescriptors.firstObject key] isEqualToString:@"a"] &&
                  ![[tv.sortDescriptors.firstObject key] isEqualToString:@"b"] &&
                  [tv.sortDescriptors.firstObject ascending] == NO);
        check("header_title_second_arrow",
              [[[c0 headerCell] stringValue] isEqualToString:@"Name ▾"]);

        BOOL cellsNoRaise = YES;
        @try {
            NSCell *cell = [[NSCell alloc] initTextCell:@"x"];
            [cell setControlView:hdr];
            [cell setStringValue:@"updated"];
            [cell setImage:[[[NSImage alloc] initWithSize:NSMakeSize(1, 1)] autorelease]];
            [cell setControlSize:NSControlSizeSmall];
            NSButtonCell *buttonCell = [[NSButtonCell alloc] initTextCell:@"b"];
            [buttonCell setControlView:hdr];
            [buttonCell setButtonType:NSMomentaryPushInButton];
            [buttonCell setObjectValue:@1];
            [cell release];
            [buttonCell release];
        } @catch (NSException *e) {
            cellsNoRaise = NO;
            fprintf(stderr, "INFO cell exception: %s: %s\n", [[e name] UTF8String],
                    [[e reason] UTF8String]);
        }
        check("non_control_view_cells_no_exception", cellsNoRaise);

        printf("CHECKS=%d\nFAILS=%d\nAPPKIT-NSTABLEVIEW-HEADER-CLICK-PROBE-DONE\n", g_checks,
               g_fails);
        fflush(stdout);
        return g_fails == 0 ? 0 : 1;
    }
}
