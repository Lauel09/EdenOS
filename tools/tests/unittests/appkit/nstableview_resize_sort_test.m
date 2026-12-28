/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#import <Cocoa/Cocoa.h>
#include <math.h>
#include <stdio.h>

@interface TableTestDS : NSObject <NSTableViewDataSource>
@property (nonatomic, assign) int sortChanges;
@end
@implementation TableTestDS
- (NSInteger)numberOfRowsInTableView:(NSTableView *)tv { (void)tv; return 2; }
- (id)tableView:(NSTableView *)tv objectValueForTableColumn:(NSTableColumn *)c row:(NSInteger)r {
    (void)tv; (void)c; return @(r);
}
- (void)tableView:(NSTableView *)tv sortDescriptorsDidChange:(NSArray<NSSortDescriptor *> *)old {
    (void)tv; (void)old;
    self.sortChanges++;
}
@end

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSTableColumn *c0 = [[NSTableColumn alloc] initWithIdentifier:@"a"];
        NSTableColumn *c1 = [[NSTableColumn alloc] initWithIdentifier:@"b"];
        if (!c0.isResizable || !(c0.resizingMask & NSTableColumnUserResizingMask)) {
            fprintf(stderr, "FAIL: default NSTableColumn must be resizable\n");
            return 1;
        }
        c0.resizingMask = NSTableColumnNoResizing;
        if (c0.isResizable) {
            fprintf(stderr, "FAIL: setResizingMask:NoResizing did not clear isResizable\n");
            return 1;
        }
        [c0 setResizable:YES];
        if (!(c0.resizingMask & NSTableColumnUserResizingMask)) {
            fprintf(stderr, "FAIL: setResizable:YES did not set UserResizingMask\n");
            return 1;
        }

        NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(80, 80, 420, 200)
                                                    styleMask:NSWindowStyleMaskTitled
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
        NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 420, 200)];
        NSTableView *tv = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 420, 200)];
        if ([tv respondsToSelector:@selector(setStyle:)]) tv.style = NSTableViewStylePlain;
        tv.intercellSpacing = NSZeroSize;
        c0.width = 120.0; c1.width = 120.0;
        c0.sortDescriptorPrototype = [NSSortDescriptor sortDescriptorWithKey:@"a" ascending:YES];
        c1.sortDescriptorPrototype = [NSSortDescriptor sortDescriptorWithKey:@"b" ascending:YES];
        [tv addTableColumn:c0];
        [tv addTableColumn:c1];
        TableTestDS *ds = [TableTestDS new];
        tv.dataSource = ds;
        sv.documentView = tv;
        [win.contentView addSubview:sv];
        [tv reloadData];
        [sv tile];
        [tv tile];
        [win orderFrontRegardless];

        NSTableHeaderView *hdr = tv.headerView;
        CGFloat origW = c0.width;
        NSRect r0 = [hdr headerRectOfColumn:0];
        NSPoint start = [hdr convertPoint:NSMakePoint(NSMaxX(r0), NSMidY(r0)) toView:nil];
        NSPoint end = NSMakePoint(start.x + 36.0, start.y);
        NSEvent *down = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDown location:start modifierFlags:0 timestamp:1.0 windowNumber:win.windowNumber context:nil eventNumber:1 clickCount:1 pressure:1.0];
        NSEvent *drag = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDragged location:end modifierFlags:0 timestamp:1.05 windowNumber:win.windowNumber context:nil eventNumber:2 clickCount:1 pressure:1.0];
        NSEvent *up = [NSEvent mouseEventWithType:NSEventTypeLeftMouseUp location:end modifierFlags:0 timestamp:1.1 windowNumber:win.windowNumber context:nil eventNumber:3 clickCount:1 pressure:0.0];
        [NSApp postEvent:up atStart:YES];
        [NSApp postEvent:drag atStart:YES];
        [hdr mouseDown:down];

        if (fabs(c0.width - (origW + 36.0)) > 4.0 || ds.sortChanges != 0) {
            fprintf(stderr, "FAIL: divider drag width=%.1f expected=%.1f sortChanges=%d r0=(%.1f,%.1f,%.1f,%.1f)\n",
                    c0.width, origW + 36.0, ds.sortChanges, r0.origin.x, r0.origin.y, r0.size.width, r0.size.height);
            return 1;
        }

        /* Now click center of column 1 header -> must trigger sortDescriptorsDidChange: */
        NSRect r1 = [hdr headerRectOfColumn:1];
        NSPoint mid1 = [hdr convertPoint:NSMakePoint(NSMidX(r1), NSMidY(r1)) toView:nil];
        NSEvent *cDown = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDown location:mid1 modifierFlags:0 timestamp:2.0 windowNumber:win.windowNumber context:nil eventNumber:4 clickCount:1 pressure:1.0];
        NSEvent *cUp = [NSEvent mouseEventWithType:NSEventTypeLeftMouseUp location:mid1 modifierFlags:0 timestamp:2.05 windowNumber:win.windowNumber context:nil eventNumber:5 clickCount:1 pressure:0.0];
        [NSApp postEvent:cUp atStart:YES];
        [hdr mouseDown:cDown];

        if (ds.sortChanges != 1 || ![tv.sortDescriptors.firstObject.key isEqualToString:@"b"]) {
            fprintf(stderr, "FAIL: header click sortChanges=%d key=%s\n",
                    ds.sortChanges, tv.sortDescriptors.firstObject.key.UTF8String ?: "(nil)");
            return 1;
        }
        printf("PASS: NSTableColumn resize defaults, divider drag, and header click sort\n");
        return 0;
    }
}
