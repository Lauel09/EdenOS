/* SPDX-License-Identifier: GPL-3.0-only */
/* Additional permission: LICENSES/EdenOS-app-exception.txt */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <eden/HarmonyMetrics.h>
#include <notify.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#import "BCSearchEngine.h"
#import "BCThemeCache.h"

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
    static NSMutableDictionary<NSString *, NSFont *> *sFontCache = nil;
    if (!sFontCache) {
        sFontCache = [[NSMutableDictionary alloc] init];
    }
    NSString *key = [NSString stringWithFormat:@"ui-%.1f-%d", (double)size, bold ? 1 : 0];
    NSFont *cached = sFontCache[key];
    if (cached) {
        return cached;
    }
    NSFont *f = nil;
    if ([NSFont respondsToSelector:@selector(systemFontOfSize:weight:)]) {
        NSFontWeight w = bold ? NSFontWeightSemibold : NSFontWeightRegular;
        f = [NSFont systemFontOfSize:size weight:w];
    }
    if (!f) {
        f = bold ? [NSFont boldSystemFontOfSize:size] : [NSFont systemFontOfSize:size];
    }
    if (f) {
        sFontCache[key] = f;
    }
    return f;
}

static NSFont *BCMonoFont(CGFloat size) {
    static NSMutableDictionary<NSString *, NSFont *> *sMonoCache = nil;
    if (!sMonoCache) {
        sMonoCache = [[NSMutableDictionary alloc] init];
    }
    NSString *key = [NSString stringWithFormat:@"mono-%.1f", (double)size];
    NSFont *cached = sMonoCache[key];
    if (cached) {
        return cached;
    }
    NSFont *f = nil;
    if ([NSFont respondsToSelector:@selector(userFixedPitchFontOfSize:)]) {
        f = [NSFont userFixedPitchFontOfSize:size];
    }
    if (!f) {
        f = BCFont(size, NO);
    }
    if (f) {
        sMonoCache[key] = f;
    }
    return f;
}

static bc_theme_cache_t sBCThemeCache = {0};

static bool BCParseSystemDarkMode(const char *plistPath, void *ctx) {
    (void)ctx;
    if (plistPath && plistPath[0] != '\0') {
        NSString *path = [NSString stringWithUTF8String:plistPath];
        NSDictionary *gp = path ? [NSDictionary dictionaryWithContentsOfFile:path] : nil;
        if ([gp isKindOfClass:[NSDictionary class]]) {
            id val = gp[@"AppleInterfaceStyle"];
            return (
                [val isKindOfClass:[NSString class]] &&
                [(NSString *)val rangeOfString:@"Dark" options:NSCaseInsensitiveSearch].location !=
                    NSNotFound);
        }
    }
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
        return true;
    }
    if (NSApp && [NSApp respondsToSelector:@selector(effectiveAppearance)]) {
        NSAppearance *app = [NSApp effectiveAppearance];
        NSString *name = [app name];
        if (name &&
            [name rangeOfString:@"Dark" options:NSCaseInsensitiveSearch].location != NSNotFound) {
            return true;
        }
    }
    return false;
}

static BOOL BCIsSystemDarkMode(void) {
    NSString *home = NSHomeDirectory();
    NSString *gpPath =
        (home.length > 0)
            ? [home stringByAppendingPathComponent:@"Library/Preferences/.GlobalPreferences.plist"]
            : nil;
    const char *cPath = gpPath ? [gpPath fileSystemRepresentation] : NULL;
    return bc_theme_cache_resolve(&sBCThemeCache, cPath, BCParseSystemDarkMode, NULL) ? YES : NO;
}

static BOOL BCIsClassicTheme(void) {
    CFStringRef domain = CFSTR("org.edenos.Harmony");
    CFPreferencesAppSynchronize(domain);
    CFPropertyListRef val = CFPreferencesCopyAppValue(CFSTR("ThemeId"), domain);
    if (!val)
        val = CFPreferencesCopyAppValue(CFSTR("ThemeFamily"), domain);
    if (!val)
        return NO;
    BOOL classic = NO;
    if (CFGetTypeID(val) == CFStringGetTypeID()) {
        classic = (CFStringCompare((CFStringRef)val, CFSTR("classic"), kCFCompareCaseInsensitive) ==
                   kCFCompareEqualTo);
    }
    CFRelease(val);
    return classic;
}

static void BCFillVGrad(NSRect r, NSColor *topCol, NSColor *botCol) {
    NSGradient *grad = [[NSGradient alloc] initWithStartingColor:topCol endingColor:botCol];
    /* Non-flipped NSView: angle 270 draws startingColor at top (maxY) to endingColor at bottom. */
    [grad drawInRect:r angle:270.0];
}

typedef struct {
    BOOL dark;
    BOOL classic;
} BCThemeState;

@interface BCTheme : NSObject
@property (nonatomic, assign) BOOL dark;
@property (nonatomic, assign) BOOL classic;
- (NSColor *)windowBackground;
- (NSColor *)cardBackground;
- (NSColor *)subtleBackground;
- (NSColor *)selectedRowBackground;
- (NSColor *)selectedRowTopColor;
- (NSColor *)selectedRowBottomColor;
- (NSColor *)topBarTopColor;
- (NSColor *)topBarBottomColor;
- (NSColor *)topBarSeparatorColor;
- (NSColor *)borderColor;
- (NSColor *)accentColor;
- (NSColor *)primaryText;
- (NSColor *)secondaryText;
- (NSColor *)badgeBackgroundForCategory:(BCResultCategory)cat;
- (NSColor *)badgeTextForCategory:(BCResultCategory)cat;
@end

@implementation BCTheme

- (NSColor *)windowBackground {
    if (self.classic)
        return self.dark ? BCColorFromHex(0x26282Bu, 1.0) : BCColorFromHex(0xFFFFFFu, 1.0);
    return self.dark ? BCColorFromHex(HM_COLOR_DARK_BG_HEX, 1.0)
                     : BCColorFromHex(HM_COLOR_LIGHT_BG_HEX, 1.0);
}

- (NSColor *)cardBackground {
    if (self.classic)
        return self.dark ? BCColorFromHex(0x2E3136u, 1.0) : BCColorFromHex(0xFFFFFFu, 1.0);
    return self.dark ? BCColorFromHex(0x1C211Fu, 1.0) : BCColorFromHex(0xFFFFFFu, 1.0);
}

- (NSColor *)subtleBackground {
    if (self.classic)
        return self.dark ? BCColorFromHex(0x2A2C30u, 1.0) : BCColorFromHex(0xEDEDEDu, 1.0);
    return self.dark ? BCColorFromHex(0x232927u, 1.0) : BCColorFromHex(0xEDEAE3u, 1.0);
}

- (NSColor *)selectedRowBackground {
    if (self.classic)
        return self.dark ? BCColorFromHex(0x366EC9u, 1.0) : BCColorFromHex(0x3E72F7u, 1.0);
    return self.dark ? BCColorFromHex(0x1E3830u, 1.0) : BCColorFromHex(0xE3F1ECu, 1.0);
}

- (NSColor *)selectedRowTopColor {
    return self.dark ? BCColorFromHex(0x4B83E0u, 1.0) : BCColorFromHex(0x6389F8u, 1.0);
}

- (NSColor *)selectedRowBottomColor {
    return self.dark ? BCColorFromHex(0x245BB8u, 1.0) : BCColorFromHex(0x2563F7u, 1.0);
}

- (NSColor *)topBarTopColor {
    return self.dark ? BCColorFromHex(0x3C3F44u, 1.0) : BCColorFromHex(0xE9E9E9u, 1.0);
}

- (NSColor *)topBarBottomColor {
    return self.dark ? BCColorFromHex(0x2A2C30u, 1.0) : BCColorFromHex(0xC6C6C6u, 1.0);
}

- (NSColor *)topBarSeparatorColor {
    return self.dark ? BCColorFromHex(0x141517u, 1.0) : BCColorFromHex(0x6E6E6Eu, 1.0);
}

- (NSColor *)borderColor {
    if (self.classic)
        return self.dark ? BCColorFromHex(0x3E4147u, 1.0) : BCColorFromHex(0xC8C8C8u, 1.0);
    return self.dark ? BCColorFromHex(0x2F3834u, 1.0) : BCColorFromHex(0xD9D4CBu, 1.0);
}

- (NSColor *)accentColor {
    if (self.classic)
        return self.dark ? BCColorFromHex(0x5A9AE8u, 1.0) : BCColorFromHex(0x2E7CF6u, 1.0);
    return self.dark ? BCColorFromHex(HM_COLOR_JADE_HEX, 1.0)
                     : BCColorFromHex(HM_COLOR_EMERALD_HEX, 1.0);
}

- (NSColor *)primaryText {
    if (self.classic)
        return self.dark ? BCColorFromHex(0xFAF8F5u, 1.0) : BCColorFromHex(0x141210u, 1.0);
    return self.dark ? BCColorFromHex(0xF2F5F3u, 1.0) : BCColorFromHex(0x161A18u, 1.0);
}

- (NSColor *)secondaryText {
    if (self.classic)
        return self.dark ? BCColorFromHex(0xC2C6CCu, 1.0) : BCColorFromHex(0x5E5C5Au, 1.0);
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
+ (NSRect)titleRectForRowRect:(NSRect)rowRect
                        textX:(CGFloat)textX
                        textW:(CGFloat)textW
                    titleSize:(NSSize)titleSize;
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
            if (self.theme.classic) {
                NSRect fullRow = NSMakeRect(0.0, rowY, w, kBCRowHeight);
                BCFillVGrad(fullRow, [self.theme selectedRowTopColor],
                            [self.theme selectedRowBottomColor]);
                [BCColorFromHex(0x587FEEu, 1.0) setFill];
                NSRectFill(NSMakeRect(0.0, NSMaxY(fullRow) - 1.0, w, 1.0));
                [BCColorFromHex(0x0D52EBu, 1.0) setFill];
                NSRectFill(NSMakeRect(0.0, NSMinY(fullRow), w, 1.0));
            } else {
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
            NSColor *hintCol = self.theme.classic ? [NSColor whiteColor] : [self.theme accentColor];
            NSDictionary *hintAttrs = @{
                NSFontAttributeName : BCFont(HM_FONT_CAPTION_PT, YES),
                NSForegroundColorAttributeName : hintCol,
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

        BOOL classicSel = (selected && self.theme.classic);
        NSDictionary *titleAttrs = @{
            NSFontAttributeName : (item.category == BCResultCategoryCalc)
                ? BCMonoFont(HM_FONT_HEADLINE_PT)
                : BCFont(HM_FONT_SUBHEAD_PT, YES),
            NSForegroundColorAttributeName : classicSel ? [NSColor whiteColor]
                                                        : [self.theme primaryText],
            NSParagraphStyleAttributeName : truncStyle,
        };
        NSDictionary *subAttrs = @{
            NSFontAttributeName : BCFont(HM_FONT_CAPTION_PT, NO),
            NSForegroundColorAttributeName : classicSel ? [NSColor colorWithCalibratedWhite:1.0
                                                                                      alpha:0.86]
                                                        : [self.theme secondaryText],
            NSParagraphStyleAttributeName : truncStyle,
        };

        NSString *title = item.title ?: @"";
        NSString *subtitle = item.subtitle ?: @"";
        NSSize titleSize = [title sizeWithAttributes:titleAttrs];
        NSSize subSize = [subtitle sizeWithAttributes:subAttrs];
        NSRect titleRect = [BCResultsView titleRectForRowRect:rowRect
                                                        textX:textX
                                                        textW:textW
                                                    titleSize:titleSize];
        CGFloat subH = MAX(16.0, ceil(subSize.height) + 1.0);
        NSRect subRect = NSMakeRect(textX, NSMinY(rowRect) + 3.0, textW, subH);
        [title drawInRect:titleRect withAttributes:titleAttrs];
        [subtitle drawInRect:subRect withAttributes:subAttrs];
    }
}

+ (NSRect)titleRectForRowRect:(NSRect)rowRect
                        textX:(CGFloat)textX
                        textW:(CGFloat)textW
                    titleSize:(NSSize)titleSize {
    /* Ensure titleRect height always exceeds font line height (e.g. JetBrainsMono 15pt = 20pt)
     * so AppKit drawInRect: never drops the first line. */
    CGFloat titleH = MAX(22.0, ceil(titleSize.height) + 2.0);
    CGFloat maxH = MAX(22.0, NSHeight(rowRect) - 18.0);
    if (titleH > maxH) {
        titleH = maxH;
    }
    CGFloat titleY = NSMaxY(rowRect) - titleH - 1.0;
    return NSMakeRect(textX, titleY, textW, titleH);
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
    return NO;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = self.bounds;
    CGFloat w = NSWidth(b);
    CGFloat h = NSHeight(b);
    CGFloat radius = self.theme.classic ? 5.0 : HM_CORNER_RADIUS_WINDOW_PT;

    /* Clip the whole surface to the rounded Spotlight-style shell so the
     * corners stay transparent for SkyLight's alpha-shape shadow. */
    CGContextRef ctx = [[NSGraphicsContext currentContext] graphicsPort];
    if (ctx != NULL) {
        CGContextSaveGState(ctx);
        NSBezierPath *clipPath = [NSBezierPath bezierPathWithRoundedRect:b
                                                                 xRadius:radius
                                                                 yRadius:radius];
        [clipPath addClip];
    }

    /* Base Harmony surface (heavy backdrop blur intentionally OFF) */
    [[self.theme windowBackground] setFill];
    NSRectFill(b);

    if (self.theme.classic) {
        /* Classic Mavericks metallic search header strip */
        NSRect headerRect = NSMakeRect(0.0, h - kBCTopBarHeight, w, kBCTopBarHeight);
        BCFillVGrad(headerRect, [self.theme topBarTopColor], [self.theme topBarBottomColor]);
        if (!self.theme.dark) {
            [[NSColor colorWithCalibratedWhite:1.0 alpha:0.65] setFill];
            NSRectFill(NSMakeRect(0.0, h - 1.0, w, 1.0));
        }
    }

    /* Top search card */
    NSRect searchBox =
        NSMakeRect(HM_SPACING_LG_PT, h - kBCTopBarHeight + 12.0, w - 2.0 * HM_SPACING_LG_PT, 44.0);
    CGFloat boxRad = self.theme.classic ? 4.0 : 8.0;
    NSBezierPath *outerBorder = [NSBezierPath bezierPathWithRoundedRect:searchBox
                                                                xRadius:boxRad
                                                                yRadius:boxRad];
    [(self.theme.classic ? [self.theme topBarSeparatorColor] : [self.theme accentColor]) setFill];
    [outerBorder fill];

    NSRect innerBox =
        NSInsetRect(searchBox, self.theme.classic ? 1.0 : 1.5, self.theme.classic ? 1.0 : 1.5);
    NSBezierPath *innerCard = [NSBezierPath bezierPathWithRoundedRect:innerBox
                                                              xRadius:boxRad - 1.0
                                                              yRadius:boxRad - 1.0];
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
    [(self.theme.classic ? [self.theme topBarSeparatorColor] : [self.theme borderColor]) setFill];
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

    if (ctx != NULL)
        CGContextRestoreGState(ctx);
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
    return NO;
}

- (BOOL)isMovableByWindowBackground {
    return YES;
}

/* Spotlight-style panel: no zoom/fullscreen/minimize affordances even via menu,
 * keyboard, or double-click on the background. */
- (void)performZoom:(id)sender {
    (void)sender;
}

- (void)zoom:(id)sender {
    (void)sender;
}

- (void)toggleFullScreen:(id)sender {
    (void)sender;
}

- (void)performMiniaturize:(id)sender {
    (void)sender;
}

- (void)miniaturize:(id)sender {
    (void)sender;
}

- (void)resignKeyWindow {
    BOOL wasVisible = [self isVisible];
    [super resignKeyWindow];
    if (wasVisible && [self isVisible] && self.keyHandler) {
        [self.keyHandler dismissPanel];
    }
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
@property (nonatomic, assign) int themeNotifyToken;
@property (nonatomic, assign) int toggleNotifyToken;
@property (nonatomic, assign) NSUInteger showGeneration;
@property (nonatomic, assign) BOOL initialPaintCompleted;
@property (nonatomic, assign) BOOL hasShownOnce;
@end

@implementation BCAppController

- (instancetype)init {
    self = [super init];
    if (self) {
        _theme = [[BCTheme alloc] init];
        _theme.dark = BCIsSystemDarkMode();
        _theme.classic = BCIsClassicTheme();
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
    [[NSDistributedNotificationCenter defaultCenter] removeObserver:self];
}

- (void)applicationDidFinishLaunching:(NSNotification *)note {
    (void)note;
    [self buildWindow];
    [self registerNotifications];
    [self showAndFocusPanel];
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {
    (void)sender;
    return NO;
}

- (BOOL)applicationShouldHandleReopen:(NSApplication *)sender hasVisibleWindows:(BOOL)flag {
    (void)sender;
    (void)flag;
    [self showAndFocusPanel];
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

    /* Spotlight-like panel: borderless so the window server never draws a
     * titlebar/traffic lights and there is no zoom/full-screen control. */
    NSWindowStyleMask mask = NSWindowStyleMaskBorderless;
    self.window = [[BCPanelWindow alloc] initWithContentRect:frame
                                                   styleMask:mask
                                                     backing:NSBackingStoreBuffered
                                                       defer:NO];
    self.window.title = @"";
    self.window.keyHandler = self;
    /* Beacon is an ordinary app window (normal level 0); only real floating
     * panels and modal alerts use NSFloatingWindowLevel / NSModalPanelWindowLevel. */
    [self.window setReleasedWhenClosed:NO];
    [self.window setOpaque:NO];
    [self.window setBackgroundColor:[NSColor clearColor]];
    [self.window setHasShadow:YES];

    NSRect contentBounds = NSMakeRect(0.0, 0.0, winW, winH);
    self.rootView = [[BCRootView alloc] initWithFrame:contentBounds];
    self.rootView.theme = self.theme;
    self.window.contentView = self.rootView;

    /* Search input field inside top card */
    NSRect fieldFrame = NSMakeRect(HM_SPACING_LG_PT + 40.0, winH - kBCTopBarHeight + 20.0,
                                   winW - 2.0 * HM_SPACING_LG_PT - 52.0, 28.0);
    self.searchField = [[NSTextField alloc] initWithFrame:fieldFrame];
    self.searchField.delegate = self;
    self.searchField.editable = YES;
    self.searchField.selectable = YES;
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

    [self applyThemeColorsWithoutFlush];
}

- (void)configureFieldEditor:(NSText *)editor resetSelection:(BOOL)resetSelection {
    if (!editor) {
        return;
    }
    NSUInteger textLen = editor.string.length;
    NSRange savedRange = resetSelection ? NSMakeRange(0, 0) : [editor selectedRange];
    if (savedRange.location > textLen) {
        savedRange = NSMakeRange(textLen, 0);
    } else if (savedRange.location + savedRange.length > textLen) {
        savedRange.length = textLen - savedRange.location;
    }
    [editor setTextColor:[self.theme primaryText]];
    if ([editor isKindOfClass:[NSTextView class]]) {
        NSTextView *tv = (NSTextView *)editor;
        [tv setDrawsBackground:NO];
        [tv setBackgroundColor:[self.theme cardBackground]];
        [tv setInsertionPointColor:[self.theme accentColor]];
        [tv setTypingAttributes:@{
            NSFontAttributeName : self.searchField.font ?: BCFont(HM_FONT_TITLE3_PT, NO),
            NSForegroundColorAttributeName : [self.theme primaryText],
        }];
    }
    /* Restore caret explicitly: EdenOS NSTextView attribute writes reset selection to {0, 0}. */
    [editor setSelectedRange:savedRange];
    [editor setNeedsDisplay:YES];
}

- (void)applyThemeColorsWithoutFlush {
    self.window.backgroundColor = [self.theme windowBackground];
    self.searchField.textColor = [self.theme primaryText];
    self.searchField.backgroundColor = [self.theme cardBackground];
    [self configureFieldEditor:[self.searchField currentEditor] resetSelection:NO];
    self.rootView.theme = self.theme;
    self.resultsView.theme = self.theme;
}

- (void)applyThemeColors {
    [self applyThemeColorsWithoutFlush];
    [self flushWindowAtomically];
}

- (void)flushWindowAtomically {
    if (!self.window) {
        return;
    }
    NSView *themeFrame = [self.window.contentView superview];
    if (themeFrame) {
        [themeFrame setNeedsDisplay:YES];
    }
    [self.rootView setNeedsDisplay:YES];
    [self.resultsView setNeedsDisplay:YES];
    [self.searchField setNeedsDisplay:YES];
    NSText *editor = [self.searchField currentEditor];
    if (editor) {
        [editor setNeedsDisplay:YES];
    }
    [self.window disableFlushWindow];
    [self.window display];
    [self.window enableFlushWindow];
    [self.window flushWindow];
    [self.window setViewsNeedDisplay:NO];
    self.initialPaintCompleted = YES;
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

    /* Clicking outside the panel (another app or the desktop) deactivates us;
     * dismiss like Spotlight. */
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(handleAppResignedActive:)
                                                 name:NSApplicationDidResignActiveNotification
                                               object:nil];
}

- (void)handleSystemThemeNotification:(NSNotification *)note {
    (void)note;
    [self refreshThemeIfChanged];
}

- (void)handleAppResignedActive:(NSNotification *)note {
    (void)note;
    if (self.window && [self.window isVisible]) {
        [self dismissPanel];
    }
}

- (void)refreshThemeIfChanged {
    BOOL darkNow = BCIsSystemDarkMode();
    BOOL classicNow = BCIsClassicTheme();
    if (darkNow != self.theme.dark || classicNow != self.theme.classic) {
        self.theme.dark = darkNow;
        self.theme.classic = classicNow;
        [self applyThemeColors];
    }
}

- (void)populateSearchResultsForString:(NSString *)rawQuery {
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
}

- (void)resetSearchStateWithoutFlush {
    NSText *editor = [self.searchField currentEditor];
    if (editor) {
        [editor setString:@""];
        [editor setSelectedRange:NSMakeRange(0, 0)];
    }
    [self.searchField abortEditing];
    self.searchField.stringValue = @"";
    [self populateSearchResultsForString:@""];
}

- (void)showAndFocusPanel {
    self.showGeneration++;
    NSUInteger gen = self.showGeneration;
    BOOL isColdShow = !self.hasShownOnce;
    self.hasShownOnce = YES;

    self.theme.dark = BCIsSystemDarkMode();
    [self resetSearchStateWithoutFlush];
    [self applyThemeColorsWithoutFlush];

    [self.window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    /* Force fresh field-editor attachment even if searchField remained firstResponder
     * after abortEditing (NSWindow -makeFirstResponder: short-circuits on identity). */
    [self.window makeFirstResponder:nil];
    [self.window makeFirstResponder:self.searchField];
    if (![self.searchField currentEditor]) {
        [self.searchField selectText:nil];
    }
    NSText *editor = [self.searchField currentEditor];
    if (editor) {
        [self.window makeFirstResponder:editor];
        [self configureFieldEditor:editor resetSelection:YES];
    }
    [self flushWindowAtomically];

    /* Bounded post-show repaint settle (~100ms) on cold launch, cancelled on user input
     * or dismiss, so the SkyLight surface is non-blank in both Light and Dark Mode. */
    if (isColdShow) {
        __weak typeof(self) weakSelf = self;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(100 * NSEC_PER_MSEC)),
                       dispatch_get_main_queue(), ^{
                           BCAppController *strongSelf = weakSelf;
                           if (!strongSelf || strongSelf.showGeneration != gen ||
                               ![strongSelf.window isVisible]) {
                               return;
                           }
                           [strongSelf flushWindowAtomically];
                       });
    }
}

- (void)dismissPanel {
    self.showGeneration++;
    [self resetSearchStateWithoutFlush];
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
    [self populateSearchResultsForString:rawQuery];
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

- (void)controlTextDidBeginEditing:(NSNotification *)obj {
    (void)obj;
    [self configureFieldEditor:[self.searchField currentEditor] resetSelection:NO];
}

- (void)controlTextDidChange:(NSNotification *)obj {
    (void)obj;
    self.showGeneration++;
    NSText *editor = [self.searchField currentEditor];
    NSRange savedRange = editor ? [editor selectedRange] : NSMakeRange(0, 0);
    NSString *query = editor ? (editor.string ?: @"") : (self.searchField.stringValue ?: @"");

    /* Do NOT call [editor setTextColor:] here: mutating textStorage attributes on
     * EdenOS AppKit resets NSTextView selectedRange to {0, 0}, causing reversed typing. */
    [self runSearchForString:query];

    NSText *activeEditor = [self.searchField currentEditor];
    if (activeEditor && activeEditor == editor) {
        if ([activeEditor isKindOfClass:[NSTextView class]]) {
            [(NSTextView *)activeEditor setTypingAttributes:@{
                NSFontAttributeName : self.searchField.font ?: BCFont(HM_FONT_TITLE3_PT, NO),
                NSForegroundColorAttributeName : [self.theme primaryText],
            }];
        }
        NSUInteger len = activeEditor.string.length;
        if (savedRange.location > len) {
            savedRange = NSMakeRange(len, 0);
        } else if (savedRange.location + savedRange.length > len) {
            savedRange.length = len - savedRange.location;
        }
        if (!NSEqualRanges([activeEditor selectedRange], savedRange)) {
            [activeEditor setSelectedRange:savedRange];
        }
    }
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
    self.showGeneration++;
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

/* Declared for the --self-test reopen check; implemented by BCAppController. */
@interface BCAppController (BCReopenTest)
- (BOOL)applicationShouldHandleReopen:(NSApplication *)application hasVisibleWindows:(BOOL)visible;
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

    /* 9. P1-LIVE-45: Cold-show non-blank initial surface/layout check */
    (void)[NSApplication sharedApplication];
    BCAppController *ctrl = [[BCAppController alloc] init];
    ctrl.engine = engine;
    [ctrl buildWindow];
    [ctrl showAndFocusPanel];

    BOOL coldWindowOk =
        (ctrl.window != nil && ctrl.rootView != nil && ctrl.searchField != nil &&
         ctrl.resultsView != nil && ctrl.initialPaintCompleted &&
         NSWidth(ctrl.rootView.bounds) >= 600.0 && NSHeight(ctrl.rootView.bounds) >= 400.0 &&
         NSWidth(ctrl.resultsView.bounds) >= 600.0 && NSHeight(ctrl.resultsView.bounds) >= 200.0);
    BOOL coldQuickLaunchOk =
        ([ctrl.resultsView.sectionHeader isEqualToString:@"QUICK LAUNCH"] &&
         ctrl.resultsView.results.count > 0 && [ctrl.searchField.stringValue length] == 0);
    int coldPaintOk = (coldWindowOk && coldQuickLaunchOk) ? 1 : 0;
    printf("CHECK BEACON_COLD_PAINT_OK: %d (painted=%d results=%lu)\n", coldPaintOk,
           ctrl.initialPaintCompleted ? 1 : 0, (unsigned long)ctrl.resultsView.results.count);
    if (!coldPaintOk) {
        fails++;
    }

    /* 10. P1-LIVE-45: Sequential character insertion ("Pulse") -> forward order & caret=5 */
    NSText *editor = [ctrl.searchField currentEditor];
    if (!editor) {
        [ctrl.window makeFirstResponder:ctrl.searchField];
        editor = [ctrl.searchField currentEditor];
    }
    NSArray<NSString *> *chars = @[ @"P", @"u", @"l", @"s", @"e" ];
    for (NSString *ch in chars) {
        if ([editor isKindOfClass:[NSTextView class]]) {
            [(NSTextView *)editor insertText:ch];
        } else if (editor) {
            NSRange sel = [editor selectedRange];
            [editor replaceCharactersInRange:sel withString:ch];
            [editor setSelectedRange:NSMakeRange(sel.location + ch.length, 0)];
            NSNotification *note =
                [NSNotification notificationWithName:NSControlTextDidChangeNotification
                                              object:ctrl.searchField];
            [ctrl controlTextDidChange:note];
        }
    }
    NSString *typedStr = editor ? (editor.string ?: @"") : (ctrl.searchField.stringValue ?: @"");
    NSRange typedCaret = editor ? [editor selectedRange] : NSMakeRange(NSNotFound, 0);
    BOOL forwardTypingOk = ([typedStr isEqualToString:@"Pulse"] && typedCaret.location == 5 &&
                            typedCaret.length == 0 && ctrl.resultsView.results.count > 0);
    printf("CHECK BEACON_FORWARD_TYPING_OK: %d (text=\"%s\" caret=%lu)\n", forwardTypingOk ? 1 : 0,
           [typedStr UTF8String], (unsigned long)typedCaret.location);
    if (!forwardTypingOk) {
        fails++;
    }

    /* 11. P1-LIVE-45: Esc dismiss + reopen clears query, resets caret=0, reattaches editor */
    [ctrl dismissPanel];
    BOOL afterDismissEmpty = ([ctrl.searchField.stringValue length] == 0 &&
                              [ctrl.resultsView.sectionHeader isEqualToString:@"QUICK LAUNCH"]);
    [ctrl showAndFocusPanel];
    NSText *reopenEditor = [ctrl.searchField currentEditor];
    NSString *reopenStr =
        reopenEditor ? (reopenEditor.string ?: @"") : (ctrl.searchField.stringValue ?: @"");
    NSRange reopenCaret = reopenEditor ? [reopenEditor selectedRange] : NSMakeRange(NSNotFound, 0);
    BOOL cleanReopen = (afterDismissEmpty && reopenEditor != nil && reopenStr.length == 0 &&
                        reopenCaret.location == 0 && reopenCaret.length == 0 &&
                        [ctrl.resultsView.sectionHeader isEqualToString:@"QUICK LAUNCH"] &&
                        ctrl.resultsView.results.count > 0);
    /* Verify typing works immediately after Esc + reopen ("2+2" -> "= 4") */
    NSArray<NSString *> *calcChars = @[ @"2", @"+", @"2" ];
    for (NSString *ch in calcChars) {
        if ([reopenEditor isKindOfClass:[NSTextView class]]) {
            [(NSTextView *)reopenEditor insertText:ch];
        } else if (reopenEditor) {
            NSRange sel = [reopenEditor selectedRange];
            [reopenEditor replaceCharactersInRange:sel withString:ch];
            [reopenEditor setSelectedRange:NSMakeRange(sel.location + ch.length, 0)];
            NSNotification *note =
                [NSNotification notificationWithName:NSControlTextDidChangeNotification
                                              object:ctrl.searchField];
            [ctrl controlTextDidChange:note];
        }
    }
    NSString *retypeStr = reopenEditor ? (reopenEditor.string ?: @"") : @"";
    NSRange retypeCaret = reopenEditor ? [reopenEditor selectedRange] : NSMakeRange(NSNotFound, 0);
    BOOL retypeCalcOk = ([retypeStr isEqualToString:@"2+2"] && retypeCaret.location == 3 &&
                         ctrl.resultsView.results.count > 0 &&
                         ctrl.resultsView.results[0].category == BCResultCategoryCalc &&
                         [ctrl.resultsView.results[0].calcValueString isEqualToString:@"4"]);
    BOOL escResetOk = (cleanReopen && retypeCalcOk);
    printf("CHECK BEACON_ESC_RESET_OK: %d (reopen=\"%s\" retype=\"%s\" caret=%lu)\n",
           escResetOk ? 1 : 0, [reopenStr UTF8String], [retypeStr UTF8String],
           (unsigned long)retypeCaret.location);
    if (!escResetOk) {
        fails++;
    }

    /* 12. P2-LIVE-33: Deterministic Calc ("2+2" -> "= 4") title layout & pixel check (Light + Dark) */
    {
        NSRect rb = ctrl.resultsView.bounds;
        NSInteger bmpW = (NSInteger)floor(NSWidth(rb));
        NSInteger bmpH = (NSInteger)floor(NSHeight(rb));
        CGFloat topY = NSHeight(rb) - kBCHeaderHeight - 4.0;
        CGFloat rowY = topY - kBCRowHeight;
        NSRect rowRect = NSMakeRect(HM_SPACING_MD_PT, rowY + 2.0,
                                    NSWidth(rb) - 2.0 * HM_SPACING_MD_PT, kBCRowHeight - 4.0);
        CGFloat textX = NSMinX(rowRect) + 12.0 + 46.0 + 12.0;

        NSFont *calcFont = BCMonoFont(HM_FONT_HEADLINE_PT);
        NSDictionary *calcAttrs = @{
            NSFontAttributeName : calcFont ?: BCFont(HM_FONT_HEADLINE_PT, NO),
        };
        NSSize calcTitleSz = [@"= 4" sizeWithAttributes:calcAttrs];
        NSRect calcTitleRect = [BCResultsView titleRectForRowRect:rowRect
                                                            textX:textX
                                                            textW:NSMaxX(rowRect) - textX - 90.0
                                                        titleSize:calcTitleSz];
        CGFloat calcRectH = NSHeight(calcTitleRect);
        BOOL fontFitsRect =
            (calcFont != nil && calcTitleSz.width > 0.0 && calcTitleSz.height > 0.0 &&
             calcRectH >= ceil(calcTitleSz.height) + 2.0);

        NSUInteger lightInk = 0;
        NSUInteger darkInk = 0;
        for (int pass = 0; pass < 2; pass++) {
            ctrl.theme.dark = (pass == 1);
            ctrl.resultsView.theme = ctrl.theme;
            NSBitmapImageRep *rep =
                [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                        pixelsWide:bmpW
                                                        pixelsHigh:bmpH
                                                     bitsPerSample:8
                                                   samplesPerPixel:4
                                                          hasAlpha:YES
                                                          isPlanar:NO
                                                    colorSpaceName:NSCalibratedRGBColorSpace
                                                       bytesPerRow:bmpW * 4
                                                      bitsPerPixel:32];
            if (rep) {
                NSGraphicsContext *prev = [NSGraphicsContext currentContext];
                NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
                if (ctx) {
                    [NSGraphicsContext setCurrentContext:ctx];
                    [ctrl.resultsView drawRect:rb];
                    [ctx flushGraphics];
                    [NSGraphicsContext setCurrentContext:prev];

                    const unsigned char *px = [rep bitmapData];
                    if (px) {
                        /* Sample background pixel in row 0 away from text */
                        NSInteger bgX = MIN(bmpW - 20, (NSInteger)floor(textX) + 180);
                        NSInteger bgViewY = (NSInteger)floor(NSMidY(rowRect) + 8.0);
                        NSInteger bgY = MAX(0, MIN(bmpH - 1, bmpH - 1 - bgViewY));
                        const unsigned char *bg = px + (bgY * bmpW + bgX) * 4;

                        NSInteger x0 = MAX(0, (NSInteger)floor(textX));
                        NSInteger x1 = MIN(bmpW - 1, x0 + 80);
                        NSInteger yViewMin = (NSInteger)floor(NSMidY(rowRect) + 1.0);
                        NSInteger yViewMax = (NSInteger)floor(NSMaxY(rowRect) - 1.0);
                        NSUInteger ink = 0;
                        for (NSInteger vy = yViewMin; vy <= yViewMax; vy++) {
                            NSInteger py = bmpH - 1 - vy;
                            if (py < 0 || py >= bmpH)
                                continue;
                            const unsigned char *rowPtr = px + py * bmpW * 4;
                            for (NSInteger x = x0; x <= x1; x++) {
                                const unsigned char *p = rowPtr + x * 4;
                                int dr = (int)p[0] - (int)bg[0];
                                int dg = (int)p[1] - (int)bg[1];
                                int db = (int)p[2] - (int)bg[2];
                                if (dr * dr + dg * dg + db * db > 400) {
                                    ink++;
                                }
                            }
                        }
                        if (pass == 0) {
                            lightInk = ink;
                        } else {
                            darkInk = ink;
                        }
                    }
                }
            }
        }
        BOOL calcRenderOk = (fontFitsRect && lightInk >= 12 && darkInk >= 12);
        printf("CHECK BEACON_CALC_RENDER_OK: %d (font=%s titleH=%.1f rectH=%.1f light_px=%lu "
               "dark_px=%lu)\n",
               calcRenderOk ? 1 : 0, calcFont ? [[calcFont fontName] UTF8String] : "nil",
               (double)calcTitleSz.height, (double)calcRectH, (unsigned long)lightInk,
               (unsigned long)darkInk);
        if (!calcRenderOk) {
            fails++;
        }
    }

    /* 13. #411: Reopen after hiding restores the panel and accepts typing, 5 times */
    {
        BOOL reopenOk = YES;
        SEL reopenSel = @selector(applicationShouldHandleReopen:hasVisibleWindows:);
        for (int i = 0; i < 5 && reopenOk; i++) {
            [ctrl dismissPanel];
            if ([ctrl.window isVisible]) {
                reopenOk = NO;
                break;
            }
            if (![ctrl respondsToSelector:reopenSel]) {
                reopenOk = NO;
                break;
            }
            BOOL handled = [ctrl applicationShouldHandleReopen:NSApp hasVisibleWindows:NO];
            NSText *ed = [ctrl.searchField currentEditor];
            BOOL visible = [ctrl.window isVisible] && handled == NO && ed != nil;
            if (visible) {
                if ([ed isKindOfClass:[NSTextView class]]) {
                    [(NSTextView *)ed insertText:@"2+2"];
                } else {
                    NSRange sel = [ed selectedRange];
                    [ed replaceCharactersInRange:sel withString:@"2+2"];
                    [ed setSelectedRange:NSMakeRange(sel.location + 3, 0)];
                    NSNotification *note =
                        [NSNotification notificationWithName:NSControlTextDidChangeNotification
                                                      object:ctrl.searchField];
                    [ctrl controlTextDidChange:note];
                }
            }
            NSString *text = ed ? (ed.string ?: @"") : @"";
            BOOL calc = (ctrl.resultsView.results.count > 0 &&
                         ctrl.resultsView.results[0].category == BCResultCategoryCalc &&
                         [ctrl.resultsView.results[0].calcValueString isEqualToString:@"4"]);
            if (!visible || ![text isEqualToString:@"2+2"] || !calc)
                reopenOk = NO;
        }
        [ctrl dismissPanel];
        [ctrl togglePanel];
        BOOL toggleOn = [ctrl.window isVisible];
        [ctrl togglePanel];
        BOOL toggleOff = ![ctrl.window isVisible];
        BOOL toggleOk = toggleOn && toggleOff;
        printf("CHECK BEACON_REOPEN_OK: %d\n", reopenOk ? 1 : 0);
        printf("CHECK BEACON_TOGGLE_OK: %d\n", toggleOk ? 1 : 0);
        if (!reopenOk)
            fails++;
        if (!toggleOk)
            fails++;
    }

    [ctrl dismissPanel];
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
        [app setActivationPolicy:NSApplicationActivationPolicyAccessory];
        BCAppController *controller = [[BCAppController alloc] init];
        [app setDelegate:controller];
        [app run];
    }
    return 0;
}
