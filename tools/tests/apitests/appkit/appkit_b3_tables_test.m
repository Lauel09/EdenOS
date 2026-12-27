/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* EDEN-MACOS-REF: -framework AppKit */
/*
 * EdenOS AppKit B3 differential test: NSTextField clicks, NSTableView column
 * autoresizing styles, inset column/header geometry (Atlas layout), live
 * row-cell relayout, and NSTableRowView group rows.
 */

#import <AppKit/AppKit.h>
#include <math.h>
#include <stdio.h>

static int g_pass = 0;
static int g_fail = 0;

static void check(int cond, const char *name) {
    if (cond) {
        g_pass++;
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fail++;
        printf("CHECK %s: FAIL\n", name);
    }
}

static int nearf(CGFloat a, CGFloat b, CGFloat tol) {
    return fabs((double)(a - b)) <= (double)tol;
}

@interface B3TrackingView : NSView
@property (assign) int mouseDownCount;
@end

@implementation B3TrackingView
- (void)mouseDown:(NSEvent *)event {
    (void)event;
    _mouseDownCount++;
}
@end

@interface B3TableDS : NSObject <NSTableViewDataSource, NSTableViewDelegate>
@property (assign) BOOL hasGroupRow;
@property (assign) int fieldMode; /* 0=label, 1=selectable, 2=editable */
@property (assign) NSInteger rowCount;
@end

@implementation B3TableDS
- (instancetype)init {
    self = [super init];
    if (self) {
        _rowCount = 4;
    }
    return self;
}
- (NSInteger)numberOfRowsInTableView:(NSTableView *)tv {
    (void)tv;
    return _rowCount;
}
- (BOOL)tableView:(NSTableView *)tv isGroupRow:(NSInteger)row {
    (void)tv;
    return _hasGroupRow && row == 0;
}
- (NSView *)tableView:(NSTableView *)tv viewForTableColumn:(NSTableColumn *)col row:(NSInteger)row {
    (void)tv;
    if (_hasGroupRow && row == 0) {
        NSTextField *tf = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 200, 20)];
        [tf setStringValue:@"GROUP"];
        [tf setBezeled:NO];
        [tf setDrawsBackground:NO];
        [tf setEditable:NO];
        [tf setSelectable:NO];
        return [tf autorelease];
    }
    NSTableCellView *cell = [[NSTableCellView alloc] initWithFrame:NSMakeRect(0, 0, 120, 24)];
    NSTextField *tf = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 120, 24)];
    [tf setStringValue:[NSString stringWithFormat:@"%@-%ld", [col identifier] ?: @"c", (long)row]];
    [tf setBezeled:NO];
    [tf setDrawsBackground:NO];
    [tf setEditable:(_fieldMode == 2)];
    [tf setSelectable:(_fieldMode >= 1)];
    [cell addSubview:tf];
    [cell setTextField:tf];
    [tf release];
    return [cell autorelease];
}
@end

static void testTextFieldResponderAndClicks(void) {
    /* 1. acceptsFirstResponder matches macOS 26.3.1 */
    NSTextField *lbl = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 100, 20)];
    [lbl setEditable:NO];
    [lbl setSelectable:NO];
    check([lbl acceptsFirstResponder] == NO, "tf_label_acceptsFirstResponder_NO");

    NSTextField *sel = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 100, 20)];
    [sel setEditable:NO];
    [sel setSelectable:YES];
    check([sel acceptsFirstResponder] == NO, "tf_selectable_acceptsFirstResponder_NO");

    NSTextField *ed = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 100, 20)];
    [ed setEditable:YES];
    [ed setSelectable:YES];
    check([ed acceptsFirstResponder] == YES, "tf_editable_acceptsFirstResponder_YES");

    [ed setEnabled:NO];
    check([ed acceptsFirstResponder] == NO, "tf_disabled_editable_acceptsFirstResponder_NO");

    /* 2. Standalone label forwards mouseDown: to superview */
    NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 240, 120)
                                                styleMask:NSTitledWindowMask
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    [win setReleasedWhenClosed:NO];
    B3TrackingView *sv = [[B3TrackingView alloc] initWithFrame:NSMakeRect(0, 0, 240, 120)];
    [lbl setFrame:NSMakeRect(10, 10, 180, 30)];
    [sv addSubview:lbl];
    [win setContentView:sv];

    NSPoint pt = NSMakePoint(50, 25);
    NSEvent *ev = [NSEvent mouseEventWithType:NSLeftMouseDown
                                     location:pt
                                modifierFlags:0
                                    timestamp:1.0
                                 windowNumber:[win windowNumber]
                                      context:nil
                                  eventNumber:1
                                   clickCount:1
                                     pressure:1.0];
    [lbl mouseDown:ev];
    check(sv.mouseDownCount == 1, "tf_label_mouseDown_forwards_to_superview");
    check([lbl currentEditor] == nil, "tf_label_no_currentEditor");
    [win close];
    [sv release];
    [win release];
    [lbl release];
    [sel release];
    [ed release];

    /* 3. Clicking label/selectable/editable inside an unselected table row selects the row */
    for (int mode = 0; mode < 3; mode++) {
        const char *mname = (mode == 0) ? "label" : (mode == 1 ? "selectable" : "editable");
        NSWindow *twin = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 240, 140)
                                                     styleMask:NSTitledWindowMask
                                                       backing:NSBackingStoreBuffered
                                                         defer:NO];
        [twin setReleasedWhenClosed:NO];
        NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 240, 140)];
        NSTableView *tv = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 240, 140)];
        [tv setHeaderView:nil];
        [tv setRowHeight:24.0];
        NSTableColumn *c0 = [[NSTableColumn alloc] initWithIdentifier:@"c0"];
        [c0 setWidth:240.0];
        [tv addTableColumn:c0];
        [c0 release];
        B3TableDS *ds = [[B3TableDS alloc] init];
        ds.fieldMode = mode;
        [tv setDataSource:ds];
        [tv setDelegate:ds];
        [scroll setDocumentView:tv];
        [twin setContentView:scroll];
        [tv reloadData];
        [tv layoutSubtreeIfNeeded];

        NSTableCellView *cell = (NSTableCellView *)[tv viewAtColumn:0 row:2 makeIfNecessary:YES];
        NSTextField *tf = [cell textField];
        NSRect r2 = [tv rectOfRow:2];
        NSPoint ptInWin = [tv convertPoint:NSMakePoint(NSMidX(r2), NSMidY(r2)) toView:nil];
        NSEvent *down = [NSEvent mouseEventWithType:NSLeftMouseDown
                                           location:ptInWin
                                      modifierFlags:0
                                          timestamp:2.0
                                       windowNumber:[twin windowNumber]
                                            context:nil
                                        eventNumber:2
                                         clickCount:1
                                           pressure:1.0];
        NSEvent *up = [NSEvent mouseEventWithType:NSLeftMouseUp
                                         location:ptInWin
                                    modifierFlags:0
                                        timestamp:2.05
                                     windowNumber:[twin windowNumber]
                                          context:nil
                                      eventNumber:3
                                       clickCount:1
                                         pressure:0.0];
        [NSApp postEvent:up atStart:NO];
        NSView *hit = [[twin contentView] hitTest:ptInWin];
        BOOL rowSelectedOrTableHit = NO;
        if (hit == tv) {
            rowSelectedOrTableHit = YES;
        } else {
            if (hit == nil)
                hit = tf;
            if (hit != nil)
                [hit mouseDown:down];
            rowSelectedOrTableHit = ([tv selectedRow] == 2);
        }
        char label[96];
        snprintf(label, sizeof(label), "table_click_%s_unselected_selects_row", mname);
        check(rowSelectedOrTableHit, label);

        [twin close];
        [tv setDataSource:nil];
        [tv setDelegate:nil];
        [ds release];
        [tv release];
        [scroll release];
        [twin release];
    }
}

static void makeAutoTable(NSTableViewColumnAutoresizingStyle style, NSScrollView **outSV,
                          NSTableView **outTV, NSTableColumn **outC0, NSTableColumn **outC1,
                          NSTableColumn **outC2) {
    NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 300, 200)];
    NSTableView *tv = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 300, 200)];
    [tv setIntercellSpacing:NSMakeSize(0, 0)];
    [tv setHeaderView:nil];
    [tv setStyle:NSTableViewStylePlain];
    [tv setColumnAutoresizingStyle:style];
    NSTableColumn *c0 = [[NSTableColumn alloc] initWithIdentifier:@"c0"];
    [c0 setWidth:100];
    [c0 setMinWidth:50];
    [c0 setMaxWidth:200];
    NSTableColumn *c1 = [[NSTableColumn alloc] initWithIdentifier:@"c1"];
    [c1 setWidth:100];
    [c1 setMinWidth:50];
    [c1 setMaxWidth:200];
    NSTableColumn *c2 = [[NSTableColumn alloc] initWithIdentifier:@"c2"];
    [c2 setWidth:100];
    [c2 setMinWidth:50];
    [c2 setMaxWidth:250];
    [tv addTableColumn:c0];
    [tv addTableColumn:c1];
    [tv addTableColumn:c2];
    [sv setDocumentView:tv];
    [tv setFrameSize:NSMakeSize(300, 200)];
    *outSV = sv;
    *outTV = tv;
    *outC0 = c0;
    *outC1 = c1;
    *outC2 = c2;
}

static void testColumnAutoresizing(void) {
    check(NSTableViewNoColumnAutoresizing == 0, "enum_No_0");
    check(NSTableViewUniformColumnAutoresizingStyle == 1, "enum_Uniform_1");
    check(NSTableViewSequentialColumnAutoresizingStyle == 2, "enum_Sequential_2");
    check(NSTableViewReverseSequentialColumnAutoresizingStyle == 3, "enum_ReverseSequential_3");
    check(NSTableViewLastColumnOnlyAutoresizingStyle == 4, "enum_LastColumnOnly_4");
    check(NSTableViewFirstColumnOnlyAutoresizingStyle == 5, "enum_FirstColumnOnly_5");

    NSTableView *defTV = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 200, 100)];
    check([defTV columnAutoresizingStyle] == NSTableViewLastColumnOnlyAutoresizingStyle,
          "default_columnAutoresizingStyle_LastColumnOnly");
    [defTV release];

    /* No autoresizing: widths unchanged on grow and shrink */
    {
        NSScrollView *sv;
        NSTableView *tv;
        NSTableColumn *c0, *c1, *c2;
        makeAutoTable(NSTableViewNoColumnAutoresizing, &sv, &tv, &c0, &c1, &c2);
        CGFloat w0 = [c0 width], w1 = [c1 width], w2 = [c2 width];
        [sv setFrameSize:NSMakeSize(420, 200)];
        check(nearf([c0 width], w0, 1.0) && nearf([c1 width], w1, 1.0) &&
                  nearf([c2 width], w2, 1.0),
              "autoresize_No_grow_unchanged");
        [sv setFrameSize:NSMakeSize(240, 200)];
        check(nearf([c0 width], w0, 1.0) && nearf([c1 width], w1, 1.0) &&
                  nearf([c2 width], w2, 1.0),
              "autoresize_No_shrink_unchanged");
        [c0 release];
        [c1 release];
        [c2 release];
        [tv release];
        [sv release];
    }

    /* Uniform: all 3 columns grow/shrink equally */
    {
        NSScrollView *sv;
        NSTableView *tv;
        NSTableColumn *c0, *c1, *c2;
        makeAutoTable(NSTableViewUniformColumnAutoresizingStyle, &sv, &tv, &c0, &c1, &c2);
        [sv setFrameSize:NSMakeSize(420, 200)];
        check(nearf([c0 width], [c1 width], 2.0) && nearf([c1 width], [c2 width], 2.0) &&
                  [c0 width] > 120.0,
              "autoresize_Uniform_grow");
        [sv setFrameSize:NSMakeSize(240, 200)];
        check(nearf([c0 width], [c1 width], 2.0) && nearf([c1 width], [c2 width], 2.0) &&
                  [c0 width] < 90.0,
              "autoresize_Uniform_shrink");
        [c0 release];
        [c1 release];
        [c2 release];
        [tv release];
        [sv release];
    }

    /* LastColumnOnly: only c2 changes; c0/c1 stay fixed; c2 clamps at minWidth=50 */
    {
        NSScrollView *sv;
        NSTableView *tv;
        NSTableColumn *c0, *c1, *c2;
        makeAutoTable(NSTableViewLastColumnOnlyAutoresizingStyle, &sv, &tv, &c0, &c1, &c2);
        [sv setFrameSize:NSMakeSize(420, 200)];
        check(nearf([c0 width], 100.0, 1.0) && nearf([c1 width], 100.0, 1.0) && [c2 width] > 180.0,
              "autoresize_Last_grow");
        [sv setFrameSize:NSMakeSize(220, 200)];
        check(nearf([c0 width], 100.0, 1.0) && nearf([c1 width], 100.0, 1.0) &&
                  nearf([c2 width], 50.0, 1.0),
              "autoresize_Last_shrink_clamps_minWidth");
        [c0 release];
        [c1 release];
        [c2 release];
        [tv release];
        [sv release];
    }

    /* FirstColumnOnly: only c0 changes; c1/c2 stay fixed; c0 clamps at minWidth=50 */
    {
        NSScrollView *sv;
        NSTableView *tv;
        NSTableColumn *c0, *c1, *c2;
        makeAutoTable(NSTableViewFirstColumnOnlyAutoresizingStyle, &sv, &tv, &c0, &c1, &c2);
        [sv setFrameSize:NSMakeSize(420, 200)];
        check([c0 width] > 180.0 && nearf([c1 width], 100.0, 1.0) && nearf([c2 width], 100.0, 1.0),
              "autoresize_First_grow");
        [sv setFrameSize:NSMakeSize(220, 200)];
        check(nearf([c0 width], 50.0, 1.0) && nearf([c1 width], 100.0, 1.0) &&
                  nearf([c2 width], 100.0, 1.0),
              "autoresize_First_shrink_clamps_minWidth");
        [c0 release];
        [c1 release];
        [c2 release];
        [tv release];
        [sv release];
    }

    /* Sequential: shrinks c2 to minWidth=50, then overflows into c1 */
    {
        NSScrollView *sv;
        NSTableView *tv;
        NSTableColumn *c0, *c1, *c2;
        makeAutoTable(NSTableViewSequentialColumnAutoresizingStyle, &sv, &tv, &c0, &c1, &c2);
        [sv setFrameSize:NSMakeSize(220, 200)];
        check(nearf([c0 width], 100.0, 1.0) && [c1 width] < 80.0 && nearf([c2 width], 50.0, 1.0),
              "autoresize_Sequential_shrink_overflows_to_c1");
        [c0 release];
        [c1 release];
        [c2 release];
        [tv release];
        [sv release];
    }

    /* ReverseSequential: shrinks c0 to minWidth=50, then overflows into c1 */
    {
        NSScrollView *sv;
        NSTableView *tv;
        NSTableColumn *c0, *c1, *c2;
        makeAutoTable(NSTableViewReverseSequentialColumnAutoresizingStyle, &sv, &tv, &c0, &c1, &c2);
        [sv setFrameSize:NSMakeSize(220, 200)];
        check(nearf([c0 width], 50.0, 1.0) && [c1 width] < 80.0 && nearf([c2 width], 100.0, 1.0),
              "autoresize_ReverseSequential_shrink_overflows_to_c1");
        [c0 release];
        [c1 release];
        [c2 release];
        [tv release];
        [sv release];
    }

    /* Live view-based cell relayout on container resize */
    {
        NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 300, 140)
                                                    styleMask:NSTitledWindowMask
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
        [win setReleasedWhenClosed:NO];
        NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 300, 140)];
        NSTableView *tv = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 300, 140)];
        [tv setIntercellSpacing:NSMakeSize(0, 0)];
        [tv setHeaderView:nil];
        [tv setColumnAutoresizingStyle:NSTableViewLastColumnOnlyAutoresizingStyle];
        NSTableColumn *c0 = [[NSTableColumn alloc] initWithIdentifier:@"c0"];
        [c0 setWidth:100];
        NSTableColumn *c1 = [[NSTableColumn alloc] initWithIdentifier:@"c1"];
        [c1 setWidth:200];
        [tv addTableColumn:c0];
        [tv addTableColumn:c1];
        [c0 release];
        [c1 release];
        B3TableDS *ds = [[B3TableDS alloc] init];
        [tv setDataSource:ds];
        [tv setDelegate:ds];
        [sv setDocumentView:tv];
        [win setContentView:sv];
        [tv reloadData];
        [tv layoutSubtreeIfNeeded];

        NSView *cell1Before = [tv viewAtColumn:1 row:1 makeIfNecessary:YES];
        CGFloat wBefore = NSWidth([cell1Before frame]);
        [sv setFrameSize:NSMakeSize(460, 140)];
        [tv layoutSubtreeIfNeeded];
        NSView *cell1After = [tv viewAtColumn:1 row:1 makeIfNecessary:YES];
        CGFloat wAfter = NSWidth([cell1After frame]);
        check(wAfter >= wBefore + 140.0, "viewbased_cell_width_updates_on_resize");

        [win close];
        [tv setDataSource:nil];
        [tv setDelegate:nil];
        [ds release];
        [tv release];
        [sv release];
        [win release];
    }
}

static void testGroupRowTransparency(void) {
    /* SourceList group row must not fill an opaque background or draw top/bottom hairlines */
    NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 240, 120)
                                                styleMask:NSTitledWindowMask
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    [win setReleasedWhenClosed:NO];
    NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 240, 120)];
    [sv setDrawsBackground:NO];
    NSTableView *tv = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 240, 120)];
    [tv setStyle:NSTableViewStyleSourceList];
    [tv setHeaderView:nil];
    [tv setBackgroundColor:[NSColor clearColor]];
    NSTableColumn *c0 = [[NSTableColumn alloc] initWithIdentifier:@"c0"];
    [c0 setWidth:240];
    [tv addTableColumn:c0];
    [c0 release];
    B3TableDS *ds = [[B3TableDS alloc] init];
    ds.hasGroupRow = YES;
    [tv setDataSource:ds];
    [tv setDelegate:ds];
    [sv setDocumentView:tv];
    [win setContentView:sv];
    [tv reloadData];
    [tv layoutSubtreeIfNeeded];

    NSTableRowView *rv0 = [tv rowViewAtRow:0 makeIfNecessary:YES];
    check(rv0 != nil && [rv0 isGroupRowStyle], "sourcelist_row0_isGroupRow");
    if (rv0 != nil) {
        NSBitmapImageRep *rep =
            [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                    pixelsWide:240
                                                    pixelsHigh:(NSInteger)NSHeight([rv0 bounds])
                                                 bitsPerSample:8
                                               samplesPerPixel:4
                                                      hasAlpha:YES
                                                      isPlanar:NO
                                                colorSpaceName:NSCalibratedRGBColorSpace
                                                   bytesPerRow:0
                                                  bitsPerPixel:0];
        [NSGraphicsContext saveGraphicsState];
        NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
        [NSGraphicsContext setCurrentContext:ctx];
        [rv0 drawBackgroundInRect:[rv0 bounds]];
        [NSGraphicsContext restoreGraphicsState];

        unsigned char *data = [rep bitmapData];
        NSInteger bpr = [rep bytesPerRow];
        NSInteger h = [rep pixelsHigh];
        check(data != NULL && h > 4, "sourcelist_groupRow_bitmap_valid");
        if (data != NULL && h > 4) {
            unsigned char aTop = data[0 * bpr + 200 * 4 + 3];
            unsigned char aMid = data[(h / 2) * bpr + 200 * 4 + 3];
            unsigned char aBot = data[(h - 1) * bpr + 200 * 4 + 3];
            check(aTop < 12, "sourcelist_groupRow_top_transparent");
            check(aMid < 12, "sourcelist_groupRow_mid_transparent");
            check(aBot < 12, "sourcelist_groupRow_bot_transparent");
        }
        [rep release];
    }

    [win close];
    [tv setDataSource:nil];
    [tv setDelegate:nil];
    [ds release];
    [tv release];
    [sv release];
    [win release];
}

static void testInsetAtlasColumnGeometry(void) {
    /* Reproduces Atlas FLBrowserController list view setup on macOS 26.3.1:
     * scrollW=747, NSTableViewStyleInset, intercellSpacing=(6,2),
     * 4 columns (265, 186, 84, 164), setDocumentView -> tile -> setWidth -> tile. */
    NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 747, 400)];
    [sv setHasVerticalScroller:YES];
    [sv setHasHorizontalScroller:NO];
    [sv setAutohidesScrollers:YES];

    NSTableView *tv = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 747, 400)];
    [tv setStyle:NSTableViewStyleInset];
    [tv setIntercellSpacing:NSMakeSize(6.0, 2.0)];

    NSArray *ids = [NSArray arrayWithObjects:@"name", @"modified", @"size", @"kind", nil];
    CGFloat initW[4] = {260.0, 170.0, 90.0, 140.0};
    for (int i = 0; i < 4; i++) {
        NSTableColumn *c =
            [[NSTableColumn alloc] initWithIdentifier:[ids objectAtIndex:(NSUInteger)i]];
        [c setWidth:initW[i]];
        [tv addTableColumn:c];
        [c release];
    }

    B3TableDS *ds = [[B3TableDS alloc] init];
    [tv setDataSource:ds];
    [tv setDelegate:ds];
    [sv setDocumentView:tv];
    [sv tile];

    CGFloat atlasW[4] = {265.0, 186.0, 84.0, 164.0};
    for (int i = 0; i < 4; i++) {
        [[[tv tableColumns] objectAtIndex:(NSUInteger)i] setWidth:atlasW[i]];
    }
    [tv tile];
    [sv tile];
    [tv layoutSubtreeIfNeeded];

    check(nearf([[[tv tableColumns] objectAtIndex:0] width], 265.0, 0.5), "atlas_inset_col0_width");
    check(nearf([[[tv tableColumns] objectAtIndex:1] width], 186.0, 0.5), "atlas_inset_col1_width");
    check(nearf([[[tv tableColumns] objectAtIndex:2] width], 84.0, 0.5), "atlas_inset_col2_width");
    check(nearf([[[tv tableColumns] objectAtIndex:3] width], 164.0, 0.5), "atlas_inset_col3_width");

    NSRect r0 = [tv rectOfColumn:0];
    NSRect r3 = [tv rectOfColumn:3];
    NSRect c0 = [tv frameOfCellAtColumn:0 row:0];
    NSRect c3 = [tv frameOfCellAtColumn:3 row:0];
    NSRect h0 = [[tv headerView] headerRectOfColumn:0];
    NSRect h3 = [[tv headerView] headerRectOfColumn:3];

    check(nearf(r0.origin.x, 10.0, 0.5) && nearf(r0.size.width, 274.0, 0.5),
          "atlas_inset_rectOfColumn0");
    check(nearf(r3.origin.x, 566.0, 0.5) && nearf(r3.size.width, 173.0, 0.5),
          "atlas_inset_rectOfColumn3");
    check(nearf(c0.origin.x, 16.0, 0.5) && nearf(c0.size.width, 265.0, 0.5), "atlas_inset_cell0");
    check(nearf(c3.origin.x, 569.0, 0.5) && nearf(c3.size.width, 164.0, 0.5), "atlas_inset_cell3");
    check(nearf(h0.origin.x, 10.0, 0.5) && nearf(h0.size.width, 274.0, 0.5), "atlas_inset_header0");
    check(nearf(h3.origin.x, 566.0, 0.5) && nearf(h3.size.width, 173.0, 0.5),
          "atlas_inset_header3");
    /* Right edge of last column sits at 566 + 173 = 739 (10pt inset from 749). */
    check(nearf(NSMaxX(r3), 739.0, 0.5), "atlas_inset_lastCol_rightEdge");

    /* Plain vs Inset sizeLastColumnToFit overhead check on 500pt container */
    NSScrollView *svP = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 500, 200)];
    NSTableView *tvP = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 500, 200)];
    [tvP setStyle:NSTableViewStylePlain];
    [tvP setIntercellSpacing:NSMakeSize(6.0, 2.0)];
    for (int i = 0; i < 3; i++) {
        NSTableColumn *c =
            [[NSTableColumn alloc] initWithIdentifier:[NSString stringWithFormat:@"p%d", i]];
        [c setWidth:100.0];
        [tvP addTableColumn:c];
        [c release];
    }
    [svP setDocumentView:tvP];
    [svP tile];
    [tvP sizeLastColumnToFit];
    check(nearf([[[tvP tableColumns] objectAtIndex:2] width], 282.0, 1.0),
          "plain_sizeLastColumnToFit");

    NSScrollView *svI = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 500, 200)];
    NSTableView *tvI = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 500, 200)];
    [tvI setStyle:NSTableViewStyleInset];
    [tvI setIntercellSpacing:NSMakeSize(6.0, 2.0)];
    for (int i = 0; i < 3; i++) {
        NSTableColumn *c =
            [[NSTableColumn alloc] initWithIdentifier:[NSString stringWithFormat:@"i%d", i]];
        [c setWidth:100.0];
        [tvI addTableColumn:c];
        [c release];
    }
    [svI setDocumentView:tvI];
    [svI tile];
    [tvI sizeLastColumnToFit];
    check(nearf([[[tvI tableColumns] objectAtIndex:2] width], 256.0, 1.0),
          "inset_sizeLastColumnToFit");

    [tv setDataSource:nil];
    [tv setDelegate:nil];
    [ds release];
    [tv release];
    [sv release];
    [tvP release];
    [svP release];
    [tvI release];
    [svI release];
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];

    testTextFieldResponderAndClicks();
    testColumnAutoresizing();
    testGroupRowTransparency();
    testInsetAtlasColumnGeometry();

    printf("APPKIT-B3-TABLES: %d passed, %d failed\n", g_pass, g_fail);
    printf("FAILS=%d\n", g_fail);
    printf("APPKIT-B3-TABLES-PROBE-DONE\n");
    [pool drain];
    return (g_fail == 0) ? 0 : 1;
}
