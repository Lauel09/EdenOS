/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSTrackingSeparatorToolbarItem.m -- Toolbar separator tracking a vertical
 * NSSplitView divider position using Harmony semantic tokens.
 */

#import <AppKit/NSTrackingSeparatorToolbarItem.h>
#import <AppKit/NSAppearance.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSSplitView.h>
#import <AppKit/NSToolbar.h>
#import <AppKit/NSToolbarView.h>
#import <CoreUI/HarmonyTheme.h>

@interface NSToolbar (NSTrackingSeparatorPrivate)
- (NSToolbarView *)_view;
@end

@interface NSToolbarItem (NSTrackingSeparatorPrivate)
- (NSSize)constrainedSize;
@end

@implementation NSTrackingSeparatorToolbarItem

+ (instancetype)trackingSeparatorToolbarItemWithIdentifier:(NSToolbarItemIdentifier)identifier
                                                 splitView:(NSSplitView *)splitView
                                              dividerIndex:(NSInteger)dividerIndex {
    NSTrackingSeparatorToolbarItem *item =
        [[[self alloc] initWithItemIdentifier:identifier] autorelease];
    [item setSplitView:splitView];
    [item setDividerIndex:dividerIndex];
    return item;
}

- (instancetype)initWithItemIdentifier:(NSString *)identifier {
    self = [super initWithItemIdentifier:identifier];
    if (self != nil) {
        _splitView = nil;
        _dividerIndex = 0;
        [self setLabel:@""];
        [self setEnabled:NO];
    }
    return self;
}

- (void)dealloc {
    if (_splitView != nil) {
        [[NSNotificationCenter defaultCenter]
            removeObserver:self
                      name:NSSplitViewDidResizeSubviewsNotification
                    object:_splitView];
        [_splitView release];
        _splitView = nil;
    }
    [super dealloc];
}

- (NSSplitView *)splitView {
    return _splitView;
}

- (void)setSplitView:(NSSplitView *)splitView {
    if (_splitView == splitView) {
        return;
    }
    if (_splitView != nil) {
        [[NSNotificationCenter defaultCenter]
            removeObserver:self
                      name:NSSplitViewDidResizeSubviewsNotification
                    object:_splitView];
        [_splitView release];
    }
    _splitView = [splitView retain];
    if (_splitView != nil) {
        [[NSNotificationCenter defaultCenter]
            addObserver:self
               selector:@selector(_edenSplitViewDidResize:)
                   name:NSSplitViewDidResizeSubviewsNotification
                 object:_splitView];
    }
    [[[self toolbar] _view] layoutViews];
}

- (NSInteger)dividerIndex {
    return _dividerIndex;
}

- (void)setDividerIndex:(NSInteger)dividerIndex {
    if (_dividerIndex != dividerIndex) {
        _dividerIndex = dividerIndex;
        [[[self toolbar] _view] layoutViews];
    }
}

- (void)_edenSplitViewDidResize:(NSNotification *)note {
    (void)note;
    [[[self toolbar] _view] layoutViews];
}

- (CGFloat)_edenTrackedDividerXInView:(NSView *)targetView {
    if (_splitView == nil || ![_splitView isVertical] || targetView == nil) {
        return -1.0;
    }
    NSArray *panes = [_splitView arrangedSubviews];
    if ([panes count] == 0) {
        panes = [_splitView subviews];
    }
    NSInteger count = (NSInteger)[panes count];
    if (_dividerIndex < 0 || _dividerIndex >= count - 1) {
        return -1.0;
    }
    NSView *leftPane = [panes objectAtIndex:(NSUInteger)_dividerIndex];
    CGFloat divX = NSMaxX([leftPane frame]);
    if ([_splitView window] != nil && [targetView window] == [_splitView window]) {
        NSPoint converted = [targetView convertPoint:NSMakePoint(divX, 0.0) fromView:_splitView];
        return converted.x;
    }
    return divX;
}

- (NSSize)constrainedSize {
    NSSize sz = [super constrainedSize];
    sz.width = 1.0;
    if (sz.height < 24.0) {
        sz.height = 24.0;
    }
    return sz;
}

- (void)drawInRect:(NSRect)bounds highlighted:(BOOL)highlighted {
    (void)highlighted;
    NSToolbarView *tbView = [[self toolbar] _view];
    NSAppearance *effApp = tbView ? [tbView effectiveAppearance] : nil;
    CUIHarmonyThemeFamily family = (CUIHarmonyThemeFamily)[NSAppearance _harmonyThemeFamily];
    CUIHarmonyAppearance appCode = effApp
        ? (CUIHarmonyAppearance)[effApp _harmonyAppearanceCode]
        : CUIHarmonyAppearanceLight;
    CUIHarmonyAccent accent = (CUIHarmonyAccent)[NSAppearance _harmonyAccent];

    double sr = 0.0, sg = 0.0, sb = 0.0, sa = 0.0;
    double bw = 1.0;
    if (CUIHarmonyThemeCopyColor(family, appCode, accent, "separatorColor", &sr, &sg, &sb, &sa)) {
        [[NSColor colorWithSRGBRed:(CGFloat)sr green:(CGFloat)sg blue:(CGFloat)sb alpha:(CGFloat)sa]
            setFill];
    } else {
        [[NSColor separatorColor] setFill];
    }
    CUIHarmonyThemeGetMetric(family, "borderWidth", &bw);
    CGFloat w = (CGFloat)(bw >= 1.0 ? bw : 1.0);
    NSRect lineRect = NSMakeRect(floor(bounds.origin.x + (bounds.size.width - w) * 0.5),
                                 bounds.origin.y, w, bounds.size.height);
    NSRectFill(lineRect);
}

@end
