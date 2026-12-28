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

@interface SITableKeyTarget : NSObject <NSTableViewDataSource>
@property (nonatomic, assign) int okCount;
@property (nonatomic, assign) int cancelCount;
- (void)okPressed:(id)sender;
- (void)cancelPressed:(id)sender;
@end

@implementation SITableKeyTarget

- (void)okPressed:(id)sender {
    (void)sender;
    self.okCount += 1;
}

- (void)cancelPressed:(id)sender {
    (void)sender;
    self.cancelCount += 1;
}

- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView {
    (void)tableView;
    return 3;
}

- (id)tableView:(NSTableView *)tableView
    objectValueForTableColumn:(NSTableColumn *)tableColumn
                          row:(NSInteger)row {
    (void)tableView;
    (void)tableColumn;
    return [NSString stringWithFormat:@"Row %ld", (long)row];
}

@end

static NSEvent *makeKeyDownEvent(NSWindow *win, unichar ch, NSUInteger mods,
                                 unsigned short keyCode) {
    NSString *s = [NSString stringWithCharacters:&ch length:1];
    return [NSEvent keyEventWithType:NSKeyDown
                            location:NSMakePoint(20.0, 20.0)
                       modifierFlags:mods
                           timestamp:0.0
                        windowNumber:[win windowNumber]
                             context:nil
                          characters:s
         charactersIgnoringModifiers:s
                           isARepeat:NO
                             keyCode:keyCode];
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];

        SITableKeyTarget *target = [[SITableKeyTarget alloc] init];
        NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 360, 240)
                                                    styleMask:NSTitledWindowMask
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];

        NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(12, 60, 336, 160)];
        NSTableView *tv = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 336, 160)];
        NSTableColumn *col = [[NSTableColumn alloc] initWithIdentifier:@"name"];
        [col setWidth:320.0];
        [col setEditable:NO];
        [tv addTableColumn:col];
        [tv setDataSource:target];
        [sv setDocumentView:tv];
        [[win contentView] addSubview:sv];

        NSButton *cancelBtn = [[NSButton alloc] initWithFrame:NSMakeRect(180, 14, 80, 28)];
        [cancelBtn setTitle:@"Cancel"];
        [cancelBtn setTarget:target];
        [cancelBtn setAction:@selector(cancelPressed:)];
        [cancelBtn setKeyEquivalent:@"\033"];
        [cancelBtn setKeyEquivalentModifierMask:0];
        [[win contentView] addSubview:cancelBtn];

        NSButton *okBtn = [[NSButton alloc] initWithFrame:NSMakeRect(268, 14, 80, 28)];
        [okBtn setTitle:@"OK"];
        [okBtn setTarget:target];
        [okBtn setAction:@selector(okPressed:)];
        [okBtn setKeyEquivalent:@"\r"];
        [okBtn setKeyEquivalentModifierMask:0];
        [[win contentView] addSubview:okBtn];

        [tv reloadData];
        [tv selectRowIndexes:[NSIndexSet indexSetWithIndex:0] byExtendingSelection:NO];
        CHECK([win makeFirstResponder:tv], "NSTableView becomes first responder");
        CHECK([win firstResponder] == tv, "NSTableView has focus");

        /* Return ("\r") and Escape ("\033") must reach the window and fire OK and Cancel */
        [win sendEvent:makeKeyDownEvent(win, '\r', 0, 0x24)];
        CHECK(target.okCount == 1, "Return fires OK button once while NSTableView has focus");
        CHECK(target.cancelCount == 0, "Return does not fire Cancel button");

        [win sendEvent:makeKeyDownEvent(win, 0x1B, 0, 0x35)];
        CHECK(target.cancelCount == 1,
              "Escape fires Cancel button once while NSTableView has focus");
        CHECK(target.okCount == 1, "OK button count stays 1 after Escape");

        /* Arrow keys must still move selection on the focused NSTableView */
        NSUInteger arrowMods = (NSNumericPadKeyMask | NSFunctionKeyMask);
        [win sendEvent:makeKeyDownEvent(win, NSDownArrowFunctionKey, arrowMods, 0x7D)];
        CHECK([tv selectedRow] == 1, "Down arrow still moves NSTableView selection to row 1");
        [win sendEvent:makeKeyDownEvent(win, NSUpArrowFunctionKey, arrowMods, 0x7E)];
        CHECK([tv selectedRow] == 0, "Up arrow still moves NSTableView selection to row 0");
        CHECK(target.okCount == 1 && target.cancelCount == 1,
              "Arrow keys do not trigger OK or Cancel buttons");

        printf("CHECK SI_TABLE_KEYEQUIV_PASS: %d\n", gPass);
        printf("CHECK SI_TABLE_KEYEQUIV_FAIL: %d\n", gFail);
        printf("si_table_keyequiv_test: %d passed, %d failed\n", gPass, gFail);
    }
    return gFail == 0 ? 0 : 1;
}
