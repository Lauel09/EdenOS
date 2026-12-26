/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import "DUMainWindowController.h"
#import "DUIconFactory.h"
#import "DUInfoWindowController.h"
#import "DULayoutMetrics.h"
#import "DUUsageBarView.h"

static NSString *const kDUToolbarID = @"org.edenos.DiskUtility.MainToolbar";
static NSString *const kDUToolbarItemViewMode = @"DUViewMode";
static NSString *const kDUToolbarItemSidebar = @"DUSidebar";
static NSString *const kDUToolbarItemAddVolume = @"DUAddVolume";
static NSString *const kDUToolbarItemRemoveVolume = @"DURemoveVolume";
static NSString *const kDUToolbarItemFirstAid = @"DUFirstAid";
static NSString *const kDUToolbarItemPartition = @"DUPartition";
static NSString *const kDUToolbarItemErase = @"DUErase";
static NSString *const kDUToolbarItemRestore = @"DURestore";
static NSString *const kDUToolbarItemUnmount = @"DUUnmount";
static NSString *const kDUToolbarItemInfo = @"DUInfo";

static NSString *const kDUSidebarColumnID = @"DUSidebarColumn";
static const NSUInteger kDUMetadataRowsPerColumn = 6;
static const NSUInteger kDUMetadataFieldCount = 12;

static NSTextField *DUMakeLabel(NSString *text, CGFloat fontSize, BOOL bold, NSColor *color) {
    NSTextField *field = [[NSTextField alloc] initWithFrame:NSZeroRect];
    [field setStringValue:text ?: @""];
    [field setEditable:NO];
    [field setSelectable:NO];
    [field setBezeled:NO];
    [field setBordered:NO];
    [field setDrawsBackground:NO];
    [field
        setFont:bold ? [NSFont boldSystemFontOfSize:fontSize] : [NSFont systemFontOfSize:fontSize]];
    [field setTextColor:color ?: [NSColor labelColor]];
    return field;
}

static NSBox *DUMakeHorizontalDivider(void) {
    NSBox *box = [[NSBox alloc] initWithFrame:NSZeroRect];
    [box setBoxType:NSBoxSeparator];
    return box;
}

static DUIconKind DUIconKindForDiskItem(DUDiskItem *item) {
    if (item == nil) {
        return DUIconKindInternalDrive;
    }
    if (item.isDiskImage) {
        return DUIconKindDiskImage;
    }
    if (!item.isWhole) {
        return DUIconKindVolume;
    }
    if (!item.isInternal || item.isRemovable || item.isEjectable) {
        return DUIconKindExternalDrive;
    }
    return DUIconKindInternalDrive;
}

/* Flipped container so all detail layout coordinates stay top-down */
@interface DUFlippedView : NSView
@property (nonatomic, copy) void (^layoutHandler)(NSSize size);
@end

@implementation DUFlippedView

- (BOOL)isFlipped {
    return YES;
}

- (void)resizeSubviewsWithOldSize:(NSSize)oldSize {
    [super resizeSubviewsWithOldSize:oldSize];
    if (_layoutHandler != nil) {
        _layoutHandler([self bounds].size);
    }
}

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    if (_layoutHandler != nil) {
        _layoutHandler([self bounds].size);
    }
}

@end

/* Sidebar row cell carrying a BSD name for its optional inline eject button */
@interface DUSidebarRowCellView : NSTableCellView {
    NSImageView *_iconView;
    NSTextField *_titleField;
    NSButton *_ejectButton;
}
@property (nonatomic, copy) NSString *bsdName;
- (instancetype)initWithFrame:(NSRect)frame
                        title:(NSString *)title
                         icon:(NSImage *)icon
                       dimmed:(BOOL)dimmed
                 showEjectBtn:(BOOL)showEject
                       target:(id)target
                  ejectAction:(SEL)ejectAction
                      bsdName:(NSString *)bsdName;
@end

@implementation DUSidebarRowCellView

- (BOOL)isFlipped {
    return YES;
}

- (instancetype)initWithFrame:(NSRect)frame
                        title:(NSString *)title
                         icon:(NSImage *)icon
                       dimmed:(BOOL)dimmed
                 showEjectBtn:(BOOL)showEject
                       target:(id)target
                  ejectAction:(SEL)ejectAction
                      bsdName:(NSString *)bsdName {
    self = [super initWithFrame:frame];
    if (self != nil) {
        _bsdName = [bsdName copy];
        [self setAutoresizingMask:NSViewWidthSizable];

        _iconView = [[NSImageView alloc] initWithFrame:NSZeroRect];
        [_iconView setImage:icon];
        [_iconView setImageScaling:NSImageScaleProportionallyUpOrDown];
        [self addSubview:_iconView];
        [self setImageView:_iconView];

        NSColor *textColor = dimmed ? [NSColor secondaryLabelColor] : [NSColor labelColor];
        _titleField = DUMakeLabel(title ?: @"", kDUSidebarItemFontSize, NO, textColor);
        [[_titleField cell] setLineBreakMode:NSLineBreakByTruncatingTail];
        [self addSubview:_titleField];
        [self setTextField:_titleField];

        if (showEject) {
            _ejectButton = [[NSButton alloc] initWithFrame:NSZeroRect];
            [_ejectButton setButtonType:NSButtonTypeMomentaryChange];
            [_ejectButton setBordered:NO];
            [_ejectButton setTitle:@""];
            [_ejectButton setImage:[DUIconFactory iconForKind:DUIconKindInlineEject
                                                         size:kDUSidebarEjectButtonSize]];
            [_ejectButton setToolTip:@"Eject"];
            [_ejectButton setTarget:target];
            [_ejectButton setAction:ejectAction];
            [self addSubview:_ejectButton];
        }

        [self layoutControls];
    }
    return self;
}

- (void)layoutControls {
    NSRect b = [self bounds];
    CGFloat x = kDUSidebarCellHorizontalPad;
    CGFloat iconY = (b.size.height - kDUSidebarIconSize) * 0.5;
    [_iconView setFrame:NSMakeRect(x, iconY, kDUSidebarIconSize, kDUSidebarIconSize)];

    CGFloat rightEdge = b.size.width - kDUSidebarCellHorizontalPad;
    if (_ejectButton != nil) {
        CGFloat ejectY = (b.size.height - kDUSidebarEjectButtonSize) * 0.5;
        CGFloat ejectX = rightEdge - kDUSidebarEjectButtonSize;
        [_ejectButton setFrame:NSMakeRect(ejectX, ejectY, kDUSidebarEjectButtonSize,
                                          kDUSidebarEjectButtonSize)];
        rightEdge = ejectX - kDUSidebarIconTextGap;
    }

    CGFloat textX = x + kDUSidebarIconSize + kDUSidebarIconTextGap;
    CGFloat textW = rightEdge - textX;
    if (textW < 0.0) {
        textW = 0.0;
    }
    CGFloat textH = kDUSidebarItemFontSize + kDUSidebarTextVerticalPad;
    CGFloat textY = (b.size.height - textH) * 0.5;
    [_titleField setFrame:NSMakeRect(textX, textY, textW, textH)];
}

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    [self layoutControls];
}

- (void)layout {
    [self layoutControls];
}

- (void)resizeSubviewsWithOldSize:(NSSize)oldSize {
    (void)oldSize;
    [self layoutControls];
}

@end

@interface DUMainWindowController () {
    DUDiskManager *_diskManager;
    DUInfoWindowController *_infoController;

    NSToolbar *_toolbar;
    NSPopUpButton *_viewModePopup;
    NSToolbarItem *_unmountToolbarItem;
    NSToolbarItem *_infoToolbarItem;

    NSSplitView *_splitView;
    NSScrollView *_sidebarScrollView;
    NSOutlineView *_outlineView;
    CGFloat _lastSidebarWidth;
    BOOL _isSidebarHidden;

    DUFlippedView *_detailView;
    NSTextField *_emptyStateLabel;

    NSImageView *_heroIconView;
    NSTextField *_titleLabel;
    NSTextField *_subtitleLabel;
    NSBox *_headerDivider;
    DUUsageBarView *_usageBarView;
    NSBox *_usageDivider;
    NSMutableArray<NSTextField *> *_metaLabels;
    NSMutableArray<NSTextField *> *_metaValues;
    NSTextField *_statusLabel;

    NSString *_selectedBSDName;
    BOOL _operationInProgress;
    BOOL _suppressSelectionEvents;
}
@end

@implementation DUMainWindowController

- (instancetype)initWithDiskManager:(DUDiskManager *)diskManager {
    NSRect frame = NSMakeRect(0.0, 0.0, kDUMainWindowDefaultWidth, kDUMainWindowDefaultHeight);
    NSWindowStyleMask mask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                             NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
    NSWindow *window = [[NSWindow alloc] initWithContentRect:frame
                                                   styleMask:mask
                                                     backing:NSBackingStoreBuffered
                                                       defer:NO];
    [window setTitle:@"Disk Utility"];
    [window setMinSize:NSMakeSize(kDUMainWindowMinWidth, kDUMainWindowMinHeight)];
    [window center];

    self = [super initWithWindow:window];
    if (self != nil) {
        _diskManager = diskManager;
        [_diskManager setDelegate:self];
        _lastSidebarWidth = kDUSidebarDefaultWidth;
        _metaLabels = [NSMutableArray arrayWithCapacity:kDUMetadataFieldCount];
        _metaValues = [NSMutableArray arrayWithCapacity:kDUMetadataFieldCount];

        [window setDelegate:self];
        [self setupToolbar];
        [self setupSplitView];
        [self updateDetailForItem:nil];
        [self updateToolbarState];
    }
    return self;
}

- (DUDiskManager *)diskManager {
    return _diskManager;
}

- (BOOL)isSidebarHidden {
    return _isSidebarHidden;
}

- (DUDiskItem *)selectedItem {
    if (_selectedBSDName == nil) {
        return nil;
    }
    return [_diskManager itemWithBSDName:_selectedBSDName];
}

#pragma mark - Toolbar Setup

- (void)setupToolbar {
    _toolbar = [[NSToolbar alloc] initWithIdentifier:kDUToolbarID];
    [_toolbar setDelegate:self];
    [_toolbar setDisplayMode:NSToolbarDisplayModeIconAndLabel];
    [_toolbar setSizeMode:NSToolbarSizeModeRegular];
    [_toolbar setAllowsUserCustomization:NO];
    [_toolbar setAutosavesConfiguration:NO];
    [[self window] setToolbar:_toolbar];
}

- (NSArray *)toolbarAllowedItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return @[
        kDUToolbarItemViewMode,
        kDUToolbarItemSidebar,
        NSToolbarFlexibleSpaceItemIdentifier,
        kDUToolbarItemAddVolume,
        kDUToolbarItemRemoveVolume,
        kDUToolbarItemFirstAid,
        kDUToolbarItemPartition,
        kDUToolbarItemErase,
        kDUToolbarItemRestore,
        kDUToolbarItemUnmount,
        kDUToolbarItemInfo,
    ];
}

- (NSArray *)toolbarDefaultItemIdentifiers:(NSToolbar *)toolbar {
    return [self toolbarAllowedItemIdentifiers:toolbar];
}

- (NSToolbarItem *)makeDisabledToolbarItemWithID:(NSString *)identifier
                                           label:(NSString *)label
                                        iconKind:(DUIconKind)iconKind
                                         toolTip:(NSString *)toolTip {
    NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:identifier];
    [item setLabel:label];
    [item setPaletteLabel:label];
    [item setImage:[DUIconFactory iconForKind:iconKind size:kDUToolbarIconSize]];
    [item setToolTip:toolTip];
    [item setAutovalidates:NO];
    [item setEnabled:NO];
    return item;
}

- (NSToolbarItem *)toolbar:(NSToolbar *)toolbar
        itemForItemIdentifier:(NSToolbarItemIdentifier)identifier
    willBeInsertedIntoToolbar:(BOOL)flag {
    (void)toolbar;
    (void)flag;

    if ([identifier isEqualToString:kDUToolbarItemViewMode]) {
        NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:identifier];
        [item setLabel:@"View"];
        [item setPaletteLabel:@"View"];
        [item setToolTip:@"Choose which devices appear in the sidebar"];

        _viewModePopup = [[NSPopUpButton alloc]
            initWithFrame:NSMakeRect(0.0, 0.0, kDUToolbarViewPopupWidth, kDUToolbarViewPopupHeight)
                pullsDown:NO];
        [_viewModePopup addItemWithTitle:@"Volumes"];
        [[_viewModePopup lastItem] setTag:DUDiskViewModeOnlyVolumes];
        [_viewModePopup addItemWithTitle:@"All Devices"];
        [[_viewModePopup lastItem] setTag:DUDiskViewModeAllDevices];
        [_viewModePopup selectItemWithTag:_diskManager.viewMode];
        [_viewModePopup setTarget:self];
        [_viewModePopup setAction:@selector(viewModePopupChanged:)];

        [item setView:_viewModePopup];
        [item setMinSize:NSMakeSize(kDUToolbarViewPopupWidth, kDUToolbarViewPopupHeight)];
        [item setMaxSize:NSMakeSize(kDUToolbarViewPopupWidth, kDUToolbarViewPopupHeight)];
        return item;
    }

    if ([identifier isEqualToString:kDUToolbarItemSidebar]) {
        NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:identifier];
        [item setLabel:@"Sidebar"];
        [item setPaletteLabel:@"Sidebar"];
        [item setToolTip:@"Hide or show the sidebar"];
        [item setImage:[DUIconFactory iconForKind:DUIconKindToolbarSidebar
                                             size:kDUToolbarIconSize]];
        [item setTarget:self];
        [item setAction:@selector(toggleSidebar:)];
        [item setAutovalidates:NO];
        [item setEnabled:YES];
        return item;
    }

    if ([identifier isEqualToString:kDUToolbarItemAddVolume]) {
        return [self makeDisabledToolbarItemWithID:identifier
                                             label:@"Volume +"
                                          iconKind:DUIconKindToolbarAddVolume
                                           toolTip:@"Adding APFS volumes is not yet supported"];
    }
    if ([identifier isEqualToString:kDUToolbarItemRemoveVolume]) {
        return [self makeDisabledToolbarItemWithID:identifier
                                             label:@"Volume -"
                                          iconKind:DUIconKindToolbarRemoveVolume
                                           toolTip:@"Removing APFS volumes is not yet supported"];
    }
    if ([identifier isEqualToString:kDUToolbarItemFirstAid]) {
        return [self
            makeDisabledToolbarItemWithID:identifier
                                    label:@"First Aid"
                                 iconKind:DUIconKindToolbarFirstAid
                                  toolTip:@"First Aid is disabled in this read-only milestone"];
    }
    if ([identifier isEqualToString:kDUToolbarItemPartition]) {
        return [self
            makeDisabledToolbarItemWithID:identifier
                                    label:@"Partition"
                                 iconKind:DUIconKindToolbarPartition
                                  toolTip:@"Partitioning is disabled in this read-only milestone"];
    }
    if ([identifier isEqualToString:kDUToolbarItemErase]) {
        return [self
            makeDisabledToolbarItemWithID:identifier
                                    label:@"Erase"
                                 iconKind:DUIconKindToolbarErase
                                  toolTip:@"Erasing disks is disabled in this read-only milestone"];
    }
    if ([identifier isEqualToString:kDUToolbarItemRestore]) {
        return [self
            makeDisabledToolbarItemWithID:identifier
                                    label:@"Restore"
                                 iconKind:DUIconKindToolbarRestore
                                  toolTip:
                                      @"Restoring volumes is disabled in this read-only milestone"];
    }

    if ([identifier isEqualToString:kDUToolbarItemUnmount]) {
        NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:identifier];
        [item setLabel:@"Unmount"];
        [item setPaletteLabel:@"Mount / Unmount"];
        [item setToolTip:@"Mount or unmount the selected volume"];
        [item setImage:[DUIconFactory iconForKind:DUIconKindToolbarUnmount
                                             size:kDUToolbarIconSize]];
        [item setTarget:self];
        [item setAction:@selector(mountOrUnmountSelectedItem:)];
        [item setAutovalidates:NO];
        [item setEnabled:NO];
        _unmountToolbarItem = item;
        return item;
    }

    if ([identifier isEqualToString:kDUToolbarItemInfo]) {
        NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:identifier];
        [item setLabel:@"Info"];
        [item setPaletteLabel:@"Info"];
        [item setToolTip:@"Show detailed information for the selected disk"];
        [item setImage:[DUIconFactory iconForKind:DUIconKindToolbarInfo size:kDUToolbarIconSize]];
        [item setTarget:self];
        [item setAction:@selector(showInfoPanel:)];
        [item setAutovalidates:NO];
        [item setEnabled:NO];
        _infoToolbarItem = item;
        return item;
    }

    return nil;
}

#pragma mark - Split View, Sidebar & Detail Setup

- (void)setupSplitView {
    NSView *content = [[self window] contentView];
    NSRect bounds = [content bounds];

    _splitView = [[NSSplitView alloc] initWithFrame:bounds];
    [_splitView setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
    [_splitView setVertical:YES];
    [_splitView setDividerStyle:NSSplitViewDividerStyleThin];
    [_splitView setDelegate:self];

    /* Left sidebar */
    NSRect sidebarFrame = NSMakeRect(0.0, 0.0, kDUSidebarDefaultWidth, bounds.size.height);
    _sidebarScrollView = [[NSScrollView alloc] initWithFrame:sidebarFrame];
    [_sidebarScrollView setHasVerticalScroller:YES];
    [_sidebarScrollView setHasHorizontalScroller:NO];
    [_sidebarScrollView setBorderType:NSNoBorder];
    [_sidebarScrollView setDrawsBackground:YES];
    [_sidebarScrollView setBackgroundColor:[NSColor underPageBackgroundColor]];

    _outlineView = [[NSOutlineView alloc] initWithFrame:sidebarFrame];
    [_outlineView setDataSource:self];
    [_outlineView setDelegate:self];
    [_outlineView setHeaderView:nil];
    [_outlineView setSelectionHighlightStyle:NSTableViewSelectionHighlightStyleSourceList];
    [_outlineView setIndentationPerLevel:kDUSidebarIndentPerLevel];
    [_outlineView setAutoresizesOutlineColumn:YES];
    [_outlineView setAllowsMultipleSelection:NO];
    [_outlineView setAllowsEmptySelection:NO];
    [_outlineView setBackgroundColor:[NSColor underPageBackgroundColor]];

    NSTableColumn *col = [[NSTableColumn alloc] initWithIdentifier:kDUSidebarColumnID];
    [col setWidth:kDUSidebarDefaultWidth];
    [col setEditable:NO];
    [_outlineView addTableColumn:col];
    [_outlineView setOutlineTableColumn:col];

    [_sidebarScrollView setDocumentView:_outlineView];

    /* Right detail pane */
    NSRect detailFrame =
        NSMakeRect(kDUSidebarDefaultWidth + 1.0, 0.0,
                   bounds.size.width - kDUSidebarDefaultWidth - 1.0, bounds.size.height);
    _detailView = [[DUFlippedView alloc] initWithFrame:detailFrame];
    [_detailView setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];

    __weak DUMainWindowController *weakSelf = self;
    _detailView.layoutHandler = ^(NSSize size) {
        [weakSelf layoutDetailViewsForSize:size];
    };

    [self buildDetailSubviews];

    [_splitView addSubview:_sidebarScrollView];
    [_splitView addSubview:_detailView];
    [content addSubview:_splitView];
    [_splitView setPosition:kDUSidebarDefaultWidth ofDividerAtIndex:0];
}

- (void)buildDetailSubviews {
    _emptyStateLabel =
        DUMakeLabel(@"No Disk Selected", kDUEmptyStateFontSize, NO, [NSColor secondaryLabelColor]);
    [_emptyStateLabel setAlignment:NSTextAlignmentCenter];
    [_detailView addSubview:_emptyStateLabel];

    _heroIconView = [[NSImageView alloc] initWithFrame:NSZeroRect];
    [_heroIconView setImageScaling:NSImageScaleProportionallyUpOrDown];
    [_detailView addSubview:_heroIconView];

    _titleLabel = DUMakeLabel(@"", kDUDetailTitleFontSize, YES, [NSColor labelColor]);
    [[_titleLabel cell] setLineBreakMode:NSLineBreakByTruncatingTail];
    [_detailView addSubview:_titleLabel];

    _subtitleLabel = DUMakeLabel(@"", kDUDetailSubtitleFontSize, NO, [NSColor secondaryLabelColor]);
    [[_subtitleLabel cell] setLineBreakMode:NSLineBreakByTruncatingTail];
    [_detailView addSubview:_subtitleLabel];

    _headerDivider = DUMakeHorizontalDivider();
    [_detailView addSubview:_headerDivider];

    _usageBarView = [[DUUsageBarView alloc] initWithFrame:NSZeroRect];
    [_detailView addSubview:_usageBarView];

    _usageDivider = DUMakeHorizontalDivider();
    [_detailView addSubview:_usageDivider];

    NSArray<NSString *> *fieldTitles = @[
        @"Location",
        @"Capacity",
        @"Available",
        @"Used",
        @"Mount Point",
        @"Device",
        @"File System",
        @"Partition Map",
        @"Connection",
        @"Writable",
        @"Ejectable",
        @"Boot Disk",
    ];

    for (NSUInteger i = 0; i < kDUMetadataFieldCount; i++) {
        NSTextField *keyLabel =
            DUMakeLabel(fieldTitles[i], kDUMetadataFontSize, NO, [NSColor secondaryLabelColor]);
        [keyLabel setAlignment:NSTextAlignmentRight];
        [_detailView addSubview:keyLabel];
        [_metaLabels addObject:keyLabel];

        NSTextField *valLabel = DUMakeLabel(@"—", kDUMetadataFontSize, NO, [NSColor labelColor]);
        [valLabel setSelectable:YES];
        [[valLabel cell] setLineBreakMode:NSLineBreakByTruncatingTail];
        [_detailView addSubview:valLabel];
        [_metaValues addObject:valLabel];
    }

    _statusLabel = DUMakeLabel(@"", kDUSidebarGroupFontSize, NO, [NSColor secondaryLabelColor]);
    [[_statusLabel cell] setLineBreakMode:NSLineBreakByTruncatingTail];
    [_detailView addSubview:_statusLabel];

    [self layoutDetailViewsForSize:[_detailView bounds].size];
}

- (void)layoutDetailViewsForSize:(NSSize)size {
    CGFloat w = size.width;
    CGFloat h = size.height;
    CGFloat contentX = kDUDetailMarginSide;
    CGFloat contentW = w - (kDUDetailMarginSide * 2.0);
    if (contentW < 0.0) {
        contentW = 0.0;
    }

    [_emptyStateLabel setFrame:NSMakeRect(contentX, (h - kDUEmptyStateHeight) * 0.5, contentW,
                                          kDUEmptyStateHeight)];

    CGFloat y = kDUDetailMarginTop;

    /* Hero header */
    [_heroIconView
        setFrame:NSMakeRect(contentX, y + (kDUDetailHeaderHeight - kDUDetailHeroIconSize) * 0.5,
                            kDUDetailHeroIconSize, kDUDetailHeroIconSize)];
    CGFloat textX = contentX + kDUDetailHeroIconSize + kDUDetailHeroTextGap;
    CGFloat textW = contentX + contentW - textX;
    if (textW < 0.0) {
        textW = 0.0;
    }
    CGFloat titleH = kDUDetailTitleFontSize + kDUDetailHeaderTitleExtraH;
    CGFloat subH = kDUDetailSubtitleFontSize + kDUDetailHeaderSubtitleExtraH;
    [_titleLabel setFrame:NSMakeRect(textX, y + kDUDetailHeaderTextTopInset, textW, titleH)];
    [_subtitleLabel
        setFrame:NSMakeRect(textX,
                            y + kDUDetailHeaderTextTopInset + titleH + kDUDetailHeaderTitleSubGap,
                            textW, subH)];

    y += kDUDetailHeaderHeight + kDUDetailSectionGap;

    /* Divider 1 */
    [_headerDivider setFrame:NSMakeRect(contentX, y, contentW, kDUDetailDividerHeight)];
    y += kDUDetailDividerHeight + kDUDetailSectionGap;

    /* Usage bar */
    [_usageBarView setFrame:NSMakeRect(contentX, y, contentW, kDUUsageBarViewHeight)];
    y += kDUUsageBarViewHeight + kDUDetailSectionGap;

    /* Divider 2 */
    [_usageDivider setFrame:NSMakeRect(contentX, y, contentW, kDUDetailDividerHeight)];
    y += kDUDetailDividerHeight + kDUDetailSectionGap;

    /* Two-column metadata grid */
    CGFloat colW = (contentW - kDUMetadataColumnGap) * 0.5;
    if (colW < kDUMetadataLabelWidth) {
        colW = contentW;
    }
    CGFloat valW = colW - kDUMetadataLabelWidth - kDUMetadataLabelValueGap;
    if (valW < 0.0) {
        valW = 0.0;
    }

    for (NSUInteger i = 0; i < kDUMetadataFieldCount; i++) {
        NSUInteger col = i / kDUMetadataRowsPerColumn;
        NSUInteger row = i % kDUMetadataRowsPerColumn;
        CGFloat colX = contentX + (col == 0 ? 0.0 : (colW + kDUMetadataColumnGap));
        CGFloat rowY = y + ((CGFloat)row * kDUMetadataRowHeight);

        [_metaLabels[i]
            setFrame:NSMakeRect(colX, rowY, kDUMetadataLabelWidth, kDUMetadataRowHeight)];
        [_metaValues[i] setFrame:NSMakeRect(colX + kDUMetadataLabelWidth + kDUMetadataLabelValueGap,
                                            rowY, valW, kDUMetadataRowHeight)];
    }

    CGFloat statusY =
        y + ((CGFloat)kDUMetadataRowsPerColumn * kDUMetadataRowHeight) + kDUDetailSectionGap;
    [_statusLabel setFrame:NSMakeRect(contentX, statusY, contentW, kDUMetadataRowHeight)];
}

#pragma mark - State Updates

- (void)setDetailControlsHidden:(BOOL)hidden {
    [_emptyStateLabel setHidden:!hidden];
    [_heroIconView setHidden:hidden];
    [_titleLabel setHidden:hidden];
    [_subtitleLabel setHidden:hidden];
    [_headerDivider setHidden:hidden];
    [_usageBarView setHidden:hidden];
    [_usageDivider setHidden:hidden];
    for (NSUInteger i = 0; i < kDUMetadataFieldCount; i++) {
        [_metaLabels[i] setHidden:hidden];
        [_metaValues[i] setHidden:hidden];
    }
}

- (void)updateDetailForItem:(DUDiskItem *)item {
    if (item == nil) {
        [self setDetailControlsHidden:YES];
        [_usageBarView setDiskItem:nil];
        [_infoController updateWithDiskItem:nil];
        return;
    }

    [self setDetailControlsHidden:NO];
    [_heroIconView setImage:[DUIconFactory iconForKind:DUIconKindForDiskItem(item)
                                                  size:kDUDetailHeroIconSize]];
    [_titleLabel setStringValue:item.displayName ?: @""];
    [_subtitleLabel setStringValue:item.subtitleText ?: @""];
    [_usageBarView setDiskItem:item];

    NSString *capacityStr =
        [DUDiskItem formatByteCount:item.hasUsageStats ? item.capacityBytes : item.mediaSizeBytes];
    NSString *availStr =
        item.hasUsageStats ? [DUDiskItem formatByteCount:item.availableBytes] : @"—";
    NSString *usedStr = item.hasUsageStats ? [DUDiskItem formatByteCount:item.usedBytes] : @"—";
    NSString *mountStr =
        (item.isMounted && [item.mountPath length] > 0) ? item.mountPath : @"Not Mounted";
    NSString *fsStr = ([item.volumeType length] > 0)
                          ? item.volumeType
                          : (([item.volumeKind length] > 0) ? item.volumeKind : @"—");
    NSString *bootStr = item.isBootVolume ? @"Yes (Startup Volume)"
                                          : (item.isOnBootDisk ? @"Yes (Boot Disk)" : @"No");

    NSArray<NSString *> *values = @[
        item.locationDescription ?: @"—",
        capacityStr ?: @"—",
        availStr,
        usedStr,
        mountStr,
        item.bsdName ?: @"—",
        fsStr,
        item.partitionMapDescription ?: @"—",
        item.connectionDescription ?: @"—",
        item.isWritable ? @"Yes" : @"No",
        item.isEjectable ? @"Yes" : @"No",
        bootStr,
    ];

    for (NSUInteger i = 0; i < kDUMetadataFieldCount; i++) {
        [_metaValues[i] setStringValue:values[i]];
    }

    [_infoController updateWithDiskItem:item];
}

- (void)updateToolbarState {
    DUDiskItem *item = [self selectedItem];

    if (_viewModePopup != nil) {
        [_viewModePopup selectItemWithTag:_diskManager.viewMode];
    }

    if (_infoToolbarItem != nil) {
        [_infoToolbarItem setEnabled:(item != nil)];
    }

    if (_unmountToolbarItem != nil) {
        if (item != nil && item.isMounted) {
            [_unmountToolbarItem setLabel:@"Unmount"];
            [_unmountToolbarItem setImage:[DUIconFactory iconForKind:DUIconKindToolbarUnmount
                                                                size:kDUToolbarIconSize]];
            [_unmountToolbarItem setToolTip:@"Unmount the selected volume"];
            [_unmountToolbarItem
                setEnabled:(!_operationInProgress && [_diskManager canUnmountItem:item])];
        } else if (item != nil && !item.isMounted && [_diskManager canMountItem:item]) {
            [_unmountToolbarItem setLabel:@"Mount"];
            [_unmountToolbarItem setImage:[DUIconFactory iconForKind:DUIconKindToolbarMount
                                                                size:kDUToolbarIconSize]];
            [_unmountToolbarItem setToolTip:@"Mount the selected volume"];
            [_unmountToolbarItem setEnabled:!_operationInProgress];
        } else {
            [_unmountToolbarItem setLabel:@"Unmount"];
            [_unmountToolbarItem setImage:[DUIconFactory iconForKind:DUIconKindToolbarUnmount
                                                                size:kDUToolbarIconSize]];
            [_unmountToolbarItem setToolTip:@"Mount or unmount the selected volume"];
            [_unmountToolbarItem setEnabled:NO];
        }
    }
}

- (void)reloadSidebarPreservingSelection {
    NSString *previousBSD = [_selectedBSDName copy];
    _suppressSelectionEvents = YES;

    [_outlineView reloadData];
    for (DUDiskSection *section in _diskManager.sections) {
        [_outlineView expandItem:section expandChildren:YES];
    }

    NSInteger rowToSelect = -1;
    if (previousBSD != nil) {
        NSInteger count = [_outlineView numberOfRows];
        for (NSInteger r = 0; r < count; r++) {
            id obj = [_outlineView itemAtRow:r];
            if ([obj isKindOfClass:[DUDiskItem class]]) {
                DUDiskItem *disk = (DUDiskItem *)obj;
                if ([disk.bsdName isEqualToString:previousBSD]) {
                    rowToSelect = r;
                    break;
                }
            }
        }
    }

    if (rowToSelect < 0) {
        NSInteger count = [_outlineView numberOfRows];
        for (NSInteger r = 0; r < count; r++) {
            id obj = [_outlineView itemAtRow:r];
            if ([obj isKindOfClass:[DUDiskItem class]]) {
                rowToSelect = r;
                break;
            }
        }
    }

    if (rowToSelect >= 0) {
        [_outlineView selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)rowToSelect]
                  byExtendingSelection:NO];
        id obj = [_outlineView itemAtRow:rowToSelect];
        _selectedBSDName =
            [obj isKindOfClass:[DUDiskItem class]] ? [[(DUDiskItem *)obj bsdName] copy] : nil;
    } else {
        [_outlineView deselectAll:nil];
        _selectedBSDName = nil;
    }

    _suppressSelectionEvents = NO;

    [self updateDetailForItem:[self selectedItem]];
    [self updateToolbarState];
}

- (void)refreshAppearance {
    [_sidebarScrollView setBackgroundColor:[NSColor underPageBackgroundColor]];
    [_outlineView setBackgroundColor:[NSColor underPageBackgroundColor]];
    [self reloadSidebarPreservingSelection];
    [_usageBarView setNeedsDisplay:YES];
    [_detailView setNeedsDisplay:YES];
    [_infoController updateWithDiskItem:[self selectedItem]];
}

#pragma mark - DUDiskManagerDelegate

- (void)diskManagerDidUpdateDisks:(DUDiskManager *)manager {
    (void)manager;
    [self reloadSidebarPreservingSelection];
}

#pragma mark - Actions

- (void)viewModePopupChanged:(id)sender {
    NSInteger tag = [sender selectedTag];
    DUDiskViewMode mode =
        (tag == DUDiskViewModeAllDevices) ? DUDiskViewModeAllDevices : DUDiskViewModeOnlyVolumes;
    [_diskManager setViewMode:mode];
}

- (void)showOnlyVolumes:(id)sender {
    (void)sender;
    [_diskManager setViewMode:DUDiskViewModeOnlyVolumes];
}

- (void)showAllDevices:(id)sender {
    (void)sender;
    [_diskManager setViewMode:DUDiskViewModeAllDevices];
}

- (void)toggleSidebar:(id)sender {
    (void)sender;
    if (_isSidebarHidden) {
        _isSidebarHidden = NO;
        [_sidebarScrollView setHidden:NO];
        CGFloat restoreW =
            (_lastSidebarWidth >= kDUSidebarMinWidth) ? _lastSidebarWidth : kDUSidebarDefaultWidth;
        [_splitView setPosition:restoreW ofDividerAtIndex:0];
    } else {
        CGFloat currentW = [_sidebarScrollView frame].size.width;
        if (currentW >= kDUSidebarMinWidth) {
            _lastSidebarWidth = currentW;
        }
        _isSidebarHidden = YES;
        [_sidebarScrollView setHidden:YES];
        [_splitView adjustSubviews];
    }
}

- (void)showInfoPanel:(id)sender {
    (void)sender;
    DUDiskItem *item = [self selectedItem];
    if (item == nil) {
        return;
    }
    if (_infoController == nil) {
        _infoController = [[DUInfoWindowController alloc] init];
    }
    [_infoController updateWithDiskItem:item];
    [_infoController showWindow:self];
    [[_infoController window] makeKeyAndOrderFront:self];
}

- (void)refreshDisks:(id)sender {
    (void)sender;
    [_diskManager refreshNow];
}

- (void)presentErrorAlert:(NSError *)error title:(NSString *)title {
    NSAlert *alert = [[NSAlert alloc] init];
    [alert setAlertStyle:NSAlertStyleWarning];
    [alert setMessageText:title ?: @"Disk Operation Failed"];
    NSString *reason = [error localizedFailureReason];
    NSString *desc = [error localizedDescription] ?: @"Unknown error";
    if ([reason length] > 0 && ![reason isEqualToString:desc]) {
        [alert setInformativeText:[NSString stringWithFormat:@"%@\n\n%@", desc, reason]];
    } else {
        [alert setInformativeText:desc];
    }
    [alert addButtonWithTitle:@"OK"];
    [alert runModal];
}

- (void)mountOrUnmountSelectedItem:(id)sender {
    DUDiskItem *item = [self selectedItem];
    if (item == nil) {
        return;
    }
    if (item.isMounted) {
        [self unmountSelectedItem:sender];
    } else {
        [self mountSelectedItem:sender];
    }
}

- (void)mountSelectedItem:(id)sender {
    (void)sender;
    DUDiskItem *item = [self selectedItem];
    if (item == nil || _operationInProgress || ![_diskManager canMountItem:item]) {
        return;
    }

    _operationInProgress = YES;
    [_statusLabel setStringValue:[NSString stringWithFormat:@"Mounting %@...", item.displayName]];
    [self updateToolbarState];

    NSString *targetName = [item.displayName copy];
    __weak DUMainWindowController *weakSelf = self;
    [_diskManager mountItem:item
                 completion:^(NSError *error) {
                     DUMainWindowController *strongSelf = weakSelf;
                     if (strongSelf == nil) {
                         return;
                     }
                     strongSelf->_operationInProgress = NO;
                     [strongSelf->_statusLabel setStringValue:@""];
                     [strongSelf updateToolbarState];
                     if (error != nil) {
                         [strongSelf
                             presentErrorAlert:error
                                         title:[NSString stringWithFormat:@"Could not mount \"%@\"",
                                                                          targetName]];
                     }
                 }];
}

- (void)unmountSelectedItem:(id)sender {
    (void)sender;
    DUDiskItem *item = [self selectedItem];
    if (item == nil || _operationInProgress || ![_diskManager canUnmountItem:item]) {
        return;
    }

    _operationInProgress = YES;
    [_statusLabel setStringValue:[NSString stringWithFormat:@"Unmounting %@...", item.displayName]];
    [self updateToolbarState];

    NSString *targetName = [item.displayName copy];
    __weak DUMainWindowController *weakSelf = self;
    [_diskManager
        unmountItem:item
         completion:^(NSError *error) {
             DUMainWindowController *strongSelf = weakSelf;
             if (strongSelf == nil) {
                 return;
             }
             strongSelf->_operationInProgress = NO;
             [strongSelf->_statusLabel setStringValue:@""];
             [strongSelf updateToolbarState];
             if (error != nil) {
                 [strongSelf
                     presentErrorAlert:error
                                 title:[NSString stringWithFormat:@"Could not unmount \"%@\"",
                                                                  targetName]];
             }
         }];
}

- (void)performEjectForItem:(DUDiskItem *)item {
    if (item == nil || _operationInProgress || ![_diskManager canEjectItem:item]) {
        return;
    }

    _operationInProgress = YES;
    [_statusLabel setStringValue:[NSString stringWithFormat:@"Ejecting %@...", item.displayName]];
    [self updateToolbarState];

    NSString *targetName = [item.displayName copy];
    __weak DUMainWindowController *weakSelf = self;
    [_diskManager ejectItem:item
                 completion:^(NSError *error) {
                     DUMainWindowController *strongSelf = weakSelf;
                     if (strongSelf == nil) {
                         return;
                     }
                     strongSelf->_operationInProgress = NO;
                     [strongSelf->_statusLabel setStringValue:@""];
                     [strongSelf updateToolbarState];
                     if (error != nil) {
                         [strongSelf
                             presentErrorAlert:error
                                         title:[NSString stringWithFormat:@"Could not eject \"%@\"",
                                                                          targetName]];
                     }
                 }];
}

- (void)ejectSelectedItem:(id)sender {
    (void)sender;
    [self performEjectForItem:[self selectedItem]];
}

- (void)inlineEjectClicked:(id)sender {
    if (![sender isKindOfClass:[NSView class]]) {
        return;
    }
    NSView *parent = [(NSView *)sender superview];
    if (![parent isKindOfClass:[DUSidebarRowCellView class]]) {
        return;
    }
    NSString *bsd = [(DUSidebarRowCellView *)parent bsdName];
    DUDiskItem *item = [_diskManager itemWithBSDName:bsd];
    [self performEjectForItem:item];
}

#pragma mark - NSOutlineViewDataSource

- (NSInteger)outlineView:(NSOutlineView *)outlineView numberOfChildrenOfItem:(id)item {
    (void)outlineView;
    if (item == nil) {
        return (NSInteger)[_diskManager.sections count];
    }
    if ([item isKindOfClass:[DUDiskSection class]]) {
        return (NSInteger)[[(DUDiskSection *)item items] count];
    }
    if ([item isKindOfClass:[DUDiskItem class]]) {
        return (NSInteger)[[(DUDiskItem *)item children] count];
    }
    return 0;
}

- (id)outlineView:(NSOutlineView *)outlineView child:(NSInteger)index ofItem:(id)item {
    (void)outlineView;
    if (item == nil) {
        return _diskManager.sections[(NSUInteger)index];
    }
    if ([item isKindOfClass:[DUDiskSection class]]) {
        return [(DUDiskSection *)item items][(NSUInteger)index];
    }
    if ([item isKindOfClass:[DUDiskItem class]]) {
        return [(DUDiskItem *)item children][(NSUInteger)index];
    }
    return nil;
}

- (BOOL)outlineView:(NSOutlineView *)outlineView isItemExpandable:(id)item {
    (void)outlineView;
    if ([item isKindOfClass:[DUDiskSection class]]) {
        return [[(DUDiskSection *)item items] count] > 0;
    }
    if ([item isKindOfClass:[DUDiskItem class]]) {
        return [[(DUDiskItem *)item children] count] > 0;
    }
    return NO;
}

#pragma mark - NSOutlineViewDelegate

- (BOOL)outlineView:(NSOutlineView *)outlineView isGroupItem:(id)item {
    (void)outlineView;
    return [item isKindOfClass:[DUDiskSection class]];
}

- (BOOL)outlineView:(NSOutlineView *)outlineView shouldSelectItem:(id)item {
    (void)outlineView;
    return [item isKindOfClass:[DUDiskItem class]];
}

- (CGFloat)outlineView:(NSOutlineView *)outlineView heightOfRowByItem:(id)item {
    (void)outlineView;
    if ([item isKindOfClass:[DUDiskSection class]]) {
        return kDUSidebarGroupRowHeight;
    }
    return kDUSidebarItemRowHeight;
}

- (NSView *)outlineView:(NSOutlineView *)outlineView
     viewForTableColumn:(NSTableColumn *)tableColumn
                   item:(id)item {
    (void)tableColumn;
    CGFloat width = [outlineView bounds].size.width;
    if (width <= 0.0) {
        width = kDUSidebarDefaultWidth;
    }

    if ([item isKindOfClass:[DUDiskSection class]]) {
        DUDiskSection *section = (DUDiskSection *)item;
        NSRect rowFrame = NSMakeRect(0.0, 0.0, width, kDUSidebarGroupRowHeight);
        NSView *container = [[NSView alloc] initWithFrame:rowFrame];
        NSTextField *header =
            DUMakeLabel(section.title, kDUSidebarGroupFontSize, YES, [NSColor secondaryLabelColor]);
        [header setFrame:NSMakeRect(kDUSidebarCellHorizontalPad, kDUSidebarGroupTopInset,
                                    width - (kDUSidebarCellHorizontalPad * 2.0),
                                    kDUSidebarGroupRowHeight - (kDUSidebarGroupTopInset * 2.0))];
        [header setAutoresizingMask:NSViewWidthSizable];
        [container addSubview:header];
        return container;
    }

    if ([item isKindOfClass:[DUDiskItem class]]) {
        DUDiskItem *disk = (DUDiskItem *)item;
        BOOL dimmed = (!disk.isWhole && !disk.isMounted);
        BOOL showEject = [_diskManager canEjectItem:disk];
        NSImage *icon = [DUIconFactory iconForKind:DUIconKindForDiskItem(disk)
                                              size:kDUSidebarIconSize];
        NSRect rowFrame = NSMakeRect(0.0, 0.0, width, kDUSidebarItemRowHeight);
        return [[DUSidebarRowCellView alloc] initWithFrame:rowFrame
                                                     title:disk.displayName
                                                      icon:icon
                                                    dimmed:dimmed
                                              showEjectBtn:showEject
                                                    target:self
                                               ejectAction:@selector(inlineEjectClicked:)
                                                   bsdName:disk.bsdName];
    }

    return nil;
}

- (void)outlineViewSelectionDidChange:(NSNotification *)notification {
    (void)notification;
    if (_suppressSelectionEvents) {
        return;
    }
    NSInteger row = [_outlineView selectedRow];
    id obj = (row >= 0) ? [_outlineView itemAtRow:row] : nil;
    if ([obj isKindOfClass:[DUDiskItem class]]) {
        _selectedBSDName = [[(DUDiskItem *)obj bsdName] copy];
    } else {
        _selectedBSDName = nil;
    }
    [self updateDetailForItem:[self selectedItem]];
    [self updateToolbarState];
}

#pragma mark - NSSplitViewDelegate

- (BOOL)splitView:(NSSplitView *)splitView canCollapseSubview:(NSView *)subview {
    (void)splitView;
    return subview == _sidebarScrollView;
}

- (CGFloat)splitView:(NSSplitView *)splitView
    constrainMinCoordinate:(CGFloat)proposedMinimumPosition
               ofSubviewAt:(NSInteger)dividerIndex {
    (void)splitView;
    (void)dividerIndex;
    (void)proposedMinimumPosition;
    return kDUSidebarMinWidth;
}

- (CGFloat)splitView:(NSSplitView *)splitView
    constrainMaxCoordinate:(CGFloat)proposedMaximumPosition
               ofSubviewAt:(NSInteger)dividerIndex {
    (void)dividerIndex;
    CGFloat maxByDetail = [splitView bounds].size.width - kDUDetailMinWidth;
    CGFloat limit = (maxByDetail < kDUSidebarMaxWidth) ? maxByDetail : kDUSidebarMaxWidth;
    if (limit < kDUSidebarMinWidth) {
        limit = kDUSidebarMinWidth;
    }
    return (proposedMaximumPosition < limit) ? proposedMaximumPosition : limit;
}

- (BOOL)splitView:(NSSplitView *)splitView shouldAdjustSizeOfSubview:(NSView *)view {
    (void)splitView;
    return view == _detailView;
}

@end
