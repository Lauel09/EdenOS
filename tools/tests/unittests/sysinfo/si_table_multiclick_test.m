/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Cocoa/Cocoa.h>
#include <stdio.h>

static int gPass = 0;
static int gFail = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        if (cond) {                                                                                \
            gPass++;                                                                               \
        } else {                                                                                   \
            gFail++;                                                                               \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));                      \
        }                                                                                          \
    } while (0)

@interface SIKeyTestWindow : NSWindow
@end

@implementation SIKeyTestWindow
- (BOOL)canBecomeKeyWindow {
    return YES;
}
- (BOOL)isKeyWindow {
    return YES;
}
@end

@interface SIMultiClickTableSource : NSObject <NSTableViewDataSource, NSTableViewDelegate>
@property (nonatomic, assign) int actionCount;
@property (nonatomic, assign) int doubleActionCount;
- (void)onAction:(id)sender;
- (void)onDoubleAction:(id)sender;
@end

@implementation SIMultiClickTableSource

- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView {
    (void)tableView;
    return 8;
}

- (id)tableView:(NSTableView *)tableView
    objectValueForTableColumn:(NSTableColumn *)tableColumn
                          row:(NSInteger)row {
    (void)tableView;
    (void)tableColumn;
    return [NSString stringWithFormat:@"Row %ld", (long)row];
}

- (void)onAction:(id)sender {
    (void)sender;
    self.actionCount += 1;
}

- (void)onDoubleAction:(id)sender {
    (void)sender;
    self.doubleActionCount += 1;
}

@end

static NSIndexSet *makeIndexSet(const NSUInteger *rows, NSUInteger count) {
    NSMutableIndexSet *set = [NSMutableIndexSet indexSet];
    for (NSUInteger i = 0; i < count; i++) {
        [set addIndex:rows[i]];
    }
    return set;
}

static void sendSyntheticRowClick(NSTableView *tv, NSWindow *win, NSInteger row,
                                  NSUInteger modifiers, NSInteger clickCount) {
    NSRect rowRect = [tv rectOfRow:row];
    NSPoint ptInView = NSMakePoint(NSMidX(rowRect), NSMidY(rowRect));
    NSPoint ptInWin = [tv convertPoint:ptInView toView:nil];
    NSTimeInterval ts = [[NSProcessInfo processInfo] systemUptime];
    NSEvent *down = [NSEvent mouseEventWithType:NSLeftMouseDown
                                       location:ptInWin
                                  modifierFlags:modifiers
                                      timestamp:ts
                                   windowNumber:[win windowNumber]
                                        context:nil
                                    eventNumber:1
                                     clickCount:clickCount
                                       pressure:1.0f];
    NSEvent *up = [NSEvent mouseEventWithType:NSLeftMouseUp
                                     location:ptInWin
                                modifierFlags:modifiers
                                    timestamp:ts + 0.01
                                 windowNumber:[win windowNumber]
                                      context:nil
                                  eventNumber:2
                                   clickCount:clickCount
                                     pressure:0.0f];
    /* Queue mouse-up before mouseDown: so macOS NSTableView's internal tracking loop completes. */
    [NSApp postEvent:up atStart:YES];
    [tv mouseDown:down];
    /* Drain queued synthetic mouse-up on implementations that do not run a tracking loop. */
    [NSApp nextEventMatchingMask:NSLeftMouseUpMask
                       untilDate:[NSDate distantPast]
                          inMode:NSDefaultRunLoopMode
                         dequeue:YES];
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];

        SIKeyTestWindow *win =
            [[SIKeyTestWindow alloc] initWithContentRect:NSMakeRect(0, 0, 320, 320)
                                               styleMask:NSTitledWindowMask
                                                 backing:NSBackingStoreBuffered
                                                   defer:NO];
        NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 320, 320)];
        NSTableView *tv = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 320, 320)];
        NSTableColumn *col = [[NSTableColumn alloc] initWithIdentifier:@"col"];
        [col setEditable:NO];
        [col setWidth:280.0];
        [tv addTableColumn:col];
        [tv setAllowsMultipleSelection:YES];
        [tv setAllowsEmptySelection:YES];

        SIMultiClickTableSource *src = [[SIMultiClickTableSource alloc] init];
        [tv setDataSource:src];
        [tv setDelegate:src];
        [tv setTarget:src];
        [tv setAction:@selector(onAction:)];
        [tv setDoubleAction:@selector(onDoubleAction:)];

        [sv setDocumentView:tv];
        [win setContentView:sv];
        [win makeFirstResponder:tv];
        [tv reloadData];
        if ([sv respondsToSelector:@selector(layoutSubtreeIfNeeded)]) {
            [sv layoutSubtreeIfNeeded];
        }

        /* 1. Select row 1, then quick Cmd-click row 3 (clickCount = 2) -> {1, 3} */
        sendSyntheticRowClick(tv, win, 1, 0, 1);
        const NSUInteger exp1[] = {1};
        CHECK([[tv selectedRowIndexes] isEqualToIndexSet:makeIndexSet(exp1, 1)],
              "single click on row 1 selects {1}");

        sendSyntheticRowClick(tv, win, 3, NSCommandKeyMask, 2);
        const NSUInteger exp13[] = {1, 3};
        CHECK([[tv selectedRowIndexes] isEqualToIndexSet:makeIndexSet(exp13, 2)],
              "quick Cmd-click (clickCount=2) on row 3 extends selection to {1, 3}");

        /* 2. Quick Cmd-click on already-selected row 1 (clickCount = 2) toggles it off -> {3} */
        sendSyntheticRowClick(tv, win, 1, NSCommandKeyMask, 2);
        const NSUInteger exp3[] = {3};
        CHECK([[tv selectedRowIndexes] isEqualToIndexSet:makeIndexSet(exp3, 1)],
              "quick Cmd-click (clickCount=2) on selected row 1 deselects it leaving {3}");

        /* 3. Select row 1, then quick Shift-click row 4 (clickCount = 2) -> {1, 2, 3, 4} */
        sendSyntheticRowClick(tv, win, 1, 0, 1);
        sendSyntheticRowClick(tv, win, 4, NSShiftKeyMask, 2);
        const NSUInteger exp1234[] = {1, 2, 3, 4};
        CHECK([[tv selectedRowIndexes] isEqualToIndexSet:makeIndexSet(exp1234, 4)],
              "quick Shift-click (clickCount=2) on row 4 extends range to {1, 2, 3, 4}");

        /* 4. Select row 4, then quick upward Shift-click row 1 (clickCount = 2) -> {1, 2, 3, 4} */
        sendSyntheticRowClick(tv, win, 4, 0, 1);
        sendSyntheticRowClick(tv, win, 1, NSShiftKeyMask, 2);
        CHECK([[tv selectedRowIndexes] isEqualToIndexSet:makeIndexSet(exp1234, 4)],
              "quick upward Shift-click (clickCount=2) on row 1 selects {1, 2, 3, 4}");

        /* 5. Quick plain click (clickCount = 2, no modifiers) on unselected row 6 -> {6} */
        sendSyntheticRowClick(tv, win, 6, 0, 2);
        const NSUInteger exp6[] = {6};
        CHECK([[tv selectedRowIndexes] isEqualToIndexSet:makeIndexSet(exp6, 1)],
              "quick plain click (clickCount=2) on unselected row 6 replaces selection with {6}");

        /* 6. Multi-selection {1, 3}, then plain double-click on already-selected row 3 keeps {1, 3} */
        sendSyntheticRowClick(tv, win, 1, 0, 1);
        sendSyntheticRowClick(tv, win, 3, NSCommandKeyMask, 1);
        int dblBefore = src.doubleActionCount;
        sendSyntheticRowClick(tv, win, 3, 0, 2);
        CHECK([[tv selectedRowIndexes] isEqualToIndexSet:makeIndexSet(exp13, 2)],
              "plain double-click on already-selected row 3 preserves {1, 3}");
        CHECK(src.doubleActionCount == dblBefore + 1,
              "plain double-click on selected row fires doubleAction");

        /* 7. Single-select table: quick Cmd-click on unselected row 3 moves selection {1} -> {3} */
        [tv setAllowsMultipleSelection:NO];
        [tv setAllowsEmptySelection:NO];
        sendSyntheticRowClick(tv, win, 1, 0, 1);
        sendSyntheticRowClick(tv, win, 3, NSCommandKeyMask, 2);
        CHECK([[tv selectedRowIndexes] isEqualToIndexSet:makeIndexSet(exp3, 1)],
              "single-select quick Cmd-click on row 3 selects {3}");

        /* 8. Odd clicks send action; even clicks send doubleAction, or action when it is NULL */
        [tv setAllowsMultipleSelection:YES];
        [tv setAllowsEmptySelection:YES];
        for (int hasDouble = 1; hasDouble >= 0; hasDouble--) {
            [tv setDoubleAction:hasDouble ? @selector(onDoubleAction:) : NULL];
            for (NSInteger clicks = 1; clicks <= 4; clicks++) {
                for (NSInteger row = 2; row <= 5; row += 3) {
                    [tv selectRowIndexes:[NSIndexSet indexSetWithIndex:2] byExtendingSelection:NO];
                    int actions = src.actionCount;
                    int doubles = src.doubleActionCount;
                    sendSyntheticRowClick(tv, win, row, 0, clicks);
                    int expDouble = (hasDouble && clicks % 2 == 0) ? 1 : 0;
                    char msg[96];
                    snprintf(msg, sizeof(msg), "click %ld on %s row, doubleAction %s", (long)clicks,
                             row == 2 ? "selected" : "unselected", hasDouble ? "set" : "NULL");
                    CHECK(src.actionCount - actions == 1 - expDouble &&
                              src.doubleActionCount - doubles == expDouble &&
                              [tv selectedRow] == row,
                          msg);
                }
            }
        }

        printf("CHECK SI_TABLE_MULTICLICK_PASS: %d\n", gPass);
        printf("CHECK SI_TABLE_MULTICLICK_FAIL: %d\n", gFail);
        printf("si_table_multiclick_test: %d passed, %d failed\n", gPass, gFail);
    }
    return gFail == 0 ? 0 : 1;
}
