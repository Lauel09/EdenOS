/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <eden/HarmonyMetrics.h>
#include <notify.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#import "BCSearchEngine.h"

/* =========================================================================
 * Harmony Theme & Typography Helpers
 * ========================================================================= */

static NSColor *BCColorFromHex(uint32_t hex, CGFloat alpha) {
    CGFloat r = (CGFloat)((hex >> 16) & 0xFFu) / 255.0;
    CGFloat g = (CGFloat)((hex >> 8) & 0xFFu) / 255.0;
    CGFloat b = (CGFloat)(hex & 0xFFu) / 255.0;
    return [NSColor colorWithCalibratedRed:r green:g blue:b alpha:alpha];
}

static NSFont *BCFont(CGFloat size, BOOL bold) {
    if ([NSFont respondsToSelector:@selector(systemFontOfSize:weight:)]) {
        NSFontWeight w = bold ? NSFontWeightSemibold : NSFontWeightRegular;
        NSFont *f = [NSFont systemFontOfSize:size weight:w];
        if (f) {
            return f;
        }
    }
    return bold ? [NSFont boldSystemFontOfSize:size] : [NSFont systemFontOfSize:size];
}

static NSFont *BCMonoFont(CGFloat size) {
    if ([NSFont respondsToSelector:@selector(userFixedPitchFontOfSize:)]) {
        NSFont *f = [NSFont userFixedPitchFontOfSize:size];
        if (f) {
            return f;
        }
    }
    return BCFont(size, NO);
}

static BOOL BCIsSystemDarkMode(void) {
    NSUserDefaults *defaults = [NSUserDefaults standardUserDefaults];
    NSString *style = [defaults stringForKey:@"AppleInterfaceStyle"];
    if (!style) {
        NSDictionary *globalDomain = [defaults persistentDomainForName:NSGlobalDomain];
        if ([globalDomain isKindOfClass:[NSDictionary class]]) {
            id val = globalDomain[@"AppleInterfaceStyle"];
            if ([val isKindOfClass:[NSString class]]) {
                style = (NSString *)val;
            }
        }
    }
    if (style &&
        [style rangeOfString:@"Dark" options:NSCaseInsensitiveSearch].location != NSNotFound) {
        return YES;
    }
    if (NSApp && [NSApp respondsToSelector:@selector(effectiveAppearance)]) {
        NSAppearance *app = [NSApp effectiveAppearance];
        NSString *name = [app name];
        if (name &&
            [name rangeOfString:@"Dark" options:NSCaseInsensitiveSearch].location != NSNotFound) {
            return YES;
        }
    }
    return NO;
}

typedef struct {
    BOOL dark;
} BCThemeState;

@interface BCTheme : NSObject
@property (nonatomic, assign) BOOL dark;
- (NSColor *)windowBackground;
- (NSColor *)cardBackground;
- (NSColor *)subtleBackground;
- (NSColor *)selectedRowBackground;
- (NSColor *)borderColor;
- (NSColor *)accentColor;
- (NSColor *)primaryText;
- (NSColor *)secondaryText;
- (NSColor *)badgeBackgroundForCategory:(BCResultCategory)cat;
- (NSColor *)badgeTextForCategory:(BCResultCategory)cat;
@end

@implementation BCTheme

- (NSColor *)windowBackground {
    return self.dark ? BCColorFromHex(HM_COLOR_DARK_BG_HEX, 1.0)
                     : BCColorFromHex(HM_COLOR_LIGHT_BG_HEX, 1.0);
}

- (NSColor *)cardBackground {
    return self.dark ? BCColorFromHex(0x1C211Fu, 1.0) : BCColorFromHex(0xFFFFFFu, 1.0);
}

- (NSColor *)subtleBackground {
    return self.dark ? BCColorFromHex(0x232927u, 1.0) : BCColorFromHex(0xEDEAE3u, 1.0);
}

- (NSColor *)selectedRowBackground {
    return self.dark ? BCColorFromHex(0x1E3830u, 1.0) : BCColorFromHex(0xE3F1ECu, 1.0);
}

- (NSColor *)borderColor {
    return self.dark ? BCColorFromHex(0x2F3834u, 1.0) : BCColorFromHex(0xD9D4CBu, 1.0);
}

- (NSColor *)accentColor {
    return self.dark ? BCColorFromHex(HM_COLOR_JADE_HEX, 1.0)
                     : BCColorFromHex(HM_COLOR_EMERALD_HEX, 1.0);
}

- (NSColor *)primaryText {
    return self.dark ? BCColorFromHex(0xF2F5F3u, 1.0) : BCColorFromHex(0x161A18u, 1.0);
}

- (NSColor *)secondaryText {
    return self.dark ? BCColorFromHex(0x9BA7A1u, 1.0) : BCColorFromHex(0x5E6662u, 1.0);
}

- (NSColor *)badgeBackgroundForCategory:(BCResultCategory)cat {
    switch (cat) {
    case BCResultCategoryApp:
        return self.dark ? BCColorFromHex(0x1A3D33u, 1.0) : BCColorFromHex(0xDEF0E9u, 1.0);
    case BCResultCategoryFile:
        return self.dark ? BCColorFromHex(0x203147u, 1.0) : BCColorFromHex(0xE1EAF6u, 1.0);
    case BCResultCategoryCalc:
        return self.dark ? BCColorFromHex(0x3D301Bu, 1.0) : BCColorFromHex(0xF6ECD9u, 1.0);
    }
    return [self subtleBackground];
}

- (NSColor *)badgeTextForCategory:(BCResultCategory)cat {
    switch (cat) {
    case BCResultCategoryApp:
        return self.dark ? BCColorFromHex(HM_COLOR_JADE_HEX, 1.0)
                         : BCColorFromHex(HM_COLOR_EMERALD_HEX, 1.0);
    case BCResultCategoryFile:
        return self.dark ? BCColorFromHex(0x7DA8E0u, 1.0)
                         : BCColorFromHex(HM_COLOR_INDIGO_HEX, 1.0);
    case BCResultCategoryCalc:
        return self.dark ? BCColorFromHex(0xE4AE52u, 1.0) : BCColorFromHex(HM_COLOR_AMBER_HEX, 1.0);
    }
    return [self primaryText];
}

@end

/* =========================================================================
 * Results List View (Custom Retina-Crisp Drawing, Non-Flipped)
 * ========================================================================= */

@protocol BCResultsViewDelegate <NSObject>
- (void)resultsViewDidSelectIndex:(NSInteger)index;
- (void)resultsViewDidActivateIndex:(NSInteger)index;
@end

@interface BCResultsView : NSView
@property (nonatomic, strong) BCTheme *theme;
@property (nonatomic, copy) NSArray<BCSearchResult *> *results;
@property (nonatomic, assign) NSInteger selectedIndex;
@property (nonatomic, copy) NSString *sectionHeader;
@property (nonatomic, copy) NSString *emptyMessage;
@property (nonatomic, weak) id<BCResultsViewDelegate> delegate;
@end

@implementation BCResultsView

static const CGFloat kBCRowHeight = 46.0;
static const CGFloat kBCHeaderHeight = 24.0;
static const NSInteger kBCMaxVisibleRows = 6;

- (BOOL)isOpaque {
    return YES;
}

- (NSInteger)rowIndexAtPoint:(NSPoint)pt {
    CGFloat topY = NSHeight(self.bounds) - kBCHeaderHeight - 4.0;
    if (pt.y > topY) {
        return -1;
    }
    NSInteger idx = (NSInteger)((topY - pt.y) / kBCRowHeight);
    if (idx < 0 || idx >= (NSInteger)self.results.count || idx >= kBCMaxVisibleRows) {
        return -1;
    }
    return idx;
}

- (void)mouseDown:(NSEvent *)event {
    NSPoint pt = [self convertPoint:[event locationInWindow] fromView:nil];
    NSInteger idx = [self rowIndexAtPoint:pt];
    if (idx >= 0) {
        self.selectedIndex = idx;
        [self setNeedsDisplay:YES];
        if ([self.delegate respondsToSelector:@selector(resultsViewDidSelectIndex:)]) {
            [self.delegate resultsViewDidSelectIndex:idx];
        }
        if ([event clickCount] >= 2 &&
            [self.delegate respondsToSelector:@selector(resultsViewDidActivateIndex:)]) {
            [self.delegate resultsViewDidActivateIndex:idx];
        }
    }
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = self.bounds;
    CGFloat w = NSWidth(b);
    CGFloat h = NSHeight(b);

    [[self.theme windowBackground] setFill];
    NSRectFill(b);

    /* Section header */
    NSString *hdr = self.sectionHeader.length > 0 ? self.sectionHeader : @"RESULTS";
    NSDictionary *hdrAttrs = @{
        NSFontAttributeName : BCFont(HM_FONT_CAPTION_PT, YES),
        NSForegroundColorAttributeName : [self.theme secondaryText],
    };
    [hdr drawInRect:NSMakeRect(HM_SPACING_LG_PT, h - kBCHeaderHeight + 3.0,
                               w - 2.0 * HM_SPACING_LG_PT, 18.0)
        withAttributes:hdrAttrs];

    if (self.results.count == 0) {
        NSString *msg = self.emptyMessage.length > 0 ? self.emptyMessage
                                                     : @"No matching apps, files, or expressions.";
        NSDictionary *emptyAttrs = @{
            NSFontAttributeName : BCFont(HM_FONT_SUBHEAD_PT, NO),
            NSForegroundColorAttributeName : [self.theme secondaryText],
        };
        [msg drawInRect:NSMakeRect(HM_SPACING_LG_PT, h - kBCHeaderHeight - 54.0,
                                   w - 2.0 * HM_SPACING_LG_PT, 26.0)
            withAttributes:emptyAttrs];
        return;
    }

    NSMutableParagraphStyle *truncStyle = [[NSMutableParagraphStyle alloc] init];
    [truncStyle setLineBreakMode:NSLineBreakByTruncatingTail];

    NSMutableParagraphStyle *rightStyle = [[NSMutableParagraphStyle alloc] init];
    [rightStyle setAlignment:NSTextAlignmentRight];

    NSInteger count = (NSInteger)self.results.count;
    if (count > kBCMaxVisibleRows) {
        count = kBCMaxVisibleRows;
    }

    CGFloat topY = h - kBCHeaderHeight - 4.0;
    for (NSInteger i = 0; i < count; i++) {
        BCSearchResult *item = self.results[(NSUInteger)i];
        CGFloat rowY = topY - (CGFloat)(i + 1) * kBCRowHeight;
        NSRect rowRect = NSMakeRect(HM_SPACING_MD_PT, rowY + 2.0, w - 2.0 * HM_SPACING_MD_PT,
                                    kBCRowHeight - 4.0);
        BOOL selected = (i == self.selectedIndex);

        if (selected) {
            NSBezierPath *selPath =
                [NSBezierPath bezierPathWithRoundedRect:rowRect
                                                xRadius:HM_CORNER_RADIUS_CONTROL_PT
                                                yRadius:HM_CORNER_RADIUS_CONTROL_PT];
            [[self.theme selectedRowBackground] setFill];
            [selPath fill];

            NSRect barRect = NSMakeRect(NSMinX(rowRect) + 3.0, NSMinY(rowRect) + 7.0, 3.0,
                                        NSHeight(rowRect) - 14.0);
            NSBezierPath *barPath = [NSBezierPath bezierPathWithRoundedRect:barRect
                                                                    xRadius:1.5
                                                                    yRadius:1.5];
            [[self.theme accentColor] setFill];
            [barPath fill];
        }

        /* Category pill badge */
        CGFloat badgeW = 46.0;
        CGFloat badgeH = 22.0;
        NSRect badgeRect =
            NSMakeRect(NSMinX(rowRect) + 12.0, NSMidY(rowRect) - badgeH * 0.5, badgeW, badgeH);
        NSBezierPath *badgePath = [NSBezierPath bezierPathWithRoundedRect:badgeRect
                                                                  xRadius:5.0
                                                                  yRadius:5.0];
        [[self.theme badgeBackgroundForCategory:item.category] setFill];
        [badgePath fill];

        NSDictionary *badgeAttrs = @{
            NSFontAttributeName : BCFont(HM_FONT_CAPTION_PT, YES),
            NSForegroundColorAttributeName : [self.theme badgeTextForCategory:item.category],
        };
        NSString *badgeLabel = item.categoryBadge ?: @"Item";
        NSSize bSize = [badgeLabel sizeWithAttributes:badgeAttrs];
        CGFloat bx = NSMinX(badgeRect) + floor((badgeW - bSize.width) * 0.5);
        CGFloat by = NSMinY(badgeRect) + floor((badgeH - bSize.height) * 0.5);
        [badgeLabel drawAtPoint:NSMakePoint(bx, by) withAttributes:badgeAttrs];

        /* Right action hint on selected row */
        CGFloat rightHintW = selected ? 76.0 : 0.0;
        if (selected) {
            NSString *hint = (item.category == BCResultCategoryCalc) ? @"Copy" : @"Return";
            NSDictionary *hintAttrs = @{
                NSFontAttributeName : BCFont(HM_FONT_CAPTION_PT, YES),
                NSForegroundColorAttributeName : [self.theme accentColor],
                NSParagraphStyleAttributeName : rightStyle,
            };
            [hint drawInRect:NSMakeRect(NSMaxX(rowRect) - rightHintW - 10.0, NSMidY(rowRect) - 8.0,
                                        rightHintW, 16.0)
                withAttributes:hintAttrs];
        }

        /* Title & Subtitle */
        CGFloat textX = NSMaxX(badgeRect) + 12.0;
        CGFloat textW = NSMaxX(rowRect) - textX - rightHintW - 14.0;
        if (textW < 60.0) {
            textW = 60.0;
        }

        NSDictionary *titleAttrs = @{
            NSFontAttributeName : (item.category == BCResultCategoryCalc)
                ? BCMonoFont(HM_FONT_HEADLINE_PT)
                : BCFont(HM_FONT_SUBHEAD_PT, YES),
            NSForegroundColorAttributeName : [self.theme primaryText],
            NSParagraphStyleAttributeName : truncStyle,
        };
        NSDictionary *subAttrs = @{
            NSFontAttributeName : BCFont(HM_FONT_CAPTION_PT, NO),
            NSForegroundColorAttributeName : [self.theme secondaryText],
            NSParagraphStyleAttributeName : truncStyle,
        };

        NSString *title = item.title ?: @"";
        NSString *subtitle = item.subtitle ?: @"";
        [title drawInRect:NSMakeRect(textX, NSMidY(rowRect) + 1.0, textW, 19.0)
            withAttributes:titleAttrs];
        [subtitle drawInRect:NSMakeRect(textX, NSMinY(rowRect) + 5.0, textW, 15.0)
              withAttributes:subAttrs];
    }
}

@end

/* =========================================================================
 * Root Surface View (Search Bar Chrome + Beacon Icon + Privacy Footer)
 * ========================================================================= */

@interface BCRootView : NSView
@property (nonatomic, strong) BCTheme *theme;
@property (nonatomic, copy) NSString *statusText;
@end

@implementation BCRootView

static const CGFloat kBCTopBarHeight = 68.0;
static const CGFloat kBCFooterHeight = 32.0;

- (BOOL)isOpaque {
    return YES;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = self.bounds;
    CGFloat w = NSWidth(b);
    CGFloat h = NSHeight(b);

    /* Base Harmony surface (heavy backdrop blur intentionally OFF) */
    [[self.theme windowBackground] setFill];
    NSRectFill(b);

    /* Top search card */
    NSRect searchBox =
        NSMakeRect(HM_SPACING_LG_PT, h - kBCTopBarHeight + 12.0, w - 2.0 * HM_SPACING_LG_PT, 44.0);
    NSBezierPath *outerBorder = [NSBezierPath bezierPathWithRoundedRect:searchBox
                                                                xRadius:8.0
                                                                yRadius:8.0];
    [[self.theme accentColor] setFill];
    [outerBorder fill];

    NSRect innerBox = NSInsetRect(searchBox, 1.5, 1.5);
    NSBezierPath *innerCard = [NSBezierPath bezierPathWithRoundedRect:innerBox
                                                              xRadius:6.5
                                                              yRadius:6.5];
    [[self.theme cardBackground] setFill];
    [innerCard fill];

    /* Crisp vector Beacon / Magnifier glyph using filled concentric ring + handle */
    CGFloat iconCx = NSMinX(searchBox) + 22.0;
    CGFloat iconCy = NSMidY(searchBox) + 1.5;
    NSBezierPath *lensOuter =
        [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(iconCx - 7.0, iconCy - 7.0, 14.0, 14.0)];
    [[self.theme accentColor] setFill];
    [lensOuter fill];
    NSBezierPath *lensInner =
        [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(iconCx - 4.8, iconCy - 4.8, 9.6, 9.6)];
    [[self.theme cardBackground] setFill];
    [lensInner fill];

    NSBezierPath *handle = [NSBezierPath bezierPath];
    [handle moveToPoint:NSMakePoint(iconCx + 4.2, iconCy - 3.0)];
    [handle lineToPoint:NSMakePoint(iconCx + 9.8, iconCy - 8.6)];
    [handle lineToPoint:NSMakePoint(iconCx + 8.2, iconCy - 10.2)];
    [handle lineToPoint:NSMakePoint(iconCx + 2.6, iconCy - 4.6)];
    [handle closePath];
    [[self.theme accentColor] setFill];
    [handle fill];

    /* Hairline divider below search area */
    [[self.theme borderColor] setFill];
    NSRectFill(NSMakeRect(0.0, h - kBCTopBarHeight, w, 1.0));

    /* Footer bar */
    NSRect footerRect = NSMakeRect(0.0, 0.0, w, kBCFooterHeight);
    [[self.theme subtleBackground] setFill];
    NSRectFill(footerRect);

    [[self.theme borderColor] setFill];
    NSRectFill(NSMakeRect(0.0, kBCFooterHeight - 1.0, w, 1.0));

    NSDictionary *footLeftAttrs = @{
        NSFontAttributeName : BCFont(HM_FONT_CAPTION_PT, NO),
        NSForegroundColorAttributeName : [self.theme secondaryText],
    };
    NSString *leftHint = self.statusText.length > 0
                             ? self.statusText
                             : @"Up/Down Navigate   |   Return Open   |   Esc Dismiss";
    [leftHint drawInRect:NSMakeRect(HM_SPACING_LG_PT, 7.0, w - 190.0, 16.0)
          withAttributes:footLeftAttrs];

    NSMutableParagraphStyle *rightAlign = [[NSMutableParagraphStyle alloc] init];
    [rightAlign setAlignment:NSTextAlignmentRight];
    NSDictionary *footRightAttrs = @{
        NSFontAttributeName : BCFont(HM_FONT_CAPTION_PT, YES),
        NSForegroundColorAttributeName : [self.theme accentColor],
        NSParagraphStyleAttributeName : rightAlign,
    };
    [@"On-Demand  |  Local Only" drawInRect:NSMakeRect(w - 184.0, 7.0, 168.0, 16.0)
                             withAttributes:footRightAttrs];
}

@end

/* =========================================================================
 * Keyboard-First Panel Window
 * ========================================================================= */

@protocol BCPanelKeyHandler <NSObject>
- (BOOL)handlePanelKeyEvent:(NSEvent *)event;
- (void)dismissPanel;
@end

@interface BCPanelWindow : NSWindow
@property (nonatomic, weak) id<BCPanelKeyHandler> keyHandler;
@end

@implementation BCPanelWindow

- (BOOL)canBecomeKeyWindow {
    return YES;
}

- (BOOL)canBecomeMainWindow {
    return YES;
}

- (void)sendEvent:(NSEvent *)event {
    if ([event type] == NSEventTypeKeyDown && self.keyHandler) {
        if ([self.keyHandler handlePanelKeyEvent:event]) {
            return;
        }
    }
    [super sendEvent:event];
}

- (void)cancelOperation:(id)sender {
    (void)sender;
    if (self.keyHandler) {
        [self.keyHandler dismissPanel];
    }
}

@end

/* =========================================================================
 * App Controller
 * ========================================================================= */

@interface BCAppController : NSObject <NSApplicationDelegate, NSTextFieldDelegate,
                                       BCResultsViewDelegate, BCPanelKeyHandler>
@property (nonatomic, strong) BCPanelWindow *window;
@property (nonatomic, strong) BCRootView *rootView;
@property (nonatomic, strong) NSTextField *searchField;
@property (nonatomic, strong) BCResultsView *resultsView;
@property (nonatomic, strong) BCTheme *theme;
@property (nonatomic, strong) BCSearchEngine *engine;
@property (nonatomic, strong) NSTimer *themeTimer;
@property (nonatomic, assign) int themeNotifyToken;
@property (nonatomic, assign) int toggleNotifyToken;
@end

@implementation BCAppController

- (instancetype)init {
    self = [super init];
    if (self) {
        _theme = [[BCTheme alloc] init];
        _theme.dark = BCIsSystemDarkMode();
        _engine = [[BCSearchEngine alloc] init];
        _themeNotifyToken = -1;
        _toggleNotifyToken = -1;
    }
    return self;
}

- (void)dealloc {
    if (_themeNotifyToken >= 0) {
        notify_cancel(_themeNotifyToken);
    }
    if (_toggleNotifyToken >= 0) {
        notify_cancel(_toggleNotifyToken);
    }
    [_themeTimer invalidate];
}

- (void)applicationDidFinishLaunching:(NSNotification *)note {
    (void)note;
    [self buildWindow];
    [self registerNotifications];
    [self runSearchForString:@""];
    [self showAndFocusPanel];
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {
    (void)sender;
    return NO;
}

- (void)buildWindow {
    CGFloat scale = hm_clamp_scale([[NSScreen mainScreen] backingScaleFactor]);
    CGFloat winW = hm_pixel_align(640.0, scale);
    CGFloat winH = hm_pixel_align(424.0, scale);

    NSRect screenFrame = [[NSScreen mainScreen] visibleFrame];
    if (NSWidth(screenFrame) < winW || NSHeight(screenFrame) < winH) {
        screenFrame = NSMakeRect(0.0, 0.0, 1280.0, 800.0);
    }
    CGFloat originX =
        hm_pixel_align(NSMinX(screenFrame) + (NSWidth(screenFrame) - winW) * 0.5, scale);
    CGFloat originY =
        hm_pixel_align(NSMinY(screenFrame) + (NSHeight(screenFrame) - winH) * 0.62, scale);
    NSRect frame = NSMakeRect(originX, originY, winW, winH);

    NSWindowStyleMask mask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable;
    self.window = [[BCPanelWindow alloc] initWithContentRect:frame
                                                   styleMask:mask
                                                     backing:NSBackingStoreBuffered
                                                       defer:NO];
    self.window.title = @"Beacon";
    self.window.keyHandler = self;
    [self.window setLevel:NSFloatingWindowLevel];
    [self.window setReleasedWhenClosed:NO];

    NSRect contentBounds = NSMakeRect(0.0, 0.0, winW, winH);
    self.rootView = [[BCRootView alloc] initWithFrame:contentBounds];
    self.rootView.theme = self.theme;
    self.window.contentView = self.rootView;

    /* Search input field inside top card */
    NSRect fieldFrame = NSMakeRect(HM_SPACING_LG_PT + 40.0, winH - kBCTopBarHeight + 20.0,
                                   winW - 2.0 * HM_SPACING_LG_PT - 52.0, 28.0);
    self.searchField = [[NSTextField alloc] initWithFrame:fieldFrame];
    self.searchField.delegate = self;
    self.searchField.bordered = NO;
    self.searchField.bezeled = NO;
    self.searchField.drawsBackground = NO;
    self.searchField.focusRingType = NSFocusRingTypeNone;
    self.searchField.font = BCFont(HM_FONT_TITLE3_PT, NO);
    if ([self.searchField respondsToSelector:@selector(setPlaceholderString:)]) {
        self.searchField.placeholderString = @"Search apps, files, or calculate (e.g. 2 + 2)...";
    }
    [self.rootView addSubview:self.searchField];

    /* Results list view */
    NSRect resultsFrame =
        NSMakeRect(0.0, kBCFooterHeight, winW, winH - kBCTopBarHeight - kBCFooterHeight);
    self.resultsView = [[BCResultsView alloc] initWithFrame:resultsFrame];
    self.resultsView.theme = self.theme;
    self.resultsView.delegate = self;
    [self.rootView addSubview:self.resultsView];

    [self applyThemeColors];
}

- (void)applyThemeColors {
    self.window.backgroundColor = [self.theme windowBackground];
    self.searchField.textColor = [self.theme primaryText];
    self.searchField.backgroundColor = [self.theme cardBackground];
    NSText *editor = [self.searchField currentEditor];
    if (editor) {
        [editor setTextColor:[self.theme primaryText]];
        if ([editor isKindOfClass:[NSTextView class]]) {
            NSTextView *tv = (NSTextView *)editor;
            [tv setInsertionPointColor:[self.theme accentColor]];
            [tv setTypingAttributes:@{
                NSFontAttributeName : self.searchField.font ?: BCFont(HM_FONT_TITLE3_PT, NO),
                NSForegroundColorAttributeName : [self.theme primaryText],
            }];
        }
        [editor setNeedsDisplay:YES];
    }
    self.rootView.theme = self.theme;
    self.resultsView.theme = self.theme;
    [self flushWindowAtomically];
}

- (void)flushWindowAtomically {
    if (!self.window) {
        return;
    }
    [self.rootView setNeedsDisplay:YES];
    [self.resultsView setNeedsDisplay:YES];
    [self.searchField setNeedsDisplay:YES];
    [self.window disableFlushWindow];
    [self.window display];
    [self.window enableFlushWindow];
    [self.window flushWindow];
    [self.window setViewsNeedDisplay:NO];
}

- (void)registerNotifications {
    [[NSDistributedNotificationCenter defaultCenter]
        addObserver:self
           selector:@selector(handleSystemThemeNotification:)
               name:@"AppleInterfaceThemeChangedNotification"
             object:nil];

    __weak typeof(self) weakSelf = self;
    notify_register_dispatch("org.edenos.harmony.themeChanged", &_themeNotifyToken,
                             dispatch_get_main_queue(), ^(int token) {
                                 (void)token;
                                 [weakSelf refreshThemeIfChanged];
                             });

    notify_register_dispatch("org.edenos.beacon.toggle", &_toggleNotifyToken,
                             dispatch_get_main_queue(), ^(int token) {
                                 (void)token;
                                 [weakSelf togglePanel];
                             });

    self.themeTimer = [NSTimer scheduledTimerWithTimeInterval:0.8
                                                       target:self
                                                     selector:@selector(refreshThemeIfChanged)
                                                     userInfo:nil
                                                      repeats:YES];
}

- (void)handleSystemThemeNotification:(NSNotification *)note {
    (void)note;
    [self refreshThemeIfChanged];
}

- (void)refreshThemeIfChanged {
    BOOL darkNow = BCIsSystemDarkMode();
    if (darkNow != self.theme.dark) {
        self.theme.dark = darkNow;
        [self applyThemeColors];
    }
}

- (void)showAndFocusPanel {
    [self refreshThemeIfChanged];
    [self.window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    [self.window makeFirstResponder:self.searchField];
    [self flushWindowAtomically];
}

- (void)dismissPanel {
    [self.window orderOut:nil];
}

- (void)togglePanel {
    if ([self.window isVisible]) {
        [self dismissPanel];
    } else {
        [self showAndFocusPanel];
    }
}

- (void)runSearchForString:(NSString *)rawQuery {
    NSString *trimmed = [rawQuery
        stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    NSArray<BCSearchResult *> *hits = [self.engine searchForQuery:trimmed];
    if (trimmed.length == 0) {
        self.resultsView.sectionHeader = @"QUICK LAUNCH";
        self.resultsView.emptyMessage = @"Type to search installed apps, files, or math.";
    } else {
        self.resultsView.sectionHeader =
            [NSString stringWithFormat:@"RESULTS (%lu)", (unsigned long)hits.count];
        self.resultsView.emptyMessage =
            [NSString stringWithFormat:@"No local matches for \"%@\".", trimmed];
    }
    self.resultsView.results = hits;
    self.resultsView.selectedIndex = (hits.count > 0) ? 0 : -1;
    self.rootView.statusText = @"Up/Down Navigate   |   Return Open   |   Esc Dismiss";
    [self flushWindowAtomically];
}

- (void)moveSelectionBy:(NSInteger)delta {
    NSInteger count = (NSInteger)self.resultsView.results.count;
    if (count > kBCMaxVisibleRows) {
        count = kBCMaxVisibleRows;
    }
    if (count <= 0) {
        return;
    }
    NSInteger next = self.resultsView.selectedIndex + delta;
    if (next < 0) {
        next = count - 1;
    } else if (next >= count) {
        next = 0;
    }
    self.resultsView.selectedIndex = next;
    [self flushWindowAtomically];
}

- (void)activateSelectedResult {
    NSInteger idx = self.resultsView.selectedIndex;
    if (idx < 0 || idx >= (NSInteger)self.resultsView.results.count) {
        return;
    }
    BCSearchResult *item = self.resultsView.results[(NSUInteger)idx];
    if (item.category == BCResultCategoryCalc && item.calcValueString.length > 0) {
        NSPasteboard *pb = [NSPasteboard generalPasteboard];
        [pb clearContents];
        [pb setString:item.calcValueString forType:NSPasteboardTypeString];
        self.rootView.statusText =
            [NSString stringWithFormat:@"Copied %@ to clipboard", item.calcValueString];
        [self flushWindowAtomically];
        return;
    }

    NSString *err = nil;
    if ([self.engine activateResult:item error:&err]) {
        [self dismissPanel];
    } else {
        self.rootView.statusText = err ?: @"Unable to open item";
        [self flushWindowAtomically];
    }
}

/* =========================================================================
 * NSTextFieldDelegate & Keyboard Handling
 * ========================================================================= */

- (void)controlTextDidChange:(NSNotification *)obj {
    (void)obj;
    NSText *editor = [self.searchField currentEditor];
    if ([editor isKindOfClass:[NSTextView class]]) {
        [(NSTextView *)editor setTextColor:[self.theme primaryText]];
        [(NSTextView *)editor setTypingAttributes:@{
            NSFontAttributeName : self.searchField.font ?: BCFont(HM_FONT_TITLE3_PT, NO),
            NSForegroundColorAttributeName : [self.theme primaryText],
        }];
    }
    [self runSearchForString:self.searchField.stringValue ?: @""];
}

- (BOOL)control:(NSControl *)control
               textView:(NSTextView *)textView
    doCommandBySelector:(SEL)commandSelector {
    (void)control;
    (void)textView;
    if (commandSelector == @selector(moveUp:)) {
        [self moveSelectionBy:-1];
        return YES;
    }
    if (commandSelector == @selector(moveDown:)) {
        [self moveSelectionBy:1];
        return YES;
    }
    if (commandSelector == @selector(insertNewline:)) {
        [self activateSelectedResult];
        return YES;
    }
    if (commandSelector == @selector(cancelOperation:)) {
        [self dismissPanel];
        return YES;
    }
    return NO;
}

- (BOOL)handlePanelKeyEvent:(NSEvent *)event {
    unsigned short kc = [event keyCode];
    if (kc == 53) { /* Escape */
        [self dismissPanel];
        return YES;
    }
    if (kc == 51) { /* Backspace / Delete */
        NSText *editor = [self.searchField currentEditor];
        NSString *cur = editor ? (editor.string ?: @"") : (self.searchField.stringValue ?: @"");
        if (cur.length > 0) {
            NSString *next = [cur substringToIndex:(cur.length - 1)];
            if (editor) {
                [editor setString:next];
                [editor setSelectedRange:NSMakeRange(next.length, 0)];
            } else {
                self.searchField.stringValue = next;
            }
            [self runSearchForString:next];
        }
        return YES;
    }
    if (kc == 126) { /* Up arrow */
        [self moveSelectionBy:-1];
        return YES;
    }
    if (kc == 125) { /* Down arrow */
        [self moveSelectionBy:1];
        return YES;
    }
    if (kc == 36 || kc == 76) { /* Return / Keypad Enter */
        [self activateSelectedResult];
        return YES;
    }
    return NO;
}

- (void)resultsViewDidSelectIndex:(NSInteger)index {
    self.resultsView.selectedIndex = index;
    [self flushWindowAtomically];
}

- (void)resultsViewDidActivateIndex:(NSInteger)index {
    self.resultsView.selectedIndex = index;
    [self activateSelectedResult];
}

@end

/* =========================================================================
 * Deterministic Headless --self-test Mode
 * ========================================================================= */

static int BCRunSelfTest(NSString *sysrootOverride) {
    int fails = 0;

    /* 1. Privacy default: backgroundIndexingEnabled must default to NO */
    BOOL bgIndexing = [BCSearchEngine isBackgroundIndexingEnabled];
    int privacyOff = (!bgIndexing) ? 1 : 0;
    printf("CHECK BEACON_PRIVACY_DEFAULT_OFF: %d\n", privacyOff);
    if (!privacyOff) {
        fails++;
    }

    /* 2. Zero open network sockets */
    int netSockets = [BCSearchEngine openNetworkSocketCount];
    int zeroNet = (netSockets == 0) ? 1 : 0;
    printf("CHECK BEACON_ZERO_NET_SOCKETS: %d (sockets=%d)\n", zeroNet, netSockets);
    if (!zeroNet) {
        fails++;
    }

    /* 3. Temporary directory for bounded file search test */
    NSString *tmpDir = [NSString stringWithFormat:@"/tmp/beacon-selftest-%d", (int)getpid()];
    NSFileManager *fm = [NSFileManager defaultManager];
    [fm removeItemAtPath:tmpDir error:nil];
    [fm createDirectoryAtPath:tmpDir withIntermediateDirectories:YES attributes:nil error:nil];
    NSString *visibleFile = [tmpDir stringByAppendingPathComponent:@"harmony-notes.txt"];
    NSString *hiddenDir = [tmpDir stringByAppendingPathComponent:@".secret"];
    [fm createDirectoryAtPath:hiddenDir withIntermediateDirectories:YES attributes:nil error:nil];
    NSString *hiddenFile = [hiddenDir stringByAppendingPathComponent:@"harmony-hidden.txt"];
    [@"Beacon local search verification" writeToFile:visibleFile
                                          atomically:YES
                                            encoding:NSUTF8StringEncoding
                                               error:nil];
    [@"Should be skipped" writeToFile:hiddenFile
                           atomically:YES
                             encoding:NSUTF8StringEncoding
                                error:nil];

    NSArray<NSString *> *appDirs = nil;
    if (sysrootOverride.length > 0) {
        appDirs = @[
            [sysrootOverride stringByAppendingPathComponent:@"Applications"],
            [sysrootOverride stringByAppendingPathComponent:@"System/Applications"],
            [sysrootOverride stringByAppendingPathComponent:@"System/Library/CoreServices"],
        ];
    }
    BCSearchEngine *engine = [[BCSearchEngine alloc] initWithAppDirectories:appDirs
                                                              homeDirectory:tmpDir];

    /* 4. App discovery: Pulse, Atlas, System Settings */
    NSArray<NSString *> *expectedApps = @[ @"Pulse", @"Atlas", @"System Settings" ];
    int appsMatched = 0;
    for (NSString *appName in expectedApps) {
        NSArray<BCSearchResult *> *hits = [engine searchForQuery:appName];
        BOOL found = NO;
        for (BCSearchResult *r in hits) {
            if (r.category == BCResultCategoryApp &&
                [r.title rangeOfString:appName options:NSCaseInsensitiveSearch].location !=
                    NSNotFound) {
                found = YES;
                break;
            }
        }
        printf("INFO BEACON_APP_LOOKUP[%s]: %d\n", [appName UTF8String], found ? 1 : 0);
        if (found) {
            appsMatched++;
        }
    }
    int appsOk = (appsMatched == (int)expectedApps.count) ? 1 : 0;
    printf("CHECK BEACON_APPS_FOUND: %d (%d/%lu)\n", appsOk, appsMatched,
           (unsigned long)expectedApps.count);
    if (!appsOk) {
        fails++;
    }

    /* 5. File search in temp dir (finds visible file, skips hidden dot-dir) */
    NSArray<BCSearchResult *> *fileHits = [engine searchForQuery:@"harmony"];
    BOOL foundVisible = NO;
    BOOL leakedHidden = NO;
    for (BCSearchResult *r in fileHits) {
        if (r.category == BCResultCategoryFile) {
            if ([r.title isEqualToString:@"harmony-notes.txt"]) {
                foundVisible = YES;
            }
            if ([r.path rangeOfString:@".secret"].location != NSNotFound) {
                leakedHidden = YES;
            }
        }
    }
    int fileOk = (foundVisible && !leakedHidden) ? 1 : 0;
    printf("CHECK BEACON_FILE_SEARCH_OK: %d\n", fileOk);
    if (!fileOk) {
        fails++;
    }

    /* 6. Safe arithmetic evaluator */
    double v1 = 0.0, v2 = 0.0, v3 = 0.0, vBad = 0.0;
    BOOL c1 =
        [BCSearchEngine evaluateExpression:@"(12 + 8) * 3" outValue:&v1] && fabs(v1 - 60.0) < 1e-9;
    BOOL c2 =
        [BCSearchEngine evaluateExpression:@"2 + 3 * 4" outValue:&v2] && fabs(v2 - 14.0) < 1e-9;
    BOOL c3 =
        [BCSearchEngine evaluateExpression:@"(120 / 4) + 5" outValue:&v3] && fabs(v3 - 35.0) < 1e-9;
    BOOL cReject = ![BCSearchEngine evaluateExpression:@"rm -rf /" outValue:&vBad];
    NSArray<BCSearchResult *> *calcHits = [engine searchForQuery:@"(12 + 8) * 3"];
    BOOL cSearch = (calcHits.count > 0 && calcHits[0].category == BCResultCategoryCalc &&
                    [calcHits[0].calcValueString isEqualToString:@"60"]);
    int calcOk = (c1 && c2 && c3 && cReject && cSearch) ? 1 : 0;
    printf("CHECK BEACON_CALC_OK: %d\n", calcOk);
    if (!calcOk) {
        fails++;
    }

    /* 7. Deterministic ranking: exact prefix app outranks file */
    NSString *pulseFile = [tmpDir stringByAppendingPathComponent:@"pulse-log.txt"];
    [@"log" writeToFile:pulseFile atomically:YES encoding:NSUTF8StringEncoding error:nil];
    NSArray<BCSearchResult *> *rankHits = [engine searchForQuery:@"Pulse"];
    BOOL rankOk = (rankHits.count >= 2 && rankHits[0].category == BCResultCategoryApp);
    printf("CHECK BEACON_RANKING_OK: %d\n", rankOk ? 1 : 0);
    if (!rankOk) {
        fails++;
    }

    /* 8. HarmonyMetrics & Light/Dark palette verification */
    BCTheme *theme = [[BCTheme alloc] init];
    theme.dark = NO;
    NSColor *lightBg = [theme windowBackground];
    theme.dark = YES;
    NSColor *darkBg = [theme windowBackground];
    int themeOk = (lightBg != nil && darkBg != nil && hm_pixel_align(640.0, 2.0) == 640.0 &&
                   HM_COLOR_EMERALD_HEX == 0x1F7A63u && HM_COLOR_JADE_HEX == 0x34B391u)
                      ? 1
                      : 0;
    printf("CHECK BEACON_THEME_OK: %d\n", themeOk);
    if (!themeOk) {
        fails++;
    }

    [fm removeItemAtPath:tmpDir error:nil];

    printf("BEACON_SELF_TEST_RESULT=%s FAILS=%d\n", (fails == 0) ? "PASS" : "FAIL", fails);
    fflush(stdout);
    return (fails == 0) ? 0 : 1;
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        BOOL selfTest = NO;
        NSString *sysrootOverride = nil;
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--self-test") == 0) {
                selfTest = YES;
            } else if (strcmp(argv[i], "--sysroot") == 0 && i + 1 < argc) {
                sysrootOverride = [NSString stringWithUTF8String:argv[++i]];
            }
        }
        if (selfTest) {
            return BCRunSelfTest(sysrootOverride);
        }

        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        BCAppController *controller = [[BCAppController alloc] init];
        [app setDelegate:controller];
        [app run];
    }
    return 0;
}
