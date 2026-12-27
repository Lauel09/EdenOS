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

/* Toolbar item identifiers */
static NSString *const kDUToolbarIdentifier = @"org.edenos.DiskUtility.MainToolbar";
static NSString *const kDUToolbarViewMenuId = @"DUViewMenu";
static NSString *const kDUToolbarTitleId = @"DUTitle";
static NSString *const kDUToolbarVolumeId = @"DUVolume";
static NSString *const kDUToolbarFirstAidId = @"DUFirstAid";
static NSString *const kDUToolbarPartitionId = @"DUPartition";
static NSString *const kDUToolbarEraseId = @"DUErase";
static NSString *const kDUToolbarRestoreId = @"DURestore";
static NSString *const kDUToolbarUnmountId = @"DUUnmount";
static NSString *const kDUToolbarInfoId = @"DUInfo";

static NSTextField *DUMakeLabel(NSString *text, CGFloat fontSize, NSFontWeight weight,
                                NSColor *color) {
    NSTextField *tf = [[NSTextField alloc] initWithFrame:NSZeroRect];
    [tf setStringValue:text ?: @""];
    [tf setBezeled:NO];
    [tf setDrawsBackground:NO];
    [tf setEditable:NO];
    [tf setSelectable:NO];
    NSFont *font = (weight >= NSFontWeightSemibold)
                       ? [NSFont boldSystemFontOfSize:fontSize]
                       : [NSFont systemFontOfSize:fontSize weight:weight];
    [tf setFont:font];
    [tf setTextColor:color ?: [NSColor labelColor]];
    [[tf cell] setLineBreakMode:NSLineBreakByTruncatingTail];
    [[tf cell] setWraps:NO];
    return tf;
}

#pragma mark - DUDetailContentView

@interface DUDetailContentView : NSView
@property (nonatomic, copy) void (^onLayout)(NSSize size);
@end

@implementation DUDetailContentView

- (BOOL)isFlipped {
    return YES;
}

- (void)drawRect:(NSRect)dirtyRect {
    BOOL dark = DUIsDarkAppearance(self);
    [DUDetailCanvasColor(dark) setFill];
    NSRectFill(dirtyRect);
}

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    if (self.onLayout) {
        self.onLayout(newSize);
    }
}

- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    [self setNeedsDisplay:YES];
}

@end

#pragma mark - DUHeaderDividerView

@interface DUHeaderDividerView : NSView
@end

@implementation DUHeaderDividerView

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    BOOL dark = DUIsDarkAppearance(self);
    [DUHeaderDividerColor(dark) setFill];
    NSRectFill([self bounds]);
}

@end

#pragma mark - DUCapacityBoxView

@interface DUCapacityBoxView : NSView
@property (nonatomic, copy) NSString *valueText;
@property (nonatomic, copy) NSString *captionText;
@end

@implementation DUCapacityBoxView

- (BOOL)isFlipped {
    return YES;
}

- (void)setValueText:(NSString *)valueText {
    _valueText = [valueText copy];
    [self setNeedsDisplay:YES];
}

- (void)setCaptionText:(NSString *)captionText {
    _captionText = [captionText copy];
    [self setNeedsDisplay:YES];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    BOOL dark = DUIsDarkAppearance(self);
    NSRect bounds = [self bounds];

    NSRect boxRect =
        NSMakeRect(0.5, 0.5, MAX(0.0, bounds.size.width - 1.0), kDUCapacityBoxHeight - 1.0);
    NSBezierPath *boxPath = [NSBezierPath bezierPathWithRoundedRect:boxRect
                                                            xRadius:kDUCapacityBoxCornerRadius
                                                            yRadius:kDUCapacityBoxCornerRadius];
    [DUCardFillColor(dark) setFill];
    [boxPath fill];

    [DUCardBorderColor(dark) setStroke];
    [boxPath setLineWidth:1.0];
    [boxPath stroke];

    NSMutableParagraphStyle *centerPS = [[NSMutableParagraphStyle alloc] init];
    [centerPS setAlignment:NSTextAlignmentCenter];
    [centerPS setLineBreakMode:NSLineBreakByTruncatingTail];

    NSString *val = self.valueText ?: @"—";
    NSDictionary *valAttrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:kDUCapacityBoxFontSize
                                                weight:NSFontWeightRegular],
        NSForegroundColorAttributeName : [NSColor labelColor],
        NSParagraphStyleAttributeName : centerPS,
    };
    NSSize valSize = [val sizeWithAttributes:valAttrs];
    CGFloat valY = floor((kDUCapacityBoxHeight - valSize.height) * 0.5);
    [val drawInRect:NSMakeRect(6.0, valY, MAX(0.0, bounds.size.width - 12.0), valSize.height + 2.0)
        withAttributes:valAttrs];

    NSString *cap = self.captionText ?: @"";
    if (cap.length > 0) {
        NSDictionary *capAttrs = @{
            NSFontAttributeName : [NSFont systemFontOfSize:kDUCapacityBoxCaptionFontSize
                                                    weight:NSFontWeightRegular],
            NSForegroundColorAttributeName : [NSColor secondaryLabelColor],
            NSParagraphStyleAttributeName : centerPS,
        };
        CGFloat capY = kDUCapacityBoxHeight + kDUCapacityBoxCaptionGap;
        [cap drawInRect:NSMakeRect(0.0, capY, bounds.size.width, kDUCapacityBoxCaptionHeight)
            withAttributes:capAttrs];
    }
}

@end

#pragma mark - DUDetailsTableView

@interface DUDetailsTableView : NSView
@property (nonatomic, copy) NSArray<NSString *> *leftLabels;
@property (nonatomic, copy) NSArray<NSString *> *leftValues;
@property (nonatomic, copy) NSArray<NSString *> *rightLabels;
@property (nonatomic, copy) NSArray<NSString *> *rightValues;
@end

@implementation DUDetailsTableView

- (BOOL)isFlipped {
    return YES;
}

- (void)drawColumnRows:(NSArray<NSString *> *)labels
                values:(NSArray<NSString *> *)values
                   inX:(CGFloat)colX
                 width:(CGFloat)colW {
    NSMutableParagraphStyle *leftPS = [[NSMutableParagraphStyle alloc] init];
    [leftPS setAlignment:NSTextAlignmentLeft];
    [leftPS setLineBreakMode:NSLineBreakByTruncatingTail];

    NSMutableParagraphStyle *rightPS = [[NSMutableParagraphStyle alloc] init];
    [rightPS setAlignment:NSTextAlignmentRight];
    [rightPS setLineBreakMode:NSLineBreakByTruncatingTail];

    NSFont *font = [NSFont systemFontOfSize:kDUDetailsTableFontSize weight:NSFontWeightRegular];
    NSDictionary *labelAttrs = @{
        NSFontAttributeName : font,
        NSForegroundColorAttributeName : [NSColor labelColor],
        NSParagraphStyleAttributeName : leftPS,
    };
    NSDictionary *valueAttrs = @{
        NSFontAttributeName : font,
        NSForegroundColorAttributeName : [NSColor secondaryLabelColor],
        NSParagraphStyleAttributeName : rightPS,
    };

    CGFloat rowY = 0.0;
    for (NSUInteger r = 0; r < kDUDetailsTableRowCount; r++) {
        CGFloat rowH = (r == 0) ? kDUDetailsTableFirstRowHeight : kDUDetailsTableRowHeight;
        NSString *lbl = (r < labels.count) ? labels[r] : @"";
        NSString *val = (r < values.count) ? values[r] : @"—";

        NSSize lblSize = [lbl sizeWithAttributes:labelAttrs];
        CGFloat maxLabelW = floor(colW * 0.48);
        CGFloat drawLabelW = MIN(ceil(lblSize.width) + 2.0, maxLabelW);
        CGFloat textY = rowY + floor((rowH - lblSize.height) * 0.5);

        NSRect lblRect =
            NSMakeRect(colX + kDUDetailsTableLabelInset, textY, drawLabelW, lblSize.height + 2.0);
        [lbl drawInRect:lblRect withAttributes:labelAttrs];

        CGFloat valX = NSMaxX(lblRect) + kDUDetailsTableMinLabelValueGap;
        CGFloat valRight = colX + colW - kDUDetailsTableValueInset;
        CGFloat valW = MAX(0.0, valRight - valX);
        if (valW > 4.0) {
            NSRect valRect = NSMakeRect(valX, textY, valW, lblSize.height + 2.0);
            [val drawInRect:valRect withAttributes:valueAttrs];
        }

        rowY += rowH;
    }
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    BOOL dark = DUIsDarkAppearance(self);
    NSRect bounds = [self bounds];

    NSRect cardRect =
        NSMakeRect(0.5, 0.5, MAX(0.0, bounds.size.width - 1.0), MAX(0.0, bounds.size.height - 1.0));
    NSBezierPath *cardPath = [NSBezierPath bezierPathWithRoundedRect:cardRect
                                                             xRadius:kDUDetailsTableCornerRadius
                                                             yRadius:kDUDetailsTableCornerRadius];
    [DUCardFillColor(dark) setFill];
    [cardPath fill];

    /* Horizontal row hairlines */
    [DUCardInnerDividerColor(dark) setFill];
    CGFloat y = kDUDetailsTableFirstRowHeight;
    for (NSUInteger r = 1; r < kDUDetailsTableRowCount; r++) {
        NSRectFill(NSMakeRect(1.0, y, MAX(0.0, bounds.size.width - 2.0), 1.0));
        y += kDUDetailsTableRowHeight;
    }

    /* Centre vertical hairline (inset 8 pt top/bottom) */
    CGFloat midX = floor(bounds.size.width * 0.5);
    NSRectFill(
        NSMakeRect(midX, kDUDetailsTableCenterDividerInset, 1.0,
                   MAX(0.0, bounds.size.height - (kDUDetailsTableCenterDividerInset * 2.0))));

    /* Crisp 1 pt outer border */
    [DUCardBorderColor(dark) setStroke];
    [cardPath setLineWidth:1.0];
    [cardPath stroke];

    /* Column contents */
    [self drawColumnRows:self.leftLabels values:self.leftValues inX:0.0 width:midX];
    [self drawColumnRows:self.rightLabels
                  values:self.rightValues
                     inX:midX + 1.0
                   width:MAX(0.0, bounds.size.width - (midX + 1.0))];
}

@end

#pragma mark - DUSidebarRowCellView

@interface DUSidebarRowCellView : NSView
@property (nonatomic, copy) NSString *bsdName;
@property (nonatomic, strong) NSImageView *iconView;
@property (nonatomic, strong) NSTextField *titleField;
@property (nonatomic, strong) NSTextField *suffixField;
@property (nonatomic, strong) NSButton *ejectButton;
- (instancetype)initWithFrame:(NSRect)frame
                        title:(NSString *)title
                       suffix:(NSString *)suffix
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
                       suffix:(NSString *)suffix
                         icon:(NSImage *)icon
                       dimmed:(BOOL)dimmed
                 showEjectBtn:(BOOL)showEject
                       target:(id)target
                  ejectAction:(SEL)ejectAction
                      bsdName:(NSString *)bsdName {
    self = [super initWithFrame:frame];
    if (self) {
        _bsdName = [bsdName copy];
        [self setAutoresizingMask:NSViewWidthSizable];

        _iconView = [[NSImageView alloc] initWithFrame:NSZeroRect];
        [_iconView setImage:icon];
        [_iconView setImageScaling:NSImageScaleProportionallyUpOrDown];
        if (dimmed) {
            [_iconView setAlphaValue:0.5];
        }
        [self addSubview:_iconView];

        NSColor *textColor = dimmed ? [NSColor secondaryLabelColor] : [NSColor labelColor];
        _titleField =
            DUMakeLabel(title ?: @"", kDUSidebarItemFontSize, NSFontWeightRegular, textColor);
        [self addSubview:_titleField];

        if (suffix.length > 0) {
            _suffixField = DUMakeLabel(suffix, kDUSidebarSuffixFontSize, NSFontWeightRegular,
                                       [NSColor secondaryLabelColor]);
            [_suffixField setAlignment:NSTextAlignmentRight];
            [self addSubview:_suffixField];
        }

        if (showEject) {
            _ejectButton = [[NSButton alloc] initWithFrame:NSZeroRect];
            [_ejectButton setBordered:NO];
            [_ejectButton setButtonType:NSButtonTypeMomentaryChange];
            [_ejectButton setImage:[DUIconFactory iconForKind:DUIconKindInlineEject size:13.0]];
            [_ejectButton setImagePosition:NSImageOnly];
            [_ejectButton setTarget:target];
            [_ejectButton setAction:ejectAction];
            [_ejectButton setToolTip:@"Eject"];
            [self addSubview:_ejectButton];
        }

        [self layoutSubviews];
    }
    return self;
}

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    [self layoutSubviews];
}

- (void)layoutSubviews {
    CGFloat w = [self bounds].size.width;
    CGFloat h = [self bounds].size.height;

    CGFloat iconY = floor((h - kDUSidebarIconSize) * 0.5);
    [_iconView setFrame:NSMakeRect(2.0, iconY, kDUSidebarIconSize, kDUSidebarIconSize)];

    CGFloat rightEdge = w - kDUSidebarCellRightInset;
    if (_ejectButton != nil) {
        CGFloat btnY = floor((h - kDUSidebarEjectButtonSize) * 0.5);
        [_ejectButton setFrame:NSMakeRect(rightEdge - kDUSidebarEjectButtonSize, btnY,
                                          kDUSidebarEjectButtonSize, kDUSidebarEjectButtonSize)];
        rightEdge -= (kDUSidebarEjectButtonSize + 6.0);
    }

    CGFloat textX = 2.0 + kDUSidebarIconSize + kDUSidebarIconTitleGap;
    CGFloat suffixW = 0.0;
    if (_suffixField != nil && rightEdge - textX > 110.0) {
        NSSize sz = [[_suffixField stringValue]
            sizeWithAttributes:@{NSFontAttributeName : [_suffixField font]}];
        suffixW = MIN(ceil(sz.width) + 4.0, 68.0);
        CGFloat sufH = 15.0;
        CGFloat sufY = floor((h - sufH) * 0.5);
        [_suffixField setFrame:NSMakeRect(rightEdge - suffixW, sufY, suffixW, sufH)];
        [_suffixField setHidden:NO];
        rightEdge -= (suffixW + 6.0);
    } else if (_suffixField != nil) {
        [_suffixField setHidden:YES];
    }

    CGFloat titleH = 19.0;
    CGFloat titleY = floor((h - titleH) * 0.5);
    CGFloat titleW = MAX(0.0, rightEdge - textX);
    [_titleField setFrame:NSMakeRect(textX, titleY, titleW, titleH)];
}

@end

#pragma mark - DUMainWindowController

@interface DUMainWindowController () {
    NSSplitView *_splitView;
    NSScrollView *_sidebarScrollView;
    NSOutlineView *_outlineView;
    DUDetailContentView *_detailView;

    /* Toolbar controls */
    NSPopUpButton *_viewMenuButton;
    NSMenuItem *_viewOnlyVolumesItem;
    NSMenuItem *_viewAllDevicesItem;
    NSMenuItem *_viewToggleSidebarItem;
    NSSegmentedControl *_volumeSegmented;
    NSToolbarItem *_unmountToolbarItem;
    NSToolbarItem *_infoToolbarItem;

    /* Detail header & sections */
    NSTextField *_emptyStateLabel;
    NSImageView *_heroIconView;
    NSTextField *_titleLabel;
    NSTextField *_subtitle1Label;
    NSTextField *_subtitle2Label;
    DUCapacityBoxView *_capacityBoxView;
    DUHeaderDividerView *_headerDivider;
    DUUsageBarView *_usageBarView;
    DUDetailsTableView *_detailsTableView;
    NSTextField *_statusLabel;

    /* State */
    NSString *_selectedBSDName;
    BOOL _suppressSelectionEvents;
    BOOL _operationInProgress;
    CGFloat _lastSidebarWidth;
    DUInfoWindowController *_infoController;
}
@end

@implementation DUMainWindowController

- (instancetype)initWithDiskManager:(DUDiskManager *)diskManager {
    NSRect frame = NSMakeRect(100.0, 120.0, kDUMainWindowDefaultWidth, kDUMainWindowDefaultHeight);
    NSWindowStyleMask style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                              NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
    NSWindow *win = [[NSWindow alloc] initWithContentRect:frame
                                                styleMask:style
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    [win setTitle:@"Disk Utility"];
    [win setMinSize:NSMakeSize(kDUMainWindowMinWidth, kDUMainWindowMinHeight)];
    [win setToolbarStyle:NSWindowToolbarStyleUnified];
    [win setTitleVisibility:NSWindowTitleHidden];
    [win setReleasedWhenClosed:NO];

    self = [super initWithWindow:win];
    if (self) {
        _diskManager = diskManager;
        _diskManager.delegate = self;
        _lastSidebarWidth = kDUSidebarDefaultWidth;

        [win setDelegate:self];
        [self setupToolbarForWindow:win];
        [self setupContentViewForWindow:win];
        [self reloadSidebarPreservingSelection];
    }
    return self;
}

- (DUDiskItem *)selectedItem {
    if (_selectedBSDName.length == 0) {
        return nil;
    }
    return [_diskManager itemWithBSDName:_selectedBSDName];
}

#pragma mark - Toolbar

- (void)setupToolbarForWindow:(NSWindow *)window {
    NSToolbar *toolbar = [[NSToolbar alloc] initWithIdentifier:kDUToolbarIdentifier];
    [toolbar setDelegate:self];
    [toolbar setDisplayMode:NSToolbarDisplayModeIconAndLabel];
    [toolbar setSizeMode:NSToolbarSizeModeSmall];
    [toolbar setAllowsUserCustomization:NO];
    [toolbar setAutosavesConfiguration:NO];
    [window setToolbar:toolbar];
}

- (NSArray<NSToolbarItemIdentifier> *)toolbarAllowedItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return @[
        kDUToolbarViewMenuId,
        kDUToolbarTitleId,
        NSToolbarFlexibleSpaceItemIdentifier,
        kDUToolbarVolumeId,
        kDUToolbarFirstAidId,
        kDUToolbarPartitionId,
        kDUToolbarEraseId,
        kDUToolbarRestoreId,
        kDUToolbarUnmountId,
        kDUToolbarInfoId,
    ];
}

- (NSArray<NSToolbarItemIdentifier> *)toolbarDefaultItemIdentifiers:(NSToolbar *)toolbar {
    return [self toolbarAllowedItemIdentifiers:toolbar];
}

- (NSToolbarItem *)makeButtonToolbarItemWithId:(NSString *)identifier
                                         label:(NSString *)label
                                      iconKind:(DUIconKind)iconKind
                                        action:(SEL)action
                                       enabled:(BOOL)enabled
                                       toolTip:(NSString *)toolTip {
    NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:identifier];
    [item setLabel:label];
    [item setPaletteLabel:label];
    [item setImage:[DUIconFactory iconForKind:iconKind size:kDUToolbarIconSize]];
    [item setTarget:self];
    [item setAction:action];
    [item setEnabled:enabled];
    [item setToolTip:toolTip];
    return item;
}

- (NSToolbarItem *)toolbar:(NSToolbar *)toolbar
        itemForItemIdentifier:(NSToolbarItemIdentifier)itemIdentifier
    willBeInsertedIntoToolbar:(BOOL)flag {
    (void)toolbar;
    (void)flag;

    if ([itemIdentifier isEqualToString:kDUToolbarViewMenuId]) {
        NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:itemIdentifier];
        [item setLabel:@"View"];
        [item setPaletteLabel:@"View"];

        NSPopUpButton *btn =
            [[NSPopUpButton alloc] initWithFrame:NSMakeRect(0.0, 0.0, kDUToolbarViewButtonWidth,
                                                            kDUToolbarViewButtonHeight)
                                       pullsDown:YES];
        [btn setBordered:NO];
        [[btn cell] setArrowPosition:NSPopUpNoArrow];

        NSMenu *menu = [[NSMenu alloc] initWithTitle:@"View"];
        /* First item is the pull-down button's displayed icon */
        NSMenuItem *iconHolder = [[NSMenuItem alloc] initWithTitle:@""
                                                            action:NULL
                                                     keyEquivalent:@""];
        [iconHolder setImage:[DUIconFactory viewMenuToolbarIcon]];
        [menu addItem:iconHolder];

        _viewOnlyVolumesItem = [[NSMenuItem alloc] initWithTitle:@"Show Only Volumes"
                                                          action:@selector(showOnlyVolumes:)
                                                   keyEquivalent:@"1"];
        [_viewOnlyVolumesItem setKeyEquivalentModifierMask:NSEventModifierFlagCommand];
        [_viewOnlyVolumesItem setTarget:self];
        [menu addItem:_viewOnlyVolumesItem];

        _viewAllDevicesItem = [[NSMenuItem alloc] initWithTitle:@"Show All Devices"
                                                         action:@selector(showAllDevices:)
                                                  keyEquivalent:@"2"];
        [_viewAllDevicesItem setKeyEquivalentModifierMask:NSEventModifierFlagCommand];
        [_viewAllDevicesItem setTarget:self];
        [menu addItem:_viewAllDevicesItem];

        [menu addItem:[NSMenuItem separatorItem]];

        _viewToggleSidebarItem = [[NSMenuItem alloc] initWithTitle:@"Hide Sidebar"
                                                            action:@selector(toggleSidebar:)
                                                     keyEquivalent:@"s"];
        [_viewToggleSidebarItem
            setKeyEquivalentModifierMask:NSEventModifierFlagCommand | NSEventModifierFlagControl];
        [_viewToggleSidebarItem setTarget:self];
        [menu addItem:_viewToggleSidebarItem];

        [btn setMenu:menu];
        [btn setToolTip:@"Change sidebar view"];
        _viewMenuButton = btn;

        [item setView:btn];
        [item setMinSize:NSMakeSize(kDUToolbarViewButtonWidth, kDUToolbarViewButtonHeight)];
        [item setMaxSize:NSMakeSize(kDUToolbarViewButtonWidth, kDUToolbarViewButtonHeight)];
        return item;
    }

    if ([itemIdentifier isEqualToString:kDUToolbarTitleId]) {
        NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:itemIdentifier];
        [item setLabel:@""];
        [item setPaletteLabel:@"Title"];
        NSTextField *titleView = DUMakeLabel(@"Disk Utility", kDUToolbarTitleFontSize,
                                             NSFontWeightSemibold, [NSColor labelColor]);
        [titleView setFrame:NSMakeRect(0.0, 0.0, kDUToolbarTitleWidth, kDUToolbarTitleHeight)];
        [item setView:titleView];
        [item setMinSize:NSMakeSize(kDUToolbarTitleWidth, kDUToolbarTitleHeight)];
        [item setMaxSize:NSMakeSize(kDUToolbarTitleWidth, kDUToolbarTitleHeight)];
        return item;
    }

    if ([itemIdentifier isEqualToString:kDUToolbarVolumeId]) {
        NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:itemIdentifier];
        [item setLabel:@"Volume"];
        [item setPaletteLabel:@"Volume"];
        NSSegmentedControl *seg = [[NSSegmentedControl alloc]
            initWithFrame:NSMakeRect(0.0, 0.0, kDUToolbarVolumeControlWidth,
                                     kDUToolbarVolumeControlHeight)];
        [seg setSegmentCount:2];
        [seg setTrackingMode:NSSegmentSwitchTrackingMomentary];
        [seg setImage:[DUIconFactory iconForKind:DUIconKindToolbarVolumeAdd size:12.0]
            forSegment:0];
        [seg setImage:[DUIconFactory iconForKind:DUIconKindToolbarVolumeRemove size:12.0]
            forSegment:1];
        [seg setWidth:22.0 forSegment:0];
        [seg setWidth:22.0 forSegment:1];
        [seg setEnabled:NO];
        [seg setToolTip:@"Add or delete volume (not yet enabled)"];
        _volumeSegmented = seg;
        [item setView:seg];
        [item setMinSize:NSMakeSize(kDUToolbarVolumeControlWidth, kDUToolbarVolumeControlHeight)];
        [item setMaxSize:NSMakeSize(kDUToolbarVolumeControlWidth, kDUToolbarVolumeControlHeight)];
        [item setEnabled:NO];
        return item;
    }

    if ([itemIdentifier isEqualToString:kDUToolbarFirstAidId]) {
        return [self makeButtonToolbarItemWithId:itemIdentifier
                                           label:@"First Aid"
                                        iconKind:DUIconKindToolbarFirstAid
                                          action:@selector(disabledToolbarAction:)
                                         enabled:NO
                                         toolTip:@"First Aid (not yet enabled)"];
    }
    if ([itemIdentifier isEqualToString:kDUToolbarPartitionId]) {
        return [self makeButtonToolbarItemWithId:itemIdentifier
                                           label:@"Partition"
                                        iconKind:DUIconKindToolbarPartition
                                          action:@selector(disabledToolbarAction:)
                                         enabled:NO
                                         toolTip:@"Partition (not yet enabled)"];
    }
    if ([itemIdentifier isEqualToString:kDUToolbarEraseId]) {
        return [self makeButtonToolbarItemWithId:itemIdentifier
                                           label:@"Erase"
                                        iconKind:DUIconKindToolbarErase
                                          action:@selector(disabledToolbarAction:)
                                         enabled:NO
                                         toolTip:@"Erase (not yet enabled)"];
    }
    if ([itemIdentifier isEqualToString:kDUToolbarRestoreId]) {
        return [self makeButtonToolbarItemWithId:itemIdentifier
                                           label:@"Restore"
                                        iconKind:DUIconKindToolbarRestore
                                          action:@selector(disabledToolbarAction:)
                                         enabled:NO
                                         toolTip:@"Restore (not yet enabled)"];
    }
    if ([itemIdentifier isEqualToString:kDUToolbarUnmountId]) {
        _unmountToolbarItem =
            [self makeButtonToolbarItemWithId:itemIdentifier
                                        label:@"Unmount"
                                     iconKind:DUIconKindToolbarUnmount
                                       action:@selector(mountOrUnmountSelectedItem:)
                                      enabled:NO
                                      toolTip:@"Mount or unmount the selected volume"];
        return _unmountToolbarItem;
    }
    if ([itemIdentifier isEqualToString:kDUToolbarInfoId]) {
        _infoToolbarItem = [self makeButtonToolbarItemWithId:itemIdentifier
                                                       label:@"Info"
                                                    iconKind:DUIconKindToolbarInfo
                                                      action:@selector(showInfoPanel:)
                                                     enabled:NO
                                                     toolTip:@"Show detailed disk information"];
        return _infoToolbarItem;
    }
    return nil;
}

- (BOOL)validateToolbarItem:(NSToolbarItem *)item {
    NSString *ident = [item itemIdentifier];
    if ([ident isEqualToString:kDUToolbarFirstAidId] ||
        [ident isEqualToString:kDUToolbarPartitionId] ||
        [ident isEqualToString:kDUToolbarEraseId] || [ident isEqualToString:kDUToolbarRestoreId] ||
        [ident isEqualToString:kDUToolbarVolumeId]) {
        return NO;
    }
    if ([ident isEqualToString:kDUToolbarInfoId]) {
        return [self selectedItem] != nil;
    }
    if ([ident isEqualToString:kDUToolbarUnmountId]) {
        DUDiskItem *sel = [self selectedItem];
        if (sel == nil || _operationInProgress) {
            return NO;
        }
        return sel.isMounted ? [_diskManager canUnmountItem:sel] : [_diskManager canMountItem:sel];
    }
    return YES;
}

- (void)disabledToolbarAction:(id)sender {
    (void)sender;
}

#pragma mark - Split View & Detail Content

- (void)setupContentViewForWindow:(NSWindow *)window {
    NSView *content = [window contentView];
    NSRect bounds = [content bounds];
    BOOL dark = DUIsDarkAppearance(content);

    _splitView = [[NSSplitView alloc] initWithFrame:bounds];
    [_splitView setVertical:YES];
    [_splitView setDividerStyle:NSSplitViewDividerStyleThin];
    [_splitView setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
    [_splitView setDelegate:self];
    [content addSubview:_splitView];

    /* Left pane: Sidebar */
    NSRect sidebarFrame = NSMakeRect(0.0, 0.0, kDUSidebarDefaultWidth, bounds.size.height);
    _sidebarScrollView = [[NSScrollView alloc] initWithFrame:sidebarFrame];
    [_sidebarScrollView setHasVerticalScroller:YES];
    [_sidebarScrollView setHasHorizontalScroller:NO];
    [_sidebarScrollView setAutohidesScrollers:YES];
    [_sidebarScrollView setBorderType:NSNoBorder];
    [_sidebarScrollView setDrawsBackground:YES];
    [_sidebarScrollView setBackgroundColor:DUSidebarBgColor(dark)];

    _outlineView = [[NSOutlineView alloc] initWithFrame:[_sidebarScrollView bounds]];
    [_outlineView setHeaderView:nil];
    [_outlineView setAllowsMultipleSelection:NO];
    [_outlineView setAllowsEmptySelection:NO];
    [_outlineView setSelectionHighlightStyle:NSTableViewSelectionHighlightStyleSourceList];
    [_outlineView setIndentationPerLevel:kDUSidebarIndentPerLevel];
    [_outlineView setIntercellSpacing:NSMakeSize(0.0, 2.0)];
    [_outlineView setFloatsGroupRows:NO];
    [_outlineView setBackgroundColor:DUSidebarBgColor(dark)];

    NSTableColumn *col = [[NSTableColumn alloc] initWithIdentifier:@"DiskColumn"];
    [col setWidth:kDUSidebarDefaultWidth];
    [col setResizingMask:NSTableColumnAutoresizingMask];
    [_outlineView addTableColumn:col];
    [_outlineView setOutlineTableColumn:col];
    [_outlineView setColumnAutoresizingStyle:NSTableViewUniformColumnAutoresizingStyle];
    [_outlineView setDataSource:self];
    [_outlineView setDelegate:self];

    [_sidebarScrollView setDocumentView:_outlineView];
    [_splitView addSubview:_sidebarScrollView];

    /* Right pane: Detail Canvas */
    NSRect detailFrame =
        NSMakeRect(kDUSidebarDefaultWidth + 1.0, 0.0,
                   MAX(kDUDetailMinWidth, bounds.size.width - kDUSidebarDefaultWidth - 1.0),
                   bounds.size.height);
    _detailView = [[DUDetailContentView alloc] initWithFrame:detailFrame];
    __weak DUMainWindowController *weakSelf = self;
    _detailView.onLayout = ^(NSSize size) {
        [weakSelf layoutDetailViewsForSize:size];
    };
    [_splitView addSubview:_detailView];
    [_splitView setPosition:kDUSidebarDefaultWidth ofDividerAtIndex:0];

    [self buildDetailSubviews];
    [self layoutDetailViewsForSize:[_detailView bounds].size];
}

- (void)buildDetailSubviews {
    _emptyStateLabel =
        DUMakeLabel(@"No Disk Selected", 16.0, NSFontWeightRegular, [NSColor secondaryLabelColor]);
    [_emptyStateLabel setAlignment:NSTextAlignmentCenter];
    [_detailView addSubview:_emptyStateLabel];

    _heroIconView = [[NSImageView alloc] initWithFrame:NSZeroRect];
    [_heroIconView setImageScaling:NSImageScaleProportionallyUpOrDown];
    [_detailView addSubview:_heroIconView];

    _titleLabel = DUMakeLabel(@"", kDUDetailTitleFontSize, NSFontWeightBold, [NSColor labelColor]);
    [_detailView addSubview:_titleLabel];

    _subtitle1Label = DUMakeLabel(@"", kDUDetailSubtitle1FontSize, NSFontWeightRegular,
                                  [NSColor secondaryLabelColor]);
    [_detailView addSubview:_subtitle1Label];

    _subtitle2Label = DUMakeLabel(@"", kDUDetailSubtitle2FontSize, NSFontWeightRegular,
                                  [NSColor secondaryLabelColor]);
    [_detailView addSubview:_subtitle2Label];

    _capacityBoxView = [[DUCapacityBoxView alloc] initWithFrame:NSZeroRect];
    [_detailView addSubview:_capacityBoxView];

    _headerDivider = [[DUHeaderDividerView alloc] initWithFrame:NSZeroRect];
    [_detailView addSubview:_headerDivider];

    _usageBarView = [[DUUsageBarView alloc] initWithFrame:NSZeroRect];
    [_detailView addSubview:_usageBarView];

    _detailsTableView = [[DUDetailsTableView alloc] initWithFrame:NSZeroRect];
    _detailsTableView.leftLabels = @[
        @"Location:",
        @"Connection:",
        @"Mount Point:",
        @"Capacity:",
        @"Available:",
    ];
    _detailsTableView.rightLabels = @[
        @"Device:",
        @"Type:",
        @"Partition Map:",
        @"Writable:",
        @"Startup Disk:",
    ];
    [_detailView addSubview:_detailsTableView];

    _statusLabel = DUMakeLabel(@"", 12.0, NSFontWeightRegular, [NSColor secondaryLabelColor]);
    [_detailView addSubview:_statusLabel];
}

- (void)layoutDetailViewsForSize:(NSSize)size {
    CGFloat contentX = kDUDetailMarginX;
    CGFloat contentW = MAX(200.0, size.width - (kDUDetailMarginX * 2.0));
    CGFloat y = kDUDetailTopInset;

    [_emptyStateLabel setFrame:NSMakeRect(contentX, floor(size.height * 0.45), contentW, 24.0)];

    /* Hero icon on the left */
    [_heroIconView setFrame:NSMakeRect(contentX, y, kDUDetailHeroIconSize, kDUDetailHeroIconSize)];

    /* Outlined capacity box + uppercase caption pinned to right edge */
    CGFloat capX = contentX + contentW - kDUCapacityBoxWidth;
    CGFloat capTotalH =
        kDUCapacityBoxHeight + kDUCapacityBoxCaptionGap + kDUCapacityBoxCaptionHeight;
    [_capacityBoxView setFrame:NSMakeRect(capX, y + 4.0, kDUCapacityBoxWidth, capTotalH)];

    /* Header text column strictly bounded before capacity box so long names never overlap */
    CGFloat textX = contentX + kDUDetailHeroIconSize + kDUDetailHeroTextGap;
    CGFloat textW = MAX(60.0, capX - kDUCapacityBoxMinGapFromTitle - textX);

    [_titleLabel setFrame:NSMakeRect(textX, y - 2.0, textW, kDUDetailTitleHeight)];
    CGFloat sub1Y = y - 2.0 + kDUDetailTitleHeight + kDUDetailSubtitle1Gap;
    [_subtitle1Label setFrame:NSMakeRect(textX, sub1Y, textW, kDUDetailSubtitle1Height)];
    CGFloat sub2Y = sub1Y + kDUDetailSubtitle1Height + kDUDetailSubtitle2Gap;
    [_subtitle2Label setFrame:NSMakeRect(textX, sub2Y, textW, kDUDetailSubtitle2Height)];

    CGFloat headerBottom = MAX(y + kDUDetailHeroIconSize, sub2Y + kDUDetailSubtitle2Height);
    y = headerBottom + kDUHeaderBottomGap;

    /* Header separator hairline */
    [_headerDivider setFrame:NSMakeRect(contentX, y, contentW, kDUDetailDividerHeight)];
    y += kDUDetailDividerHeight + kDUUsageBarTopGap;

    /* Usage bar + 3-column legend */
    [_usageBarView setFrame:NSMakeRect(contentX, y, contentW, kDUUsageBarViewHeight)];
    y += kDUUsageBarViewHeight + kDUDetailsTableTopGap;

    /* Outlined 5-row two-column details table */
    [_detailsTableView setFrame:NSMakeRect(contentX, y, contentW, kDUDetailsTableTotalHeight)];
    y += kDUDetailsTableTotalHeight + kDUStatusTopGap;

    /* Optional operation status line */
    [_statusLabel setFrame:NSMakeRect(contentX, y, contentW, kDUStatusHeight)];
}

#pragma mark - State Updates

- (void)setDetailControlsHidden:(BOOL)hidden {
    [_emptyStateLabel setHidden:!hidden];
    [_heroIconView setHidden:hidden];
    [_titleLabel setHidden:hidden];
    [_subtitle1Label setHidden:hidden];
    [_subtitle2Label setHidden:hidden];
    [_capacityBoxView setHidden:hidden];
    [_headerDivider setHidden:hidden];
    [_usageBarView setHidden:hidden];
    [_detailsTableView setHidden:hidden];
}

- (void)updateDetailForItem:(DUDiskItem *)item {
    if (item == nil) {
        [self setDetailControlsHidden:YES];
        [_usageBarView setDiskItem:nil];
        [_infoController updateWithDiskItem:nil];
        return;
    }

    BOOL dark = DUIsDarkAppearance(_detailView);
    [self setDetailControlsHidden:NO];

    [_heroIconView setImage:[DUIconFactory iconForDiskItem:item
                                                      size:kDUDetailHeroIconSize
                                                      dark:dark]];
    [_titleLabel setStringValue:item.displayName ?: @""];
    [_subtitle1Label setStringValue:item.subtitleLine1 ?: @""];
    [_subtitle2Label setStringValue:item.subtitleLine2 ?: @""];

    uint64_t totalCap = item.hasUsageStats ? item.capacityBytes : item.mediaSizeBytes;
    NSString *capacityStr = [DUDiskItem formatByteCount:totalCap];
    [_capacityBoxView setValueText:capacityStr ?: @"—"];
    [_capacityBoxView setCaptionText:item.capacityBoxCaption ?: @""];

    [_usageBarView setDiskItem:item];

    NSString *availStr =
        item.hasUsageStats ? [DUDiskItem formatByteCount:item.availableBytes] : @"—";
    NSString *mountStr =
        (item.isMounted && [item.mountPath length] > 0) ? item.mountPath : @"Not Mounted";
    NSString *fsStr =
        ([item.volumeType length] > 0)
            ? item.volumeType
            : (([item.volumeKind length] > 0) ? item.volumeKind
                                              : (item.isWhole ? @"Physical Disk" : @"—"));
    NSString *bootStr = item.isBootVolume ? @"Yes" : (item.isOnBootDisk ? @"Boot Disk" : @"No");

    _detailsTableView.leftValues = @[
        item.locationDescription ?: @"—",
        item.connectionDescription ?: @"—",
        mountStr,
        capacityStr ?: @"—",
        availStr,
    ];
    _detailsTableView.rightValues = @[
        item.bsdName ?: @"—",
        fsStr,
        item.partitionMapDescription ?: @"—",
        item.isWritable ? @"Yes" : @"No",
        bootStr,
    ];
    [_detailsTableView setNeedsDisplay:YES];

    [_infoController updateWithDiskItem:item];
}

- (void)updateToolbarState {
    DUDiskItem *item = [self selectedItem];

    if (_viewOnlyVolumesItem != nil) {
        [_viewOnlyVolumesItem setState:(_diskManager.viewMode == DUDiskViewModeOnlyVolumes)
                                           ? NSControlStateValueOn
                                           : NSControlStateValueOff];
    }
    if (_viewAllDevicesItem != nil) {
        [_viewAllDevicesItem setState:(_diskManager.viewMode == DUDiskViewModeAllDevices)
                                          ? NSControlStateValueOn
                                          : NSControlStateValueOff];
    }
    if (_viewToggleSidebarItem != nil) {
        [_viewToggleSidebarItem setTitle:_isSidebarHidden ? @"Show Sidebar" : @"Hide Sidebar"];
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
    BOOL dark = DUIsDarkAppearance(_detailView);
    [_sidebarScrollView setBackgroundColor:DUSidebarBgColor(dark)];
    [_outlineView setBackgroundColor:DUSidebarBgColor(dark)];
    [self reloadSidebarPreservingSelection];
    [_detailView setNeedsDisplay:YES];
    [_capacityBoxView setNeedsDisplay:YES];
    [_headerDivider setNeedsDisplay:YES];
    [_usageBarView setNeedsDisplay:YES];
    [_detailsTableView setNeedsDisplay:YES];
    [_infoController updateWithDiskItem:[self selectedItem]];
}

#pragma mark - NSWindowDelegate

- (void)windowDidBecomeMain:(NSNotification *)notification {
    (void)notification;
    [_outlineView setNeedsDisplay:YES];
    [_detailView setNeedsDisplay:YES];
}

- (void)windowDidResignMain:(NSNotification *)notification {
    (void)notification;
    [_outlineView setNeedsDisplay:YES];
    [_detailView setNeedsDisplay:YES];
}

#pragma mark - DUDiskManagerDelegate

- (void)diskManagerDidUpdateDisks:(DUDiskManager *)manager {
    (void)manager;
    [self reloadSidebarPreservingSelection];
}

#pragma mark - Actions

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
    [self updateToolbarState];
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
        NSTextField *header = DUMakeLabel(section.title, kDUSidebarGroupFontSize,
                                          NSFontWeightSemibold, [NSColor secondaryLabelColor]);
        [header setFrame:NSMakeRect(kDUSidebarCellLeftInset, kDUSidebarGroupTopInset,
                                    width - (kDUSidebarCellLeftInset * 2.0),
                                    kDUSidebarGroupRowHeight - (kDUSidebarGroupTopInset * 2.0))];
        [header setAutoresizingMask:NSViewWidthSizable];
        [container addSubview:header];
        return container;
    }

    if ([item isKindOfClass:[DUDiskItem class]]) {
        DUDiskItem *disk = (DUDiskItem *)item;
        BOOL dark = DUIsDarkAppearance(outlineView);
        BOOL dimmed = (!disk.isWhole && !disk.isMounted);
        BOOL showEject = [_diskManager canEjectItem:disk];
        NSImage *icon = [DUIconFactory iconForDiskItem:disk size:kDUSidebarIconSize dark:dark];
        NSString *suffix = nil;
        if (dimmed) {
            suffix = @"Unmounted";
        }
        NSRect rowFrame = NSMakeRect(0.0, 0.0, width, kDUSidebarItemRowHeight);
        return [[DUSidebarRowCellView alloc] initWithFrame:rowFrame
                                                     title:disk.displayName
                                                    suffix:suffix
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
