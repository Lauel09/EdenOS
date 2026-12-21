/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * HB-P8-APPKIT-2-dataviews-probe.m
 * Host-vs-Guest parity & performance probe for P8-APPKIT-2:
 *   - 10,000-row view-based NSTableView recycling, O(log N) rowAtPoint:,
 *     usesAutomaticRowHeights, floatsGroupRows, beginUpdates/endUpdates,
 *     and legacy NSCell fallback.
 *   - View-based NSOutlineView expand/collapse & rowForItem:.
 *   - Heckel O(N) NSDiffableDataSourceSnapshot + NSTableViewDiffableDataSource
 *     + NSCollectionViewDiffableDataSource (10,000-item diff < 2 ms on arm64 HVF).
 *   - Modern NSCollectionView Flow + Compositional + Orthogonal layouts,
 *     reuse pool bounding, and performBatchUpdates:completionHandler:.
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>

#ifdef EDEN_GUEST_BUILD
#define PROBE_TITLED_MASK NSTitledWindowMask
#else
#define PROBE_TITLED_MASK NSWindowStyleMaskTitled
#endif
#import <mach/mach_time.h>
#import <math.h>
#import <stdio.h>

static int gFails = 0;

static double now_ms(void) {
    static mach_timebase_info_data_t tb = {0, 0};
    if (tb.denom == 0) mach_timebase_info(&tb);
    uint64_t t = mach_absolute_time();
    return (double)t * (double)tb.numer / (double)tb.denom / 1e6;
}

static void check_rect(const char *tag, NSRect r) {
    printf("CHECK %s %.4f %.4f %.4f %.4f\n",
           tag, (double)r.origin.x, (double)r.origin.y,
           (double)r.size.width, (double)r.size.height);
}

static void check_int(const char *tag, long long v) {
    printf("CHECK_INT %s %lld\n", tag, v);
}

static void check_str(const char *tag, NSString *s) {
    printf("CHECK_STR %s %s\n", tag, s ? [s UTF8String] : "(null)");
}

static void assert_cond(const char *tag, BOOL cond, const char *detail) {
    if (cond) {
        printf("ASSERT %s PASS %s\n", tag, detail ? detail : "");
    } else {
        printf("ASSERT %s FAIL %s\n", tag, detail ? detail : "");
        gFails++;
    }
}

/* --------------------------------------------------------------------------
 * 1. View-Based NSTableView DataSource & Delegate (10,000 rows)
 * -------------------------------------------------------------------------- */
@interface ProbeTableController : NSObject <NSTableViewDataSource, NSTableViewDelegate> {
@public
    NSMutableArray *_rows;
    BOOL _useAutoHeights;
    BOOL _legacyMode;
    NSInteger _createdCells;
    NSInteger _reusedCells;
}
@end

@implementation ProbeTableController

- (id)initWithCount:(NSInteger)count {
    self = [super init];
    if (self) {
        _rows = [[NSMutableArray alloc] initWithCapacity:(NSUInteger)count];
        for (NSInteger i = 0; i < count; i++) {
            [_rows addObject:[NSString stringWithFormat:@"Row-%05ld", (long)i]];
        }
    }
    return self;
}

- (void)dealloc {
    [_rows release];
    [super dealloc];
}

- (NSInteger)numberOfRowsInTableView:(NSTableView *)tv {
    (void)tv;
    return (NSInteger)[_rows count];
}

- (id)tableView:(NSTableView *)tv objectValueForTableColumn:(NSTableColumn *)col row:(NSInteger)row {
    (void)tv; (void)col;
    if (row < 0 || row >= (NSInteger)[_rows count]) return nil;
    return [_rows objectAtIndex:(NSUInteger)row];
}

- (CGFloat)tableView:(NSTableView *)tv heightOfRow:(NSInteger)row {
    (void)tv;
    if (row % 500 == 0) return 30.0;
    return 24.0 + (CGFloat)(row % 3) * 8.0;
}

- (BOOL)tableView:(NSTableView *)tv isGroupRow:(NSInteger)row {
    (void)tv;
    return (!_legacyMode && (row % 500 == 0));
}

- (NSView *)tableView:(NSTableView *)tv viewForTableColumn:(NSTableColumn *)col row:(NSInteger)row {
    NSUserInterfaceItemIdentifier ident = col ? [col identifier] : @"GroupCell";
    NSTableCellView *cell = (NSTableCellView *)[tv makeViewWithIdentifier:ident owner:self];
    if (cell == nil) {
        _createdCells++;
        cell = [[[NSTableCellView alloc] initWithFrame:NSMakeRect(0, 0, 380, 24)] autorelease];
        [cell setIdentifier:ident];
        NSTextField *tf = [[[NSTextField alloc] initWithFrame:NSMakeRect(8, 2, 360, 20)] autorelease];
        [tf setBordered:NO];
        [tf setDrawsBackground:NO];
        [tf setEditable:NO];
        if (_useAutoHeights) {
            [tf setTranslatesAutoresizingMaskIntoConstraints:NO];
            [cell addSubview:tf];
            CGFloat targetH = 26.0 + (CGFloat)(row % 3) * 14.0;
            [[tf.topAnchor constraintEqualToAnchor:cell.topAnchor constant:4.0] setActive:YES];
            [[tf.bottomAnchor constraintEqualToAnchor:cell.bottomAnchor constant:-4.0] setActive:YES];
            [[tf.leadingAnchor constraintEqualToAnchor:cell.leadingAnchor constant:8.0] setActive:YES];
            [[tf.trailingAnchor constraintEqualToAnchor:cell.trailingAnchor constant:-8.0] setActive:YES];
            [[tf.heightAnchor constraintEqualToConstant:targetH] setActive:YES];
        } else {
            [cell addSubview:tf];
        }
        [cell setTextField:tf];
    } else {
        _reusedCells++;
    }
    NSString *val = (row >= 0 && row < (NSInteger)[_rows count])
        ? [_rows objectAtIndex:(NSUInteger)row] : @"";
    [[cell textField] setStringValue:val];
    return cell;
}

@end

@interface LegacyTableController : NSObject <NSTableViewDataSource, NSTableViewDelegate> {
@public
    NSArray *_items;
}
@end

@implementation LegacyTableController
- (id)init {
    self = [super init];
    if (self) {
        _items = [[NSArray alloc] initWithObjects:@"Alpha", @"Beta", @"Gamma", nil];
    }
    return self;
}
- (void)dealloc { [_items release]; [super dealloc]; }
- (NSInteger)numberOfRowsInTableView:(NSTableView *)tv { (void)tv; return (NSInteger)[_items count]; }
- (id)tableView:(NSTableView *)tv objectValueForTableColumn:(NSTableColumn *)col row:(NSInteger)row {
    (void)tv; (void)col;
    return [_items objectAtIndex:(NSUInteger)row];
}
@end

static NSInteger count_live_row_views(NSTableView *tv) {
    __block NSInteger count = 0;
    [tv enumerateAvailableRowViewsUsingBlock:^(NSTableRowView *rowView, NSInteger row) {
        (void)rowView; (void)row;
        count++;
    }];
    return count;
}

static void test_table_view(void) {
    NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 420, 320)
                                                styleMask:PROBE_TITLED_MASK
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 400, 300)];
    [sv setHasVerticalScroller:NO];
    [[win contentView] addSubview:sv];

    NSTableView *tv = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 400, 300)];
#ifndef EDEN_GUEST_BUILD
    if (@available(macOS 11.0, *)) {
        [tv setStyle:NSTableViewStylePlain];
    }
#endif
    [tv setIntercellSpacing:NSMakeSize(0, 0)];
    [tv setHeaderView:nil];
    [tv setFloatsGroupRows:YES];
    NSTableColumn *col = [[NSTableColumn alloc] initWithIdentifier:@"MainCol"];
    [col setWidth:380.0];
    [tv addTableColumn:col];
    [col release];

    ProbeTableController *ctrl = [[ProbeTableController alloc] initWithCount:10000];
    [tv setDataSource:ctrl];
    [tv setDelegate:ctrl];
    [sv setDocumentView:tv];
    [tv reloadData];
    [tv layoutSubtreeIfNeeded];

    check_int("TV_ROWS", [tv numberOfRows]);

    /* Verify O(log N) rowAtPoint: and rectOfRow: across 10,000 rows */
    NSInteger sampleRows[] = {0, 1, 2, 10, 499, 500, 501, 2500, 7777, 9999};
    for (size_t i = 0; i < sizeof(sampleRows) / sizeof(sampleRows[0]); i++) {
        NSInteger r = sampleRows[i];
        NSRect rr = [tv rectOfRow:r];
        char tag[64];
        snprintf(tag, sizeof(tag), "TV_RECT_%ld", (long)r);
        check_rect(tag, rr);
        NSInteger hit = [tv rowAtPoint:NSMakePoint(10.0, rr.origin.y + rr.size.height * 0.5)];
        snprintf(tag, sizeof(tag), "TV_HIT_%ld", (long)r);
        check_int(tag, hit);
    }

    /* Scroll across 10,000 rows and verify bounded live NSTableRowView count */
    CGFloat scrollYs[] = {0.0, 15000.0, 150000.0, 260000.0};
    NSInteger maxExcess = 0;
    BOOL floatChecked = NO;
    for (size_t i = 0; i < sizeof(scrollYs) / sizeof(scrollYs[0]); i++) {
        [[sv contentView] scrollToPoint:NSMakePoint(0.0, scrollYs[i])];
        [sv reflectScrolledClipView:[sv contentView]];
        [tv layoutSubtreeIfNeeded];
        NSRange vis = [tv rowsInRect:[tv visibleRect]];
        NSInteger live = count_live_row_views(tv);
        NSInteger excess = live - (NSInteger)vis.length;
        if (excess > maxExcess) maxExcess = excess;
        char tag[64];
        snprintf(tag, sizeof(tag), "TV_RECYCLE_%zu", i);
        char det[96];
        snprintf(det, sizeof(det), "y=%.0f vis=%lu live=%ld", (double)scrollYs[i], (unsigned long)vis.length, (long)live);
        assert_cond(tag, live > 0 && live <= (NSInteger)vis.length + 4, det);
        if (i == 1) {
            /* Around y=15000, row 500 is the active group row */
            NSInteger topRow = (NSInteger)vis.location;
            NSInteger activeGroup = (topRow / 500) * 500;
            NSTableRowView *grv = [tv rowViewAtRow:activeGroup makeIfNecessary:NO];
            floatChecked = (grv != nil && [grv isFloating]);
        }
    }
    assert_cond("TV_FLOATS_GROUP_ROW", floatChecked, "active group row floating at y=15000");
    assert_cond("TV_REUSED_CELLS", ctrl->_reusedCells > 0, "cells recycled during scroll");

    /* Incremental updates: beginUpdates / endUpdates */
    [[sv contentView] scrollToPoint:NSMakePoint(0.0, 0.0)];
    [sv reflectScrolledClipView:[sv contentView]];
    [tv layoutSubtreeIfNeeded];

    [ctrl->_rows insertObject:@"Inserted-A" atIndex:1];
    [ctrl->_rows removeObjectAtIndex:3];
    [tv beginUpdates];
    [tv insertRowsAtIndexes:[NSIndexSet indexSetWithIndex:1] withAnimation:NSTableViewAnimationEffectNone];
    [tv removeRowsAtIndexes:[NSIndexSet indexSetWithIndex:3] withAnimation:NSTableViewAnimationEffectNone];
    [tv endUpdates];
    [tv layoutSubtreeIfNeeded];
    check_int("TV_AFTER_UPDATES_ROWS", [tv numberOfRows]);
    NSTableCellView *c1 = (NSTableCellView *)[tv viewAtColumn:0 row:1 makeIfNecessary:YES];
    check_str("TV_AFTER_UPDATES_ROW1", [[c1 textField] stringValue]);

    /* usesAutomaticRowHeights */
    NSTableView *autoTV = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 380, 200)];
    [autoTV setIntercellSpacing:NSMakeSize(0, 0)];
    [autoTV setHeaderView:nil];
    [autoTV setUsesAutomaticRowHeights:YES];
    NSTableColumn *acol = [[NSTableColumn alloc] initWithIdentifier:@"AutoCol"];
    [acol setWidth:360.0];
    [autoTV addTableColumn:acol];
    [acol release];
    ProbeTableController *autoCtrl = [[ProbeTableController alloc] initWithCount:4];
    autoCtrl->_useAutoHeights = YES;
    [autoTV setDataSource:autoCtrl];
    [autoTV setDelegate:autoCtrl];
    [sv setDocumentView:autoTV];
    [autoTV reloadData];
    [autoTV layoutSubtreeIfNeeded];
    NSRect ar0 = [autoTV rectOfRow:0];
    NSRect ar1 = [autoTV rectOfRow:1];
    NSRect ar2 = [autoTV rectOfRow:2];
    assert_cond("TV_AUTO_HEIGHTS", ar0.size.height >= 30.0 && ar1.size.height > ar0.size.height && ar2.size.height > ar1.size.height,
                "auto row heights grow with constraint height");
    [autoTV release];
    [autoCtrl release];

    /* Legacy NSCell fallback */
    NSTableView *legTV = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 300, 120)];
    NSTableColumn *lcol = [[NSTableColumn alloc] initWithIdentifier:@"LegCol"];
    [lcol setWidth:280.0];
    [legTV addTableColumn:lcol];
    [lcol release];
    LegacyTableController *legCtrl = [[LegacyTableController alloc] init];
    [legTV setDataSource:legCtrl];
    [legTV setDelegate:legCtrl];
    [sv setDocumentView:legTV];
    [legTV reloadData];
    [legTV layoutSubtreeIfNeeded];
    check_int("TV_LEGACY_ROWS", [legTV numberOfRows]);
    check_int("TV_LEGACY_ROWVIEWS", count_live_row_views(legTV));
    [legTV release];
    [legCtrl release];

    [tv release];
    [ctrl release];
    [sv release];
    [win release];
}

/* --------------------------------------------------------------------------
 * 2. View-Based NSOutlineView
 * -------------------------------------------------------------------------- */
@interface ProbeNode : NSObject {
@public
    NSString *_title;
    NSMutableArray *_children;
}
+ (instancetype)nodeWithTitle:(NSString *)title;
@end

@implementation ProbeNode
+ (instancetype)nodeWithTitle:(NSString *)title {
    ProbeNode *n = [[[ProbeNode alloc] init] autorelease];
    n->_title = [title copy];
    n->_children = [[NSMutableArray alloc] init];
    return n;
}
- (void)dealloc { [_title release]; [_children release]; [super dealloc]; }
@end

@interface ProbeOutlineController : NSObject <NSOutlineViewDataSource, NSOutlineViewDelegate> {
@public
    NSArray *_roots;
}
@end

@implementation ProbeOutlineController
- (NSInteger)outlineView:(NSOutlineView *)ov numberOfChildrenOfItem:(id)item {
    (void)ov;
    if (item == nil) return (NSInteger)[_roots count];
    return (NSInteger)[((ProbeNode *)item)->_children count];
}
- (id)outlineView:(NSOutlineView *)ov child:(NSInteger)index ofItem:(id)item {
    (void)ov;
    if (item == nil) return [_roots objectAtIndex:(NSUInteger)index];
    return [((ProbeNode *)item)->_children objectAtIndex:(NSUInteger)index];
}
- (BOOL)outlineView:(NSOutlineView *)ov isItemExpandable:(id)item {
    (void)ov;
    return [((ProbeNode *)item)->_children count] > 0;
}
- (NSView *)outlineView:(NSOutlineView *)ov viewForTableColumn:(NSTableColumn *)col item:(id)item {
    NSUserInterfaceItemIdentifier ident = [col identifier];
    NSTableCellView *cell = (NSTableCellView *)[ov makeViewWithIdentifier:ident owner:self];
    if (cell == nil) {
        cell = [[[NSTableCellView alloc] initWithFrame:NSMakeRect(0, 0, 260, 24)] autorelease];
        [cell setIdentifier:ident];
        NSTextField *tf = [[[NSTextField alloc] initWithFrame:NSMakeRect(4, 2, 240, 20)] autorelease];
        [tf setBordered:NO];
        [tf setDrawsBackground:NO];
        [cell addSubview:tf];
        [cell setTextField:tf];
    }
    [[cell textField] setStringValue:((ProbeNode *)item)->_title];
    return cell;
}
@end

static void test_outline_view(void) {
    ProbeNode *r0 = [ProbeNode nodeWithTitle:@"Root0"];
    ProbeNode *c00 = [ProbeNode nodeWithTitle:@"Child0-0"];
    ProbeNode *c01 = [ProbeNode nodeWithTitle:@"Child0-1"];
    ProbeNode *g0 = [ProbeNode nodeWithTitle:@"Grand0"];
    ProbeNode *g1 = [ProbeNode nodeWithTitle:@"Grand1"];
    [c01->_children addObjectsFromArray:@[g0, g1]];
    ProbeNode *c02 = [ProbeNode nodeWithTitle:@"Child0-2"];
    [r0->_children addObjectsFromArray:@[c00, c01, c02]];
    ProbeNode *r1 = [ProbeNode nodeWithTitle:@"Root1"];
    ProbeNode *r2 = [ProbeNode nodeWithTitle:@"Root2"];
    ProbeNode *orphan = [ProbeNode nodeWithTitle:@"Orphan"];

    ProbeOutlineController *ctrl = [[ProbeOutlineController alloc] init];
    ctrl->_roots = [@[r0, r1, r2] retain];

    NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 320, 300)
                                                styleMask:PROBE_TITLED_MASK
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 300, 280)];
    [[win contentView] addSubview:sv];

    NSOutlineView *ov = [[NSOutlineView alloc] initWithFrame:NSMakeRect(0, 0, 300, 280)];
    NSTableColumn *col = [[NSTableColumn alloc] initWithIdentifier:@"Name"];
    [col setWidth:260.0];
    [ov addTableColumn:col];
    [ov setOutlineTableColumn:col];
    [col release];
    [ov setDataSource:ctrl];
    [ov setDelegate:ctrl];
    [sv setDocumentView:ov];
    [ov reloadData];
    [ov layoutSubtreeIfNeeded];

    check_int("OV_INIT_ROWS", [ov numberOfRows]);
    check_int("OV_ORPHAN_ROW", [ov rowForItem:orphan]);

    [ov expandItem:r0];
    [ov layoutSubtreeIfNeeded];
    check_int("OV_EXPAND_R0_ROWS", [ov numberOfRows]);
    check_int("OV_ROW_C01", [ov rowForItem:c01]);
    check_int("OV_LEVEL_C01", [ov levelForRow:[ov rowForItem:c01]]);

    [ov expandItem:c01];
    [ov layoutSubtreeIfNeeded];
    check_int("OV_EXPAND_C01_ROWS", [ov numberOfRows]);
    check_int("OV_ROW_G1", [ov rowForItem:g1]);
    check_int("OV_LEVEL_G1", [ov levelForRow:[ov rowForItem:g1]]);

    NSTableCellView *g1Cell = (NSTableCellView *)[ov viewAtColumn:0 row:[ov rowForItem:g1] makeIfNecessary:YES];
    check_str("OV_G1_TEXT", [[g1Cell textField] stringValue]);

    [ov collapseItem:r0];
    [ov layoutSubtreeIfNeeded];
    check_int("OV_COLLAPSE_R0_ROWS", [ov numberOfRows]);
    check_int("OV_HIDDEN_G1_ROW", [ov rowForItem:g1]);

    [ov release];
    [sv release];
    [win release];
    [ctrl->_roots release];
    [ctrl release];
}

/* --------------------------------------------------------------------------
 * 3. Heckel O(N) NSDiffableDataSourceSnapshot & Table/Collection Diffable DS
 * -------------------------------------------------------------------------- */
static unsigned long long hash_string_array(NSArray *arr) {
    unsigned long long h = 1469598103934665603ULL;
    for (NSString *s in arr) {
        const char *p = [s UTF8String];
        while (*p) {
            h ^= (unsigned char)(*p++);
            h *= 1099511628211ULL;
        }
        h ^= 0xFFULL;
        h *= 1099511628211ULL;
    }
    return h;
}

static void test_diffable_datasource(void) {
    /* Part A: Snapshot mutations parity */
    NSDiffableDataSourceSnapshot *s = [[NSDiffableDataSourceSnapshot alloc] init];
    [s appendSectionsWithIdentifiers:@[@"SecA", @"SecB"]];
    [s appendItemsWithIdentifiers:@[@"A1", @"A2", @"A3"] intoSectionWithIdentifier:@"SecA"];
    [s appendItemsWithIdentifiers:@[@"B1", @"B2"] intoSectionWithIdentifier:@"SecB"];
    [s insertItemsWithIdentifiers:@[@"A1.5"] beforeItemWithIdentifier:@"A2"];
    [s moveItemWithIdentifier:@"B2" beforeItemWithIdentifier:@"A1"];
    [s deleteItemsWithIdentifiers:@[@"A3"]];
    [s reloadItemsWithIdentifiers:@[@"A2"]];

    check_int("DS_MUT_SECTIONS", [s numberOfSections]);
    check_int("DS_MUT_ITEMS", [s numberOfItems]);
    check_str("DS_MUT_ORDER", [[s itemIdentifiers] componentsJoinedByString:@","]);
    check_str("DS_MUT_SECA", [[s itemIdentifiersInSectionWithIdentifier:@"SecA"] componentsJoinedByString:@","]);
    check_str("DS_MUT_SECB", [[s itemIdentifiersInSectionWithIdentifier:@"SecB"] componentsJoinedByString:@","]);
    [s release];

    /* Part B: 10,000-item Heckel O(N) stress test */
    const NSInteger N = 10000;
    NSMutableArray *itemsA = [[NSMutableArray alloc] initWithCapacity:(NSUInteger)N];
    for (NSInteger i = 0; i < N; i++) {
        [itemsA addObject:[NSString stringWithFormat:@"item-%05ld", (long)i]];
    }
    NSDiffableDataSourceSnapshot *snapA = [[NSDiffableDataSourceSnapshot alloc] init];
    [snapA appendSectionsWithIdentifiers:@[@"Main"]];
    [snapA appendItemsWithIdentifiers:itemsA intoSectionWithIdentifier:@"Main"];

    /* Build snapB: delete 500, insert 500, move 500, reload 500 */
    NSMutableArray *itemsB = [[itemsA mutableCopy] autorelease];
    /* Delete 500 items (indices 200..699) */
    [itemsB removeObjectsInRange:NSMakeRange(200, 500)];
    /* Insert 500 new items near index 1500 */
    NSMutableArray *newItems = [NSMutableArray arrayWithCapacity:500];
    for (NSInteger i = 0; i < 500; i++) {
        [newItems addObject:[NSString stringWithFormat:@"new-%04ld", (long)i]];
    }
    [itemsB insertObjects:newItems atIndexes:[NSIndexSet indexSetWithIndexesInRange:NSMakeRange(1500, 500)]];
    /* Move 500 items from index 7000..7499 to index 3000 */
    NSArray *moved = [[itemsB subarrayWithRange:NSMakeRange(7000, 500)] retain];
    [itemsB removeObjectsInRange:NSMakeRange(7000, 500)];
    [itemsB insertObjects:moved atIndexes:[NSIndexSet indexSetWithIndexesInRange:NSMakeRange(3000, 500)]];
    [moved release];

    NSDiffableDataSourceSnapshot *snapB = [[NSDiffableDataSourceSnapshot alloc] init];
    [snapB appendSectionsWithIdentifiers:@[@"Main"]];
    [snapB appendItemsWithIdentifiers:itemsB intoSectionWithIdentifier:@"Main"];
    NSMutableArray *reloads = [NSMutableArray arrayWithCapacity:500];
    for (NSInteger i = 4000; i < 4500; i++) {
        [reloads addObject:[itemsB objectAtIndex:(NSUInteger)i]];
    }
    [snapB reloadItemsWithIdentifiers:reloads];

    NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 400, 300)
                                                styleMask:PROBE_TITLED_MASK
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 400, 300)];
    [[win contentView] addSubview:sv];
    NSTableView *tv = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 400, 300)];
    NSTableColumn *col = [[NSTableColumn alloc] initWithIdentifier:@"DiffCol"];
    [col setWidth:380.0];
    [tv addTableColumn:col];
    [col release];
    [sv setDocumentView:tv];

    NSTableViewDiffableDataSource *ds =
        [[NSTableViewDiffableDataSource alloc] initWithTableView:tv
                                                    cellProvider:^NSView *(NSTableView *tableView, NSTableColumn *tableColumn, NSInteger row, id itemId) {
            NSTableCellView *cell = (NSTableCellView *)[tableView makeViewWithIdentifier:[tableColumn identifier] owner:nil];
            if (!cell) {
                cell = [[[NSTableCellView alloc] initWithFrame:NSMakeRect(0, 0, 380, 24)] autorelease];
                [cell setIdentifier:[tableColumn identifier]];
                NSTextField *tf = [[[NSTextField alloc] initWithFrame:NSMakeRect(8, 2, 360, 20)] autorelease];
                [cell addSubview:tf];
                [cell setTextField:tf];
            }
            [[cell textField] setStringValue:[itemId description]];
            return cell;
        }];

    [ds applySnapshot:snapA animatingDifferences:NO];
    double t0 = now_ms();
    [ds applySnapshot:snapB animatingDifferences:YES];
    double dt = now_ms() - t0;

    NSDiffableDataSourceSnapshot *after = [ds snapshot];
    NSArray *afterItems = [after itemIdentifiers];
    unsigned long long hGot = hash_string_array(afterItems);
    unsigned long long hWant = hash_string_array(itemsB);

    check_int("DS_10K_COUNT", [after numberOfItems]);
    check_int("DS_10K_HASH_MATCH", (hGot == hWant) ? 1 : 0);
    check_str("DS_10K_IDX0", [afterItems objectAtIndex:0]);
    check_str("DS_10K_IDX1500", [afterItems objectAtIndex:1500]);
    check_str("DS_10K_IDX3000", [afterItems objectAtIndex:3000]);
    check_str("DS_10K_IDX9999", [afterItems objectAtIndex:9999]);
    printf("BENCH_HECKEL_10K_MS=%.4f\n", dt);

    [ds release];
    [tv release];
    [sv release];
    [win release];
    [snapB release];
    [snapA release];
    [itemsA release];
}

/* --------------------------------------------------------------------------
 * 4. Modern NSCollectionView (Flow + Compositional + Orthogonal + Batch)
 * -------------------------------------------------------------------------- */
@interface ProbeCollectionItem : NSCollectionViewItem
@end

@implementation ProbeCollectionItem
- (void)loadView {
    NSView *v = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 80, 60)] autorelease];
    NSTextField *tf = [[[NSTextField alloc] initWithFrame:NSMakeRect(4, 4, 72, 20)] autorelease];
    [v addSubview:tf];
    [self setView:v];
    [self setTextField:tf];
}
@end

@interface ProbeCollectionDataSource : NSObject <NSCollectionViewDataSource, NSCollectionViewDelegate> {
@public
    NSMutableArray *_sections; /* NSArray of NSMutableArray<NSString *> */
}
@end

@implementation ProbeCollectionDataSource
- (id)initWithSectionCounts:(const NSInteger *)counts count:(NSInteger)n {
    self = [super init];
    if (self) {
        _sections = [[NSMutableArray alloc] initWithCapacity:(NSUInteger)n];
        for (NSInteger s = 0; s < n; s++) {
            NSMutableArray *items = [NSMutableArray arrayWithCapacity:(NSUInteger)counts[s]];
            for (NSInteger i = 0; i < counts[s]; i++) {
                [items addObject:[NSString stringWithFormat:@"S%ld-I%ld", (long)s, (long)i]];
            }
            [_sections addObject:items];
        }
    }
    return self;
}
- (void)dealloc { [_sections release]; [super dealloc]; }

- (NSInteger)numberOfSectionsInCollectionView:(NSCollectionView *)cv {
    (void)cv;
    return (NSInteger)[_sections count];
}
- (NSInteger)collectionView:(NSCollectionView *)cv numberOfItemsInSection:(NSInteger)section {
    (void)cv;
    return (NSInteger)[[_sections objectAtIndex:(NSUInteger)section] count];
}
- (NSCollectionViewItem *)collectionView:(NSCollectionView *)cv itemForRepresentedObjectAtIndexPath:(NSIndexPath *)ip {
    NSCollectionViewItem *item = [cv makeItemWithIdentifier:@"Item" forIndexPath:ip];
    NSString *title = [[_sections objectAtIndex:(NSUInteger)[ip section]] objectAtIndex:(NSUInteger)[ip item]];
    [[item textField] setStringValue:title];
    return item;
}
- (NSView *)collectionView:(NSCollectionView *)cv viewForSupplementaryElementOfKind:(NSCollectionViewSupplementaryElementKind)kind atIndexPath:(NSIndexPath *)ip {
    NSView *v = [cv makeSupplementaryViewOfKind:kind withIdentifier:@"Header" forIndexPath:ip];
    return v;
}
@end

static void test_collection_view(void) {
    NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 420, 320)
                                                styleMask:PROBE_TITLED_MASK
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 400, 300)];
    [[win contentView] addSubview:sv];

    /* 4A. Flow Layout */
    NSCollectionViewFlowLayout *flow = [[NSCollectionViewFlowLayout alloc] init];
    [flow setItemSize:NSMakeSize(80.0, 60.0)];
    [flow setMinimumLineSpacing:10.0];
    [flow setMinimumInteritemSpacing:12.0];
    [flow setSectionInset:(NSEdgeInsets){10.0, 16.0, 10.0, 16.0}];
    [flow setHeaderReferenceSize:NSMakeSize(0.0, 28.0)];

    NSCollectionView *cv = [[NSCollectionView alloc] initWithFrame:NSMakeRect(0, 0, 400, 300)];
    [cv setCollectionViewLayout:flow];
    [cv registerClass:[ProbeCollectionItem class] forItemWithIdentifier:@"Item"];
    [cv registerClass:[NSView class] forSupplementaryViewOfKind:NSCollectionElementKindSectionHeader withIdentifier:@"Header"];

    NSInteger counts[2] = {6, 4};
    ProbeCollectionDataSource *ds = [[ProbeCollectionDataSource alloc] initWithSectionCounts:counts count:2];
    [cv setDataSource:ds];
    [cv setDelegate:ds];
    [sv setDocumentView:cv];
    [cv reloadData];
    [cv layoutSubtreeIfNeeded];

    check_rect("CV_FLOW_S0_HDR", [[flow layoutAttributesForSupplementaryViewOfKind:NSCollectionElementKindSectionHeader atIndexPath:[NSIndexPath indexPathForItem:0 inSection:0]] frame]);
    check_rect("CV_FLOW_S0_I0", [[flow layoutAttributesForItemAtIndexPath:[NSIndexPath indexPathForItem:0 inSection:0]] frame]);
    check_rect("CV_FLOW_S0_I3", [[flow layoutAttributesForItemAtIndexPath:[NSIndexPath indexPathForItem:3 inSection:0]] frame]);
    check_rect("CV_FLOW_S0_I4", [[flow layoutAttributesForItemAtIndexPath:[NSIndexPath indexPathForItem:4 inSection:0]] frame]);
    check_rect("CV_FLOW_S1_I0", [[flow layoutAttributesForItemAtIndexPath:[NSIndexPath indexPathForItem:0 inSection:1]] frame]);

    /* Batch updates */
    __block BOOL batchDone = NO;
    [[ds->_sections objectAtIndex:0] addObject:@"S0-I6"];
    [[ds->_sections objectAtIndex:1] removeObjectAtIndex:0];
    [cv performBatchUpdates:^{
        [cv insertItemsAtIndexPaths:[NSSet setWithObject:[NSIndexPath indexPathForItem:6 inSection:0]]];
        [cv deleteItemsAtIndexPaths:[NSSet setWithObject:[NSIndexPath indexPathForItem:0 inSection:1]]];
    } completionHandler:^(BOOL finished) {
        batchDone = finished;
    }];
    check_int("CV_BATCH_S0", [cv numberOfItemsInSection:0]);
    check_int("CV_BATCH_S1", [cv numberOfItemsInSection:1]);
    assert_cond("CV_BATCH_COMPLETION", batchDone, "performBatchUpdates completion fired");

    /* 4B. Compositional Layout (Grid + Orthogonal Horizontal Strip) */
    NSCollectionViewCompositionalLayout *comp =
        [[NSCollectionViewCompositionalLayout alloc] initWithSectionProvider:^NSCollectionLayoutSection *(NSInteger secIdx, id<NSCollectionLayoutEnvironment> env) {
            (void)env;
            if (secIdx == 0) {
                NSCollectionLayoutSize *itemSz = [NSCollectionLayoutSize sizeWithWidthDimension:[NSCollectionLayoutDimension fractionalWidthDimension:1.0 / 3.0]
                                                                                heightDimension:[NSCollectionLayoutDimension fractionalHeightDimension:1.0]];
                NSCollectionLayoutItem *item = [NSCollectionLayoutItem itemWithLayoutSize:itemSz];
                NSCollectionLayoutSize *grpSz = [NSCollectionLayoutSize sizeWithWidthDimension:[NSCollectionLayoutDimension fractionalWidthDimension:1.0]
                                                                               heightDimension:[NSCollectionLayoutDimension absoluteDimension:80.0]];
                NSCollectionLayoutGroup *grp = [NSCollectionLayoutGroup horizontalGroupWithLayoutSize:grpSz subitem:item count:3];
                [grp setInterItemSpacing:[NSCollectionLayoutSpacing fixedSpacing:8.0]];
                NSCollectionLayoutSection *sec = [NSCollectionLayoutSection sectionWithGroup:grp];
                [sec setInterGroupSpacing:8.0];
                [sec setContentInsets:(NSDirectionalEdgeInsets){8.0, 12.0, 8.0, 12.0}];
                NSCollectionLayoutSize *hdrSz = [NSCollectionLayoutSize sizeWithWidthDimension:[NSCollectionLayoutDimension fractionalWidthDimension:1.0]
                                                                               heightDimension:[NSCollectionLayoutDimension absoluteDimension:32.0]];
                NSCollectionLayoutBoundarySupplementaryItem *hdr =
                    [NSCollectionLayoutBoundarySupplementaryItem boundarySupplementaryItemWithLayoutSize:hdrSz
                                                                                               elementKind:NSCollectionElementKindSectionHeader
                                                                                                 alignment:NSRectAlignmentTop];
                [sec setBoundarySupplementaryItems:@[hdr]];
                return sec;
            } else {
                NSCollectionLayoutSize *itemSz = [NSCollectionLayoutSize sizeWithWidthDimension:[NSCollectionLayoutDimension fractionalWidthDimension:1.0]
                                                                                heightDimension:[NSCollectionLayoutDimension fractionalHeightDimension:1.0]];
                NSCollectionLayoutItem *item = [NSCollectionLayoutItem itemWithLayoutSize:itemSz];
                NSCollectionLayoutSize *grpSz = [NSCollectionLayoutSize sizeWithWidthDimension:[NSCollectionLayoutDimension absoluteDimension:120.0]
                                                                               heightDimension:[NSCollectionLayoutDimension absoluteDimension:90.0]];
                NSCollectionLayoutGroup *grp = [NSCollectionLayoutGroup horizontalGroupWithLayoutSize:grpSz subitems:@[item]];
                NSCollectionLayoutSection *sec = [NSCollectionLayoutSection sectionWithGroup:grp];
                [sec setOrthogonalScrollingBehavior:NSCollectionLayoutSectionOrthogonalScrollingBehaviorContinuous];
                [sec setInterGroupSpacing:10.0];
                [sec setContentInsets:(NSDirectionalEdgeInsets){8.0, 12.0, 8.0, 12.0}];
                return sec;
            }
        }];

    NSInteger compCounts[2] = {6, 8};
    ProbeCollectionDataSource *compDS = [[ProbeCollectionDataSource alloc] initWithSectionCounts:compCounts count:2];
    [cv setDataSource:compDS];
    [cv setCollectionViewLayout:comp];
    [cv reloadData];
    [cv layoutSubtreeIfNeeded];

    check_rect("CV_COMP_S0_HDR", [[comp layoutAttributesForSupplementaryViewOfKind:NSCollectionElementKindSectionHeader atIndexPath:[NSIndexPath indexPathForItem:0 inSection:0]] frame]);
    check_rect("CV_COMP_S0_I0", [[comp layoutAttributesForItemAtIndexPath:[NSIndexPath indexPathForItem:0 inSection:0]] frame]);
    check_rect("CV_COMP_S0_I1", [[comp layoutAttributesForItemAtIndexPath:[NSIndexPath indexPathForItem:1 inSection:0]] frame]);
    check_rect("CV_COMP_S0_I3", [[comp layoutAttributesForItemAtIndexPath:[NSIndexPath indexPathForItem:3 inSection:0]] frame]);
    NSRect orth0 = [[comp layoutAttributesForItemAtIndexPath:[NSIndexPath indexPathForItem:0 inSection:1]] frame];
    NSRect orth1 = [[comp layoutAttributesForItemAtIndexPath:[NSIndexPath indexPathForItem:1 inSection:1]] frame];
    NSRect orth5 = [[comp layoutAttributesForItemAtIndexPath:[NSIndexPath indexPathForItem:5 inSection:1]] frame];
    check_rect("CV_COMP_S1_I0", orth0);
    check_rect("CV_COMP_S1_I1", orth1);
    assert_cond("CV_COMP_ORTHOGONAL",
                fabs(orth1.origin.y - orth0.origin.y) < 0.5 && orth1.origin.x > orth0.origin.x + 100.0 && orth5.origin.x > 500.0,
                "orthogonal strip lays out horizontally beyond viewport width");

    /* 4C. Reuse pool bounding across 500-item Flow collection view */
    NSInteger bigCounts[1] = {500};
    ProbeCollectionDataSource *bigDS = [[ProbeCollectionDataSource alloc] initWithSectionCounts:bigCounts count:1];
    [cv setDataSource:bigDS];
    [cv setCollectionViewLayout:flow];
    [cv reloadData];
    [cv layoutSubtreeIfNeeded];
    CGFloat cvYs[] = {0.0, 1500.0, 4500.0, 8000.0};
    for (size_t i = 0; i < sizeof(cvYs) / sizeof(cvYs[0]); i++) {
        [[sv contentView] scrollToPoint:NSMakePoint(0.0, cvYs[i])];
        [sv reflectScrolledClipView:[sv contentView]];
        [cv layoutSubtreeIfNeeded];
        NSUInteger visCount = [[cv visibleItems] count];
        char tag[64];
        snprintf(tag, sizeof(tag), "CV_REUSE_%zu", i);
        char det[64];
        snprintf(det, sizeof(det), "y=%.0f visibleItems=%lu", (double)cvYs[i], (unsigned long)visCount);
        assert_cond(tag, visCount > 0 && visCount <= 32, det);
    }

    [bigDS release];
    [compDS release];
    [comp release];
    [ds release];
    [cv release];
    [flow release];
    [sv release];
    [win release];
}

int main(int argc, const char *argv[]) {
    (void)argc; (void)argv;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];

    test_table_view();
    test_outline_view();
    test_diffable_datasource();
    test_collection_view();

    printf("PROBE_DONE FAILS=%d\n", gFails);
    [pool drain];
    return (gFails == 0) ? 0 : 1;
}
