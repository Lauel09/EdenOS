/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import "DUInfoWindowController.h"
#import "DUDiskModel.h"
#import "DULayoutMetrics.h"

static NSString *const kDUInfoKeyColumnID = @"DUInfoKey";
static NSString *const kDUInfoValueColumnID = @"DUInfoValue";

@interface DUInfoWindowController () {
    NSTableView *_tableView;
    NSArray<NSDictionary<NSString *, NSString *> *> *_rows;
}
@end

@implementation DUInfoWindowController

- (instancetype)init {
    NSRect frame = NSMakeRect(0.0, 0.0, kDUInfoPanelWidth, kDUInfoPanelHeight);
    NSWindowStyleMask mask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                             NSWindowStyleMaskResizable | NSWindowStyleMaskUtilityWindow;
    NSPanel *panel = [[NSPanel alloc] initWithContentRect:frame
                                                styleMask:mask
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    [panel setTitle:@"Info"];
    [panel setMinSize:NSMakeSize(kDUInfoPanelMinWidth, kDUInfoPanelMinHeight)];
    [panel setReleasedWhenClosed:NO];
    [panel center];

    self = [super initWithWindow:panel];
    if (self != nil) {
        _rows = @[];
        [self buildUI];
    }
    return self;
}

- (void)buildUI {
    NSView *content = [[self window] contentView];
    NSRect bounds = [content bounds];

    NSScrollView *scrollView = [[NSScrollView alloc] initWithFrame:bounds];
    [scrollView setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
    [scrollView setHasVerticalScroller:YES];
    [scrollView setHasHorizontalScroller:NO];
    [scrollView setBorderType:NSNoBorder];
    [scrollView setDrawsBackground:YES];
    [scrollView setBackgroundColor:[NSColor controlBackgroundColor]];

    _tableView = [[NSTableView alloc] initWithFrame:bounds];
    [_tableView setDataSource:self];
    [_tableView setDelegate:self];
    [_tableView setHeaderView:nil];
    [_tableView setUsesAlternatingRowBackgroundColors:YES];
    [_tableView setRowHeight:kDUInfoPanelRowHeight];
    [_tableView setAllowsMultipleSelection:NO];
    [_tableView setAllowsEmptySelection:YES];

    NSTableColumn *keyCol = [[NSTableColumn alloc] initWithIdentifier:kDUInfoKeyColumnID];
    [keyCol setWidth:kDUInfoPanelKeyColumnWidth];
    [keyCol setMinWidth:kDUInfoPanelKeyColumnMinWidth];
    [keyCol setMaxWidth:kDUInfoPanelKeyColumnMaxWidth];
    [keyCol setEditable:NO];
    [_tableView addTableColumn:keyCol];

    NSTableColumn *valCol = [[NSTableColumn alloc] initWithIdentifier:kDUInfoValueColumnID];
    [valCol setWidth:bounds.size.width - kDUInfoPanelKeyColumnWidth - kDUInfoPanelPadding];
    [valCol setMinWidth:kDUInfoPanelValColumnMinWidth];
    [valCol setEditable:NO];
    [_tableView addTableColumn:valCol];

    [scrollView setDocumentView:_tableView];
    [content addSubview:scrollView];
}

- (void)updateWithDiskItem:(DUDiskItem *)item {
    if (item != nil) {
        NSString *title = [NSString stringWithFormat:@"%@ Info", item.displayName];
        [[self window] setTitle:title];
        _rows = [item infoPropertyRows];
    } else {
        [[self window] setTitle:@"Info"];
        _rows = @[];
    }
    [_tableView reloadData];
}

#pragma mark - NSTableViewDataSource / Delegate

- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView {
    (void)tableView;
    return (NSInteger)[_rows count];
}

- (id)tableView:(NSTableView *)tableView
    objectValueForTableColumn:(NSTableColumn *)tableColumn
                          row:(NSInteger)row {
    (void)tableView;
    if (row < 0 || row >= (NSInteger)[_rows count]) {
        return @"";
    }
    NSDictionary<NSString *, NSString *> *entry = _rows[(NSUInteger)row];
    if ([[tableColumn identifier] isEqualToString:kDUInfoKeyColumnID]) {
        return entry[@"key"] ?: @"";
    }
    return entry[@"value"] ?: @"";
}

- (void)tableView:(NSTableView *)tableView
    willDisplayCell:(id)cell
     forTableColumn:(NSTableColumn *)tableColumn
                row:(NSInteger)row {
    (void)tableView;
    (void)row;
    if (![cell isKindOfClass:[NSTextFieldCell class]]) {
        return;
    }
    NSTextFieldCell *tfCell = (NSTextFieldCell *)cell;
    [tfCell setFont:[NSFont systemFontOfSize:kDUInfoPanelFontSize]];
    if ([[tableColumn identifier] isEqualToString:kDUInfoKeyColumnID]) {
        [tfCell setTextColor:[NSColor secondaryLabelColor]];
        [tfCell setAlignment:NSTextAlignmentRight];
    } else {
        [tfCell setTextColor:[NSColor labelColor]];
        [tfCell setAlignment:NSTextAlignmentLeft];
    }
}

- (BOOL)tableView:(NSTableView *)tableView shouldSelectRow:(NSInteger)row {
    (void)tableView;
    (void)row;
    return NO;
}

@end
