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

@interface SITestNode : NSObject
@property (nonatomic, copy) NSString *title;
@property (nonatomic, copy) NSArray<SITestNode *> *children;
@end

@implementation SITestNode
@end

@interface SITestOutlineSource : NSObject <NSOutlineViewDataSource, NSOutlineViewDelegate>
@property (nonatomic, copy) NSArray<SITestNode *> *roots;
@end

@implementation SITestOutlineSource

- (NSInteger)outlineView:(NSOutlineView *)outlineView numberOfChildrenOfItem:(id)item {
    (void)outlineView;
    if (item == nil) {
        return (NSInteger)self.roots.count;
    }
    return (NSInteger)[(SITestNode *)item children].count;
}

- (id)outlineView:(NSOutlineView *)outlineView child:(NSInteger)index ofItem:(id)item {
    (void)outlineView;
    if (item == nil) {
        return self.roots[(NSUInteger)index];
    }
    return [(SITestNode *)item children][(NSUInteger)index];
}

- (BOOL)outlineView:(NSOutlineView *)outlineView isItemExpandable:(id)item {
    (void)outlineView;
    return [(SITestNode *)item children].count > 0;
}

- (NSView *)outlineView:(NSOutlineView *)outlineView
     viewForTableColumn:(NSTableColumn *)tableColumn
                   item:(id)item {
    (void)outlineView;
    (void)tableColumn;
    NSTextField *tf = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 140, 16)];
    [tf setEditable:NO];
    [tf setSelectable:NO];
    [tf setBordered:NO];
    [tf setDrawsBackground:NO];
    [tf setStringValue:[(SITestNode *)item title] ?: @""];
    return tf;
}

@end

static NSEvent *makeArrowKeyEvent(NSWindow *win, unichar arrowChar, unsigned short keyCode) {
    NSString *s = [NSString stringWithCharacters:&arrowChar length:1];
    return [NSEvent keyEventWithType:NSKeyDown
                            location:NSMakePoint(20.0, 20.0)
                       modifierFlags:(NSNumericPadKeyMask | NSFunctionKeyMask)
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

        SITestNode *c1 = [[SITestNode alloc] init];
        c1.title = @"ATA";
        SITestNode *c2 = [[SITestNode alloc] init];
        c2.title = @"Audio";
        SITestNode *g1 = [[SITestNode alloc] init];
        g1.title = @"Hardware";
        g1.children = @[ c1, c2 ];

        SITestNode *n1 = [[SITestNode alloc] init];
        n1.title = @"Firewall";
        SITestNode *g2 = [[SITestNode alloc] init];
        g2.title = @"Network";
        g2.children = @[ n1 ];

        SITestOutlineSource *src = [[SITestOutlineSource alloc] init];
        src.roots = @[ g1, g2 ];

        NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 300, 300)
                                                    styleMask:NSTitledWindowMask
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
        NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 163, 300)];
        NSOutlineView *ov = [[NSOutlineView alloc] initWithFrame:NSMakeRect(0, 0, 163, 300)];
        NSTableColumn *col = [[NSTableColumn alloc] initWithIdentifier:@"sidebar"];
        [col setWidth:163.0];
        [ov addTableColumn:col];
        [ov setOutlineTableColumn:col];
        [ov setHeaderView:nil];
        [ov setDataSource:src];
        [ov setDelegate:src];
        [sv setDocumentView:ov];
        [[win contentView] addSubview:sv];

        [ov reloadData];
        [ov expandItem:g1];
        [ov expandItem:g2];
        CHECK([ov numberOfRows] == 5, "initial expanded outline has 5 rows");

        [ov selectRowIndexes:[NSIndexSet indexSetWithIndex:0] byExtendingSelection:NO];
        CHECK([win makeFirstResponder:ov], "outline view accepts first responder");
        CHECK([ov selectedRow] == 0, "initial selected row is 0 (Hardware)");

        /* Down arrow moves selection 0 -> 1 -> 2 */
        [win sendEvent:makeArrowKeyEvent(win, NSDownArrowFunctionKey, 0x7D)];
        CHECK([ov selectedRow] == 1, "Down arrow moves selection from row 0 to row 1 (ATA)");

        [win sendEvent:makeArrowKeyEvent(win, NSDownArrowFunctionKey, 0x7D)];
        CHECK([ov selectedRow] == 2, "Down arrow moves selection from row 1 to row 2 (Audio)");

        /* Up arrow moves selection 2 -> 1 */
        [win sendEvent:makeArrowKeyEvent(win, NSUpArrowFunctionKey, 0x7E)];
        CHECK([ov selectedRow] == 1, "Up arrow moves selection from row 2 to row 1 (ATA)");

        /* Left arrow on leaf child (ATA) selects its parent group (Hardware, row 0) */
        [win sendEvent:makeArrowKeyEvent(win, NSLeftArrowFunctionKey, 0x7B)];
        CHECK([ov selectedRow] == 0, "Left arrow on leaf selects parent group (Hardware)");
        CHECK([ov isItemExpanded:g1], "Left arrow on leaf keeps parent expanded");

        /* Left arrow on expanded group (Hardware) collapses it */
        [win sendEvent:makeArrowKeyEvent(win, NSLeftArrowFunctionKey, 0x7B)];
        CHECK(![ov isItemExpanded:g1], "Left arrow on expanded group collapses Hardware");
        CHECK([ov numberOfRows] == 3, "collapsing Hardware reduces rows from 5 to 3");
        CHECK([ov selectedRow] == 0, "Hardware remains selected at row 0 after collapse");

        /* Right arrow on collapsed group (Hardware) expands it */
        [win sendEvent:makeArrowKeyEvent(win, NSRightArrowFunctionKey, 0x7C)];
        CHECK([ov isItemExpanded:g1], "Right arrow on collapsed group expands Hardware");
        CHECK([ov numberOfRows] == 5, "expanding Hardware restores 5 rows");
        CHECK([ov selectedRow] == 0, "Hardware remains selected at row 0 after expand");

        printf("CHECK SI_OUTLINE_KEYS_PASS: %d\n", gPass);
        printf("CHECK SI_OUTLINE_KEYS_FAIL: %d\n", gFail);
        printf("si_outline_keys_test: %d passed, %d failed\n", gPass, gFail);
    }
    return gFail == 0 ? 0 : 1;
}
