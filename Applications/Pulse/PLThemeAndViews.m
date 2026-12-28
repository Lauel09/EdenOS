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

NSFont *PLSystemFont(CGFloat size, NSFontWeight weight) {
    static NSMutableDictionary<NSString *, NSFont *> *sSysCache = nil;
    if (!sSysCache) {
        sSysCache = [NSMutableDictionary dictionaryWithCapacity:12];
    }
    CGFloat intSz = round(size);
    NSString *key = [NSString stringWithFormat:@"s_%.0f_%.2f", (double)intSz, (double)weight];
    NSFont *cached = sSysCache[key];
    if (cached) {
        return cached;
    }
    NSFont *f = [NSFont systemFontOfSize:intSz weight:weight];
    if (!f) {
        f = [NSFont systemFontOfSize:intSz];
    }
    if (f) {
        sSysCache[key] = f;
    }
    return f;
}

NSFont *PLTabularFont(CGFloat size, NSFontWeight weight) {
    static NSMutableDictionary<NSString *, NSFont *> *sTabCache = nil;
    if (!sTabCache) {
        sTabCache = [NSMutableDictionary dictionaryWithCapacity:8];
    }
    CGFloat intSz = round(size);
    NSString *key = [NSString stringWithFormat:@"t_%.0f_%.2f", (double)intSz, (double)weight];
    NSFont *cached = sTabCache[key];
    if (cached) {
        return cached;
    }
    NSFont *f = nil;
    if ([NSFont respondsToSelector:@selector(monospacedDigitSystemFontOfSize:weight:)]) {
        f = [NSFont monospacedDigitSystemFontOfSize:intSz weight:weight];
    }
    if (!f) {
        f = PLSystemFont(intSz, weight);
    }
    if (f) {
        sTabCache[key] = f;
    }
    return f;
}

NSString *PLFormatGroupedUInt64(uint64_t value) {
    char raw[32];
    char out[48];
    int len = snprintf(raw, sizeof(raw), "%llu", (unsigned long long)value);
    if (len <= 0) {
        return @"0";
    }
    int pos = 0;
    for (int i = 0; i < len; i++) {
        int rem = len - i;
        if (i > 0 && (rem % 3) == 0) {
            out[pos++] = ',';
        }
        out[pos++] = raw[i];
    }
    out[pos] = '\0';
    return [NSString stringWithUTF8String:out];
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
        t.toolbarTop = PLHex(inactive ? 0x313233u : 0x414243u, 1.0);
        t.toolbarBottom = PLHex(inactive ? 0x2B2C2Du : 0x363637u, 1.0);
        t.toolbarBorder = PLHex(0x000000u, 1.0);
        t.titleText = PLHex(inactive ? 0x8A8B8Cu : 0xD8D9DAu, 1.0);
        t.toolbarBtnBg = PLHex(inactive ? 0x48494Au : 0x68696Au, 1.0);
        t.toolbarBtnBorder = [NSColor clearColor];
        t.toolbarBtnGlyph = PLHex(inactive ? 0x8A8B8Cu : 0xEAEAEBu, 1.0);
        t.toolbarBtnDisabledGlyph = PLHex(inactive ? 0x68696Au : 0x9C9D9Eu, 1.0);

        t.tabSelectedBg = PLHex(inactive ? 0x5C5D5Eu : 0xC6C7C8u, 1.0);
        t.tabSelectedText = PLHex(inactive ? 0xC6C7C8u : 0x1E1F21u, 1.0);
        t.tabUnselectedTop = PLHex(inactive ? 0x48494Au : 0x68696Au, 1.0);
        t.tabUnselectedBottom = PLHex(inactive ? 0x48494Au : 0x68696Au, 1.0);
        t.tabUnselectedText = PLHex(inactive ? 0x929394u : 0xEAEAEBu, 1.0);
        t.tabBorder = PLHex(0x4C4D4Fu, 1.0);
        t.searchBg = PLHex(inactive ? 0x48494Au : 0x68696Au, 1.0);

        t.headerTop = PLHex(0x2D2F32u, 1.0);
        t.headerBottom = PLHex(0x2D2F32u, 1.0);
        t.headerDivider = PLHex(0x4C4E52u, 1.0);
        t.headerBorder = PLHex(0x000000u, 1.0);
        t.headerText = PLHex(0xEAEAEBu, 1.0);
        t.headerActiveText = PLHex(0xFFFFFFu, 1.0);

        t.rowEvenBg = PLHex(0x1E1F21u, 1.0);
        t.rowOddBg = PLHex(0x292A2Bu, 1.0);
        t.rowSelectedBg = PLHex(inactive ? 0x464749u : 0x1E5BC9u, 1.0);
        t.primaryText = PLHex(0xEAEAEBu, 1.0);
        t.secondaryText = PLHex(0x9E9FA2u, 1.0);

        t.bottomBg = PLHex(0x303133u, 1.0);
        t.bottomCardBg = PLHex(0x38393Bu, 1.0);
        t.bottomCardBorder = PLHex(0xA5A6A6u, 1.0);
        t.bottomDivider = PLHex(0xA5A6A6u, 1.0);
        t.bottomRowRule = PLHex(0x565759u, 1.0);

        t.cpuSystemColor = PLHex(0xFF453Au, 1.0);
        t.cpuUserColor = PLHex(0x4EA3FFu, 1.0);
        t.memLowColor = PLHex(0x30D158u, 1.0);
        t.memMidColor = PLHex(0xFFD60Au, 1.0);
        t.memHighColor = PLHex(0xFF453Au, 1.0);
    } else {
        t.toolbarTop = PLHex(inactive ? 0xF5F5F5u : 0xEBE9EBu, 1.0);
        t.toolbarBottom = PLHex(inactive ? 0xECECECu : 0xD3D1D3u, 1.0);
        t.toolbarBorder = PLHex(0xB2B0B2u, 1.0);
        t.titleText = PLHex(inactive ? 0x8C8C8Eu : 0x262626u, 1.0);
        t.toolbarBtnBg = PLHex(inactive ? 0xF7F7F7u : 0xF6F6F6u, 1.0);
        t.toolbarBtnBorder = PLHex(0xBEBCBEu, 1.0);
        t.toolbarBtnGlyph = PLHex(inactive ? 0x909094u : 0x4E4E4Eu, 1.0);
        t.toolbarBtnDisabledGlyph = PLHex(0xAEAEB2u, 1.0);

        t.tabSelectedBg = PLHex(inactive ? 0xA8A8AAu : 0x6C6B6Cu, 1.0);
        t.tabSelectedText = PLHex(0xFFFFFFu, 1.0);
        t.tabUnselectedTop = PLHex(inactive ? 0xF8F8F8u : 0xFCFCFCu, 1.0);
        t.tabUnselectedBottom = PLHex(inactive ? 0xF0F0F0u : 0xECECECu, 1.0);
        t.tabUnselectedText = PLHex(inactive ? 0x8A8A8Cu : 0x2C2C2Cu, 1.0);
        t.tabBorder = PLHex(0xB4B2B4u, 1.0);
        t.searchBg = PLHex(0xFFFFFFu, 1.0);

        t.headerTop = PLHex(0xFFFFFFu, 1.0);
        t.headerBottom = PLHex(0xF6F6F6u, 1.0);
        t.headerDivider = PLHex(0xCACACAu, 1.0);
        t.headerBorder = PLHex(0xB8B8B8u, 1.0);
        t.headerText = PLHex(0x363636u, 1.0);
        t.headerActiveText = PLHex(0x111111u, 1.0);

        t.rowEvenBg = PLHex(0xFFFFFFu, 1.0);
        t.rowOddBg = PLHex(0xF5F5F5u, 1.0);
        t.rowSelectedBg = PLHex(inactive ? 0xDCDCDCu : 0x0063E1u, 1.0);
        t.primaryText = PLHex(0x1A1A1Au, 1.0);
        t.secondaryText = PLHex(0x606060u, 1.0);

        t.bottomBg = PLHex(0xECECECu, 1.0);
        t.bottomCardBg = PLHex(0xFFFFFFu, 1.0);
        t.bottomCardBorder = PLHex(0xB0B0B0u, 1.0);
        t.bottomDivider = PLHex(0xD2D2D2u, 1.0);
        t.bottomRowRule = PLHex(0xE0E0E0u, 1.0);

        t.cpuSystemColor = PLHex(0xE02826u, 1.0);
        t.cpuUserColor = PLHex(0x007AFFu, 1.0);
        t.memLowColor = PLHex(0x2B9E48u, 1.0);
        t.memMidColor = PLHex(0xD99B00u, 1.0);
        t.memHighColor = PLHex(0xE02826u, 1.0);
    }
    return t;
}

@end

/* Original vector Eden icons (14x14 pt), zero heap allocation, crisp at 1x/2x. */
void PLDrawRowIcon(PLRowIconKind kind, NSRect r, BOOL dark) {
    if (kind == PLRowIconNone) {
        return;
    }
    CGFloat x = floor(r.origin.x);
    CGFloat y = floor(r.origin.y);
    if (kind == PLRowIconPulse) {
        NSBezierPath *bg = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x + 1, y + 1, 12, 12)
                                                           xRadius:2.5
                                                           yRadius:2.5];
        [PLHex(0x162420u, 1.0) setFill];
        [bg fill];
        [PLHex(0x34B391u, 1.0) setStroke];
        NSBezierPath *w = [NSBezierPath bezierPath];
        [w setLineWidth:1.3];
        [w setLineJoinStyle:NSLineJoinStyleRound];
        [w setLineCapStyle:NSLineCapStyleRound];
        [w moveToPoint:NSMakePoint(x + 2.2, y + 7.0)];
        [w lineToPoint:NSMakePoint(x + 4.8, y + 7.0)];
        [w lineToPoint:NSMakePoint(x + 6.2, y + 3.4)];
        [w lineToPoint:NSMakePoint(x + 8.0, y + 10.4)];
        [w lineToPoint:NSMakePoint(x + 9.4, y + 7.0)];
        [w lineToPoint:NSMakePoint(x + 11.8, y + 7.0)];
        [w stroke];
    } else if (kind == PLRowIconSystemUI) {
        NSBezierPath *box =
            [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x + 1.5, y + 1.5, 11, 11)
                                            xRadius:2.0
                                            yRadius:2.0];
        [PLHex(dark ? 0x2B3A4Au : 0xDDE8F6u, 1.0) setFill];
        [box fill];
        [PLHex(dark ? 0x5B86B4u : 0x4A6FA5u, 1.0) setStroke];
        [box setLineWidth:1.0];
        [box stroke];
        [PLHex(dark ? 0x5B86B4u : 0x4A6FA5u, 1.0) setFill];
        NSRectFill(NSMakeRect(x + 2.0, y + 2.0, 10.0, 2.5));
    } else if (kind == PLRowIconApp) {
        NSBezierPath *box =
            [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x + 1.5, y + 1.5, 11, 11)
                                            xRadius:2.5
                                            yRadius:2.5];
        [PLHex(dark ? 0x26443Au : 0xDDF0E8u, 1.0) setFill];
        [box fill];
        [PLHex(dark ? 0x34B391u : 0x1F7A63u, 1.0) setStroke];
        [box setLineWidth:1.0];
        [box stroke];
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
    }
}

/* ---- Catalina Toolbar Button (crisp vector glyphs, solid 8-tooth gear) ---- */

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
        bg = t.dark ? PLHex(0x626264u, 1.0) : PLHex(0xD8D6D8u, 1.0);
    }
    [bg setFill];
    [pill fill];
    if (!t.dark) {
        [t.toolbarBtnBorder setStroke];
        [pill setLineWidth:1.0];
        [pill stroke];
    }

    NSColor *fg = self.isEnabled ? t.toolbarBtnGlyph : t.toolbarBtnDisabledGlyph;
    CGFloat cx = floor(NSMidX(self.bounds)) + 0.5;
    CGFloat cy = floor(NSMidY(self.bounds)) + 0.5;

    if (self.glyph == PLToolbarGlyphQuit) {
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

        [bg setFill];
        /* Two crisp filled diagonal bars for the 'x' inside the stop octagon */
        const CGFloat a = 2.6;
        const CGFloat w = 0.85;
        NSBezierPath *bar1 = [NSBezierPath bezierPath];
        [bar1 moveToPoint:NSMakePoint(cx - a - w, cy - a + w)];
        [bar1 lineToPoint:NSMakePoint(cx - a + w, cy - a - w)];
        [bar1 lineToPoint:NSMakePoint(cx + a + w, cy + a - w)];
        [bar1 lineToPoint:NSMakePoint(cx + a - w, cy + a + w)];
        [bar1 closePath];
        [bar1 fill];

        NSBezierPath *bar2 = [NSBezierPath bezierPath];
        [bar2 moveToPoint:NSMakePoint(cx - a + w, cy + a + w)];
        [bar2 lineToPoint:NSMakePoint(cx - a - w, cy + a - w)];
        [bar2 lineToPoint:NSMakePoint(cx + a - w, cy - a - w)];
        [bar2 lineToPoint:NSMakePoint(cx + a + w, cy - a + w)];
        [bar2 closePath];
        [bar2 fill];
    } else if (self.glyph == PLToolbarGlyphInfo) {
        NSBezierPath *circ =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - 5.8, cy - 5.8, 11.6, 11.6)];
        [fg setFill];
        [circ fill];

        [bg setFill];
        NSRectFill(NSMakeRect(cx - 0.9, cy - 3.3, 1.8, 4.4));
        NSRectFill(NSMakeRect(cx - 0.9, cy + 2.1, 1.8, 1.6));
    } else {
        /* Crisp solid 8-tooth gear + filled downward disclosure triangle */
        CGFloat gx = cx - 4.5;
        NSBezierPath *gear = [NSBezierPath bezierPath];
        const int teeth = 8;
        const CGFloat rOuter = 5.8;
        const CGFloat rInner = 4.1;
        for (int k = 0; k < teeth; k++) {
            double base = (double)k * (2.0 * M_PI / (double)teeth);
            double a0 = base - 0.16;
            double a1 = base + 0.16;
            double a2 = base + (M_PI / (double)teeth) - 0.16;
            double a3 = base + (M_PI / (double)teeth) + 0.16;
            NSPoint p0 = NSMakePoint(gx + (CGFloat)cos(a0) * rOuter, cy + (CGFloat)sin(a0) * rOuter);
            NSPoint p1 = NSMakePoint(gx + (CGFloat)cos(a1) * rOuter, cy + (CGFloat)sin(a1) * rOuter);
            NSPoint p2 = NSMakePoint(gx + (CGFloat)cos(a2) * rInner, cy + (CGFloat)sin(a2) * rInner);
            NSPoint p3 = NSMakePoint(gx + (CGFloat)cos(a3) * rInner, cy + (CGFloat)sin(a3) * rInner);
            if (k == 0) {
                [gear moveToPoint:p0];
            } else {
                [gear lineToPoint:p0];
            }
            [gear lineToPoint:p1];
            [gear lineToPoint:p2];
            [gear lineToPoint:p3];
        }
        [gear closePath];
        [fg setFill];
        [gear fill];

        NSBezierPath *hole =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(gx - 2.0, cy - 2.0, 4.0, 4.0)];
        [bg setFill];
        [hole fill];

        /* Crisp filled disclosure triangle */
        NSBezierPath *tri = [NSBezierPath bezierPath];
        [tri moveToPoint:NSMakePoint(cx + 4.5, cy + 1.5)];
        [tri lineToPoint:NSMakePoint(cx + 9.5, cy + 1.5)];
        [tri lineToPoint:NSMakePoint(cx + 7.0, cy - 2.0)];
        [tri closePath];
        [fg setFill];
        [tri fill];
    }
}

- (void)mouseDown:(NSEvent *)event {
    if (!self.isEnabled) {
        return;
    }
    self.pressed = YES;
    [self setNeedsDisplay:YES];

    BOOL inside = YES;
    NSEvent *cur = event;
    while (cur && cur.type != NSEventTypeLeftMouseUp) {
        cur = [self.window nextEventMatchingMask:(NSEventMaskLeftMouseDragged | NSEventMaskLeftMouseUp)];
        if (!cur) break;
        NSPoint pt = [self convertPoint:cur.locationInWindow fromView:nil];
        BOOL nowInside = NSPointInRect(pt, self.bounds);
        if (nowInside != inside) {
            inside = nowInside;
            self.pressed = inside;
            [self setNeedsDisplay:YES];
        }
    }

    self.pressed = NO;
    [self setNeedsDisplay:YES];
    if (inside && self.target && self.action) {
        [NSApp sendAction:self.action to:self.target from:self];
    }
}

@end

/* ---- Catalina 5-Tab Segmented Pill Control (pixel-exact centered labels) ---- */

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

    NSGradient *unselectedGrad =
        [[NSGradient alloc] initWithStartingColor:t.tabUnselectedBottom
                                      endingColor:t.tabUnselectedTop];
    [unselectedGrad drawInRect:bounds angle:90.0];

    NSFont *font = PLSystemFont(12.0, NSFontWeightRegular);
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

        NSDictionary *attrs = @{
            NSFontAttributeName : font,
            NSForegroundColorAttributeName : sel ? t.tabSelectedText : t.tabUnselectedText,
        };
        NSString *title = self.titles[i];
        NSSize tsz = [title sizeWithAttributes:attrs];
        CGFloat tx = floor(segRect.origin.x + (segRect.size.width - tsz.width) * 0.5);
        CGFloat ty = floor(segRect.origin.y + (segRect.size.height - tsz.height) * 0.5);
        [title drawAtPoint:NSMakePoint(tx, ty) withAttributes:attrs];
    }

    [NSGraphicsContext restoreGraphicsState];
    if (!t.dark) {
        [t.tabBorder setStroke];
        [outer setLineWidth:1.0];
        [outer stroke];
    }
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

/* ---- Standard NSSearchField styled via cell properties (no custom text/hint drawRect:) ---- */

@implementation PLSearchField

- (void)setTheme:(PLTheme *)theme {
    _theme = theme;
    PLTheme *t = theme ?: [PLTheme themeForDark:NO inactive:NO];
    self.drawsBackground = YES;
    self.backgroundColor = t.searchBg ?: [NSColor textBackgroundColor];
    self.textColor = t.primaryText ?: [NSColor labelColor];
    if ([self.cell isKindOfClass:[NSTextFieldCell class]]) {
        NSTextFieldCell *cell = (NSTextFieldCell *)self.cell;
        cell.drawsBackground = YES;
        cell.backgroundColor = t.searchBg ?: [NSColor textBackgroundColor];
        cell.textColor = t.primaryText ?: [NSColor labelColor];
    }
    if (self.currentEditor) {
        self.currentEditor.backgroundColor = t.searchBg ?: [NSColor textBackgroundColor];
        self.currentEditor.textColor = t.primaryText ?: [NSColor labelColor];
    }
    if (t.appearance && [self respondsToSelector:@selector(setAppearance:)]) {
        self.appearance = t.appearance;
    }
    [self setNeedsDisplay:YES];
}

@end

@implementation PLTableHeaderView

- (NSMenu *)menuForEvent:(NSEvent *)event {
    if (self.contextMenuProvider) {
        return self.contextMenuProvider(event);
    }
    return [super menuForEvent:event];
}

- (void)rightMouseDown:(NSEvent *)event {
    NSMenu *menu = [self menuForEvent:event];
    if (menu) {
        [NSMenu popUpContextMenu:menu withEvent:event forView:self];
        return;
    }
    [super rightMouseDown:event];
}

@end

/* ---- Catalina Unified Titlebar + Toolbar Gradient ---- */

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

    /* Crisp bottom chrome divider below toolbar (no line between titlebar and toolbar) */
    [t.toolbarBorder setFill];
    NSRectFill(NSMakeRect(0.0, 0.0, b.size.width, 1.0));
}

@end

/* ---- Catalina Crisp Alternating-Row NSTableView ---- */

@implementation PLTableView

- (void)drawBackgroundInClipRect:(NSRect)clipRect {
    PLTheme *t = self.theme ?: [PLTheme themeForDark:NO inactive:NO];
    [t.rowEvenBg setFill];
    NSRectFill(clipRect);

    CGFloat rh = self.rowHeight;
    if (rh < 1.0) {
        rh = 18.0;
    }
    NSInteger firstRow = (NSInteger)floor(clipRect.origin.y / rh);
    if (firstRow < 0) {
        firstRow = 0;
    }
    NSInteger lastRow = (NSInteger)ceil(NSMaxY(clipRect) / rh);
    [t.rowOddBg setFill];
    for (NSInteger r = firstRow; r <= lastRow; r++) {
        if ((r & 1) == 1) {
            NSRectFill(NSMakeRect(clipRect.origin.x, (CGFloat)r * rh, clipRect.size.width, rh));
        }
    }
}

- (void)highlightSelectionInClipRect:(NSRect)clipRect {
    NSIndexSet *sel = [self selectedRowIndexes];
    if (sel.count == 0) {
        return;
    }
    PLTheme *t = self.theme ?: [PLTheme themeForDark:NO inactive:NO];
    [t.rowSelectedBg setFill];
    [sel enumerateIndexesUsingBlock:^(NSUInteger idx, BOOL *stop) {
        (void)stop;
        NSRect rr = [self rectOfRow:(NSInteger)idx];
        if (NSIntersectsRect(rr, clipRect)) {
            NSRectFill(rr);
        }
    }];
}

@end

/* ---- Catalina Table Header Cell (22pt, crisp "|" dividers, right-aligned chev) ---- */

@implementation PLTableHeaderCell

- (NSSize)cellSize {
    NSSize s = [super cellSize];
    return NSMakeSize(s.width, 22.0);
}

- (void)drawWithFrame:(NSRect)cellFrame inView:(NSView *)controlView {
    BOOL flipped = [controlView isFlipped];
    PLTheme *t = self.theme ?: [PLTheme themeForDark:NO inactive:NO];
    NSGradient *grad = [[NSGradient alloc] initWithStartingColor:t.headerBottom
                                                     endingColor:t.headerTop];
    [grad drawInRect:cellFrame angle:90.0];

    /* Short vertical divider inset top/bottom + bottom border */
    [t.headerBorder setFill];
    NSRectFill(NSMakeRect(cellFrame.origin.x, NSMaxY(cellFrame) - 1.0, cellFrame.size.width, 1.0));
    if (!self.isLastColumn) {
        [t.headerDivider setFill];
        NSRectFill(NSMakeRect(NSMaxX(cellFrame) - 1.0, cellFrame.origin.y + 4.0, 1.0,
                              MAX(1.0, cellFrame.size.height - 8.0)));
    }

    NSFont *font = PLSystemFont(11.0, self.sortActive ? NSFontWeightSemibold : NSFontWeightRegular);
    NSDictionary *attrs = @{
        NSFontAttributeName : font,
        NSForegroundColorAttributeName : self.sortActive ? t.headerActiveText : t.headerText,
    };
    NSString *title = self.stringValue ?: @"";
    NSSize tsz = [title sizeWithAttributes:attrs];

    /* Center all column titles in both Light and Dark modes */
    CGFloat rightReserve = self.sortActive ? 18.0 : (self.isLastColumn ? 16.0 : 0.0);
    CGFloat availW = MAX(0.0, cellFrame.size.width - rightReserve);
    CGFloat ty = floor(cellFrame.origin.y + (cellFrame.size.height - tsz.height) * 0.5);
    CGFloat tx = floor(cellFrame.origin.x + (availW - tsz.width) * 0.5);
    if (tx < cellFrame.origin.x + 4.0) {
        tx = cellFrame.origin.x + 4.0;
    }
    [title drawAtPoint:NSMakePoint(tx, ty) withAttributes:attrs];

    if (self.sortActive && cellFrame.size.width >= 26.0) {
        CGFloat cx = floor(NSMaxX(cellFrame) - 9.0) + 0.5;
        CGFloat cy = floor(NSMidY(cellFrame)) + 0.5;
        NSBezierPath *chev = [NSBezierPath bezierPath];
        [chev setLineWidth:1.25];
        [chev setLineCapStyle:NSLineCapStyleRound];
        [chev setLineJoinStyle:NSLineJoinStyleRound];
        CGFloat tipDy = (self.sortAscending != flipped) ? 1.5 : -1.5;
        [chev moveToPoint:NSMakePoint(cx - 3.0, cy - tipDy)];
        [chev lineToPoint:NSMakePoint(cx, cy + tipDy)];
        [chev lineToPoint:NSMakePoint(cx + 3.0, cy - tipDy)];
        [t.headerText setStroke];
        [chev stroke];
    }
}

@end

/* ---- Process Name Cell (12pt crisp integer text + optional Eden icon) ---- */

@implementation PLProcessNameCell

- (id)copyWithZone:(NSZone *)zone {
    PLProcessNameCell *copy = [super copyWithZone:zone];
    copy.iconKind = self.iconKind;
    copy.darkMode = self.darkMode;
    return copy;
}

- (void)drawInteriorWithFrame:(NSRect)cellFrame inView:(NSView *)controlView {
    (void)controlView;
    CGFloat iconSlot = 22.0;
    if (self.iconKind != PLRowIconNone) {
        CGFloat iconSize = 14.0;
        CGFloat ix = floor(cellFrame.origin.x + 6.0);
        CGFloat iy = floor(cellFrame.origin.y + (cellFrame.size.height - iconSize) * 0.5);
        PLDrawRowIcon(self.iconKind, NSMakeRect(ix, iy, iconSize, iconSize), self.darkMode);
    }

    NSString *str = self.stringValue ?: @"";
    NSFont *font = self.font ?: PLSystemFont(12.0, NSFontWeightRegular);
    NSColor *color = self.textColor ?: [NSColor blackColor];
    NSDictionary *attrs = @{
        NSFontAttributeName : font,
        NSForegroundColorAttributeName : color,
    };
    NSSize tsz = [str sizeWithAttributes:attrs];
    CGFloat tx = floor(cellFrame.origin.x + iconSlot + 2.0);
    CGFloat ty = floor(cellFrame.origin.y + (cellFrame.size.height - tsz.height) * 0.5);
    CGFloat maxW = MAX(0.0, cellFrame.size.width - iconSlot - 6.0);

    [NSGraphicsContext saveGraphicsState];
    NSRectClip(NSMakeRect(tx, cellFrame.origin.y, maxW, cellFrame.size.height));
    [str drawAtPoint:NSMakePoint(tx, ty) withAttributes:attrs];
    [NSGraphicsContext restoreGraphicsState];
}

@end

/* ---- Right/Left-Aligned Crisp Tabular Cell ---- */

@implementation PLNumericCell

- (id)copyWithZone:(NSZone *)zone {
    PLNumericCell *copy = [super copyWithZone:zone];
    copy.rightAligned = self.rightAligned;
    copy.isLastColumn = self.isLastColumn;
    return copy;
}

- (void)drawInteriorWithFrame:(NSRect)cellFrame inView:(NSView *)controlView {
    (void)controlView;
    NSString *str = self.stringValue ?: @"";
    NSFont *font = self.font ?: PLTabularFont(12.0, NSFontWeightRegular);
    NSColor *color = self.textColor ?: [NSColor blackColor];
    NSDictionary *attrs = @{
        NSFontAttributeName : font,
        NSForegroundColorAttributeName : color,
    };
    NSSize tsz = [str sizeWithAttributes:attrs];
    CGFloat ty = floor(cellFrame.origin.y + (cellFrame.size.height - tsz.height) * 0.5);
    CGFloat rightPad = self.isLastColumn ? 30.0 : 14.0;
    CGFloat tx = self.rightAligned ? floor(NSMaxX(cellFrame) - rightPad - tsz.width)
                                   : floor(cellFrame.origin.x + 8.0);
    if (tx < cellFrame.origin.x + 4.0) {
        tx = cellFrame.origin.x + 4.0;
    }

    [NSGraphicsContext saveGraphicsState];
    NSRectClip(cellFrame);
    [str drawAtPoint:NSMakePoint(tx, ty) withAttributes:attrs];
    [NSGraphicsContext restoreGraphicsState];
}

@end

/* ---- Catalina 115pt Bottom Summary Panel with Area Waveform Graphs ---- */

static const NSUInteger kPLGraphCap = 90;

@interface PLSummaryPanelView () {
    double _cpuSysHist[90];
    double _cpuUsrHist[90];
    double _memHist[90];
    double _energyHist[90];
    double _diskReadHist[90];
    double _diskWriteHist[90];
    double _netInHist[90];
    double _netOutHist[90];
    NSUInteger _histHead;
    NSUInteger _histCount;
}
@end

@implementation PLSummaryPanelView {
    NSRect _cpuGraphHitRect;
}

- (BOOL)isOpaque {
    return YES;
}

- (void)pushSampleFromSnapshot:(PLSystemSnapshot *)snap {
    if (!snap || snap.isBaselineSample) {
        return;
    }
    NSUInteger idx = _histHead;
    _cpuSysHist[idx] = snap.cpuOK ? snap.cpuSystemPercent : 0.0;
    _cpuUsrHist[idx] = snap.cpuOK ? snap.cpuUserPercent : 0.0;
    _energyHist[idx] = snap.cpuOK ? snap.cpuTotalPercent : 0.0;
    if (snap.hasMemPressure) {
        _memHist[idx] = snap.memPressurePercent;
    } else if (snap.memOK && snap.memTotalBytes > 0) {
        _memHist[idx] = 100.0 * (double)snap.memUsedBytes / (double)snap.memTotalBytes;
    } else {
        _memHist[idx] = 0.0;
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

- (void)mouseDown:(NSEvent *)event {
    if (self.activeTab != PLTabCPU || !self.onCPUHistoryClicked) {
        [super mouseDown:event];
        return;
    }
    NSPoint pt = [self convertPoint:event.locationInWindow fromView:nil];
    if (!NSPointInRect(pt, _cpuGraphHitRect)) {
        [super mouseDown:event];
        return;
    }
    NSEvent *cur = event;
    while (cur && cur.type != NSEventTypeLeftMouseUp) {
        cur = [self.window nextEventMatchingMask:(NSEventMaskLeftMouseDragged | NSEventMaskLeftMouseUp)];
    }
    if (cur) {
        NSPoint upPt = [self convertPoint:cur.locationInWindow fromView:nil];
        if (NSPointInRect(upPt, _cpuGraphHitRect)) {
            self.onCPUHistoryClicked();
        }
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
          drawRule:(BOOL)drawRule
             theme:(PLTheme *)t {
    NSDictionary *lAttrs = @{
        NSFontAttributeName : PLSystemFont(11.0, NSFontWeightRegular),
        NSForegroundColorAttributeName : t.primaryText,
    };
    NSDictionary *vAttrs = @{
        NSFontAttributeName : PLTabularFont(11.0, NSFontWeightRegular),
        NSForegroundColorAttributeName : valColor ?: t.primaryText,
    };
    NSSize lsz = [label sizeWithAttributes:lAttrs];
    NSSize vsz = [val sizeWithAttributes:vAttrs];
    CGFloat ly = floor(r.origin.y + (r.size.height - lsz.height) * 0.5);
    CGFloat vy = floor(r.origin.y + (r.size.height - vsz.height) * 0.5);
    [label drawAtPoint:NSMakePoint(floor(r.origin.x), ly) withAttributes:lAttrs];
    [val drawAtPoint:NSMakePoint(floor(NSMaxX(r) - vsz.width - 4.0), vy) withAttributes:vAttrs];
    if (drawRule && t.bottomRowRule) {
        [t.bottomRowRule setFill];
        NSRectFill(NSMakeRect(floor(r.origin.x), floor(r.origin.y) - 1.0, r.size.width - 4.0, 1.0));
    }
}

- (void)_drawAreaGraphInRect:(NSRect)r
                       title:(NSString *)title
                     seriesA:(const double *)a
                      colorA:(NSColor *)colA
                     seriesB:(const double *)b
                      colorB:(NSColor *)colB
                    maxScale:(double)maxScale
                       theme:(PLTheme *)t {
    NSDictionary *tAttrs = @{
        NSFontAttributeName : PLSystemFont(10.0, NSFontWeightSemibold),
        NSForegroundColorAttributeName : t.secondaryText,
    };
    NSSize tsz = [title sizeWithAttributes:tAttrs];
    CGFloat tx = floor(r.origin.x + (r.size.width - tsz.width) * 0.5);
    CGFloat ty = floor(NSMaxY(r) - tsz.height - 2.0);
    [title drawAtPoint:NSMakePoint(MAX(r.origin.x, tx), ty) withAttributes:tAttrs];

    CGFloat ruleY = floor(ty - 3.0);
    [t.bottomDivider setFill];
    NSRectFill(NSMakeRect(r.origin.x + 2.0, ruleY, MAX(4.0, r.size.width - 4.0), 1.0));

    NSRect gr = NSMakeRect(r.origin.x + 2.0, r.origin.y + 2.0, MAX(10.0, r.size.width - 4.0),
                           MAX(10.0, ruleY - r.origin.y - 4.0));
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

    /* Smooth Catalina-style stacked polygon/area graph anchored at bottom-right */
    CGFloat step = gr.size.width / (CGFloat)(kPLGraphCap - 1);
    NSUInteger pad = kPLGraphCap - _histCount;

    if (b) {
        NSBezierPath *totArea = [NSBezierPath bezierPath];
        NSBezierPath *totLine = [NSBezierPath bezierPath];
        CGFloat xFirst = gr.origin.x + (CGFloat)pad * step;
        [totArea moveToPoint:NSMakePoint(xFirst, gr.origin.y)];
        for (NSUInteger i = 0; i < _histCount; i++) {
            double vt = [self _histVal:a offsetFromOldest:i] + [self _histVal:b offsetFromOldest:i];
            CGFloat x = gr.origin.x + (CGFloat)(pad + i) * step;
            CGFloat y = gr.origin.y + (CGFloat)MIN(1.0, MAX(0.0, vt / scale)) * gr.size.height;
            [totArea lineToPoint:NSMakePoint(x, y)];
            if (i == 0) {
                [totLine moveToPoint:NSMakePoint(x, y)];
            } else {
                [totLine lineToPoint:NSMakePoint(x, y)];
            }
        }
        [totArea lineToPoint:NSMakePoint(NSMaxX(gr), gr.origin.y)];
        [totArea closePath];
        [[colB colorWithAlphaComponent:0.55] setFill];
        [totArea fill];
        [colB setStroke];
        [totLine setLineWidth:1.2];
        [totLine stroke];
    }

    NSBezierPath *aArea = [NSBezierPath bezierPath];
    NSBezierPath *aLine = [NSBezierPath bezierPath];
    CGFloat xFirst = gr.origin.x + (CGFloat)pad * step;
    [aArea moveToPoint:NSMakePoint(xFirst, gr.origin.y)];
    for (NSUInteger i = 0; i < _histCount; i++) {
        double va = [self _histVal:a offsetFromOldest:i];
        CGFloat x = gr.origin.x + (CGFloat)(pad + i) * step;
        CGFloat y = gr.origin.y + (CGFloat)MIN(1.0, MAX(0.0, va / scale)) * gr.size.height;
        [aArea lineToPoint:NSMakePoint(x, y)];
        if (i == 0) {
            [aLine moveToPoint:NSMakePoint(x, y)];
        } else {
            [aLine lineToPoint:NSMakePoint(x, y)];
        }
    }
    [aArea lineToPoint:NSMakePoint(NSMaxX(gr), gr.origin.y)];
    [aArea closePath];
    [[colA colorWithAlphaComponent:0.75] setFill];
    [aArea fill];
    [colA setStroke];
    [aLine setLineWidth:1.2];
    [aLine stroke];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    PLTheme *t = self.theme ?: [PLTheme themeForDark:NO inactive:NO];
    NSRect b = self.bounds;
    [t.bottomBg setFill];
    NSRectFill(b);

    [t.headerBorder setFill];
    NSRectFill(NSMakeRect(0.0, NSMaxY(b) - 1.0, b.size.width, 1.0));

    CGFloat marginX = (b.size.width >= 760.0) ? floor((b.size.width - 570.0) * 0.5) : 16.0;
    marginX = MAX(16.0, MIN(120.0, marginX));
    NSRect card = NSMakeRect(marginX + 0.5, 11.5, b.size.width - marginX * 2.0 - 1.0,
                             b.size.height - 24.0);

    NSBezierPath *box = [NSBezierPath bezierPathWithRoundedRect:card xRadius:4.0 yRadius:4.0];
    [t.bottomCardBg setFill];
    [box fill];
    [t.bottomCardBorder setStroke];
    [box setLineWidth:1.0];
    [box stroke];

    CGFloat colW = floor(card.size.width / 3.0);
    CGFloat padX = 12.0;
    NSRect leftCol = NSMakeRect(card.origin.x + padX, card.origin.y + 8.0, colW - padX * 2.0,
                                card.size.height - 16.0);
    NSRect midCol = NSMakeRect(card.origin.x + colW + 8.0, card.origin.y + 4.0, colW - 16.0,
                               card.size.height - 8.0);
    NSRect rightCol = NSMakeRect(card.origin.x + colW * 2.0 + padX, card.origin.y + 8.0,
                                 card.size.width - colW * 2.0 - padX * 2.0, card.size.height - 16.0);

    [t.bottomDivider setFill];
    NSRectFill(
        NSMakeRect(floor(card.origin.x + colW), card.origin.y + 1.0, 1.0, card.size.height - 2.0));
    NSRectFill(NSMakeRect(floor(card.origin.x + colW * 2.0), card.origin.y + 1.0, 1.0,
                          card.size.height - 2.0));

    PLSystemSnapshot *s = self.snapshot;
    CGFloat rowH = 18.0;
    CGFloat topY = NSMaxY(leftCol) - rowH;

    switch (self.activeTab) {
    case PLTabCPU: {
        _cpuGraphHitRect = midCol;
        [self _drawKVRow:@"System:"
                   value:[NSString stringWithFormat:@"%.2f%%", s ? s.cpuSystemPercent : 0.0]
              valueColor:t.cpuSystemColor
                    rect:NSMakeRect(leftCol.origin.x, topY, leftCol.size.width, rowH)
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"User:"
                   value:[NSString stringWithFormat:@"%.2f%%", s ? s.cpuUserPercent : 0.0]
              valueColor:t.cpuUserColor
                    rect:NSMakeRect(leftCol.origin.x, topY - 21.0, leftCol.size.width, rowH)
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"Idle:"
                   value:[NSString stringWithFormat:@"%.2f%%", s ? s.cpuIdlePercent : 100.0]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY - 42.0, leftCol.size.width, rowH)
                drawRule:NO
                   theme:t];
        [self _drawAreaGraphInRect:midCol
                             title:@"CPU LOAD"
                           seriesA:_cpuSysHist
                            colorA:t.cpuSystemColor
                           seriesB:_cpuUsrHist
                            colorB:t.cpuUserColor
                          maxScale:100.0
                             theme:t];
        [self _drawKVRow:@"Threads:"
                   value:PLFormatGroupedUInt64(s ? (uint64_t)s.totalThreadCount : 0)
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY, rightCol.size.width, rowH)
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"Processes:"
                   value:PLFormatGroupedUInt64(s ? (uint64_t)s.processCount : 0)
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY - 21.0, rightCol.size.width, rowH)
                drawRule:YES
                   theme:t];
        break;
    }
    case PLTabMemory: {
        _cpuGraphHitRect = NSZeroRect;
        NSColor *pCol = t.memLowColor;
        if (s && s.hasMemPressure) {
            if (s.memPressureLevel >= 4 || s.memPressurePercent >= 80.0) pCol = t.memHighColor;
            else if (s.memPressureLevel >= 2 || s.memPressurePercent >= 60.0) pCol = t.memMidColor;
        } else {
            double usedPct = (s && s.memTotalBytes > 0)
                                 ? (100.0 * (double)s.memUsedBytes / (double)s.memTotalBytes)
                                 : 0.0;
            pCol = (usedPct >= 80.0) ? t.memHighColor
                                     : ((usedPct >= 60.0) ? t.memMidColor : t.memLowColor);
        }
        [self _drawKVRow:@"Physical Memory:"
                   value:[PLMetricsCollector formatBytes:s ? s.memTotalBytes : 0]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY, leftCol.size.width, rowH)
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"Memory Used:"
                   value:[PLMetricsCollector formatBytes:s ? s.memUsedBytes : 0]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY - 18.0, leftCol.size.width, rowH)
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"Cached Files:"
                   value:[PLMetricsCollector formatBytes:s ? s.memCachedBytes : 0]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY - 36.0, leftCol.size.width, rowH)
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"Swap Used:"
                   value:[PLMetricsCollector formatBytes:s ? s.memSwapUsedBytes : 0]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY - 54.0, leftCol.size.width, rowH)
                drawRule:NO
                   theme:t];
        [self _drawAreaGraphInRect:midCol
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
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"Wired Memory:"
                   value:[PLMetricsCollector formatBytes:s ? s.memWiredBytes : 0]
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY - 21.0, rightCol.size.width, rowH)
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"Compressed:"
                   value:[PLMetricsCollector formatBytes:s ? s.memCompressedBytes : 0]
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY - 42.0, rightCol.size.width, rowH)
                drawRule:NO
                   theme:t];
        break;
    }
    case PLTabEnergy: {
        [self _drawKVRow:@"Idle Wake Ups:"
                   value:PLFormatGroupedUInt64(s ? s.totalIdleWakeups : 0)
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY, leftCol.size.width, rowH)
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"Interrupt Wake Ups:"
                   value:PLFormatGroupedUInt64(s ? s.totalInterruptWakeups : 0)
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY - 21.0, leftCol.size.width, rowH)
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"Wake Ups/sec:"
                   value:[NSString stringWithFormat:@"%.1f", s ? s.idleWakeupsPerSec : 0.0]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY - 42.0, leftCol.size.width, rowH)
                drawRule:NO
                   theme:t];
        [self _drawAreaGraphInRect:midCol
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
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"Processes:"
                   value:PLFormatGroupedUInt64(s ? (uint64_t)s.processCount : 0)
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY - 21.0, rightCol.size.width, rowH)
                drawRule:NO
                   theme:t];
        break;
    }
    case PLTabDisk: {
        [self _drawKVRow:@"Data Read:"
                   value:[PLMetricsCollector formatBytes:s ? s.totalDiskReadBytes : 0]
              valueColor:t.cpuUserColor
                    rect:NSMakeRect(leftCol.origin.x, topY, leftCol.size.width, rowH)
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"Data Written:"
                   value:[PLMetricsCollector formatBytes:s ? s.totalDiskWriteBytes : 0]
              valueColor:t.cpuSystemColor
                    rect:NSMakeRect(leftCol.origin.x, topY - 18.0, leftCol.size.width, rowH)
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"Read/sec:"
                   value:[PLMetricsCollector formatRateBytesPerSec:s ? s.diskReadBytesPerSec : 0.0]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY - 36.0, leftCol.size.width, rowH)
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"Write/sec:"
                   value:[PLMetricsCollector formatRateBytesPerSec:s ? s.diskWriteBytesPerSec : 0.0]
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY - 54.0, leftCol.size.width, rowH)
                drawRule:NO
                   theme:t];
        [self _drawAreaGraphInRect:midCol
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
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"Volume Free:"
                   value:[PLMetricsCollector formatBytes:s ? s.diskFreeBytes : 0]
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY - 21.0, rightCol.size.width, rowH)
                drawRule:NO
                   theme:t];
        break;
    }
    case PLTabNetwork: {
        [self _drawKVRow:@"Packets In:"
                   value:PLFormatGroupedUInt64(s ? s.netPacketsIn : 0)
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY, leftCol.size.width, rowH)
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"Packets Out:"
                   value:PLFormatGroupedUInt64(s ? s.netPacketsOut : 0)
              valueColor:t.primaryText
                    rect:NSMakeRect(leftCol.origin.x, topY - 18.0, leftCol.size.width, rowH)
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"Data Received:"
                   value:[PLMetricsCollector formatBytes:s ? s.netBytesIn : 0]
              valueColor:t.cpuUserColor
                    rect:NSMakeRect(leftCol.origin.x, topY - 36.0, leftCol.size.width, rowH)
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"Data Sent:"
                   value:[PLMetricsCollector formatBytes:s ? s.netBytesOut : 0]
              valueColor:t.cpuSystemColor
                    rect:NSMakeRect(leftCol.origin.x, topY - 54.0, leftCol.size.width, rowH)
                drawRule:NO
                   theme:t];
        [self _drawAreaGraphInRect:midCol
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
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"Data Sent/sec:"
                   value:[PLMetricsCollector formatRateBytesPerSec:s ? s.netBytesOutPerSec : 0.0]
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY - 21.0, rightCol.size.width, rowH)
                drawRule:YES
                   theme:t];
        [self _drawKVRow:@"Interfaces:"
                   value:PLFormatGroupedUInt64(s ? (uint64_t)s.interfaces.count : 0)
              valueColor:t.primaryText
                    rect:NSMakeRect(rightCol.origin.x, topY - 42.0, rightCol.size.width, rowH)
                drawRule:NO
                   theme:t];
        break;
    }
    }
}

@end

/* ---- Per-Core CPU History Window (matches Activity Monitor CPU History) ---- */

#define kPLCoreHistCap 120
#define kPLMaxCores    64

@interface PLCPUHistoryView : NSView
@property (nonatomic, assign) NSUInteger coreCount;
- (void)pushPerCoreUser:(NSArray<NSNumber *> *)users system:(NSArray<NSNumber *> *)systems;
@end

@implementation PLCPUHistoryView {
    double _usr[kPLMaxCores][kPLCoreHistCap];
    double _sys[kPLMaxCores][kPLCoreHistCap];
    NSUInteger _head;
    NSUInteger _count;
}

- (BOOL)isOpaque {
    return YES;
}

- (void)pushPerCoreUser:(NSArray<NSNumber *> *)users system:(NSArray<NSNumber *> *)systems {
    NSUInteger n = MIN(users.count, MIN(systems.count, (NSUInteger)kPLMaxCores));
    if (n == 0) return;
    self.coreCount = n;
    for (NSUInteger c = 0; c < n; c++) {
        _usr[c][_head] = users[c].doubleValue;
        _sys[c][_head] = systems[c].doubleValue;
    }
    _head = (_head + 1) % kPLCoreHistCap;
    if (_count < kPLCoreHistCap) _count++;
    [self setNeedsDisplay:YES];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    [[NSColor blackColor] setFill];
    NSRectFill(self.bounds);

    NSUInteger n = self.coreCount > 0 ? MIN(self.coreCount, (NSUInteger)kPLMaxCores) : 1;
    NSUInteger cols = (n >= 2) ? 2 : 1;
    NSUInteger rows = (n + cols - 1) / cols;

    CGFloat pad = 8.0;
    CGFloat gap = 6.0;
    CGFloat cellW = floor((self.bounds.size.width - pad * 2.0 - gap * (CGFloat)(cols - 1)) / (CGFloat)cols);
    CGFloat cellH = floor((self.bounds.size.height - pad * 2.0 - gap * (CGFloat)(rows - 1)) / (CGFloat)rows);
    if (cellW < 40.0 || cellH < 24.0) return;

    NSColor *borderCol = PLHex(0x3A3A3Cu, 1.0);
    NSColor *sysCol = PLHex(0xE03A3Au, 1.0);
    NSColor *usrCol = PLHex(0x34C759u, 1.0);
    NSDictionary *labelAttrs = @{
        NSFontAttributeName : PLSystemFont(10.0, NSFontWeightSemibold),
        NSForegroundColorAttributeName : [NSColor whiteColor],
    };

    for (NSUInteger c = 0; c < n; c++) {
        NSUInteger col = c % cols;
        NSUInteger row = c / cols;
        CGFloat x = pad + (CGFloat)col * (cellW + gap);
        CGFloat y = self.bounds.size.height - pad - (CGFloat)(row + 1) * cellH - (CGFloat)row * gap;
        NSRect box = NSMakeRect(x, y, cellW, cellH);

        [[NSColor blackColor] setFill];
        NSRectFill(box);

        if (_count > 0) {
            NSRect plot = NSInsetRect(box, 1.0, 1.0);
            CGFloat barW = 2.0;
            NSUInteger maxBars = (NSUInteger)(plot.size.width / barW);
            NSUInteger drawN = MIN(_count, maxBars);
            for (NSUInteger k = 0; k < drawN; k++) {
                NSUInteger idx = (_head + kPLCoreHistCap - 1 - k) % kPLCoreHistCap;
                double sPct = MIN(100.0, MAX(0.0, _sys[c][idx]));
                double uPct = MIN(100.0 - sPct, MAX(0.0, _usr[c][idx]));
                CGFloat bx = NSMaxX(plot) - (CGFloat)(k + 1) * barW;
                CGFloat sH = floor((CGFloat)(sPct / 100.0) * plot.size.height);
                CGFloat uH = floor((CGFloat)(uPct / 100.0) * plot.size.height);
                if (sH > 0.0) {
                    [sysCol setFill];
                    NSRectFill(NSMakeRect(bx, plot.origin.y, barW - 0.5, sH));
                }
                if (uH > 0.0) {
                    [usrCol setFill];
                    NSRectFill(NSMakeRect(bx, plot.origin.y + sH, barW - 0.5, uH));
                }
            }
        }

        [borderCol setStroke];
        NSFrameRect(box);

        NSString *title = [NSString stringWithFormat:@"Core %lu", (unsigned long)(c + 1)];
        [title drawAtPoint:NSMakePoint(box.origin.x + 5.0, NSMaxY(box) - 15.0) withAttributes:labelAttrs];
    }
}

@end

@implementation PLCPUHistoryWindowController {
    PLCPUHistoryView *_historyView;
}

- (instancetype)initWithCoreCount:(NSUInteger)coreCount theme:(PLTheme *)theme {
    self = [super init];
    if (self) {
        NSUInteger n = coreCount > 0 ? coreCount : 2;
        NSUInteger rows = (n >= 2) ? ((n + 1) / 2) : 1;
        CGFloat winH = MAX(140.0, (CGFloat)rows * 88.0 + 20.0);
        NSWindowStyleMask style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                  NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
        _window = [[NSWindow alloc] initWithContentRect:NSMakeRect(160.0, 200.0, 440.0, winH)
                                              styleMask:style
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
        _window.title = @"CPU History";
        _window.minSize = NSMakeSize(260.0, 120.0);
        _window.releasedWhenClosed = NO;
        _window.delegate = self;

        _historyView = [[PLCPUHistoryView alloc] initWithFrame:_window.contentView.bounds];
        _historyView.coreCount = n;
        _historyView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        [_window.contentView addSubview:_historyView];
        [self applyTheme:theme];
    }
    return self;
}

- (void)pushSampleFromSnapshot:(PLSystemSnapshot *)snap {
    if (!snap || snap.isBaselineSample) return;
    if (snap.perCoreUser.count > 0 && snap.perCoreSystem.count > 0) {
        [_historyView pushPerCoreUser:snap.perCoreUser system:snap.perCoreSystem];
    }
}

- (void)applyTheme:(PLTheme *)theme {
    if (theme.appearance && [_window respondsToSelector:@selector(setAppearance:)]) {
        _window.appearance = theme.appearance;
    }
    [_historyView setNeedsDisplay:YES];
}

- (void)showWindow {
    [_window makeKeyAndOrderFront:nil];
}

@end

/* ---- Process Inspector Window (one per process, 3 tabs matching Activity Monitor) ---- */

@interface PLInspectorKVView : NSView
@property (nonatomic, strong) PLTheme *theme;
@property (nonatomic, copy) NSArray<NSArray<NSString *> *> *rows;
@end

@implementation PLInspectorKVView

- (BOOL)isFlipped {
    return YES;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    PLTheme *t = self.theme ?: [PLTheme themeForDark:NO inactive:NO];
    [t.bottomCardBg setFill];
    NSRectFill(self.bounds);
    [t.bottomCardBorder setStroke];
    NSFrameRect(self.bounds);

    NSDictionary *lAttrs = @{
        NSFontAttributeName : PLSystemFont(11.5, NSFontWeightMedium),
        NSForegroundColorAttributeName : t.secondaryText,
    };
    NSDictionary *vAttrs = @{
        NSFontAttributeName : PLTabularFont(11.5, NSFontWeightRegular),
        NSForegroundColorAttributeName : t.primaryText,
    };

    CGFloat splitX = floor(self.bounds.size.width * 0.48);
    CGFloat y = 12.0;
    CGFloat rowH = 22.0;
    for (NSArray<NSString *> *pair in self.rows) {
        if (pair.count < 2) continue;
        NSString *k = pair[0];
        NSString *v = pair[1];
        NSSize ksz = [k sizeWithAttributes:lAttrs];
        [k drawAtPoint:NSMakePoint(splitX - ksz.width - 8.0, y) withAttributes:lAttrs];
        [v drawAtPoint:NSMakePoint(splitX + 8.0, y) withAttributes:vAttrs];
        y += rowH;
    }
}

@end

@implementation PLInspectorWindowController {
    PLTheme *_theme;
    PLProcessInfo *_proc;
    NSString *_parentName;
    NSInteger _selectedTab; /* 0=Memory, 1=Statistics, 2=Open Files and Ports */

    NSTextField *_pathValue;
    NSButton *_parentButton;
    NSTextField *_pgidValue;
    NSTextField *_userValue;
    NSTextField *_cpuValue;
    NSArray<NSTextField *> *_headerLabels;

    PLTabBarControl *_tabBar;
    PLInspectorKVView *_kvView;
    NSScrollView *_filesScroll;
    NSTextView *_filesText;
    NSButton *_quitButton;
    BOOL _loadedFilesOnce;
}

static NSTextField *plMakeInspectorLabel(NSString *text, NSTextAlignment align, NSFont *font) {
    NSTextField *tf = [[NSTextField alloc] initWithFrame:NSZeroRect];
    tf.stringValue = text ?: @"";
    tf.editable = NO;
    tf.selectable = (align == NSTextAlignmentLeft);
    tf.bordered = NO;
    tf.drawsBackground = NO;
    tf.alignment = align;
    tf.font = font;
    return tf;
}

- (instancetype)initWithProcess:(PLProcessInfo *)proc
                      parentName:(NSString *)parentName
                           theme:(PLTheme *)theme {
    self = [super init];
    if (self) {
        _pid = proc.pid;
        _proc = proc;
        _parentName = [parentName copy];
        _theme = theme ?: [PLTheme themeForDark:NO inactive:NO];
        _selectedTab = 0;

        NSWindowStyleMask style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                  NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
        _window = [[NSWindow alloc] initWithContentRect:NSMakeRect(220.0, 180.0, 450.0, 440.0)
                                              styleMask:style
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
        _window.minSize = NSMakeSize(400.0, 380.0);
        _window.releasedWhenClosed = NO;
        _window.delegate = self;

        NSView *cv = _window.contentView;
        NSFont *lblFont = PLSystemFont(11.5, NSFontWeightSemibold);
        NSFont *valFont = PLSystemFont(11.5, NSFontWeightRegular);

        NSArray<NSString *> *names = @[
            @"Executable Path:",
            @"Parent Process:",
            @"Process Group:",
            @"User:",
            @"% CPU:",
        ];
        NSMutableArray<NSTextField *> *lbls = [NSMutableArray array];
        for (NSString *n in names) {
            NSTextField *l = plMakeInspectorLabel(n, NSTextAlignmentRight, lblFont);
            [cv addSubview:l];
            [lbls addObject:l];
        }
        _headerLabels = lbls;

        _pathValue = plMakeInspectorLabel(@"-", NSTextAlignmentLeft, valFont);
        _pathValue.lineBreakMode = NSLineBreakByTruncatingMiddle;
        if ([_pathValue.cell respondsToSelector:@selector(setLineBreakMode:)]) {
            [_pathValue.cell setLineBreakMode:NSLineBreakByTruncatingMiddle];
        }
        if ([_pathValue.cell respondsToSelector:@selector(setUsesSingleLineMode:)]) {
            [_pathValue.cell setUsesSingleLineMode:YES];
        }
        [cv addSubview:_pathValue];

        _parentButton = [[NSButton alloc] initWithFrame:NSZeroRect];
        _parentButton.bordered = NO;
        _parentButton.alignment = NSTextAlignmentLeft;
        _parentButton.target = self;
        _parentButton.action = @selector(_onParentClicked:);
        [cv addSubview:_parentButton];

        _pgidValue = plMakeInspectorLabel(@"-", NSTextAlignmentLeft, valFont);
        [cv addSubview:_pgidValue];

        _userValue = plMakeInspectorLabel(@"-", NSTextAlignmentLeft, valFont);
        [cv addSubview:_userValue];

        _cpuValue = plMakeInspectorLabel(@"-", NSTextAlignmentLeft, PLTabularFont(11.5, NSFontWeightRegular));
        [cv addSubview:_cpuValue];

        _tabBar = [[PLTabBarControl alloc] initWithFrame:NSZeroRect];
        _tabBar.titles = @[ @"Memory", @"Statistics", @"Open Files and Ports" ];
        _tabBar.selectedSegment = 0;
        _tabBar.target = self;
        _tabBar.action = @selector(_onTabChanged:);
        [cv addSubview:_tabBar];

        _kvView = [[PLInspectorKVView alloc] initWithFrame:NSZeroRect];
        [cv addSubview:_kvView];

        _filesScroll = [[NSScrollView alloc] initWithFrame:NSZeroRect];
        _filesScroll.hasVerticalScroller = YES;
        _filesScroll.hasHorizontalScroller = YES;
        _filesScroll.borderType = NSBezelBorder;
        _filesText = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 400, 200)];
        _filesText.editable = NO;
        _filesText.selectable = YES;
        _filesText.font = [NSFont fontWithName:@"Menlo" size:11.0] ?: PLTabularFont(11.0, NSFontWeightRegular);
        _filesScroll.documentView = _filesText;
        _filesScroll.hidden = YES;
        [cv addSubview:_filesScroll];

        _quitButton = [[NSButton alloc] initWithFrame:NSZeroRect];
        _quitButton.title = @"Quit";
        _quitButton.bezelStyle = NSBezelStyleRounded;
        _quitButton.target = self;
        _quitButton.action = @selector(_onQuitClicked:);
        [cv addSubview:_quitButton];

        [self _layoutSubviews];
        [self applyTheme:_theme];
        [self updateWithProcess:proc parentName:parentName];
    }
    return self;
}

- (void)_layoutSubviews {
    NSRect b = _window.contentView.bounds;
    CGFloat w = b.size.width;
    CGFloat h = b.size.height;
    CGFloat pad = 16.0;
    CGFloat lblW = 122.0;
    CGFloat valX = pad + lblW + 8.0;
    CGFloat valW = MAX(80.0, w - valX - pad);
    CGFloat rowH = 20.0;
    CGFloat y = h - pad - rowH;

    for (NSUInteger i = 0; i < _headerLabels.count; i++) {
        _headerLabels[i].frame = NSMakeRect(pad, y, lblW, rowH);
        NSView *valView = nil;
        if (i == 0) valView = _pathValue;
        else if (i == 1) valView = _parentButton;
        else if (i == 2) valView = _pgidValue;
        else if (i == 3) valView = _userValue;
        else if (i == 4) valView = _cpuValue;
        valView.frame = NSMakeRect(valX, y, valW, rowH);
        y -= (rowH + 3.0);
    }

    CGFloat tabY = y - 10.0;
    _tabBar.frame = NSMakeRect(pad, tabY - 24.0, w - pad * 2.0, 24.0);

    CGFloat bottomH = 44.0;
    NSRect contentR = NSMakeRect(pad, bottomH + 8.0, w - pad * 2.0, MAX(80.0, tabY - 32.0 - bottomH - 8.0));
    _kvView.frame = contentR;
    _filesScroll.frame = contentR;
    _filesText.frame = NSMakeRect(0, 0, MAX(contentR.size.width - 16.0, 200.0), MAX(contentR.size.height, 200.0));

    _quitButton.frame = NSMakeRect(w - pad - 84.0, 12.0, 84.0, 26.0);
}

- (void)windowDidResize:(NSNotification *)notification {
    (void)notification;
    [self _layoutSubviews];
}

- (void)windowWillClose:(NSNotification *)notification {
    (void)notification;
    if (self.onWindowClosed) {
        self.onWindowClosed(_pid);
    }
}

- (void)_onTabChanged:(id)sender {
    (void)sender;
    _selectedTab = _tabBar.selectedSegment;
    BOOL showFiles = (_selectedTab == 2);
    _kvView.hidden = showFiles;
    _filesScroll.hidden = !showFiles;
    if (showFiles) {
        NSString *files = [PLMetricsCollector openFilesForPID:_pid];
        _filesText.string = files ?: @"(Unavailable)";
        _loadedFilesOnce = YES;
    } else {
        [self _refreshTabContent];
    }
}

- (void)_onParentClicked:(id)sender {
    (void)sender;
    if (_proc && _proc.ppid >= 0 && self.onInspectParentPID) {
        self.onInspectParentPID(_proc.ppid);
    }
}

- (void)_onQuitClicked:(id)sender {
    (void)sender;
    if (_proc && self.onQuitProcess) {
        self.onQuitProcess(_proc);
    }
}

- (void)_refreshTabContent {
    if (!_proc) {
        _kvView.rows = @[ @[ @"Status:", @"Process has exited." ] ];
        [_kvView setNeedsDisplay:YES];
        return;
    }
    if (_selectedTab == 0) {
        NSString *realMem = (_proc.hasTaskInfo || _proc.hasRusage) ? [PLMetricsCollector formatBytes:_proc.rssBytes] : @"-";
        NSString *virtMem = _proc.hasTaskInfo ? [PLMetricsCollector formatBytes:_proc.virtualBytes] : @"-";
        NSString *sharedMem = _proc.hasMemoryDetail ? [PLMetricsCollector formatBytes:_proc.sharedBytes] : @"-";
        NSString *privMem = _proc.hasMemoryDetail ? [PLMetricsCollector formatBytes:_proc.privateBytes] : @"-";
        NSString *compMem = _proc.hasMemoryDetail ? [PLMetricsCollector formatBytes:_proc.compressedBytes] : @"-";
        NSString *purgMem = _proc.hasMemoryDetail ? [PLMetricsCollector formatBytes:_proc.purgeableBytes] : @"-";
        _kvView.rows = @[
            @[ @"Real Memory Size:", realMem ],
            @[ @"Virtual Memory Size:", virtMem ],
            @[ @"Shared Memory Size:", sharedMem ],
            @[ @"Private Memory Size:", privMem ],
            @[ @"Compressed Memory:", compMem ],
            @[ @"Purgeable Memory:", purgMem ],
        ];
    } else if (_selectedTab == 1) {
        NSString *threads = _proc.hasTaskInfo ? [PLMetricsCollector formatInteger:_proc.threadCount] : @"-";
        NSString *ports = _proc.hasPorts ? [PLMetricsCollector formatInteger:_proc.portCount] : @"-";
        NSString *cpuTime = (_proc.hasTaskInfo || _proc.hasRusage) ? [PLMetricsCollector formatCPUTime:_proc.cpuTimeSeconds] : @"-";
        NSString *csw = _proc.hasTaskInfo ? [PLMetricsCollector formatInteger:_proc.csw] : @"-";
        NSString *faults = _proc.hasTaskInfo ? [PLMetricsCollector formatInteger:_proc.faults] : @"-";
        NSString *pageins = _proc.hasTaskInfo ? [PLMetricsCollector formatInteger:_proc.pageins] : @"-";
        NSString *machSys = _proc.hasTaskInfo ? [PLMetricsCollector formatInteger:_proc.syscallsMach] : @"-";
        NSString *unixSys = _proc.hasTaskInfo ? [PLMetricsCollector formatInteger:_proc.syscallsUnix] : @"-";
        _kvView.rows = @[
            @[ @"Threads:", threads ],
            @[ @"Ports:", ports ],
            @[ @"CPU Time:", cpuTime ],
            @[ @"Context Switches:", csw ],
            @[ @"Faults:", faults ],
            @[ @"Page-ins:", pageins ],
            @[ @"Mach System Calls:", machSys ],
            @[ @"Unix System Calls:", unixSys ],
        ];
    }
    [_kvView setNeedsDisplay:YES];
}

static NSString *plMiddleTruncate(NSString *str, CGFloat maxWidth, NSFont *font) {
    if (str.length == 0 || maxWidth < 32.0) return str ?: @"-";
    NSDictionary *attrs = @{ NSFontAttributeName : font ?: PLSystemFont(11.5, NSFontWeightRegular) };
    if ([str sizeWithAttributes:attrs].width <= maxWidth) return str;
    NSString *ell = @"\u2026";
    NSUInteger len = str.length;
    NSUInteger lo = 1, hi = len / 2;
    NSString *best = ell;
    while (lo <= hi) {
        NSUInteger mid = (lo + hi) / 2;
        NSString *cand = [NSString stringWithFormat:@"%@%@%@",
                          [str substringToIndex:mid], ell, [str substringFromIndex:len - mid]];
        if ([cand sizeWithAttributes:attrs].width <= maxWidth) {
            best = cand;
            lo = mid + 1;
        } else {
            if (mid == 0) break;
            hi = mid - 1;
        }
    }
    return best;
}

- (void)updateWithProcess:(PLProcessInfo *)proc parentName:(NSString *)parentName {
    _proc = proc;
    _parentName = [parentName copy];
    if (!proc) {
        _window.title = [NSString stringWithFormat:@"PID %d (Exited)", (int)_pid];
        _cpuValue.stringValue = @"-";
        _quitButton.enabled = NO;
        [self _refreshTabContent];
        return;
    }

    _window.title = [NSString stringWithFormat:@"%@ (%d)", proc.name ?: @"Process", (int)proc.pid];
    NSString *fullPath = (proc.hasPath && proc.execPath.length > 0) ? proc.execPath : nil;
    CGFloat pathW = _pathValue.frame.size.width > 40.0 ? _pathValue.frame.size.width - 4.0 : 280.0;
    _pathValue.stringValue = fullPath ? plMiddleTruncate(fullPath, pathW, _pathValue.font) : @"-";
    _pathValue.toolTip = fullPath;
    NSString *pTitle = [NSString stringWithFormat:@"%@ (%d)",
                        (parentName.length > 0 ? parentName : @"kernel_task"), (int)proc.ppid];
    NSColor *linkCol = _theme.dark ? PLHex(0x5AA9FFu, 1.0) : PLHex(0x0066CCu, 1.0);
    NSDictionary *linkAttrs = @{
        NSFontAttributeName : PLSystemFont(11.5, NSFontWeightRegular),
        NSForegroundColorAttributeName : linkCol,
        NSUnderlineStyleAttributeName : @(NSUnderlineStyleSingle),
    };
    _parentButton.attributedTitle = [[NSAttributedString alloc] initWithString:pTitle attributes:linkAttrs];
    _pgidValue.stringValue = [NSString stringWithFormat:@"%d", (int)proc.pgid];
    _userValue.stringValue = [NSString stringWithFormat:@"%@ (%u)", proc.username ?: @"-", (unsigned)proc.uid];
    _cpuValue.stringValue = (proc.hasTaskInfo || proc.hasRusage)
        ? [NSString stringWithFormat:@"%.1f%%", proc.cpuPercent]
        : @"-";
    _quitButton.enabled = (proc.pid > 1 && proc.pid != getpid());

    if (_selectedTab == 2 && _loadedFilesOnce) {
        NSString *files = [PLMetricsCollector openFilesForPID:_pid];
        _filesText.string = files ?: @"(Unavailable)";
    } else {
        [self _refreshTabContent];
    }
}

- (void)applyTheme:(PLTheme *)theme {
    _theme = theme ?: [PLTheme themeForDark:NO inactive:NO];
    if (_theme.appearance && [_window respondsToSelector:@selector(setAppearance:)]) {
        _window.appearance = _theme.appearance;
    }
    _window.backgroundColor = _theme.bottomBg;
    for (NSTextField *l in _headerLabels) {
        l.textColor = _theme.secondaryText;
    }
    _pathValue.textColor = _theme.primaryText;
    _pgidValue.textColor = _theme.primaryText;
    _userValue.textColor = _theme.primaryText;
    _cpuValue.textColor = _theme.primaryText;
    _tabBar.theme = _theme;
    _kvView.theme = _theme;
    _filesText.backgroundColor = _theme.bottomCardBg;
    _filesText.textColor = _theme.primaryText;
    if (_proc) {
        [self updateWithProcess:_proc parentName:_parentName];
    }
    [_tabBar setNeedsDisplay:YES];
    [_kvView setNeedsDisplay:YES];
}

- (void)showWindow {
    [_window makeKeyAndOrderFront:nil];
}

@end
