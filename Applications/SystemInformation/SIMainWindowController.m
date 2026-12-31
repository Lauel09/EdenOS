/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import "SIMainWindowController.h"
#import "SIIconFactory.h"
#import "SILayoutMetrics.h"

static NSString *const kSIZoomScaleDefaultsKey = @"SIZoomScale";

@interface SIMainWindow : NSWindow
@end

@implementation SIMainWindow

- (BOOL)performKeyEquivalent:(NSEvent *)event {
    NSEventModifierFlags mods =
        [event modifierFlags] & (NSEventModifierFlagCommand | NSEventModifierFlagOption |
                                  NSEventModifierFlagControl);
    if (mods == NSEventModifierFlagCommand) {
        NSString *chars = [event charactersIgnoringModifiers];
        id wc = [self windowController];
        if ([wc isKindOfClass:[SIMainWindowController class]]) {
            SIMainWindowController *ctrl = (SIMainWindowController *)wc;
            if ([chars isEqualToString:@"+"] || [chars isEqualToString:@"="]) {
                [ctrl zoomIn:self];
                return YES;
            }
            if ([chars isEqualToString:@"-"] || [chars isEqualToString:@"_"]) {
                [ctrl zoomOut:self];
                return YES;
            }
            if ([chars isEqualToString:@"0"]) {
                [ctrl resetZoom:self];
                return YES;
            }
        }
    }
    return [super performKeyEquivalent:event];
}

@end

#pragma mark - SISidebarRowView

@interface SISidebarRowView : NSTableRowView
@end

@implementation SISidebarRowView

- (void)refreshRowStateDisplay {
    for (NSView *sub in [self subviews]) {
        [sub setNeedsDisplay:YES];
    }
}

- (void)setSelected:(BOOL)selected {
    [super setSelected:selected];
    [self refreshRowStateDisplay];
}

- (void)setEmphasized:(BOOL)emphasized {
    [super setEmphasized:emphasized];
    [self refreshRowStateDisplay];
}

- (void)drawBackgroundInRect:(NSRect)dirtyRect {
    BOOL dark = SIIsDarkAppearance(self);
    [SIPaneBackgroundColor(dark) setFill];
    NSRectFill(dirtyRect);
}

- (void)drawSelectionInRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    if (![self isSelected] ||
        [self selectionHighlightStyle] == NSTableViewSelectionHighlightStyleNone) {
        return;
    }
    BOOL dark = SIIsDarkAppearance(self);
    BOOL active = [self isEmphasized];
    [SISidebarSelectedFillColor(dark, active) setFill];
    NSRectFill([self bounds]);
}

@end

#pragma mark - SISidebarDisclosureView

/* Filled Catalina-style disclosure triangles for System Information only.
 * The shared NSOutlineView keeps its Harmony chevrons for every other app. */
@interface SISidebarDisclosureView : NSView {
    NSOutlineView *_outlineView;
    id _item;
    BOOL _expanded;
}
- (instancetype)initWithFrame:(NSRect)frame
                  outlineView:(NSOutlineView *)outlineView
                         item:(id)item
                     expanded:(BOOL)expanded;
@end

@implementation SISidebarDisclosureView

- (instancetype)initWithFrame:(NSRect)frame
                  outlineView:(NSOutlineView *)outlineView
                         item:(id)item
                     expanded:(BOOL)expanded {
    self = [super initWithFrame:frame];
    if (self) {
        _outlineView = outlineView;
        _item = item;
        _expanded = expanded;
    }
    return self;
}

- (BOOL)isFlipped {
    return YES;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    /* AppKit's outline disclosure slot starts at x=6 pt in row coordinates;
     * place the triangle at the measured macOS x=7.5 pt (SILayoutMetrics.h). */
    CGFloat x0 = NSMinX(b) + (kSISidebarTriangleLeft - 6.0);
    CGFloat cy = NSMidY(b);
    CGFloat w = kSISidebarTriangleWidth;
    CGFloat h = kSISidebarTriangleHeight;

    NSTableRowView *rowView = nil;
    NSView *sv = [self superview];
    if ([sv isKindOfClass:[NSTableRowView class]]) {
        rowView = (NSTableRowView *)sv;
    }
    BOOL selected = rowView ? [rowView isSelected] : NO;
    BOOL active = rowView ? [rowView isEmphasized] : YES;
    BOOL dark = SIIsDarkAppearance(self);
    NSColor *fill = SISidebarTriangleColor(dark, selected, active);
    [fill setFill];

    NSBezierPath *triangle = [NSBezierPath bezierPath];
    if (_expanded) {
        [triangle moveToPoint:NSMakePoint(x0, cy - (h * 0.5))];
        [triangle lineToPoint:NSMakePoint(x0 + w, cy - (h * 0.5))];
        [triangle lineToPoint:NSMakePoint(x0 + (w * 0.5), cy + (h * 0.5))];
    } else {
        CGFloat rw = h;
        CGFloat rh = w;
        [triangle moveToPoint:NSMakePoint(x0, cy - (rh * 0.5))];
        [triangle lineToPoint:NSMakePoint(x0 + rw, cy)];
        [triangle lineToPoint:NSMakePoint(x0, cy + (rh * 0.5))];
    }
    [triangle closePath];
    [triangle setLineJoinStyle:NSRoundLineJoinStyle];
    [triangle setLineWidth:1.0];
    [triangle fill];
}

- (void)mouseDown:(NSEvent *)event {
    (void)event;
    if (_outlineView != nil && _item != nil) {
        if ([_outlineView isItemExpanded:_item]) {
            [_outlineView collapseItem:_item];
        } else {
            [_outlineView expandItem:_item];
        }
    }
}

@end

#pragma mark - SISidebarOutlineView

@interface NSOutlineView (SIEdenOutlinePrivateHook)
- (void)_configureCellView:(NSView *)cellView
                 inRowView:(NSTableRowView *)rowView
                 forColumn:(NSInteger)colIndex
                       row:(NSInteger)row;
@end

@interface SISidebarOutlineView : NSOutlineView
@end

@implementation SISidebarOutlineView

- (void)_configureCellView:(NSView *)cellView
                 inRowView:(NSTableRowView *)rowView
                 forColumn:(NSInteger)colIndex
                       row:(NSInteger)row {
    [super _configureCellView:cellView inRowView:rowView forColumn:colIndex row:row];
    NSArray<NSView *> *subviews = [[rowView subviews] copy];
    for (NSView *sub in subviews) {
        if (![NSStringFromClass([sub class]) isEqualToString:@"_EdenOutlineDisclosureView"]) {
            continue;
        }
        NSRect frame = [sub frame];
        [sub removeFromSuperview];
        id item = [self itemAtRow:row];
        if (item != nil) {
            SISidebarDisclosureView *tri =
                [[SISidebarDisclosureView alloc] initWithFrame:frame
                                                   outlineView:self
                                                          item:item
                                                      expanded:[self isItemExpanded:item]];
            [rowView addSubview:tri];
        }
        break;
    }
}

@end

#pragma mark - SISidebarCellView

@interface SISidebarCellView : NSTableCellView
@end

@implementation SISidebarCellView

- (void)setBackgroundStyle:(NSBackgroundStyle)backgroundStyle {
    [super setBackgroundStyle:backgroundStyle];
    [self updateTextColor];
}

- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    [self updateTextColor];
}

- (void)updateTextColor {
    BOOL dark = SIIsDarkAppearance(self);
    BOOL emphasized = ([self backgroundStyle] == NSBackgroundStyleEmphasized);
    NSTableRowView *rowView = nil;
    NSView *sv = [self superview];
    if ([sv isKindOfClass:[NSTableRowView class]]) {
        rowView = (NSTableRowView *)sv;
    }
    BOOL selected = rowView ? [rowView isSelected] : emphasized;
    BOOL active = rowView ? [rowView isEmphasized] : emphasized;
    [[self textField] setTextColor:SISidebarTextColor(dark, selected, active)];
}

@end

#pragma mark - SIBottomBarView

@interface SIBottomBarView : NSView
@property (nonatomic, copy) NSString *computerName;
@property (nonatomic, copy) NSString *sectionTitle;
@property (nonatomic, assign) BOOL isPortable;
@property (nonatomic, assign) CGFloat fontSize;
@end

@implementation SIBottomBarView

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        _fontSize = kSIBottomBarFontSize;
    }
    return self;
}

- (BOOL)isFlipped {
    return YES;
}

- (void)setComputerName:(NSString *)computerName {
    _computerName = [computerName copy];
    [self setNeedsDisplay:YES];
}

- (void)setSectionTitle:(NSString *)sectionTitle {
    _sectionTitle = [sectionTitle copy];
    [self setNeedsDisplay:YES];
}

- (void)setIsPortable:(BOOL)isPortable {
    _isPortable = isPortable;
    [self setNeedsDisplay:YES];
}

- (void)setFontSize:(CGFloat)fontSize {
    _fontSize = fontSize;
    [self setNeedsDisplay:YES];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    BOOL dark = SIIsDarkAppearance(self);
    NSRect bounds = [self bounds];

    [SIDividerColor(dark) setFill];
    NSRectFill(NSMakeRect(0.0, 0.0, bounds.size.width, kSIBottomBarBorderHeight));

    NSRect bodyRect = NSMakeRect(0.0, kSIBottomBarBorderHeight, bounds.size.width,
                                 MAX(0.0, bounds.size.height - kSIBottomBarBorderHeight));
    [SIBottomBarFillColor(dark) setFill];
    NSRectFill(bodyRect);

    CGFloat iconY = kSIBottomBarBorderHeight +
                    floor((kSIBottomBarContentHeight - kSIBottomBarIconHeight) * 0.5);
    NSRect iconRect =
        NSMakeRect(kSIBottomBarIconX, iconY, kSIBottomBarIconWidth, kSIBottomBarIconHeight);
    [SIIconFactory drawComputerIconInRect:iconRect portable:self.isPortable dark:dark];

    NSString *comp = self.computerName.length > 0 ? self.computerName : @"localhost";
    NSString *sec = self.sectionTitle.length > 0 ? self.sectionTitle : @"Hardware";
    NSString *crumb = [NSString stringWithFormat:@"%@ \u203A %@", comp, sec];

    CGFloat effectiveFontSize = _fontSize > 0.0 ? _fontSize : kSIBottomBarFontSize;
    NSFont *font = [NSFont systemFontOfSize:effectiveFontSize weight:NSFontWeightRegular];
    NSMutableParagraphStyle *pStyle = [[NSMutableParagraphStyle alloc] init];
    [pStyle setLineBreakMode:NSLineBreakByTruncatingTail];
    NSDictionary *attrs = @{
        NSFontAttributeName : font,
        NSForegroundColorAttributeName : SIBottomBarTextColor(dark),
        NSParagraphStyleAttributeName : pStyle,
    };
    NSSize ts = [crumb sizeWithAttributes:attrs];
    CGFloat textY = kSIBottomBarBorderHeight +
                    floor(((kSIBottomBarContentHeight - ts.height) * 0.5) * 2.0) / 2.0;
    NSRect textRect =
        NSMakeRect(kSIBottomBarLabelX, textY,
                   MAX(0.0, bounds.size.width - kSIBottomBarLabelX - 10.0), ts.height + 1.0);
    [crumb drawInRect:textRect withAttributes:attrs];
}

@end

#pragma mark - SISplitView

@interface SISplitView : NSSplitView
@end

@implementation SISplitView

- (CGFloat)dividerThickness {
    return kSIDividerThickness;
}

- (void)drawDividerInRect:(NSRect)rect {
    BOOL dark = SIIsDarkAppearance(self);
    [SIDividerColor(dark) setFill];
    NSRectFill(rect);
}

@end

#pragma mark - SIMainWindowController

@interface SIMainWindowController () {
    SIHardwareModel *_model;
    SISplitView *_splitView;
    NSScrollView *_sidebarScrollView;
    NSOutlineView *_outlineView;
    NSScrollView *_detailScrollView;
    NSTextView *_detailTextView;
    SIBottomBarView *_bottomBar;
    BOOL _suppressSelectionChange;
    CGFloat _zoomScale;
}
@end

@implementation SIMainWindowController

@synthesize zoomScale = _zoomScale;

- (instancetype)initWithModel:(SIHardwareModel *)model {
    NSRect contentRect =
        NSMakeRect(120.0, 140.0, kSIWindowDefaultWidth, kSIWindowDefaultContentHeight);
    NSWindowStyleMask style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                              NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
    NSWindow *win = [[SIMainWindow alloc] initWithContentRect:contentRect
                                                    styleMask:style
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
    NSString *winTitle = model.hardwareOverview.modelName.length > 0
                             ? model.hardwareOverview.modelName
                             : @"System Information";
    [win setTitle:winTitle];
    [win setMinSize:NSMakeSize(kSIWindowMinWidth, kSIWindowMinHeight)];
    [win setReleasedWhenClosed:NO];
    [win center];

    self = [super initWithWindow:win];
    if (self) {
        _model = model;
        NSUserDefaults *defaults = [NSUserDefaults standardUserDefaults];
        if ([defaults objectForKey:kSIZoomScaleDefaultsKey] != nil) {
            _zoomScale = (CGFloat)SIZoomClampScale([defaults doubleForKey:kSIZoomScaleDefaultsKey]);
        } else {
            _zoomScale = (CGFloat)kSIZoomScaleDefault;
        }
        [win setDelegate:self];
        [self buildContentHierarchyForWindow:win];
        [self reloadSidebarPreservingIdentifier:@"hardware"];
        SISidebarNode *initial = [self selectedNode] ?: _model.rootGroups.firstObject;
        [self renderDetailForNode:initial];
        [win setInitialFirstResponder:_outlineView];
        [win makeFirstResponder:_outlineView];
    }
    return self;
}

- (void)buildContentHierarchyForWindow:(NSWindow *)window {
    NSView *root = [window contentView];
    NSRect bounds = [root bounds];
    BOOL dark = SIIsDarkAppearance(root);
    SIZoomScaledMetrics zm = SIZoomComputeMetrics((double)_zoomScale);

    _bottomBar = [[SIBottomBarView alloc]
        initWithFrame:NSMakeRect(0.0, 0.0, bounds.size.width, kSIBottomBarTotalHeight)];
    [_bottomBar setAutoresizingMask:NSViewWidthSizable | NSViewMaxYMargin];
    [_bottomBar setComputerName:_model.hardwareOverview.computerName];
    [_bottomBar setSectionTitle:@"Hardware"];
    [_bottomBar setIsPortable:_model.hardwareOverview.isPortable];
    [_bottomBar setFontSize:(CGFloat)zm.bottomBarFontSize];
    [root addSubview:_bottomBar];

    CGFloat splitH = MAX(0.0, bounds.size.height - kSIBottomBarTotalHeight);
    _splitView = [[SISplitView alloc]
        initWithFrame:NSMakeRect(0.0, kSIBottomBarTotalHeight, bounds.size.width, splitH)];
    [_splitView setVertical:YES];
    [_splitView setDividerStyle:NSSplitViewDividerStyleThin];
    [_splitView setDelegate:self];
    [_splitView setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];

    NSRect sbFrame = NSMakeRect(0.0, 0.0, kSISidebarDefaultWidth, splitH);
    _sidebarScrollView = [[NSScrollView alloc] initWithFrame:sbFrame];
    [_sidebarScrollView setBorderType:NSNoBorder];
    [_sidebarScrollView setScrollerStyle:NSScrollerStyleOverlay];
    [_sidebarScrollView setHasVerticalScroller:NO];
    [_sidebarScrollView setHasHorizontalScroller:NO];
    [_sidebarScrollView setAutohidesScrollers:YES];
    [_sidebarScrollView setDrawsBackground:YES];
    [_sidebarScrollView setBackgroundColor:SIPaneBackgroundColor(dark)];

    _outlineView = [[SISidebarOutlineView alloc] initWithFrame:[_sidebarScrollView bounds]];
    [_outlineView setHeaderView:nil];
    [_outlineView setStyle:NSTableViewStylePlain];
    [_outlineView setSelectionHighlightStyle:NSTableViewSelectionHighlightStyleRegular];
    [_outlineView setRowHeight:(CGFloat)zm.sidebarRowHeight];
    [_outlineView setIntercellSpacing:NSMakeSize(0.0, 0.0)];
    [_outlineView setIndentationPerLevel:(kSISidebarChildLabelX - kSISidebarGroupLabelX)];
    [_outlineView setIndentationMarkerFollowsCell:YES];
    [_outlineView setFloatsGroupRows:NO];
    [_outlineView setAllowsMultipleSelection:NO];
    [_outlineView setAllowsEmptySelection:NO];
    [_outlineView setBackgroundColor:SIPaneBackgroundColor(dark)];

    NSTableColumn *col = [[NSTableColumn alloc] initWithIdentifier:@"SISidebarColumn"];
    [col setWidth:kSISidebarDefaultWidth];
    [col setMinWidth:80.0];
    [col setEditable:NO];
    [_outlineView addTableColumn:col];
    [_outlineView setOutlineTableColumn:col];
    [_outlineView setColumnAutoresizingStyle:NSTableViewUniformColumnAutoresizingStyle];
    [_outlineView setDataSource:self];
    [_outlineView setDelegate:self];
    [_sidebarScrollView setDocumentView:_outlineView];

    CGFloat detailW =
        MAX(kSIDetailMinWidth, bounds.size.width - kSISidebarDefaultWidth - kSIDividerThickness);
    NSRect detailFrame = NSMakeRect(0.0, 0.0, detailW, splitH);
    _detailScrollView = [[NSScrollView alloc] initWithFrame:detailFrame];
    [_detailScrollView setBorderType:NSNoBorder];
    [_detailScrollView setHasVerticalScroller:YES];
    [[_detailScrollView verticalScroller] setArrowsPosition:NSScrollerArrowsNone];
    [_detailScrollView setHasHorizontalScroller:NO];
    [_detailScrollView setAutohidesScrollers:YES];
    [_detailScrollView setDrawsBackground:YES];
    [_detailScrollView setBackgroundColor:SIPaneBackgroundColor(dark)];

    NSSize detailContentSize = [_detailScrollView contentSize];
    _detailTextView = [[NSTextView alloc]
        initWithFrame:NSMakeRect(0.0, 0.0, detailContentSize.width, detailContentSize.height)];
    [_detailTextView setMinSize:NSMakeSize(0.0, detailContentSize.height)];
    [_detailTextView setMaxSize:NSMakeSize(FLT_MAX, FLT_MAX)];
    [_detailTextView setVerticallyResizable:YES];
    [_detailTextView setHorizontallyResizable:NO];
    [_detailTextView setAutoresizingMask:NSViewWidthSizable];
    [_detailTextView setEditable:NO];
    [_detailTextView setSelectable:YES];
    [_detailTextView setRichText:YES];
    [_detailTextView setDrawsBackground:YES];
    [_detailTextView setBackgroundColor:SIPaneBackgroundColor(dark)];
    [_detailTextView setTextContainerInset:NSMakeSize(kSIDetailHeadingX, kSIDetailTopPadding)];
    [[_detailTextView textContainer] setLineFragmentPadding:0.0];
    [[_detailTextView textContainer]
        setContainerSize:NSMakeSize(MAX(80.0, detailContentSize.width - (kSIDetailHeadingX * 2.0)),
                                    FLT_MAX)];
    [[_detailTextView textContainer] setWidthTracksTextView:YES];
    [_detailScrollView setDocumentView:_detailTextView];

    [_splitView addSubview:_sidebarScrollView];
    [_splitView addSubview:_detailScrollView];
    [_splitView adjustSubviews];
    [_splitView setPosition:kSISidebarDefaultWidth ofDividerAtIndex:0];

    [root addSubview:_splitView];
    [[self window] setInitialFirstResponder:_outlineView];
    [[self window] makeFirstResponder:_outlineView];
}

- (NSSet<NSString *> *)currentExpandedGroupIdentifiers {
    NSMutableSet<NSString *> *expanded = [NSMutableSet set];
    for (SISidebarNode *group in _model.rootGroups) {
        if ([_outlineView isItemExpanded:group] && group.identifier.length > 0) {
            [expanded addObject:group.identifier];
        }
    }
    return expanded;
}

- (void)reloadSidebarPreservingIdentifier:(NSString *)preferredId
                 expandedGroupIdentifiers:(nullable NSSet<NSString *> *)expandedIds {
    _suppressSelectionChange = YES;
    [_outlineView reloadData];
    for (SISidebarNode *group in _model.rootGroups) {
        if (expandedIds == nil || [expandedIds containsObject:group.identifier]) {
            [_outlineView expandItem:group expandChildren:NO];
        }
    }
    NSInteger targetRow = 0;
    if (preferredId.length > 0) {
        NSInteger count = [_outlineView numberOfRows];
        for (NSInteger r = 0; r < count; r++) {
            id item = [_outlineView itemAtRow:r];
            if ([item isKindOfClass:[SISidebarNode class]] &&
                [[(SISidebarNode *)item identifier] isEqualToString:preferredId]) {
                targetRow = r;
                break;
            }
        }
    }
    if ([_outlineView numberOfRows] > 0) {
        [_outlineView selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)targetRow]
                  byExtendingSelection:NO];
    }
    _suppressSelectionChange = NO;
}

- (void)reloadSidebarPreservingIdentifier:(NSString *)preferredId {
    [self reloadSidebarPreservingIdentifier:preferredId expandedGroupIdentifiers:nil];
}

#pragma mark - Rendering Detail Pane

- (void)renderDetailForNode:(SISidebarNode *)node {
    BOOL dark = SIIsDarkAppearance(_detailTextView);
    NSColor *textColor = SIDetailTextColor(dark);
    [_detailTextView setBackgroundColor:SIPaneBackgroundColor(dark)];
    [_detailScrollView setBackgroundColor:SIPaneBackgroundColor(dark)];

    NSArray<SIDetailSection *> *sections = [_model detailSectionsForNode:node];
    NSMutableAttributedString *doc = [[NSMutableAttributedString alloc] init];

    SIZoomScaledMetrics zm = SIZoomComputeMetrics((double)_zoomScale);

    NSFont *headingFont = [NSFont boldSystemFontOfSize:(CGFloat)zm.detailHeadingFontSize];
    NSFont *bodyFont = [NSFont systemFontOfSize:(CGFloat)zm.detailBodyFontSize
                                         weight:NSFontWeightRegular];

    CGFloat labelIndent = (kSIDetailLabelX - kSIDetailHeadingX) * (CGFloat)zm.scale;
    CGFloat valueTabX = (CGFloat)zm.valueTabX;

    NSMutableParagraphStyle *headingStyle = [[NSMutableParagraphStyle alloc] init];
    [headingStyle setFirstLineHeadIndent:0.0];
    [headingStyle setHeadIndent:0.0];
    [headingStyle setMinimumLineHeight:(CGFloat)zm.detailLineHeight];
    [headingStyle setMaximumLineHeight:(CGFloat)zm.detailLineHeight];
    [headingStyle setParagraphSpacing:(CGFloat)zm.detailHeadingAfterSpacing];

    NSTextTab *valueTab = [[NSTextTab alloc] initWithTextAlignment:NSTextAlignmentLeft
                                                          location:valueTabX
                                                           options:@{}];
    NSMutableParagraphStyle *rowStyle = [[NSMutableParagraphStyle alloc] init];
    [rowStyle setFirstLineHeadIndent:labelIndent];
    [rowStyle setHeadIndent:valueTabX];
    [rowStyle setTabStops:@[ valueTab ]];
    [rowStyle setMinimumLineHeight:(CGFloat)zm.detailLineHeight];
    [rowStyle setMaximumLineHeight:(CGFloat)zm.detailLineHeight];
    [rowStyle setParagraphSpacing:0.0];

    NSMutableParagraphStyle *emptyStyle = [[NSMutableParagraphStyle alloc] init];
    [emptyStyle setFirstLineHeadIndent:labelIndent];
    [emptyStyle setHeadIndent:labelIndent];
    [emptyStyle setMinimumLineHeight:(CGFloat)zm.detailLineHeight + 2.0];

    NSDictionary *headingAttrs = @{
        NSFontAttributeName : headingFont,
        NSForegroundColorAttributeName : textColor,
        NSParagraphStyleAttributeName : headingStyle,
    };
    NSDictionary *rowAttrs = @{
        NSFontAttributeName : bodyFont,
        NSForegroundColorAttributeName : textColor,
        NSParagraphStyleAttributeName : rowStyle,
    };
    NSDictionary *emptyAttrs = @{
        NSFontAttributeName : bodyFont,
        NSForegroundColorAttributeName : textColor,
        NSParagraphStyleAttributeName : emptyStyle,
    };

    for (NSUInteger sIdx = 0; sIdx < sections.count; sIdx++) {
        SIDetailSection *sec = sections[sIdx];
        if (sIdx > 0) {
            /* Terminate previous section and insert one blank separator line */
            [doc appendAttributedString:[[NSAttributedString alloc] initWithString:@"\n\n"
                                                                        attributes:rowAttrs]];
        }
        if (sec.heading.length > 0) {
            NSString *hLine = [NSString stringWithFormat:@"%@\n", sec.heading];
            [doc appendAttributedString:[[NSAttributedString alloc] initWithString:hLine
                                                                        attributes:headingAttrs]];
            /* Blank line below heading matching Catalina reference (13 pt vertical gap) */
            [doc appendAttributedString:[[NSAttributedString alloc] initWithString:@"\n"
                                                                        attributes:rowAttrs]];
        }
        if (sec.emptyMessage.length > 0 && sec.fields.count == 0) {
            [doc appendAttributedString:[[NSAttributedString alloc] initWithString:sec.emptyMessage
                                                                        attributes:emptyAttrs]];
            continue;
        }
        NSTextTab *labelTab = [[NSTextTab alloc] initWithTextAlignment:NSTextAlignmentLeft
                                                              location:labelIndent
                                                               options:@{}];
        NSMutableParagraphStyle *tabRowStyle = [rowStyle mutableCopy];
        [tabRowStyle setTabStops:@[ labelTab, valueTab ]];
        NSDictionary *tabRowAttrs = @{
            NSFontAttributeName : bodyFont,
            NSForegroundColorAttributeName : textColor,
            NSParagraphStyleAttributeName : tabRowStyle,
        };
        for (NSUInteger fIdx = 0; fIdx < sec.fields.count; fIdx++) {
            SIFieldPair *pair = sec.fields[fIdx];
            NSString *line = (fIdx + 1 < sec.fields.count)
                                 ? [NSString stringWithFormat:@"\t%@\t%@\n", pair.label, pair.value]
                                 : [NSString stringWithFormat:@"\t%@\t%@", pair.label, pair.value];
            [doc appendAttributedString:[[NSAttributedString alloc] initWithString:line
                                                                        attributes:tabRowAttrs]];
        }
    }

    [[_detailTextView textStorage] setAttributedString:doc];
    [_detailTextView scrollRangeToVisible:NSMakeRange(0, 0)];

    [_bottomBar setComputerName:_model.hardwareOverview.computerName];
    [_bottomBar setSectionTitle:node.title ?: @"Hardware"];
    [_bottomBar setIsPortable:_model.hardwareOverview.isPortable];
}

#pragma mark - Zoom Actions

- (void)applyZoomScale:(CGFloat)newScale persist:(BOOL)persist {
    CGFloat clamped = (CGFloat)SIZoomClampScale((double)newScale);
    if (fabs((double)clamped - (double)_zoomScale) < 0.0001 && persist) {
        return;
    }
    _zoomScale = clamped;
    if (persist) {
        [[NSUserDefaults standardUserDefaults] setDouble:(double)_zoomScale
                                                  forKey:kSIZoomScaleDefaultsKey];
    }

    SIZoomScaledMetrics zm = SIZoomComputeMetrics((double)_zoomScale);
    NSString *selId = [self selectedNode].identifier ?: @"hardware";
    NSSet<NSString *> *expandedIds = [self currentExpandedGroupIdentifiers];

    [_outlineView setRowHeight:(CGFloat)zm.sidebarRowHeight];
    [self reloadSidebarPreservingIdentifier:selId expandedGroupIdentifiers:expandedIds];
    [_bottomBar setFontSize:(CGFloat)zm.bottomBarFontSize];

    SISidebarNode *selNode = [self selectedNode] ?: _model.rootGroups.firstObject;
    [self renderDetailForNode:selNode];
}

- (IBAction)zoomIn:(id)sender {
    (void)sender;
    [self applyZoomScale:(CGFloat)SIZoomStepUp((double)_zoomScale) persist:YES];
}

- (IBAction)zoomOut:(id)sender {
    (void)sender;
    [self applyZoomScale:(CGFloat)SIZoomStepDown((double)_zoomScale) persist:YES];
}

- (IBAction)resetZoom:(id)sender {
    (void)sender;
    [self applyZoomScale:(CGFloat)SIZoomResetScale() persist:YES];
}

#pragma mark - Public Actions & Introspection

- (void)refreshInformation {
    NSString *selId = [self selectedNode].identifier ?: @"hardware";
    NSSet<NSString *> *expandedIds = [self currentExpandedGroupIdentifiers];
    [_model refresh];
    NSString *winTitle = _model.hardwareOverview.modelName.length > 0
                             ? _model.hardwareOverview.modelName
                             : @"System Information";
    [[self window] setTitle:winTitle];
    [self reloadSidebarPreservingIdentifier:selId expandedGroupIdentifiers:expandedIds];
    SISidebarNode *selNode = [self selectedNode] ?: _model.rootGroups.firstObject;
    [self renderDetailForNode:selNode];
}

- (void)refreshAppearance {
    NSString *selId = [self selectedNode].identifier ?: _model.rootGroups.firstObject.identifier;
    NSSet<NSString *> *expandedIds = [self currentExpandedGroupIdentifiers];
    BOOL dark = SIIsDarkAppearance([[self window] contentView]);
    [_sidebarScrollView setBackgroundColor:SIPaneBackgroundColor(dark)];
    [_outlineView setBackgroundColor:SIPaneBackgroundColor(dark)];
    [_detailScrollView setBackgroundColor:SIPaneBackgroundColor(dark)];
    [self reloadSidebarPreservingIdentifier:selId expandedGroupIdentifiers:expandedIds];
    [_splitView setNeedsDisplay:YES];
    [_bottomBar setNeedsDisplay:YES];
    SISidebarNode *selNode = [self selectedNode] ?: _model.rootGroups.firstObject;
    [self renderDetailForNode:selNode];
}

- (void)selectNodeWithIdentifier:(NSString *)identifier {
    if (identifier.length == 0) {
        return;
    }
    for (SISidebarNode *group in _model.rootGroups) {
        for (SISidebarNode *child in group.children) {
            if ([child.identifier isEqualToString:identifier]) {
                if (![_outlineView isItemExpanded:group]) {
                    [_outlineView expandItem:group expandChildren:NO];
                }
                break;
            }
        }
    }
    NSInteger count = [_outlineView numberOfRows];
    for (NSInteger r = 0; r < count; r++) {
        id item = [_outlineView itemAtRow:r];
        if ([item isKindOfClass:[SISidebarNode class]] &&
            [[(SISidebarNode *)item identifier] isEqualToString:identifier]) {
            [_outlineView selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)r]
                      byExtendingSelection:NO];
            [_outlineView scrollRowToVisible:r];
            [self renderDetailForNode:(SISidebarNode *)item];
            break;
        }
    }
}

- (SISidebarNode *)selectedNode {
    NSInteger row = [_outlineView selectedRow];
    if (row >= 0 && row < [_outlineView numberOfRows]) {
        id item = [_outlineView itemAtRow:row];
        if ([item isKindOfClass:[SISidebarNode class]]) {
            return (SISidebarNode *)item;
        }
    }
    return nil;
}

- (NSString *)renderedDetailPlainText {
    return [[_detailTextView string] copy] ?: @"";
}

#pragma mark - NSOutlineViewDataSource

- (NSInteger)outlineView:(NSOutlineView *)outlineView numberOfChildrenOfItem:(id)item {
    (void)outlineView;
    if (item == nil) {
        return (NSInteger)_model.rootGroups.count;
    }
    if ([item isKindOfClass:[SISidebarNode class]]) {
        return (NSInteger)[(SISidebarNode *)item children].count;
    }
    return 0;
}

- (id)outlineView:(NSOutlineView *)outlineView child:(NSInteger)index ofItem:(id)item {
    (void)outlineView;
    if (item == nil) {
        return _model.rootGroups[(NSUInteger)index];
    }
    if ([item isKindOfClass:[SISidebarNode class]]) {
        return [(SISidebarNode *)item children][(NSUInteger)index];
    }
    return nil;
}

- (BOOL)outlineView:(NSOutlineView *)outlineView isItemExpandable:(id)item {
    (void)outlineView;
    if ([item isKindOfClass:[SISidebarNode class]]) {
        SISidebarNode *node = (SISidebarNode *)item;
        return node.isGroup && node.children.count > 0;
    }
    return NO;
}

#pragma mark - NSOutlineViewDelegate

- (CGFloat)outlineView:(NSOutlineView *)outlineView heightOfRowByItem:(id)item {
    (void)outlineView;
    (void)item;
    return (CGFloat)SIZoomComputeMetrics((double)_zoomScale).sidebarRowHeight;
}

- (BOOL)outlineView:(NSOutlineView *)outlineView shouldSelectItem:(id)item {
    (void)outlineView;
    return [item isKindOfClass:[SISidebarNode class]];
}

- (NSTableRowView *)outlineView:(NSOutlineView *)outlineView rowViewForItem:(id)item {
    (void)outlineView;
    (void)item;
    return [[SISidebarRowView alloc] initWithFrame:NSZeroRect];
}

- (NSView *)outlineView:(NSOutlineView *)outlineView
     viewForTableColumn:(NSTableColumn *)tableColumn
                   item:(id)item {
    (void)tableColumn;
    if (![item isKindOfClass:[SISidebarNode class]]) {
        return nil;
    }
    SISidebarNode *node = (SISidebarNode *)item;
    CGFloat colW = [outlineView bounds].size.width;
    if (colW <= 0.0) {
        colW = kSISidebarDefaultWidth;
    }
    SIZoomScaledMetrics zm = SIZoomComputeMetrics((double)_zoomScale);
    CGFloat rowH = (CGFloat)zm.sidebarRowHeight;
    SISidebarCellView *cell =
        [[SISidebarCellView alloc] initWithFrame:NSMakeRect(0.0, 0.0, colW, rowH)];
    [cell setIdentifier:@"SISidebarCell"];

    /* Bold-free regular font scaled by zoomScale for both group and child rows */
    NSTextField *tf = [[NSTextField alloc]
        initWithFrame:NSMakeRect(0.0, 1.0, MAX(0.0, colW - kSISidebarRightInset), rowH - 2.0)];
    [tf setStringValue:node.title ?: @""];
    [tf setBezeled:NO];
    [tf setBordered:NO];
    [tf setDrawsBackground:NO];
    [tf setEditable:NO];
    [tf setSelectable:NO];
    [tf setRefusesFirstResponder:YES];
    [tf setFont:[NSFont systemFontOfSize:(CGFloat)zm.sidebarFontSize weight:NSFontWeightRegular]];
    [[tf cell] setLineBreakMode:NSLineBreakByTruncatingTail];
    [[tf cell] setWraps:NO];
    [tf setAutoresizingMask:NSViewWidthSizable];

    BOOL dark = SIIsDarkAppearance(outlineView);
    [tf setTextColor:SISidebarTextColor(dark, NO, YES)];
    [cell addSubview:tf];
    [cell setTextField:tf];
    return cell;
}

- (void)outlineViewSelectionDidChange:(NSNotification *)notification {
    (void)notification;
    if (_suppressSelectionChange) {
        return;
    }
    SISidebarNode *node = [self selectedNode];
    if (node) {
        [self renderDetailForNode:node];
    }
}

#pragma mark - NSWindowDelegate

- (void)windowDidBecomeKey:(NSNotification *)notification {
    (void)notification;
    [_outlineView setNeedsDisplay:YES];
}

- (void)windowDidResignKey:(NSNotification *)notification {
    (void)notification;
    [_outlineView setNeedsDisplay:YES];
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
    return MAX(proposedMinimumPosition, kSISidebarMinWidth);
}

- (CGFloat)splitView:(NSSplitView *)splitView
    constrainMaxCoordinate:(CGFloat)proposedMaximumPosition
               ofSubviewAt:(NSInteger)dividerIndex {
    (void)dividerIndex;
    CGFloat maxAllowed = [splitView bounds].size.width - kSIDetailMinWidth;
    return MIN(proposedMaximumPosition, MIN(kSISidebarMaxWidth, maxAllowed));
}

- (BOOL)splitView:(NSSplitView *)splitView shouldAdjustSizeOfSubview:(NSView *)view {
    (void)splitView;
    return view == _detailScrollView;
}

@end
