/* SPDX-License-Identifier: GPL-3.0-only */
/* Additional permission: LICENSES/EdenOS-app-exception.txt */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
#import "PLThemeAndViews.h"

#include <eden/HarmonyMetrics.h>
#include <math.h>
#include <sys/stat.h>

static NSColor *PLHex(uint32_t hex, CGFloat alpha) {
    return [NSColor colorWithSRGBRed:((hex >> 16) & 0xFF) / 255.0
                               green:((hex >> 8) & 0xFF) / 255.0
                                blue:(hex & 0xFF) / 255.0
                               alpha:alpha];
}

NSFont *PLTabularFont(CGFloat size, NSFontWeight weight) {
    static NSMutableDictionary<NSString *, NSFont *> *sCache = nil;
    if (!sCache) {
        sCache = [NSMutableDictionary dictionaryWithCapacity:8];
    }
    NSString *key = [NSString stringWithFormat:@"%.2f_%.2f", (double)size, (double)weight];
    NSFont *cached = sCache[key];
    if (cached) {
        return cached;
    }
    NSFont *f = nil;
    if ([NSFont respondsToSelector:@selector(monospacedDigitSystemFontOfSize:weight:)]) {
        f = [NSFont monospacedDigitSystemFontOfSize:size weight:weight];
    }
    if (!f) {
        f = [NSFont systemFontOfSize:size weight:weight];
    }
    if (f) {
        sCache[key] = f;
    }
    return f;
}

static NSString *sPLTestGlobalPrefsPath = nil;
static BOOL sPLCachedThemeValid = NO;
static BOOL sPLCachedThemeDark = NO;
static time_t sPLCachedPrefsMtime = 0;
static off_t sPLCachedPrefsSize = 0;
static ino_t sPLCachedPrefsIno = 0;
static BOOL sPLCachedPrefsMissing = NO;

@implementation PLTheme

+ (void)setTestGlobalPrefsPath:(NSString *)path {
    sPLTestGlobalPrefsPath = [path copy];
    sPLCachedThemeValid = NO;
}

+ (void)invalidateThemeCache {
    sPLCachedThemeValid = NO;
}

+ (BOOL)detectSystemDarkMode {
    if (sPLTestGlobalPrefsPath.length > 0) {
        NSDictionary *dict = [NSDictionary dictionaryWithContentsOfFile:sPLTestGlobalPrefsPath];
        id val = dict[@"AppleInterfaceStyle"];
        return ([val isKindOfClass:[NSString class]] &&
                [(NSString *)val rangeOfString:@"Dark" options:NSCaseInsensitiveSearch].location !=
                    NSNotFound);
    }

    const char *env = getenv("EDEN_THEME_MODE");
    if (env && env[0] != '\0') {
        return (strcasecmp(env, "dark") == 0);
    }

    NSString *home = NSHomeDirectory();
    NSString *gpPath = [home stringByAppendingPathComponent:
                                 @"Library/Preferences/.GlobalPreferences.plist"];
    struct stat st;
    BOOL haveStat = (gpPath.length > 0 && stat([gpPath fileSystemRepresentation], &st) == 0);
    if (sPLCachedThemeValid) {
        if (haveStat && !sPLCachedPrefsMissing && st.st_mtime == sPLCachedPrefsMtime &&
            st.st_size == sPLCachedPrefsSize && st.st_ino == sPLCachedPrefsIno) {
            return sPLCachedThemeDark;
        }
        if (!haveStat && sPLCachedPrefsMissing) {
            return sPLCachedThemeDark;
        }
    }

    BOOL isDark = NO;
    BOOL resolvedFromFile = NO;
    if (haveStat) {
        NSDictionary *gp = [NSDictionary dictionaryWithContentsOfFile:gpPath];
        id val = gp[@"AppleInterfaceStyle"];
        if ([val isKindOfClass:[NSString class]]) {
            isDark =
                ([(NSString *)val rangeOfString:@"Dark" options:NSCaseInsensitiveSearch].location !=
                 NSNotFound);
            resolvedFromFile = YES;
        }
    }
    if (!resolvedFromFile) {
        CFPropertyListRef styleVal =
            CFPreferencesCopyValue(CFSTR("AppleInterfaceStyle"), kCFPreferencesAnyApplication,
                                   kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
        if (styleVal) {
            if (CFGetTypeID(styleVal) == CFStringGetTypeID()) {
                isDark = (CFStringCompare((CFStringRef)styleVal, CFSTR("Dark"),
                                          kCFCompareCaseInsensitive) == kCFCompareEqualTo);
            }
            CFRelease(styleVal);
        }
    }

    sPLCachedPrefsMtime = haveStat ? st.st_mtime : 0;
    sPLCachedPrefsSize = haveStat ? st.st_size : 0;
    sPLCachedPrefsIno = haveStat ? st.st_ino : 0;
    sPLCachedPrefsMissing = !haveStat;
    sPLCachedThemeDark = isDark;
    sPLCachedThemeValid = YES;
    return isDark;
}

+ (instancetype)themeForDark:(BOOL)dark inactive:(BOOL)inactive {
    PLTheme *t = [[PLTheme alloc] init];
    t.dark = dark;
    t.inactive = inactive;
    t.appearance =
        [NSAppearance appearanceNamed:(dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua)];

    if (dark) {
        t.toolbarTop = PLHex(inactive ? 0x2F2F31u : 0x3A3A3Cu, 1.0);
        t.toolbarBottom = PLHex(inactive ? 0x28282Au : 0x2D2D2Fu, 1.0);
        t.toolbarBorder = PLHex(0x1A1A1Cu, 1.0);
        t.toolbarBtnBg = PLHex(inactive ? 0x38383Au : 0x4A4A4Cu, 1.0);
        t.toolbarBtnBorder = PLHex(0x1E1E20u, 1.0);
        t.toolbarBtnGlyph = PLHex(inactive ? 0x88888Cu : 0xE6E6E8u, 1.0);
        t.toolbarBtnDisabledGlyph = PLHex(0x636366u, 1.0);

        t.tabSelectedBg = PLHex(inactive ? 0x48484Au : 0x5E5E60u, 1.0);
        t.tabSelectedText = PLHex(inactive ? 0xB8B8BCu : 0xFFFFFFu, 1.0);
        t.tabUnselectedBg = PLHex(inactive ? 0x343436u : 0x4A4A4Cu, 1.0);
        t.tabUnselectedText = PLHex(inactive ? 0x8A8A8Eu : 0xDCDCE0u, 1.0);
        t.tabBorder = PLHex(0x202022u, 1.0);

        t.headerBg = PLHex(0x28282Au, 1.0);
        t.headerBorder = PLHex(0x3C3C3Eu, 1.0);
        t.headerText = PLHex(0xAEAEB2u, 1.0);
        t.headerActiveText = PLHex(0xFFFFFFu, 1.0);

        t.rowEvenBg = PLHex(0x1E1E1Eu, 1.0);
        t.rowOddBg = PLHex(0x262628u, 1.0);
        t.rowSelectedBg = PLHex(inactive ? 0x3F3F41u : 0x0A60FFu, 1.0);
        t.primaryText = PLHex(0xE8E8EAu, 1.0);
        t.secondaryText = PLHex(0x9A9A9Eu, 1.0);

        t.bottomBg = PLHex(0x2A2A2Cu, 1.0);
        t.bottomCardBg = PLHex(0x1E1E1Eu, 1.0);
        t.bottomCardBorder = PLHex(0x464648u, 1.0);
        t.bottomDivider = PLHex(0x3A3A3Cu, 1.0);

        t.cpuSystemColor = PLHex(0xFF453Au, 1.0);
        t.cpuUserColor = PLHex(0x0A84FFu, 1.0);
        t.memLowColor = PLHex(0x30D158u, 1.0);
        t.memMidColor = PLHex(0xFFD60Au, 1.0);
        t.memHighColor = PLHex(0xFF453Au, 1.0);
    } else {
        t.toolbarTop = PLHex(inactive ? 0xF3F3F3u : 0xE8E6E8u, 1.0);
        t.toolbarBottom = PLHex(inactive ? 0xEAEAEAu : 0xD2D0D2u, 1.0);
        t.toolbarBorder = PLHex(0xB4B2B4u, 1.0);
        t.toolbarBtnBg = PLHex(inactive ? 0xF5F5F5u : 0xF2F2F2u, 1.0);
        t.toolbarBtnBorder = PLHex(0xBEBCBEu, 1.0);
        t.toolbarBtnGlyph = PLHex(inactive ? 0x8E8E93u : 0x4A4A4Au, 1.0);
        t.toolbarBtnDisabledGlyph = PLHex(0xB4B4B8u, 1.0);

        t.tabSelectedBg = PLHex(inactive ? 0xA8A8AAu : 0x686768u, 1.0);
        t.tabSelectedText = PLHex(0xFFFFFFu, 1.0);
        t.tabUnselectedBg = PLHex(inactive ? 0xF5F5F5u : 0xF2F2F2u, 1.0);
        t.tabUnselectedText = PLHex(inactive ? 0x88888Au : 0x333333u, 1.0);
        t.tabBorder = PLHex(0xB8B6B8u, 1.0);

        t.headerBg = PLHex(0xFFFFFFu, 1.0);
        t.headerBorder = PLHex(0xD8D8D8u, 1.0);
        t.headerText = PLHex(0x3C3C3Cu, 1.0);
        t.headerActiveText = PLHex(0x111111u, 1.0);

        t.rowEvenBg = PLHex(0xFFFFFFu, 1.0);
        t.rowOddBg = PLHex(0xF5F5F5u, 1.0);
        t.rowSelectedBg = PLHex(inactive ? 0xDCDCDCu : 0x0063E1u, 1.0);
        t.primaryText = PLHex(0x1A1A1Au, 1.0);
        t.secondaryText = PLHex(0x666666u, 1.0);

        t.bottomBg = PLHex(0xECECECu, 1.0);
        t.bottomCardBg = PLHex(0xFFFFFFu, 1.0);
        t.bottomCardBorder = PLHex(0xCFCFCFu, 1.0);
        t.bottomDivider = PLHex(0xE2E2E2u, 1.0);

        t.cpuSystemColor = PLHex(0xE03131u, 1.0);
        t.cpuUserColor = PLHex(0x007AFFu, 1.0);
        t.memLowColor = PLHex(0x2B9E48u, 1.0);
        t.memMidColor = PLHex(0xD99B00u, 1.0);
        t.memHighColor = PLHex(0xE03131u, 1.0);
    }
    return t;
}

@end

/* Original vector Eden icons (14x14 pt), zero heap allocation, crisp at 1x/2x. */
void PLDrawRowIcon(PLRowIconKind kind, NSRect r, BOOL dark) {
    CGFloat x = r.origin.x;
    CGFloat y = r.origin.y;
    if (kind == PLRowIconPulse) {
        NSBezierPath *bg = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x + 1, y + 1, 12, 12)
                                                           xRadius:2.5
                                                           yRadius:2.5];
        [PLHex(0x182622u, 1.0) setFill];
        [bg fill];
        [PLHex(0x34B391u, 1.0) setStroke];
        NSBezierPath *w = [NSBezierPath bezierPath];
        [w setLineWidth:1.3];
        [w moveToPoint:NSMakePoint(x + 2.2, y + 7.0)];
        [w lineToPoint:NSMakePoint(x + 4.8, y + 7.0)];
        [w lineToPoint:NSMakePoint(x + 6.2, y + 3.4)];
        [w lineToPoint:NSMakePoint(x + 8.0, y + 10.4)];
        [w lineToPoint:NSMakePoint(x + 9.4, y + 7.0)];
        [w lineToPoint:NSMakePoint(x + 11.8, y + 7.0)];
        [w stroke];
    } else if (kind == PLRowIconApp) {
        NSBezierPath *box =
            [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x + 1.5, y + 1.5, 11, 11)
                                            xRadius:2.2
                                            yRadius:2.2];
        [PLHex(dark ? 0x34495Eu : 0xE8EEF5u, 1.0) setFill];
        [box fill];
        [PLHex(dark ? 0x6C92B8u : 0x4A6FA5u, 1.0) setStroke];
        [box setLineWidth:1.0];
        [box stroke];
        [PLHex(dark ? 0x6C92B8u : 0x4A6FA5u, 1.0) setFill];
        NSRectFill(NSMakeRect(x + 2.0, y + 2.0, 10.0, 2.5));
    } else if (kind == PLRowIconNetwork) {
        NSBezierPath *ring =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x + 1.5, y + 1.5, 11, 11)];
        [PLHex(dark ? 0x203830u : 0xE2F2ECu, 1.0) setFill];
        [ring fill];
        [PLHex(dark ? 0x34B391u : 0x1F7A63u, 1.0) setStroke];
        [ring setLineWidth:1.1];
        [ring stroke];
        NSBezierPath *line = [NSBezierPath bezierPath];
        [line setLineWidth:1.0];
        [line moveToPoint:NSMakePoint(x + 2.5, y + 7.0)];
        [line lineToPoint:NSMakePoint(x + 11.5, y + 7.0)];
        [line moveToPoint:NSMakePoint(x + 7.0, y + 2.0)];
        [line lineToPoint:NSMakePoint(x + 7.0, y + 12.0)];
        [line stroke];
    } else {
        NSBezierPath *doc =
            [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x + 2.5, y + 1.5, 9, 11)
                                            xRadius:1.2
                                            yRadius:1.2];
        [PLHex(dark ? 0x3A3A3Cu : 0xF7F7F7u, 1.0) setFill];
        [doc fill];
        [PLHex(dark ? 0x7A7A7Eu : 0xADADADu, 1.0) setStroke];
        [doc setLineWidth:1.0];
        [doc stroke];
    }
}

/* ---- Catalina Toolbar Button (original Eden vector glyphs) ---- */

@interface PLToolbarButton ()
@property (nonatomic, assign) BOOL pressed;
@end

@implementation PLToolbarButton

+ (Class)cellClass {
    return [NSActionCell class];
}

- (BOOL)isFlipped {
    return NO;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    PLTheme *t = self.theme ?: [PLTheme themeForDark:NO inactive:NO];
    NSRect r = NSInsetRect(self.bounds, 0.5, 0.5);
    NSBezierPath *pill = [NSBezierPath bezierPathWithRoundedRect:r xRadius:3.5 yRadius:3.5];

    NSColor *bg = t.toolbarBtnBg;
    if (self.pressed && self.isEnabled) {
        bg = t.dark ? PLHex(0x5E5E60u, 1.0) : PLHex(0xDAD8DAu, 1.0);
    }
    [bg setFill];
    [pill fill];
    [t.toolbarBtnBorder setStroke];
    [pill setLineWidth:1.0];
    [pill stroke];

    NSColor *fg = self.isEnabled ? t.toolbarBtnGlyph : t.toolbarBtnDisabledGlyph;
    CGFloat cx = NSMidX(self.bounds);
    CGFloat cy = NSMidY(self.bounds);

    if (self.glyph == PLToolbarGlyphQuit) {
        /* Octagon badge with X */
        CGFloat rad = 5.8;
        CGFloat d = rad * 0.42;
        NSBezierPath *oct = [NSBezierPath bezierPath];
        [oct moveToPoint:NSMakePoint(cx - d, cy + rad)];
        [oct lineToPoint:NSMakePoint(cx + d, cy + rad)];
        [oct lineToPoint:NSMakePoint(cx + rad, cy + d)];
        [oct lineToPoint:NSMakePoint(cx + rad, cy - d)];
        [oct lineToPoint:NSMakePoint(cx + d, cy - rad)];
        [oct lineToPoint:NSMakePoint(cx - d, cy - rad)];
        [oct lineToPoint:NSMakePoint(cx - rad, cy - d)];
        [oct lineToPoint:NSMakePoint(cx - rad, cy + d)];
        [oct closePath];
        [fg setFill];
        [oct fill];

        [bg setStroke];
        NSBezierPath *x = [NSBezierPath bezierPath];
        [x setLineWidth:1.8];
        [x moveToPoint:NSMakePoint(cx - 2.6, cy - 2.6)];
        [x lineToPoint:NSMakePoint(cx + 2.6, cy + 2.6)];
        [x moveToPoint:NSMakePoint(cx - 2.6, cy + 2.6)];
        [x lineToPoint:NSMakePoint(cx + 2.6, cy - 2.6)];
        [x stroke];
    } else if (self.glyph == PLToolbarGlyphInfo) {
        NSBezierPath *circ =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - 5.8, cy - 5.8, 11.6, 11.6)];
        [fg setFill];
        [circ fill];

        [bg setFill];
        NSRectFill(NSMakeRect(cx - 0.9, cy - 3.3, 1.8, 4.4));
        NSRectFill(NSMakeRect(cx - 0.9, cy + 2.1, 1.8, 1.6));
    } else {
        /* Actions gear + small disclosure chevron */
        CGFloat gx = cx - 4.0;
        [fg setStroke];
        NSBezierPath *ring =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(gx - 3.2, cy - 3.2, 6.4, 6.4)];
        [ring setLineWidth:1.8];
        [ring stroke];
        for (int k = 0; k < 8; k++) {
            double a = (double)k * (M_PI / 4.0);
            NSBezierPath *tooth = [NSBezierPath bezierPath];
            [tooth setLineWidth:1.7];
            [tooth moveToPoint:NSMakePoint(gx + (CGFloat)cos(a) * 3.5, cy + (CGFloat)sin(a) * 3.5)];
            [tooth lineToPoint:NSMakePoint(gx + (CGFloat)cos(a) * 5.6, cy + (CGFloat)sin(a) * 5.6)];
            [tooth stroke];
        }
        NSBezierPath *chev = [NSBezierPath bezierPath];
        [chev setLineWidth:1.3];
        [chev moveToPoint:NSMakePoint(cx + 4.0, cy + 1.5)];
        [chev lineToPoint:NSMakePoint(cx + 6.5, cy - 1.3)];
        [chev lineToPoint:NSMakePoint(cx + 9.0, cy + 1.5)];
        [chev stroke];
    }
}

- (void)mouseDown:(NSEvent *)event {
    (void)event;
    if (!self.isEnabled) {
        return;
    }
    self.pressed = YES;
    [self setNeedsDisplay:YES];
    if (self.target && self.action) {
        [NSApp sendAction:self.action to:self.target from:self];
    }
    self.pressed = NO;
    [self setNeedsDisplay:YES];
}

@end

/* ---- Catalina 5-Tab Segmented Pill Control ---- */

@implementation PLTabBarControl

+ (Class)cellClass {
    return [NSActionCell class];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSUInteger n = self.titles.count;
    if (n == 0) {
        return;
    }
    PLTheme *t = self.theme ?: [PLTheme themeForDark:NO inactive:NO];
    NSRect bounds = NSInsetRect(self.bounds, 0.5, 0.5);
    NSBezierPath *outer = [NSBezierPath bezierPathWithRoundedRect:bounds xRadius:4.0 yRadius:4.0];

    [NSGraphicsContext saveGraphicsState];
    [outer addClip];

    [t.tabUnselectedBg setFill];
    NSRectFill(bounds);

    CGFloat segW = bounds.size.width / (CGFloat)n;
    for (NSUInteger i = 0; i < n; i++) {
        CGFloat x0 = floor(bounds.origin.x + (CGFloat)i * segW);
        CGFloat x1 = (i + 1 == n) ? NSMaxX(bounds) : floor(bounds.origin.x + (CGFloat)(i + 1) * segW);
        NSRect segRect = NSMakeRect(x0, bounds.origin.y, x1 - x0, bounds.size.height);

        BOOL sel = ((NSInteger)i == self.selectedSegment);
        if (sel) {
            [t.tabSelectedBg setFill];
            NSRectFill(segRect);
        }
        if (i > 0) {
            [t.tabBorder setFill];
            NSRectFill(NSMakeRect(x0, bounds.origin.y, 1.0, bounds.size.height));
        }

        NSMutableParagraphStyle *ps = [[NSMutableParagraphStyle alloc] init];
        ps.alignment = NSTextAlignmentCenter;
        NSDictionary *attrs = @{
            NSFontAttributeName : [NSFont systemFontOfSize:12.0 weight:NSFontWeightRegular],
            NSForegroundColorAttributeName : sel ? t.tabSelectedText : t.tabUnselectedText,
            NSParagraphStyleAttributeName : ps
        };
        NSString *title = self.titles[i];
        NSSize tsz = [title sizeWithAttributes:attrs];
        CGFloat ty = floor(segRect.origin.y + (segRect.size.height - tsz.height) * 0.5);
        [title drawInRect:NSMakeRect(segRect.origin.x, ty, segRect.size.width, tsz.height + 1.0)
            withAttributes:attrs];
    }

    [NSGraphicsContext restoreGraphicsState];
    [t.tabBorder setStroke];
    [outer setLineWidth:1.0];
    [outer stroke];
}

- (void)mouseDown:(NSEvent *)event {
    NSUInteger n = self.titles.count;
    if (n == 0) {
        return;
    }
    NSPoint pt = [self convertPoint:[event locationInWindow] fromView:nil];
    CGFloat segW = self.bounds.size.width / (CGFloat)n;
    NSInteger idx = (NSInteger)(pt.x / segW);
    if (idx < 0) {
        idx = 0;
    }
    if (idx >= (NSInteger)n) {
        idx = (NSInteger)n - 1;
    }
    if (idx != self.selectedSegment) {
        self.selectedSegment = idx;
        [self setNeedsDisplay:YES];
        if (self.target && self.action) {
            [NSApp sendAction:self.action to:self.target from:self];
        }
    }
}

@end

/* ---- Catalina Toolbar Gradient Bar ---- */

@implementation PLToolbarView

- (BOOL)isOpaque {
    return YES;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    PLTheme *t = self.theme ?: [PLTheme themeForDark:NO inactive:NO];
    NSRect b = self.bounds;
    NSGradient *grad = [[NSGradient alloc] initWithStartingColor:t.toolbarBottom
                                                     endingColor:t.toolbarTop];
    [grad drawInRect:b angle:90.0];
    [t.toolbarBorder setFill];
    NSRectFill(NSMakeRect(0.0, 0.0, b.size.width, 1.0));
}

@end

/* ---- Catalina Table Header Cell (22pt + Sort Chevron) ---- */

@implementation PLTableHeaderCell

- (NSSize)cellSize {
    NSSize s = [super cellSize];
    return NSMakeSize(s.width, 22.0);
}

- (void)drawWithFrame:(NSRect)cellFrame inView:(NSView *)controlView {
    (void)controlView;
    PLTheme *t = self.theme ?: [PLTheme themeForDark:NO inactive:NO];
    [t.headerBg setFill];
    NSRectFill(cellFrame);

    /* Subtle bottom + right divider */
    [t.headerBorder setFill];
    NSRectFill(NSMakeRect(cellFrame.origin.x, NSMaxY(cellFrame) - 1.0, cellFrame.size.width, 1.0));
    NSRectFill(
        NSMakeRect(NSMaxX(cellFrame) - 1.0, cellFrame.origin.y + 3.0, 1.0, cellFrame.size.height - 6.0));

    CGFloat rightPad = self.sortActive ? 16.0 : 6.0;
    NSRect textRect = NSMakeRect(cellFrame.origin.x + 6.0, cellFrame.origin.y + 3.0,
                                 MAX(4.0, cellFrame.size.width - 6.0 - rightPad),
                                 MAX(10.0, cellFrame.size.height - 5.0));

    NSMutableParagraphStyle *ps = [[NSMutableParagraphStyle alloc] init];
    ps.alignment = self.alignment;
    ps.lineBreakMode = NSLineBreakByTruncatingTail;
    NSFont *font =
        [NSFont systemFontOfSize:11.0 weight:(self.sortActive ? NSFontWeightSemibold : NSFontWeightRegular)];
    NSDictionary *attrs = @{
        NSFontAttributeName : font,
        NSForegroundColorAttributeName : self.sortActive ? t.headerActiveText : t.headerText,
        NSParagraphStyleAttributeName : ps
    };
    NSString *title = self.stringValue ?: @"";
    [title drawInRect:textRect withAttributes:attrs];

    if (self.sortActive && cellFrame.size.width >= 24.0) {
        CGFloat cx = NSMaxX(cellFrame) - 9.0;
        CGFloat cy = NSMidY(cellFrame);
        NSBezierPath *tri = [NSBezierPath bezierPath];
        if (self.sortAscending) {
            [tri moveToPoint:NSMakePoint(cx - 3.5, cy + 2.0)];
            [tri lineToPoint:NSMakePoint(cx, cy - 2.0)];
            [tri lineToPoint:NSMakePoint(cx + 3.5, cy + 2.0)];
        } else {
            [tri moveToPoint:NSMakePoint(cx - 3.5, cy - 2.0)];
            [tri lineToPoint:NSMakePoint(cx, cy + 2.0)];
            [tri lineToPoint:NSMakePoint(cx + 3.5, cy - 2.0)];
        }
        [tri closePath];
        [t.headerText setFill];
        [tri fill];
    }
}

@end

/* ---- Process Name Cell with 14x14 Eden Icon ---- */

@implementation PLProcessNameCell

- (id)copyWithZone:(NSZone *)zone {
    PLProcessNameCell *copy = [super copyWithZone:zone];
    copy.iconKind = self.iconKind;
    copy.darkMode = self.darkMode;
    return copy;
}

- (void)drawInteriorWithFrame:(NSRect)cellFrame inView:(NSView *)controlView {
    CGFloat iconSize = 14.0;
    CGFloat ix = cellFrame.origin.x + 5.0;
    CGFloat iy = floor(cellFrame.origin.y + (cellFrame.size.height - iconSize) * 0.5);
    PLDrawRowIcon(self.iconKind, NSMakeRect(ix, iy, iconSize, iconSize), self.darkMode);

    NSRect textFrame = cellFrame;
    textFrame.origin.x += iconSize + 9.0;
    textFrame.size.width = MAX(0.0, textFrame.size.width - (iconSize + 9.0));
    textFrame.origin.y += 1.0;
    [super drawInteriorWithFrame:textFrame inView:controlView];
}

@end

/* ---- Catalina 115pt Bottom Summary Panel with Rolling Graphs ---- */

static const NSUInteger kPLGraphCap = 60;

@interface PLSummaryPanelView () {
    double _cpuSysHist[60];
    double _cpuUsrHist[60];
    double _memHist[60];
    double _energyHist[60];
    double _diskReadHist[60];
    double _diskWriteHist[60];
    double _netInHist[60];
    double _netOutHist[60];
    NSUInteger _histHead;
    NSUInteger _histCount;
}
@end

@implementation PLSummaryPanelView

- (BOOL)isOpaque {
    return YES;
}

- (void)pushSampleFromSnapshot:(PLSystemSnapshot *)snap {
    if (!snap) {
        return;
    }
    NSUInteger idx = _histHead;
    if (snap.cpuOK) {
        _cpuSysHist[idx] = snap.cpuSystemPercent;
        _cpuUsrHist[idx] = snap.cpuUserPercent;
        _energyHist[idx] = snap.cpuTotalPercent;
    }
    if (snap.memOK && snap.memTotalBytes > 0) {
        _memHist[idx] = 100.0 * (double)snap.memUsedBytes / (double)snap.memTotalBytes;
    }
    _diskReadHist[idx] = snap.diskReadBytesPerSec;
    _diskWriteHist[idx] = snap.diskWriteBytesPerSec;
    _netInHist[idx] = snap.netBytesInPerSec;
    _netOutHist[idx] = snap.netBytesOutPerSec;

    _histHead = (_histHead + 1) % kPLGraphCap;
    if (_histCount < kPLGraphCap) {
        _histCount++;
    }
}

- (double)_histVal:(const double *)arr offsetFromOldest:(NSUInteger)k {
    if (_histCount == 0 || k >= _histCount) {
        return 0.0;
    }
    NSUInteger start = (_histHead + kPLGraphCap - _histCount) % kPLGraphCap;
    return arr[(start + k) % kPLGraphCap];
}

- (void)_drawKVRow:(NSString *)label
             value:(NSString *)val
        valueColor:(NSColor *)valColor
              rect:(NSRect)r
             theme:(PLTheme *)t {
    NSDictionary *lAttrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:11.0 weight:NSFontWeightRegular],
        NSForegroundColorAttributeName : t.primaryText
    };
    NSMutableParagraphStyle *rps = [[NSMutableParagraphStyle alloc] init];
    rps.alignment = NSTextAlignmentRight;
    NSDictionary *vAttrs = @{
        NSFontAttributeName : PLTabularFont(11.0, NSFontWeightRegular),
        NSForegroundColorAttributeName : valColor ?: t.primaryText,
        NSParagraphStyleAttributeName : rps
    };
    [label drawInRect:NSMakeRect(r.origin.x, r.origin.y, r.size.width * 0.62, r.size.height)
        withAttributes:lAttrs];
    [val drawInRect:NSMakeRect(r.origin.x + r.size.width * 0.50, r.origin.y, r.size.width * 0.50,
                               r.size.height)
        withAttributes:vAttrs];
}

- (void)_drawStackedGraphInRect:(NSRect)r
                          title:(NSString *)title
                         seriesA:(const double *)a
                         colorA:(NSColor *)colA
                         seriesB:(const double *)b
                         colorB:(NSColor *)colB
                       maxScale:(double)maxScale
                          theme:(PLTheme *)t {
    NSDictionary *tAttrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:9.5 weight:NSFontWeightMedium],
        NSForegroundColorAttributeName : t.secondaryText
    };
    NSSize tsz = [title sizeWithAttributes:tAttrs];
    CGFloat tx = floor(r.origin.x + (r.size.width - tsz.width) * 0.5);
    [title drawAtPoint:NSMakePoint(MAX(r.origin.x, tx), NSMaxY(r) - 14.0) withAttributes:tAttrs];

    NSRect gr = NSMakeRect(r.origin.x + 2.0, r.origin.y + 2.0, MAX(10.0, r.size.width - 4.0),
                           MAX(10.0, r.size.height - 20.0));
    [t.bottomDivider setFill];
    NSRectFill(NSMakeRect(gr.origin.x, NSMaxY(gr), gr.size.width, 1.0));

    if (_histCount == 0) {
        return;
    }

    double scale = maxScale;
    if (scale <= 0.0) {
        scale = 1024.0;
        for (NSUInteger i = 0; i < _histCount; i++) {
            double v = [self _histVal:a offsetFromOldest:i] +
                       (b ? [self _histVal:b offsetFromOldest:i] : 0.0);
            if (v > scale) {
                scale = v;
            }
        }
    }

    CGFloat barW = gr.size.width / (CGFloat)kPLGraphCap;
    NSUInteger pad = kPLGraphCap - _histCount;
    for (NSUInteger i = 0; i < _histCount; i++) {
        double va = [self _histVal:a offsetFromOldest:i];
        double vb = b ? [self _histVal:b offsetFromOldest:i] : 0.0;
        CGFloat x = gr.origin.x + (CGFloat)(pad + i) * barW;
        CGFloat ha = (CGFloat)MIN(1.0, MAX(0.0, va / scale)) * gr.size.height;
        CGFloat hb = (CGFloat)MIN(1.0, MAX(0.0, vb / scale)) * gr.size.height;
        if (ha + hb > gr.size.height) {
            hb = MAX(0.0, gr.size.height - ha);
        }
        CGFloat w = MAX(1.0, ceil(barW));
        if (ha >= 0.5) {
            [colA setFill];
            NSRectFill(NSMakeRect(x, gr.origin.y, w, ha));
        }
        if (b && hb >= 0.5) {
            [colB setFill];
            NSRectFill(NSMakeRect(x, gr.origin.y + ha, w, hb));
        }
    }
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    PLTheme *t = self.theme ?: [PLTheme themeForDark:NO inactive:NO];
    NSRect b = self.bounds;
    [t.bottomBg setFill];
    NSRectFill(b);

    /* Top border separating table from bottom summary area */
    [t.headerBorder setFill];
    NSRectFill(NSMakeRect(0.0, NSMaxY(b) - 1.0, b.size.width, 1.0));

    CGFloat cardW = MIN(MAX(560.0, b.size.width - 160.0), b.size.width - 28.0);
    CGFloat cardX = floor((b.size.width - cardW) * 0.5);
    NSRect card = NSMakeRect(cardX, 11.0, cardW, b.size.height - 23.0);

    NSBezierPath *box = [NSBezierPath bezierPathWithRoundedRect:card xRadius:5.0 yRadius:5.0];
    [t.bottomCardBg setFill];
    [box fill];
    [t.bottomCardBorder setStroke];
    [box setLineWidth:1.0];
    [box stroke];

    CGFloat colW = floor(card.size.width / 3.0);
    NSRect leftCol = NSMakeRect(card.origin.x + 12.0, card.origin.y + 8.0, colW - 22.0,
                                card.size.height - 16.0);
    NSRect midCol = NSMakeRect(card.origin.x + colW + 8.0, card.origin.y + 6.0, colW - 16.0,
                               card.size.height - 12.0);
    NSRect rightCol = NSMakeRect(card.origin.x + colW * 2.0 + 12.0, card.origin.y + 8.0,
                                 card.size.width - colW * 2.0 - 24.0, card.size.height - 16.0);

    [t.bottomDivider setFill];
    NSRectFill(NSMakeRect(card.origin.x + colW, card.origin.y + 8.0, 1.0, card.size.height - 16.0));
    NSRectFill(
        NSMakeRect(card.origin.x + colW * 2.0, card.origin.y + 8.0, 1.0, card.size.height - 16.0));

    PLSystemSnapshot *s = self.snapshot;
    CGFloat rowH = 18.0;
    CGFloat topY = NSMaxY(leftCol) - rowH;

    switch (self.activeTab) {
    case PLTabCPU: {
        [self _drawKVRow:@"System:"
                   value:[NSString stringWithFormat:@"%.2f%%", s ? s.cpuSystemPercent : 0.0]
              valueColor:t.cpuSystemColor
                    rect:NSMakeRect(leftCol.origin.x, topY, leftCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"User:"
                   value:[NSString stringWithFormat:@"%.2f%%", s ? s.cpuUserPercent : 0.0]
              valueColor:t.cpuUserColor
                    rect:NSMakeRect(leftCol.origin.x, topY - 22.0, leftCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"Idle:"
                   value:[NSString stringWithFormat:@"%.2f%%", s ? s.cpuIdlePercent : 100.0]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY - 44.0, leftCol.size.width, rowH)
                   theme:t];
        [self _drawStackedGraphInRect:midCol
                                title:@"CPU LOAD"
                              seriesA:_cpuSysHist
                               colorA:t.cpuSystemColor
                              seriesB:_cpuUsrHist
                               colorB:t.cpuUserColor
                             maxScale:100.0
                                theme:t];
        [self _drawKVRow:@"Threads:"
                   value:[NSString stringWithFormat:@"%lu",
                                                    (unsigned long)(s ? s.totalThreadCount : 0)]
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY, rightCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"Processes:"
                   value:[NSString stringWithFormat:@"%lu", (unsigned long)(s ? s.processCount : 0)]
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY - 22.0, rightCol.size.width, rowH)
                   theme:t];
        break;
    }
    case PLTabMemory: {
        double usedPct = (s && s.memTotalBytes > 0)
                             ? (100.0 * (double)s.memUsedBytes / (double)s.memTotalBytes)
                             : 0.0;
        NSColor *pCol = (usedPct >= 80.0) ? t.memHighColor
                                          : ((usedPct >= 60.0) ? t.memMidColor : t.memLowColor);
        [self _drawKVRow:@"Physical Memory:"
                   value:[PLMetricsCollector formatBytes:s ? s.memTotalBytes : 0]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY, leftCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"Memory Used:"
                   value:[PLMetricsCollector formatBytes:s ? s.memUsedBytes : 0]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY - 18.0, leftCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"Cached Files:"
                   value:[PLMetricsCollector formatBytes:s ? s.memCachedBytes : 0]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY - 36.0, leftCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"Swap Used:"
                   value:[PLMetricsCollector formatBytes:s ? s.memSwapUsedBytes : 0]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY - 54.0, leftCol.size.width, rowH)
                   theme:t];
        [self _drawStackedGraphInRect:midCol
                                title:@"MEMORY PRESSURE"
                              seriesA:_memHist
                               colorA:pCol
                              seriesB:NULL
                               colorB:nil
                             maxScale:100.0
                                theme:t];
        [self _drawKVRow:@"App Memory:"
                   value:[PLMetricsCollector formatBytes:s ? s.memAppBytes : 0]
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY, rightCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"Wired Memory:"
                   value:[PLMetricsCollector formatBytes:s ? s.memWiredBytes : 0]
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY - 22.0, rightCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"Compressed:"
                   value:[PLMetricsCollector formatBytes:s ? s.memCompressedBytes : 0]
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY - 44.0, rightCol.size.width, rowH)
                   theme:t];
        break;
    }
    case PLTabEnergy: {
        [self _drawKVRow:@"Idle Wake Ups:"
                   value:[NSString stringWithFormat:@"%llu",
                                                    (unsigned long long)(s ? s.totalIdleWakeups : 0)]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY, leftCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"Interrupt Wake Ups:"
                   value:[NSString
                             stringWithFormat:@"%llu",
                                              (unsigned long long)(s ? s.totalInterruptWakeups : 0)]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY - 22.0, leftCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"Wake Ups/sec:"
                   value:[NSString stringWithFormat:@"%.1f", s ? s.idleWakeupsPerSec : 0.0]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY - 44.0, leftCol.size.width, rowH)
                   theme:t];
        [self _drawStackedGraphInRect:midCol
                                title:@"ENERGY ACTIVITY"
                              seriesA:_energyHist
                               colorA:t.memLowColor
                              seriesB:NULL
                               colorB:nil
                             maxScale:100.0
                                theme:t];
        [self _drawKVRow:@"CPU Active:"
                   value:[NSString stringWithFormat:@"%.1f%%", s ? s.cpuTotalPercent : 0.0]
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY, rightCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"Processes:"
                   value:[NSString stringWithFormat:@"%lu", (unsigned long)(s ? s.processCount : 0)]
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY - 22.0, rightCol.size.width, rowH)
                   theme:t];
        break;
    }
    case PLTabDisk: {
        [self _drawKVRow:@"Data Read:"
                   value:[PLMetricsCollector formatBytes:s ? s.totalDiskReadBytes : 0]
              valueColor:t.cpuUserColor
                    rect:NSMakeRect(leftCol.origin.x, topY, leftCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"Data Written:"
                   value:[PLMetricsCollector formatBytes:s ? s.totalDiskWriteBytes : 0]
              valueColor:t.cpuSystemColor
                    rect:NSMakeRect(leftCol.origin.x, topY - 18.0, leftCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"Read/sec:"
                   value:[PLMetricsCollector formatRateBytesPerSec:s ? s.diskReadBytesPerSec : 0.0]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY - 36.0, leftCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"Write/sec:"
                   value:[PLMetricsCollector formatRateBytesPerSec:s ? s.diskWriteBytesPerSec : 0.0]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY - 54.0, leftCol.size.width, rowH)
                   theme:t];
        [self _drawStackedGraphInRect:midCol
                                title:@"DISK ACTIVITY"
                              seriesA:_diskReadHist
                               colorA:t.cpuUserColor
                              seriesB:_diskWriteHist
                               colorB:t.cpuSystemColor
                             maxScale:0.0
                                theme:t];
        [self _drawKVRow:@"Volume Used:"
                   value:[PLMetricsCollector formatBytes:s ? s.diskUsedBytes : 0]
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY, rightCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"Volume Free:"
                   value:[PLMetricsCollector formatBytes:s ? s.diskFreeBytes : 0]
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY - 22.0, rightCol.size.width, rowH)
                   theme:t];
        break;
    }
    case PLTabNetwork: {
        [self _drawKVRow:@"Packets In:"
                   value:[NSString stringWithFormat:@"%llu",
                                                    (unsigned long long)(s ? s.netPacketsIn : 0)]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY, leftCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"Packets Out:"
                   value:[NSString stringWithFormat:@"%llu",
                                                    (unsigned long long)(s ? s.netPacketsOut : 0)]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY - 18.0, leftCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"Data Received:"
                   value:[PLMetricsCollector formatBytes:s ? s.netBytesIn : 0]
              valueColor:t.cpuUserColor
                    rect:NSMakeRect(leftCol.origin.x, topY - 36.0, leftCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"Data Sent:"
                   value:[PLMetricsCollector formatBytes:s ? s.netBytesOut : 0]
              valueColor:t.cpuSystemColor
                    rect:NSMakeRect(leftCol.origin.x, topY - 54.0, leftCol.size.width, rowH)
                   theme:t];
        [self _drawStackedGraphInRect:midCol
                                title:@"NETWORK ACTIVITY"
                              seriesA:_netInHist
                               colorA:t.cpuUserColor
                              seriesB:_netOutHist
                               colorB:t.cpuSystemColor
                             maxScale:0.0
                                theme:t];
        [self _drawKVRow:@"Data Recv/sec:"
                   value:[PLMetricsCollector formatRateBytesPerSec:s ? s.netBytesInPerSec : 0.0]
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY, rightCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"Data Sent/sec:"
                   value:[PLMetricsCollector formatRateBytesPerSec:s ? s.netBytesOutPerSec : 0.0]
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY - 22.0, rightCol.size.width, rowH)
                   theme:t];
        [self _drawKVRow:@"Interfaces:"
                   value:[NSString stringWithFormat:@"%lu",
                                                    (unsigned long)(s ? s.interfaces.count : 0)]
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY - 44.0, rightCol.size.width, rowH)
                   theme:t];
        break;
    }
    }
}

@end
