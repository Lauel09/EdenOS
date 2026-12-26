/* SPDX-License-Identifier: GPL-3.0-only */
/* Additional permission: LICENSES/EdenOS-app-exception.txt */
#import "PLIdlePolicy.h"
#import "PLMetrics.h"
#import <Cocoa/Cocoa.h>
#import <CoreFoundation/CoreFoundation.h>
#import <eden/HarmonyMetrics.h>
#import <notify.h>
#import <stdatomic.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

static NSString *const kPLAppleThemeChangedNotification = @"AppleInterfaceThemeChangedNotification";
static const NSUInteger kPLHistoryCapacity = 32;
static const CGFloat kPLRowHeightPt = 28.0;

typedef NS_ENUM(NSInteger, PLSortColumn) {
    PLSortByCPU = 0,
    PLSortByMemory = 1,
    PLSortByPID = 2,
    PLSortByName = 3,
};

/* ---- Harmony Theme Tokens (Light Alabaster / Dark Forest-Basalt) ---- */

static NSColor *PLColorHex(uint32_t hex, CGFloat alpha) {
    CGFloat r = (CGFloat)((hex >> 16) & 0xFFu) / 255.0;
    CGFloat g = (CGFloat)((hex >> 8) & 0xFFu) / 255.0;
    CGFloat b = (CGFloat)(hex & 0xFFu) / 255.0;
    return [NSColor colorWithSRGBRed:r green:g blue:b alpha:alpha];
}

static NSFont *PLDigitFont(CGFloat size, NSFontWeight weight) {
    if ([NSFont respondsToSelector:@selector(monospacedDigitSystemFontOfSize:weight:)]) {
        return [NSFont monospacedDigitSystemFontOfSize:size weight:weight];
    }
    if ([NSFont respondsToSelector:@selector(systemFontOfSize:weight:)]) {
        return [NSFont systemFontOfSize:size weight:weight];
    }
    if (weight >= NSFontWeightSemibold) {
        return [NSFont boldSystemFontOfSize:size];
    }
    return [NSFont systemFontOfSize:size];
}

@interface PLTheme : NSObject
@property (nonatomic, assign) BOOL dark;
@property (nonatomic, strong) NSAppearance *appearance;
@property (nonatomic, strong) NSColor *windowBg;
@property (nonatomic, strong) NSColor *headerBg;
@property (nonatomic, strong) NSColor *cardBg;
@property (nonatomic, strong) NSColor *cardBorder;
@property (nonatomic, strong) NSColor *primaryText;
@property (nonatomic, strong) NSColor *secondaryText;
@property (nonatomic, strong) NSColor *accent;
@property (nonatomic, strong) NSColor *amber;
@property (nonatomic, strong) NSColor *indigo;
@property (nonatomic, strong) NSColor *coral;
@property (nonatomic, strong) NSColor *trackBg;
@property (nonatomic, strong) NSColor *rowAltBg;
@property (nonatomic, strong) NSColor *rowSelectedBg;
+ (void)setTestGlobalPrefsPath:(NSString *)path;
+ (BOOL)systemIsDarkMode;
+ (BOOL)systemIsDarkModeForceRefresh:(BOOL)force;
+ (instancetype)themeForDark:(BOOL)dark;
@end

static NSString *sPLTestGlobalPrefsPath = nil;
static BOOL sPLCachedThemeValid = NO;
static BOOL sPLCachedPrefsMissing = NO;
static BOOL sPLCachedThemeDark = NO;
static time_t sPLCachedPrefsMtime = 0;
static off_t sPLCachedPrefsSize = -1;
static ino_t sPLCachedPrefsIno = 0;

@implementation PLTheme

+ (void)setTestGlobalPrefsPath:(NSString *)path {
    sPLTestGlobalPrefsPath = [path copy];
    sPLCachedThemeValid = NO;
    sPLCachedPrefsMissing = NO;
}

+ (BOOL)systemIsDarkMode {
    return [self systemIsDarkModeForceRefresh:NO];
}

+ (BOOL)systemIsDarkModeForceRefresh:(BOOL)force {
    if (sPLTestGlobalPrefsPath.length > 0) {
        NSDictionary *dict = [NSDictionary dictionaryWithContentsOfFile:sPLTestGlobalPrefsPath];
        if ([dict isKindOfClass:[NSDictionary class]]) {
            id val = dict[@"AppleInterfaceStyle"];
            return (
                [val isKindOfClass:[NSString class]] &&
                [(NSString *)val rangeOfString:@"Dark" options:NSCaseInsensitiveSearch].location !=
                    NSNotFound);
        }
        return NO;
    }
    NSString *home = NSHomeDirectory();
    NSString *gpPath =
        (home.length > 0)
            ? [home stringByAppendingPathComponent:@"Library/Preferences/.GlobalPreferences.plist"]
            : nil;
    struct stat st;
    memset(&st, 0, sizeof(st));
    BOOL haveStat = (gpPath.length > 0 && stat(gpPath.fileSystemRepresentation, &st) == 0);
    if (!force && sPLCachedThemeValid) {
        if (haveStat && !sPLCachedPrefsMissing && st.st_mtime == sPLCachedPrefsMtime &&
            st.st_size == sPLCachedPrefsSize && st.st_ino == sPLCachedPrefsIno) {
            return sPLCachedThemeDark;
        }
        if (!haveStat && sPLCachedPrefsMissing) {
            return sPLCachedThemeDark;
        }
    }
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFPreferencesSynchronize(CFSTR("org.edenos.Harmony"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    SEL refSel = NSSelectorFromString(@"_refreshSystemAppearance");
    if ([NSAppearance respondsToSelector:refSel]) {
        ((void (*)(id, SEL))[(id)[NSAppearance class] methodForSelector:refSel])(
            [NSAppearance class], refSel);
    }
    BOOL isDark = NO;
    BOOL resolvedFromFile = NO;
    /* Read .GlobalPreferences.plist directly from disk so live Light<->Dark toggles are
       never masked by a stale in-process CFPreferences cache. */
    if (gpPath.length > 0) {
        NSDictionary *gp = [NSDictionary dictionaryWithContentsOfFile:gpPath];
        if ([gp isKindOfClass:[NSDictionary class]]) {
            id val = gp[@"AppleInterfaceStyle"];
            isDark =
                ([val isKindOfClass:[NSString class]] &&
                 [(NSString *)val rangeOfString:@"Dark" options:NSCaseInsensitiveSearch].location !=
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
    if (haveStat) {
        sPLCachedPrefsMtime = st.st_mtime;
        sPLCachedPrefsSize = st.st_size;
        sPLCachedPrefsIno = st.st_ino;
        sPLCachedPrefsMissing = NO;
        sPLCachedThemeDark = isDark;
        sPLCachedThemeValid = YES;
    } else {
        sPLCachedPrefsMissing = YES;
        sPLCachedThemeDark = isDark;
        sPLCachedThemeValid = YES;
    }
    return isDark;
}

+ (instancetype)themeForDark:(BOOL)dark {
    PLTheme *t = [[PLTheme alloc] init];
    t.dark = dark;
    t.appearance =
        [NSAppearance appearanceNamed:(dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua)];
    t.amber = PLColorHex(HM_COLOR_AMBER_HEX, 1.0);
    t.indigo = PLColorHex(HM_COLOR_INDIGO_HEX, 1.0);
    t.coral = PLColorHex(HM_COLOR_CORAL_HEX, 1.0);
    if (dark) {
        t.windowBg = PLColorHex(HM_COLOR_DARK_BG_HEX, 1.0);
        t.headerBg = PLColorHex(0x1A1F1Du, 1.0);
        t.cardBg = PLColorHex(0x1E2422u, 1.0);
        t.cardBorder = [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.10];
        t.primaryText = PLColorHex(0xEEF2F0u, 1.0);
        t.secondaryText = PLColorHex(0x9BA6A1u, 1.0);
        t.accent = PLColorHex(HM_COLOR_JADE_HEX, 1.0);
        t.trackBg = PLColorHex(0x2B3330u, 1.0);
        t.rowAltBg = PLColorHex(0x181D1Bu, 1.0);
        /* Opaque pre-blended Harmony Dark Emerald selection (NSRectFill uses Copy). */
        t.rowSelectedBg = PLColorHex(0x1E3830u, 1.0);
    } else {
        t.windowBg = PLColorHex(HM_COLOR_LIGHT_BG_HEX, 1.0);
        t.headerBg = PLColorHex(0xEFECE4u, 1.0);
        t.cardBg = PLColorHex(0xFFFFFFu, 1.0);
        t.cardBorder = [NSColor colorWithSRGBRed:0.08 green:0.09 blue:0.09 alpha:0.11];
        t.primaryText = PLColorHex(0x161B19u, 1.0);
        t.secondaryText = PLColorHex(0x5A6460u, 1.0);
        t.accent = PLColorHex(HM_COLOR_EMERALD_HEX, 1.0);
        t.trackBg = PLColorHex(0xE6E3DAu, 1.0);
        t.rowAltBg = PLColorHex(0xF9F8F4u, 1.0);
        /* Opaque pre-blended Harmony Light soft Emerald selection (WCAG AA >= 5.2:1). */
        t.rowSelectedBg = PLColorHex(0xE3F1ECu, 1.0);
    }
    return t;
}

@end

/* ---- Solid Background Container View ---- */

@interface PLSolidView : NSView
@property (nonatomic, strong) NSColor *fillColor;
@property (nonatomic, strong) NSColor *bottomBorderColor;
@end

@implementation PLSolidView

- (BOOL)isOpaque {
    return (self.fillColor != nil && [self.fillColor alphaComponent] >= 0.999);
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    if (self.fillColor) {
        [self.fillColor setFill];
        NSRectFill(b);
    }
    if (self.bottomBorderColor) {
        [self.bottomBorderColor setFill];
        NSRectFill(NSMakeRect(0, 0, b.size.width, 1.0));
    }
}

@end

/* ---- Overview Dashboard Canvas (2x2 Harmony Metric Cards + Sparkline) ---- */

@interface PLOverviewView : NSView
@property (nonatomic, strong) PLTheme *theme;
@property (nonatomic, strong) PLSystemSnapshot *snapshot;
@property (nonatomic, copy) NSArray<NSNumber *> *cpuHistory;
@end

@implementation PLOverviewView

- (BOOL)isOpaque {
    return YES;
}

- (void)_drawCardFrame:(NSRect)rect title:(NSString *)title {
    PLTheme *t = self.theme;
    NSRect inset = NSInsetRect(rect, 0.5, 0.5);
    NSBezierPath *bg = [NSBezierPath bezierPathWithRoundedRect:inset
                                                       xRadius:HM_CORNER_RADIUS_WINDOW_PT
                                                       yRadius:HM_CORNER_RADIUS_WINDOW_PT];
    [t.cardBg setFill];
    [bg fill];
    [t.cardBorder setStroke];
    [bg setLineWidth:1.0];
    [bg stroke];

    NSDictionary *titleAttrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:HM_FONT_SUBHEAD_PT
                                                weight:NSFontWeightSemibold],
        NSForegroundColorAttributeName : t.secondaryText
    };
    [title drawAtPoint:NSMakePoint(rect.origin.x + HM_SPACING_LG_PT,
                                   NSMaxY(rect) - HM_SPACING_LG_PT - 18.0)
        withAttributes:titleAttrs];
}

- (void)_drawProgressBarInRect:(NSRect)barRect
                      segments:(NSArray<NSNumber *> *)fractions
                        colors:(NSArray<NSColor *> *)colors {
    PLTheme *t = self.theme;
    CGFloat r = barRect.size.height * 0.5;
    NSBezierPath *track = [NSBezierPath bezierPathWithRoundedRect:barRect xRadius:r yRadius:r];
    [t.trackBg setFill];
    [track fill];

    [NSGraphicsContext saveGraphicsState];
    [track addClip];
    CGFloat x = barRect.origin.x;
    for (NSUInteger i = 0; i < fractions.count && i < colors.count; i++) {
        double frac = [fractions[i] doubleValue];
        if (frac <= 0.0)
            continue;
        if (frac > 1.0)
            frac = 1.0;
        CGFloat segW = barRect.size.width * (CGFloat)frac;
        [colors[i] setFill];
        NSRectFill(NSMakeRect(x, barRect.origin.y, segW, barRect.size.height));
        x += segW;
    }
    [NSGraphicsContext restoreGraphicsState];
}

- (void)_drawSparklineInRect:(NSRect)plotRect {
    PLTheme *t = self.theme;
    NSBezierPath *bg = [NSBezierPath bezierPathWithRoundedRect:plotRect
                                                       xRadius:HM_CORNER_RADIUS_CONTROL_PT
                                                       yRadius:HM_CORNER_RADIUS_CONTROL_PT];
    [t.trackBg setFill];
    [bg fill];

    NSArray<NSNumber *> *hist = self.cpuHistory;
    if (hist.count < 2)
        return;

    NSBezierPath *line = [NSBezierPath bezierPath];
    NSBezierPath *area = [NSBezierPath bezierPath];
    CGFloat pad = 4.0;
    CGFloat w = MAX(1.0, plotRect.size.width - pad * 2.0);
    CGFloat h = MAX(1.0, plotRect.size.height - pad * 2.0);
    NSUInteger n = hist.count;

    for (NSUInteger i = 0; i < n; i++) {
        double v = [hist[i] doubleValue];
        if (v < 0.0)
            v = 0.0;
        if (v > 100.0)
            v = 100.0;
        CGFloat px = plotRect.origin.x + pad + (w * (CGFloat)i) / (CGFloat)(n - 1);
        CGFloat py = plotRect.origin.y + pad + (h * (CGFloat)(v / 100.0));
        NSPoint pt = NSMakePoint(px, py);
        if (i == 0) {
            [line moveToPoint:pt];
            [area moveToPoint:NSMakePoint(px, plotRect.origin.y + pad)];
            [area lineToPoint:pt];
        } else {
            [line lineToPoint:pt];
            [area lineToPoint:pt];
        }
    }
    CGFloat lastX = plotRect.origin.x + pad + w;
    [area lineToPoint:NSMakePoint(lastX, plotRect.origin.y + pad)];
    [area closePath];

    [[t.accent colorWithAlphaComponent:0.20] setFill];
    [area fill];
    [t.accent setStroke];
    [line setLineWidth:2.0];
    [line stroke];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    PLTheme *t = self.theme ?: [PLTheme themeForDark:NO];
    NSRect b = [self bounds];
    [t.windowBg setFill];
    NSRectFill(b);

    double scale = hm_clamp_scale(self.window ? [self.window backingScaleFactor] : 1.0);
    CGFloat pad = (CGFloat)hm_pixel_align(HM_SPACING_LG_PT, scale);
    CGFloat gap = (CGFloat)hm_pixel_align(HM_SPACING_MD_PT, scale);
    CGFloat cardW = (CGFloat)hm_pixel_align((b.size.width - pad * 2.0 - gap) * 0.5, scale);
    CGFloat cardH = (CGFloat)hm_pixel_align((b.size.height - pad * 2.0 - gap) * 0.5, scale);
    if (cardW < 180.0 || cardH < 140.0)
        return;

    NSRect cpuRect = NSMakeRect(pad, pad + cardH + gap, cardW, cardH);
    NSRect memRect = NSMakeRect(pad + cardW + gap, pad + cardH + gap, cardW, cardH);
    NSRect diskRect = NSMakeRect(pad, pad, cardW, cardH);
    NSRect sysRect = NSMakeRect(pad + cardW + gap, pad, cardW, cardH);

    NSDictionary *bigAttrs = @{
        NSFontAttributeName : PLDigitFont(HM_FONT_TITLE1_PT, NSFontWeightBold),
        NSForegroundColorAttributeName : t.primaryText
    };
    NSDictionary *subAttrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:HM_FONT_BODY_PT],
        NSForegroundColorAttributeName : t.secondaryText
    };
    NSDictionary *monoAttrs = @{
        NSFontAttributeName : PLDigitFont(HM_FONT_MONO_PT, NSFontWeightMedium),
        NSForegroundColorAttributeName : t.primaryText
    };

    PLSystemSnapshot *s = self.snapshot;

    /* 1. CPU Card */
    [self _drawCardFrame:cpuRect title:@"CPU Utilization"];
    NSString *cpuBig = [NSString stringWithFormat:@"%.1f%%", s ? s.cpuTotalPercent : 0.0];
    [cpuBig drawAtPoint:NSMakePoint(cpuRect.origin.x + HM_SPACING_LG_PT, NSMaxY(cpuRect) - 72.0)
         withAttributes:bigAttrs];
    NSString *cpuSub =
        [NSString stringWithFormat:@"User %.1f%%  ·  System %.1f%%  ·  Idle %.1f%%",
                                   s ? s.cpuUserPercent : 0.0, s ? s.cpuSystemPercent : 0.0,
                                   s ? s.cpuIdlePercent : 100.0];
    [cpuSub drawAtPoint:NSMakePoint(cpuRect.origin.x + HM_SPACING_LG_PT, NSMaxY(cpuRect) - 96.0)
         withAttributes:subAttrs];
    NSRect cpuBar = NSMakeRect(cpuRect.origin.x + HM_SPACING_LG_PT, NSMaxY(cpuRect) - 116.0,
                               cpuRect.size.width - HM_SPACING_LG_PT * 2.0, 10.0);
    [self _drawProgressBarInRect:cpuBar
                        segments:@[
                            @(s ? s.cpuUserPercent / 100.0 : 0.0),
                            @(s ? s.cpuSystemPercent / 100.0 : 0.0)
                        ]
                          colors:@[ t.accent, t.amber ]];
    CGFloat sparkH = MAX(32.0, (NSMaxY(cpuRect) - 130.0) - (cpuRect.origin.y + HM_SPACING_LG_PT));
    NSRect sparkRect =
        NSMakeRect(cpuRect.origin.x + HM_SPACING_LG_PT, cpuRect.origin.y + HM_SPACING_LG_PT,
                   cpuRect.size.width - HM_SPACING_LG_PT * 2.0, sparkH);
    [self _drawSparklineInRect:sparkRect];

    /* 2. Memory Card */
    [self _drawCardFrame:memRect title:@"Memory"];
    double memPct = (s && s.memTotalBytes > 0)
                        ? (100.0 * (double)s.memUsedBytes / (double)s.memTotalBytes)
                        : 0.0;
    NSString *memBig = [NSString
        stringWithFormat:@"%@ / %@", [PLMetricsCollector formatBytes:(s ? s.memUsedBytes : 0)],
                         [PLMetricsCollector formatBytes:(s ? s.memTotalBytes : 0)]];
    [memBig drawAtPoint:NSMakePoint(memRect.origin.x + HM_SPACING_LG_PT, NSMaxY(memRect) - 72.0)
         withAttributes:bigAttrs];
    NSString *memSub =
        [NSString stringWithFormat:@"%.1f%% in use  ·  Free %@", memPct,
                                   [PLMetricsCollector formatBytes:(s ? s.memFreeBytes : 0)]];
    [memSub drawAtPoint:NSMakePoint(memRect.origin.x + HM_SPACING_LG_PT, NSMaxY(memRect) - 96.0)
         withAttributes:subAttrs];
    NSRect memBar = NSMakeRect(memRect.origin.x + HM_SPACING_LG_PT, NSMaxY(memRect) - 116.0,
                               memRect.size.width - HM_SPACING_LG_PT * 2.0, 10.0);
    double mTot = (s && s.memTotalBytes > 0) ? (double)s.memTotalBytes : 1.0;
    [self _drawProgressBarInRect:memBar
                        segments:@[
                            @(s ? (double)s.memActiveBytes / mTot : 0.0),
                            @(s ? (double)s.memWiredBytes / mTot : 0.0),
                            @(s ? (double)s.memCompressedBytes / mTot : 0.0)
                        ]
                          colors:@[ t.accent, t.indigo, t.amber ]];
    CGFloat mValX = memRect.origin.x + 116.0;
    CGFloat my = NSMaxY(memRect) - 144.0;
    [@"Active" drawAtPoint:NSMakePoint(memRect.origin.x + HM_SPACING_LG_PT, my)
            withAttributes:subAttrs];
    [[PLMetricsCollector formatBytes:(s ? s.memActiveBytes : 0)] drawAtPoint:NSMakePoint(mValX, my)
                                                              withAttributes:monoAttrs];
    [@"Wired" drawAtPoint:NSMakePoint(memRect.origin.x + HM_SPACING_LG_PT, my - 22.0)
           withAttributes:subAttrs];
    [[PLMetricsCollector formatBytes:(s ? s.memWiredBytes : 0)]
           drawAtPoint:NSMakePoint(mValX, my - 22.0)
        withAttributes:monoAttrs];
    [@"Compressed" drawAtPoint:NSMakePoint(memRect.origin.x + HM_SPACING_LG_PT, my - 44.0)
                withAttributes:subAttrs];
    [[PLMetricsCollector formatBytes:(s ? s.memCompressedBytes : 0)]
           drawAtPoint:NSMakePoint(mValX, my - 44.0)
        withAttributes:monoAttrs];

    /* 3. Disk Card */
    [self _drawCardFrame:diskRect title:@"Root Volume (/)"];
    double diskPct = (s && s.diskTotalBytes > 0)
                         ? (100.0 * (double)s.diskUsedBytes / (double)s.diskTotalBytes)
                         : 0.0;
    NSString *diskBig = [NSString stringWithFormat:@"%.1f%% Used", diskPct];
    [diskBig drawAtPoint:NSMakePoint(diskRect.origin.x + HM_SPACING_LG_PT, NSMaxY(diskRect) - 72.0)
          withAttributes:bigAttrs];
    NSString *diskSub =
        [NSString stringWithFormat:@"%@ used of %@",
                                   [PLMetricsCollector formatBytes:(s ? s.diskUsedBytes : 0)],
                                   [PLMetricsCollector formatBytes:(s ? s.diskTotalBytes : 0)]];
    [diskSub drawAtPoint:NSMakePoint(diskRect.origin.x + HM_SPACING_LG_PT, NSMaxY(diskRect) - 96.0)
          withAttributes:subAttrs];
    NSRect diskBar = NSMakeRect(diskRect.origin.x + HM_SPACING_LG_PT, NSMaxY(diskRect) - 116.0,
                                diskRect.size.width - HM_SPACING_LG_PT * 2.0, 10.0);
    [self _drawProgressBarInRect:diskBar
                        segments:@[ @(diskPct / 100.0) ]
                          colors:@[ (diskPct > 85.0 ? t.coral : t.accent) ]];
    [@"Available"
           drawAtPoint:NSMakePoint(diskRect.origin.x + HM_SPACING_LG_PT, NSMaxY(diskRect) - 146.0)
        withAttributes:subAttrs];
    [[PLMetricsCollector formatBytes:(s ? s.diskFreeBytes : 0)]
           drawAtPoint:NSMakePoint(diskRect.origin.x + 116.0, NSMaxY(diskRect) - 146.0)
        withAttributes:monoAttrs];

    /* 4. System & Processes Card */
    [self _drawCardFrame:sysRect title:@"System & Processes"];
    NSUInteger procCount = s ? ((s.processCount > 0) ? s.processCount : s.processes.count) : 0;
    NSString *sysBig = [NSString stringWithFormat:@"%lu Processes", (unsigned long)procCount];
    [sysBig drawAtPoint:NSMakePoint(sysRect.origin.x + HM_SPACING_LG_PT, NSMaxY(sysRect) - 72.0)
         withAttributes:bigAttrs];
    CGFloat sValX = sysRect.origin.x + 116.0;
    CGFloat sy = NSMaxY(sysRect) - 108.0;
    [@"Uptime" drawAtPoint:NSMakePoint(sysRect.origin.x + HM_SPACING_LG_PT, sy)
            withAttributes:subAttrs];
    [[PLMetricsCollector formatUptime:(s ? s.uptimeSeconds : 0)] drawAtPoint:NSMakePoint(sValX, sy)
                                                              withAttributes:monoAttrs];
    [@"Load Avg" drawAtPoint:NSMakePoint(sysRect.origin.x + HM_SPACING_LG_PT, sy - 22.0)
              withAttributes:subAttrs];
    [[NSString stringWithFormat:@"%.2f, %.2f, %.2f", s ? s.loadAvg1 : 0.0, s ? s.loadAvg5 : 0.0,
                                s ? s.loadAvg15 : 0.0] drawAtPoint:NSMakePoint(sValX, sy - 22.0)
                                                    withAttributes:monoAttrs];
    [@"Hardware" drawAtPoint:NSMakePoint(sysRect.origin.x + HM_SPACING_LG_PT, sy - 44.0)
              withAttributes:subAttrs];
    [[NSString stringWithFormat:@"%u logical cores (%@)", s ? s.cpuCoreCount : 1u,
                                s.cpuArchName ?: @"arm64"] drawAtPoint:NSMakePoint(sValX, sy - 44.0)
                                                        withAttributes:monoAttrs];
}

@end

/* ---- Shared Process Table Column Geometry & Single-Line Drawing ---- */

typedef struct {
    CGFloat pidX, pidW;
    CGFloat nameX, nameW;
    CGFloat stateX, stateW;
    CGFloat cpuX, cpuW;
    CGFloat memX, memW;
} PLProcessColumns;

static const CGFloat kPLScrollerReservePt = 18.0;

static PLProcessColumns PLComputeProcessColumns(CGFloat width) {
    PLProcessColumns c;
    CGFloat w = MAX(320.0, width);
    CGFloat pad = HM_SPACING_MD_PT;
    CGFloat gap = 10.0;
    CGFloat rightReserve = pad + kPLScrollerReservePt;
    c.pidX = pad;
    c.pidW = 60.0;
    c.memW = 84.0;
    c.memX = w - rightReserve - c.memW;
    c.cpuW = 68.0;
    c.cpuX = c.memX - gap - c.cpuW;
    c.stateW = 84.0;
    c.stateX = c.cpuX - gap - c.stateW;
    c.nameX = c.pidX + c.pidW + gap;
    c.nameW = MAX(80.0, c.stateX - gap - c.nameX);
    return c;
}

static void PLDrawSingleLineTruncated(NSString *text, NSRect rect, NSDictionary *attrs,
                                      NSTextAlignment align) {
    if (!text || text.length == 0 || rect.size.width < 4.0)
        return;
    NSString *drawStr = text;
    NSSize sz = [drawStr sizeWithAttributes:attrs];
    if (sz.width > rect.size.width) {
        NSString *ellipsis = @"...";
        CGFloat ellW = [ellipsis sizeWithAttributes:attrs].width;
        if (rect.size.width <= ellW) {
            drawStr = ellipsis;
            sz = [drawStr sizeWithAttributes:attrs];
        } else {
            NSUInteger lo = 0;
            NSUInteger hi = text.length;
            while (lo < hi) {
                NSUInteger mid = lo + (hi - lo + 1) / 2;
                NSString *cand = [[text substringToIndex:mid] stringByAppendingString:ellipsis];
                if ([cand sizeWithAttributes:attrs].width <= rect.size.width) {
                    lo = mid;
                } else {
                    hi = mid - 1;
                }
            }
            drawStr = [[text substringToIndex:lo] stringByAppendingString:ellipsis];
            sz = [drawStr sizeWithAttributes:attrs];
        }
    }
    CGFloat x = rect.origin.x;
    if (align == NSTextAlignmentRight) {
        x = NSMaxX(rect) - sz.width;
        if (x < rect.origin.x)
            x = rect.origin.x;
    }
    CGFloat y = rect.origin.y + floor((rect.size.height - sz.height) * 0.5);
    [NSGraphicsContext saveGraphicsState];
    NSRectClip(rect);
    [drawStr drawAtPoint:NSMakePoint(x, y) withAttributes:attrs];
    [NSGraphicsContext restoreGraphicsState];
}

/* ---- Custom Column Header View (1:1 aligned with PLProcessListView columns) ---- */

@interface PLTableHeaderView : PLSolidView
@property (nonatomic, strong) PLTheme *theme;
@property (nonatomic, assign) CGFloat columnWidth;
@end

@implementation PLTableHeaderView

- (void)drawRect:(NSRect)dirtyRect {
    [super drawRect:dirtyRect];
    PLTheme *t = self.theme ?: [PLTheme themeForDark:NO];
    NSRect b = [self bounds];
    CGFloat w = (self.columnWidth >= 320.0) ? self.columnWidth : b.size.width;
    PLProcessColumns cols = PLComputeProcessColumns(w);
    NSDictionary *attrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:HM_FONT_CAPTION_PT
                                                weight:NSFontWeightSemibold],
        NSForegroundColorAttributeName : t.secondaryText
    };
    CGFloat h = b.size.height;
    PLDrawSingleLineTruncated(@"PID", NSMakeRect(cols.pidX, 0, cols.pidW, h), attrs,
                              NSTextAlignmentLeft);
    PLDrawSingleLineTruncated(@"PROCESS NAME", NSMakeRect(cols.nameX, 0, cols.nameW, h), attrs,
                              NSTextAlignmentLeft);
    PLDrawSingleLineTruncated(@"STATE", NSMakeRect(cols.stateX, 0, cols.stateW, h), attrs,
                              NSTextAlignmentLeft);
    PLDrawSingleLineTruncated(@"CPU %", NSMakeRect(cols.cpuX, 0, cols.cpuW, h), attrs,
                              NSTextAlignmentRight);
    PLDrawSingleLineTruncated(@"MEMORY", NSMakeRect(cols.memX, 0, cols.memW, h), attrs,
                              NSTextAlignmentRight);
}

@end

/* ---- Custom Process List Rows View (crisp Light/Dark rendering + hit-testing) ---- */

@interface PLProcessListView : NSView
@property (nonatomic, strong) PLTheme *theme;
@property (nonatomic, copy) NSArray<PLProcessInfo *> *rows;
@property (nonatomic, assign) pid_t selectedPID;
@property (nonatomic, weak) id target;
@property (nonatomic, assign) SEL selectionAction;
@end

@implementation PLProcessListView

- (BOOL)isFlipped {
    return YES;
}

- (BOOL)isOpaque {
    return YES;
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (void)drawRect:(NSRect)dirtyRect {
    PLTheme *t = self.theme ?: [PLTheme themeForDark:NO];
    NSRect b = [self bounds];
    [t.cardBg setFill];
    NSRectFill(b);

    NSUInteger count = self.rows.count;
    if (count == 0)
        return;

    NSDictionary *nameAttrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:HM_FONT_BODY_PT],
        NSForegroundColorAttributeName : t.primaryText
    };
    NSDictionary *monoAttrs = @{
        NSFontAttributeName : PLDigitFont(HM_FONT_MONO_PT, NSFontWeightRegular),
        NSForegroundColorAttributeName : t.primaryText
    };
    NSDictionary *secAttrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:HM_FONT_MONO_PT],
        NSForegroundColorAttributeName : t.secondaryText
    };

    CGFloat w = b.size.width;
    PLProcessColumns cols = PLComputeProcessColumns(w);
    for (NSUInteger i = 0; i < count; i++) {
        CGFloat y = (CGFloat)i * kPLRowHeightPt;
        if (y + kPLRowHeightPt < dirtyRect.origin.y || y > NSMaxY(dirtyRect))
            continue;

        PLProcessInfo *p = self.rows[i];
        NSRect rRect = NSMakeRect(0, y, w, kPLRowHeightPt);
        if (p.pid == self.selectedPID && self.selectedPID > 0) {
            [t.rowSelectedBg setFill];
            NSRectFill(rRect);
            [t.accent setFill];
            NSRectFill(NSMakeRect(0, y + 3.0, 3.0, kPLRowHeightPt - 6.0));
        } else if ((i % 2) == 1) {
            [t.rowAltBg setFill];
            NSRectFill(rRect);
        }

        NSString *pidStr = [NSString stringWithFormat:@"%d", (int)p.pid];
        PLDrawSingleLineTruncated(pidStr, NSMakeRect(cols.pidX, y, cols.pidW, kPLRowHeightPt),
                                  monoAttrs, NSTextAlignmentLeft);
        PLDrawSingleLineTruncated(p.name ?: @"",
                                  NSMakeRect(cols.nameX, y, cols.nameW, kPLRowHeightPt), nameAttrs,
                                  NSTextAlignmentLeft);
        PLDrawSingleLineTruncated(p.state ?: @"",
                                  NSMakeRect(cols.stateX, y, cols.stateW, kPLRowHeightPt), secAttrs,
                                  NSTextAlignmentLeft);
        NSString *cpuStr = [NSString stringWithFormat:@"%.1f%%", p.cpuPercent];
        PLDrawSingleLineTruncated(cpuStr, NSMakeRect(cols.cpuX, y, cols.cpuW, kPLRowHeightPt),
                                  monoAttrs, NSTextAlignmentRight);
        NSString *memStr = [PLMetricsCollector formatBytes:p.rssBytes];
        PLDrawSingleLineTruncated(memStr, NSMakeRect(cols.memX, y, cols.memW, kPLRowHeightPt),
                                  monoAttrs, NSTextAlignmentRight);
    }
}

- (void)mouseDown:(NSEvent *)event {
    NSPoint pt = [self convertPoint:[event locationInWindow] fromView:nil];
    if (pt.y < 0.0)
        return;
    NSUInteger idx = (NSUInteger)(pt.y / kPLRowHeightPt);
    if (idx < self.rows.count) {
        self.selectedPID = self.rows[idx].pid;
        [self setNeedsDisplay:YES];
        id tgt = self.target;
        SEL act = self.selectionAction;
        if (tgt && act) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
            [tgt performSelector:act withObject:self];
#pragma clang diagnostic pop
        }
    }
}

@end

/* ---- Main App Controller ---- */

@interface PLAppController : NSObject <NSApplicationDelegate, NSWindowDelegate> {
    int _harmonyNotifyToken;
    atomic_bool _themeRefreshPending;
    pl_idle_state_t _idleState;
    pl_overview_visual_key_t _lastOverviewKey;
    NSString *_lastSubtitle;
    BOOL _inResizeSync;
}
@property (nonatomic, strong) PLMetricsCollector *collector;
@property (nonatomic, strong) PLSystemSnapshot *latestSnapshot;
@property (nonatomic, strong) NSMutableArray<NSNumber *> *cpuHistory;
@property (nonatomic, strong) PLTheme *theme;
@property (nonatomic, strong) NSTimer *refreshTimer;

@property (nonatomic, strong) NSWindow *window;
@property (nonatomic, strong) PLSolidView *headerView;
@property (nonatomic, strong) NSTextField *titleLabel;
@property (nonatomic, strong) NSTextField *subtitleLabel;
@property (nonatomic, strong) NSSegmentedControl *tabControl;
@property (nonatomic, strong) NSButton *refreshButton;

@property (nonatomic, strong) PLOverviewView *overviewView;
@property (nonatomic, strong) PLSolidView *processesContainer;
@property (nonatomic, strong) NSSearchField *searchField;
@property (nonatomic, strong) NSSegmentedControl *sortControl;
@property (nonatomic, strong) NSButton *endProcessButton;
@property (nonatomic, strong) NSTextField *statusLabel;
@property (nonatomic, strong) PLTableHeaderView *tableHeaderView;
@property (nonatomic, strong) NSScrollView *processScrollView;
@property (nonatomic, strong) PLProcessListView *processListView;

@property (nonatomic, assign) NSInteger activeTab;
@property (nonatomic, assign) PLSortColumn sortColumn;
@property (nonatomic, copy) NSString *searchQuery;
@property (nonatomic, assign) NSUInteger themeFlushCount;
@end

@implementation PLAppController

- (instancetype)init {
    self = [super init];
    if (self) {
        _harmonyNotifyToken = -1;
        atomic_init(&_themeRefreshPending, false);
        pl_idle_state_init(&_idleState);
        pl_overview_visual_key_init(&_lastOverviewKey);
        _lastSubtitle = nil;
        _inResizeSync = NO;
        _collector = [[PLMetricsCollector alloc] init];
        _cpuHistory = [NSMutableArray arrayWithCapacity:kPLHistoryCapacity];
        _theme = [PLTheme themeForDark:[PLTheme systemIsDarkMode]];
        _activeTab = 0;
        _sortColumn = PLSortByCPU;
        _searchQuery = @"";
    }
    return self;
}

- (void)dealloc {
    if (_harmonyNotifyToken != -1) {
        notify_cancel(_harmonyNotifyToken);
        _harmonyNotifyToken = -1;
    }
    [_refreshTimer invalidate];
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    [[NSDistributedNotificationCenter defaultCenter] removeObserver:self];
}

- (void)_buildMainMenu {
    NSMenu *mainMenu = [[NSMenu alloc] initWithTitle:@"MainMenu"];
    NSMenuItem *appItem = [[NSMenuItem alloc] initWithTitle:@"Pulse" action:NULL keyEquivalent:@""];
    NSMenu *appMenu = [[NSMenu alloc] initWithTitle:@"Pulse"];
    [appMenu addItemWithTitle:@"Overview" action:@selector(showOverviewTab:) keyEquivalent:@"1"];
    [appMenu addItemWithTitle:@"Processes" action:@selector(showProcessesTab:) keyEquivalent:@"2"];
    [appMenu addItemWithTitle:@"Refresh Now" action:@selector(refreshNow:) keyEquivalent:@"r"];
    [appMenu addItem:[NSMenuItem separatorItem]];
    [appMenu addItemWithTitle:@"Quit Pulse" action:@selector(terminate:) keyEquivalent:@"q"];
    [appItem setSubmenu:appMenu];
    [mainMenu addItem:appItem];
    [NSApp setMainMenu:mainMenu];
}

- (NSTextField *)_makeLabel:(NSString *)text font:(NSFont *)font color:(NSColor *)color {
    NSTextField *tf = [[NSTextField alloc] initWithFrame:NSZeroRect];
    [tf setStringValue:(text ?: @"")];
    [tf setFont:font];
    [tf setTextColor:color];
    [tf setBezeled:NO];
    [tf setDrawsBackground:NO];
    [tf setEditable:NO];
    [tf setSelectable:NO];
    return tf;
}

- (void)_buildWindow {
    NSRect frame = NSMakeRect(100, 90, 880, 600);
    NSUInteger style = NSTitledWindowMask | NSClosableWindowMask | NSMiniaturizableWindowMask |
                       NSResizableWindowMask;
    self.window = [[NSWindow alloc] initWithContentRect:frame
                                              styleMask:style
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
    [self.window setTitle:@"Pulse — System Monitor"];
    [self.window setMinSize:NSMakeSize(720, 500)];
    [self.window setReleasedWhenClosed:NO];
    [self.window setDelegate:self];

    NSView *content = [self.window contentView];
    [content setAutoresizesSubviews:NO];
    NSRect cb = [content bounds];

    /* Top Header Bar (58pt) */
    CGFloat headerH = 58.0;
    self.headerView = [[PLSolidView alloc]
        initWithFrame:NSMakeRect(0, cb.size.height - headerH, cb.size.width, headerH)];
    [self.headerView setAutoresizesSubviews:NO];
    [self.headerView setAutoresizingMask:NSViewNotSizable];

    self.titleLabel = [self _makeLabel:@"Pulse"
                                  font:[NSFont systemFontOfSize:HM_FONT_TITLE2_PT
                                                         weight:NSFontWeightBold]
                                 color:self.theme.primaryText];
    [self.titleLabel setFrame:NSMakeRect(HM_SPACING_LG_PT, 26.0, 220.0, 24.0)];
    [self.titleLabel setAutoresizingMask:NSViewNotSizable];
    [self.headerView addSubview:self.titleLabel];

    self.subtitleLabel = [self _makeLabel:@"Live System Monitor"
                                     font:[NSFont systemFontOfSize:HM_FONT_CAPTION_PT]
                                    color:self.theme.secondaryText];
    [self.subtitleLabel setFrame:NSMakeRect(HM_SPACING_LG_PT, 8.0, 320.0, 16.0)];
    [self.subtitleLabel setAutoresizingMask:NSViewNotSizable];
    [self.headerView addSubview:self.subtitleLabel];

    self.tabControl = [[NSSegmentedControl alloc]
        initWithFrame:NSMakeRect(floor((cb.size.width - 220.0) * 0.5), 15.0, 220.0, 28.0)];
    [self.tabControl setSegmentCount:2];
    [self.tabControl setLabel:@"Overview" forSegment:0];
    [self.tabControl setLabel:@"Processes" forSegment:1];
    [self.tabControl setWidth:106.0 forSegment:0];
    [self.tabControl setWidth:106.0 forSegment:1];
    [self.tabControl setSelectedSegment:0];
    [self.tabControl setTarget:self];
    [self.tabControl setAction:@selector(tabSelectionChanged:)];
    [self.tabControl setAutoresizingMask:NSViewNotSizable];
    [self.headerView addSubview:self.tabControl];

    self.refreshButton =
        [[NSButton alloc] initWithFrame:NSMakeRect(cb.size.width - 96.0, 15.0, 80.0, 28.0)];
    [self.refreshButton setTitle:@"Refresh"];
    [self.refreshButton setBezelStyle:NSBezelStyleRounded];
    [self.refreshButton setTarget:self];
    [self.refreshButton setAction:@selector(refreshNow:)];
    [self.refreshButton setAutoresizingMask:NSViewNotSizable];
    [self.headerView addSubview:self.refreshButton];

    [content addSubview:self.headerView];

    /* Overview View (attached as initial active tab; inactive tab stays detached) */
    NSRect bodyRect = NSMakeRect(0, 0, cb.size.width, cb.size.height - headerH);
    self.overviewView = [[PLOverviewView alloc] initWithFrame:bodyRect];
    self.overviewView.theme = self.theme;
    [self.overviewView setAutoresizingMask:NSViewNotSizable];
    [content addSubview:self.overviewView];

    /* Processes Container (detached until Processes tab is selected) */
    self.processesContainer = [[PLSolidView alloc] initWithFrame:bodyRect];
    [self.processesContainer setAutoresizesSubviews:NO];
    [self.processesContainer setAutoresizingMask:NSViewNotSizable];

    CGFloat barY = bodyRect.size.height - 44.0;
    self.searchField =
        [[NSSearchField alloc] initWithFrame:NSMakeRect(HM_SPACING_LG_PT, barY, 240.0, 28.0)];
    [[self.searchField cell] setPlaceholderString:@"Filter by name or PID"];
    [self.searchField setTarget:self];
    [self.searchField setAction:@selector(searchChanged:)];
    [self.searchField setAutoresizingMask:NSViewNotSizable];
    [self.processesContainer addSubview:self.searchField];
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(searchTextDidChange:)
                                                 name:NSControlTextDidChangeNotification
                                               object:self.searchField];

    self.sortControl =
        [[NSSegmentedControl alloc] initWithFrame:NSMakeRect(268.0, barY, 224.0, 28.0)];
    [self.sortControl setSegmentCount:4];
    [self.sortControl setLabel:@"CPU" forSegment:0];
    [self.sortControl setLabel:@"Mem" forSegment:1];
    [self.sortControl setLabel:@"PID" forSegment:2];
    [self.sortControl setLabel:@"Name" forSegment:3];
    [self.sortControl setWidth:54.0 forSegment:0];
    [self.sortControl setWidth:54.0 forSegment:1];
    [self.sortControl setWidth:52.0 forSegment:2];
    [self.sortControl setWidth:58.0 forSegment:3];
    [self.sortControl setSelectedSegment:0];
    [self.sortControl setTarget:self];
    [self.sortControl setAction:@selector(sortChanged:)];
    [self.sortControl setAutoresizingMask:NSViewNotSizable];
    [self.processesContainer addSubview:self.sortControl];

    self.endProcessButton =
        [[NSButton alloc] initWithFrame:NSMakeRect(bodyRect.size.width - 132.0, barY, 116.0, 28.0)];
    [self.endProcessButton setTitle:@"End Process"];
    [self.endProcessButton setBezelStyle:NSBezelStyleRounded];
    [self.endProcessButton setEnabled:NO];
    [self.endProcessButton setTarget:self];
    [self.endProcessButton setAction:@selector(endSelectedProcess:)];
    [self.endProcessButton setAutoresizingMask:NSViewNotSizable];
    [self.processesContainer addSubview:self.endProcessButton];

    self.statusLabel = [self _makeLabel:@""
                                   font:[NSFont systemFontOfSize:HM_FONT_CAPTION_PT]
                                  color:self.theme.secondaryText];
    [self.statusLabel
        setFrame:NSMakeRect(502.0, barY + 6.0, MAX(100.0, bodyRect.size.width - 644.0), 16.0)];
    [self.statusLabel setAutoresizingMask:NSViewNotSizable];
    [self.processesContainer addSubview:self.statusLabel];

    /* Column Header Strip */
    CGFloat colH = 26.0;
    CGFloat colY = barY - colH - 8.0;
    self.tableHeaderView = [[PLTableHeaderView alloc]
        initWithFrame:NSMakeRect(HM_SPACING_LG_PT, colY,
                                 bodyRect.size.width - HM_SPACING_LG_PT * 2.0, colH)];
    self.tableHeaderView.theme = self.theme;
    [self.tableHeaderView setAutoresizingMask:NSViewNotSizable];
    [self.processesContainer addSubview:self.tableHeaderView];

    /* Scrollable Process List */
    self.processScrollView =
        [[NSScrollView alloc] initWithFrame:NSMakeRect(HM_SPACING_LG_PT, HM_SPACING_LG_PT,
                                                       bodyRect.size.width - HM_SPACING_LG_PT * 2.0,
                                                       MAX(100.0, colY - HM_SPACING_LG_PT))];
    [self.processScrollView setHasVerticalScroller:YES];
    [self.processScrollView setHasHorizontalScroller:NO];
    [self.processScrollView setAutohidesScrollers:YES];
    [self.processScrollView setBorderType:NSNoBorder];
    [self.processScrollView setDrawsBackground:YES];
    [self.processScrollView setAutoresizingMask:NSViewNotSizable];

    self.processListView = [[PLProcessListView alloc]
        initWithFrame:NSMakeRect(0, 0, self.processScrollView.bounds.size.width, 200.0)];
    self.processListView.theme = self.theme;
    self.processListView.target = self;
    self.processListView.selectionAction = @selector(processRowSelected:);
    [self.processListView setAutoresizingMask:NSViewNotSizable];
    [self.processScrollView setDocumentView:self.processListView];
    [self.processesContainer addSubview:self.processScrollView];

    [self _layoutSubviews];
    [self _applyThemeNow];
}

- (void)_populateTableHeaderLabelsForWidth:(CGFloat)colWidth {
    self.tableHeaderView.theme = self.theme;
    self.tableHeaderView.columnWidth = colWidth;
    [self.tableHeaderView setNeedsDisplay:YES];
}

- (void)_layoutSubviews {
    if (!self.window)
        return;
    NSView *content = [self.window contentView];
    if (!content)
        return;
    NSRect cb = [content bounds];
    CGFloat headerH = 58.0;
    CGFloat bw = cb.size.width;
    CGFloat bh = MAX(120.0, cb.size.height - headerH);

    /* Header bar */
    [self.headerView setFrame:NSMakeRect(0, bh, bw, headerH)];
    CGFloat refreshW = 88.0;
    CGFloat refreshX = MAX(HM_SPACING_LG_PT, bw - HM_SPACING_LG_PT - refreshW);
    [self.refreshButton setFrame:NSMakeRect(refreshX, 15.0, refreshW, 28.0)];

    CGFloat tabW = 220.0;
    CGFloat tabX = floor((bw - tabW) * 0.5);
    if (tabX + tabW + 12.0 > refreshX) {
        tabX = MAX(180.0, refreshX - 12.0 - tabW);
    }
    [self.tabControl setFrame:NSMakeRect(tabX, 15.0, tabW, 28.0)];

    CGFloat leftAvail = MAX(120.0, tabX - HM_SPACING_LG_PT - 12.0);
    [self.titleLabel setFrame:NSMakeRect(HM_SPACING_LG_PT, 26.0, MIN(220.0, leftAvail), 24.0)];
    [self.subtitleLabel setFrame:NSMakeRect(HM_SPACING_LG_PT, 8.0, leftAvail, 16.0)];

    /* Body containers */
    NSRect bodyRect = NSMakeRect(0, 0, bw, bh);
    [self.overviewView setFrame:bodyRect];
    [self.processesContainer setFrame:bodyRect];

    /* Processes toolbar */
    CGFloat barY = bh - 44.0;
    CGFloat endW = 124.0;
    CGFloat endX = MAX(HM_SPACING_LG_PT, bw - HM_SPACING_LG_PT - endW);
    [self.endProcessButton setFrame:NSMakeRect(endX, barY, endW, 28.0)];

    CGFloat searchW = MIN(230.0, MAX(150.0, bw - 500.0));
    [self.searchField setFrame:NSMakeRect(HM_SPACING_LG_PT, barY, searchW, 28.0)];

    CGFloat sortX = HM_SPACING_LG_PT + searchW + 12.0;
    CGFloat sortW = 224.0;
    [self.sortControl setFrame:NSMakeRect(sortX, barY, sortW, 28.0)];

    CGFloat statusX = sortX + sortW + 12.0;
    CGFloat statusW = MAX(0.0, endX - 12.0 - statusX);
    [self.statusLabel setFrame:NSMakeRect(statusX, barY + 6.0, statusW, 16.0)];
    [self.statusLabel setHidden:(statusW < 40.0)];

    /* Column header + scroll view */
    CGFloat colH = 26.0;
    CGFloat colY = barY - colH - 8.0;
    CGFloat listW = MAX(320.0, bw - HM_SPACING_LG_PT * 2.0);
    CGFloat scrollH = MAX(100.0, colY - HM_SPACING_LG_PT);
    [self.tableHeaderView setFrame:NSMakeRect(HM_SPACING_LG_PT, colY, listW, colH)];
    [self.processScrollView
        setFrame:NSMakeRect(HM_SPACING_LG_PT, HM_SPACING_LG_PT, listW, scrollH)];

    [self.processScrollView tile];
    NSClipView *clip = [self.processScrollView contentView];
    if (clip) {
        NSRect cf = [clip frame];
        if (cf.size.width < 1.0 || cf.size.height < 1.0) {
            cf = NSMakeRect(0, 0, listW, scrollH);
            [clip setFrame:cf];
        }
        NSRect cbClip = [clip bounds];
        if (fabs(cbClip.size.width - cf.size.width) > 0.5 ||
            fabs(cbClip.size.height - cf.size.height) > 0.5) {
            [clip setBoundsSize:cf.size];
        }
    }

    NSRect clipBounds = clip ? [clip bounds] : NSZeroRect;
    CGFloat docW = (clipBounds.size.width >= 1.0) ? clipBounds.size.width : listW;
    docW = MAX(320.0, docW);
    CGFloat clipH = (clipBounds.size.height >= 1.0) ? clipBounds.size.height : scrollH;
    CGFloat docH = MAX(clipH, (CGFloat)self.processListView.rows.count * kPLRowHeightPt);
    [self.processListView setFrame:NSMakeRect(0, 0, docW, docH)];
    [self.processScrollView tile];

    if (clip) {
        NSRect cf = [clip frame];
        NSRect cbClip = [clip bounds];
        if (fabs(cbClip.size.width - cf.size.width) > 0.5 ||
            fabs(cbClip.size.height - cf.size.height) > 0.5) {
            [clip setBoundsSize:cf.size];
        }
        clipBounds = [clip bounds];
        if (clipBounds.size.width >= 320.0 && fabs(clipBounds.size.width - docW) > 0.5) {
            docW = clipBounds.size.width;
            clipH = (clipBounds.size.height >= 1.0) ? clipBounds.size.height : scrollH;
            docH = MAX(clipH, (CGFloat)self.processListView.rows.count * kPLRowHeightPt);
            [self.processListView setFrame:NSMakeRect(0, 0, docW, docH)];
        }
        NSPoint curOrigin = [clip bounds].origin;
        CGFloat maxScrollY = MAX(0.0, docH - [clip bounds].size.height);
        CGFloat clampedY = MIN(MAX(0.0, curOrigin.y), maxScrollY);
        if (fabs(curOrigin.x) > 0.5 || fabs(curOrigin.y - clampedY) > 0.5) {
            [clip scrollToPoint:NSMakePoint(0.0, clampedY)];
        }
        [self.processScrollView reflectScrolledClipView:clip];
    }
    [self _populateTableHeaderLabelsForWidth:docW];
}

- (void)_presentWindowImmediately {
    if (!self.window)
        return;
    if (self.theme.appearance) {
        [NSAppearance setCurrentAppearance:self.theme.appearance];
    }
    NSView *content = [self.window contentView];
    NSView *bgView = [content superview];
    if (bgView) {
        [bgView setNeedsDisplay:YES];
    }
    [content setNeedsDisplay:YES];
    [self.headerView setNeedsDisplay:YES];
    [self.titleLabel setNeedsDisplay:YES];
    [self.subtitleLabel setNeedsDisplay:YES];
    [self.tabControl setNeedsDisplay:YES];
    [self.refreshButton setNeedsDisplay:YES];
    [self.overviewView setNeedsDisplay:YES];
    [self.processesContainer setNeedsDisplay:YES];
    [self.searchField setNeedsDisplay:YES];
    [self.sortControl setNeedsDisplay:YES];
    [self.endProcessButton setNeedsDisplay:YES];
    [self.statusLabel setNeedsDisplay:YES];
    [self.tableHeaderView setNeedsDisplay:YES];
    [self.processScrollView setNeedsDisplay:YES];
    NSClipView *clip = [self.processScrollView contentView];
    if (clip) {
        [clip setNeedsDisplay:YES];
    }
    [self.processListView setNeedsDisplay:YES];
    if ([self.window isVisible]) {
        [self.window disableFlushWindow];
        [self.window display];
        [self.window enableFlushWindow];
        [self.window flushWindow];
        [self.window setViewsNeedDisplay:NO];
    }
    self.themeFlushCount++;
}

- (void)_applyThemeNow {
    PLTheme *t = self.theme;
    if (t.appearance) {
        [NSAppearance setCurrentAppearance:t.appearance];
        if (NSApp) {
            [NSApp setAppearance:t.appearance];
        }
        [self.window setAppearance:t.appearance];
        [self.headerView setAppearance:t.appearance];
        [self.overviewView setAppearance:t.appearance];
        [self.processesContainer setAppearance:t.appearance];
        [self.tableHeaderView setAppearance:t.appearance];
        [self.processScrollView setAppearance:t.appearance];
        [self.processListView setAppearance:t.appearance];
    }
    [self.window setBackgroundColor:t.windowBg];
    self.headerView.fillColor = t.headerBg;
    self.headerView.bottomBorderColor = t.cardBorder;
    [self.titleLabel setTextColor:t.primaryText];
    [self.subtitleLabel setTextColor:t.secondaryText];
    [self.statusLabel setTextColor:t.secondaryText];

    self.overviewView.theme = t;
    self.processesContainer.fillColor = t.windowBg;
    self.tableHeaderView.theme = t;
    self.tableHeaderView.fillColor = t.headerBg;
    self.tableHeaderView.bottomBorderColor = t.cardBorder;
    [self _layoutSubviews];

    [self.processScrollView setBackgroundColor:t.cardBg];
    NSClipView *clip = [self.processScrollView contentView];
    if ([clip isKindOfClass:[NSClipView class]]) {
        [clip setDrawsBackground:YES];
        [clip setBackgroundColor:t.cardBg];
    }
    self.processListView.theme = t;
    _lastOverviewKey.valid = false;
    [self _presentWindowImmediately];
}

- (void)_refreshThemeFromSystemForce:(BOOL)force {
    @autoreleasepool {
        BOOL dark = [PLTheme systemIsDarkModeForceRefresh:force];
        if (dark != self.theme.dark) {
            self.theme = [PLTheme themeForDark:dark];
            [self _applyThemeNow];
        }
    }
}

- (void)_refreshThemeFromSystem {
    [self _refreshThemeFromSystemForce:NO];
}

- (void)_onDistributedThemeChanged:(NSNotification *)note {
    (void)note;
    if ([NSThread isMainThread]) {
        atomic_store(&_themeRefreshPending, false);
        [self _refreshThemeFromSystemForce:YES];
        return;
    }
    if (atomic_exchange(&_themeRefreshPending, true)) {
        return;
    }
    __weak PLAppController *weakSelf = self;
    dispatch_async(dispatch_get_main_queue(), ^{
        PLAppController *strongSelf = weakSelf;
        if (!strongSelf)
            return;
        atomic_store(&strongSelf->_themeRefreshPending, false);
        [strongSelf _refreshThemeFromSystemForce:YES];
    });
}

- (NSArray<PLProcessInfo *> *)_filteredAndSortedProcesses {
    NSArray<PLProcessInfo *> *all = self.latestSnapshot.processes ?: @[];
    NSString *q = [[self.searchQuery ?: @""
        stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]]
        lowercaseString];

    NSMutableArray<PLProcessInfo *> *filtered = [NSMutableArray arrayWithCapacity:all.count];
    for (PLProcessInfo *p in all) {
        if (q.length == 0) {
            [filtered addObject:p];
        } else {
            NSString *pidStr = [NSString stringWithFormat:@"%d", (int)p.pid];
            if ([[p.name lowercaseString] containsString:q] || [pidStr containsString:q]) {
                [filtered addObject:p];
            }
        }
    }

    PLSortColumn col = self.sortColumn;
    [filtered sortUsingComparator:^NSComparisonResult(PLProcessInfo *a, PLProcessInfo *b) {
        switch (col) {
        case PLSortByCPU:
            if (a.cpuPercent != b.cpuPercent)
                return (a.cpuPercent > b.cpuPercent) ? NSOrderedAscending : NSOrderedDescending;
            return (a.rssBytes > b.rssBytes) ? NSOrderedAscending : NSOrderedDescending;
        case PLSortByMemory:
            if (a.rssBytes != b.rssBytes)
                return (a.rssBytes > b.rssBytes) ? NSOrderedAscending : NSOrderedDescending;
            return (a.pid < b.pid) ? NSOrderedAscending : NSOrderedDescending;
        case PLSortByPID:
            return (a.pid < b.pid) ? NSOrderedAscending : NSOrderedDescending;
        case PLSortByName:
            return [a.name localizedCaseInsensitiveCompare:b.name];
        }
    }];
    return filtered;
}

- (void)_reloadProcessList {
    NSArray<PLProcessInfo *> *rows = [self _filteredAndSortedProcesses];
    self.processListView.rows = rows;

    NSClipView *clip = [self.processScrollView contentView];
    NSRect clipBounds = clip ? [clip bounds] : NSZeroRect;
    NSRect curDoc = [self.processListView frame];
    CGFloat docW =
        (clipBounds.size.width >= 320.0) ? clipBounds.size.width : MAX(320.0, curDoc.size.width);
    CGFloat clipH =
        (clipBounds.size.height >= 1.0) ? clipBounds.size.height : MAX(100.0, curDoc.size.height);
    CGFloat docH = MAX(clipH, (CGFloat)rows.count * kPLRowHeightPt);
    if (fabs(curDoc.size.width - docW) > 0.5 || fabs(curDoc.size.height - docH) > 0.5) {
        [self.processListView setFrame:NSMakeRect(0, 0, docW, docH)];
        [self.processScrollView tile];
        if (clip) {
            NSRect cf = [clip frame];
            NSRect cbClip = [clip bounds];
            if (fabs(cbClip.size.width - cf.size.width) > 0.5 ||
                fabs(cbClip.size.height - cf.size.height) > 0.5) {
                [clip setBoundsSize:cf.size];
            }
            clipBounds = [clip bounds];
            if (clipBounds.size.width >= 320.0 && fabs(clipBounds.size.width - docW) > 0.5) {
                docW = clipBounds.size.width;
                clipH = (clipBounds.size.height >= 1.0) ? clipBounds.size.height : clipH;
                docH = MAX(clipH, (CGFloat)rows.count * kPLRowHeightPt);
                [self.processListView setFrame:NSMakeRect(0, 0, docW, docH)];
            }
            [self.processScrollView reflectScrolledClipView:clip];
        }
        [self _populateTableHeaderLabelsForWidth:docW];
    }
    [self.processListView setNeedsDisplay:YES];

    pid_t sel = self.processListView.selectedPID;
    BOOL canEnd = (sel > 1 && sel != getpid());
    [self.endProcessButton setEnabled:canEnd];
}

typedef int (*PLSLSGetWindowBoundsFn)(int cid, unsigned int wid, CGRect *bounds);
typedef CGFloat (*PLScreenHeightImp)(id, SEL);

- (BOOL)_syncWindowSizeFromSkyLightIfNeeded {
    if (_inResizeSync || !self.window || ![self.window isVisible] || [self.window isMiniaturized])
        return NO;
    SEL cidSel = NSSelectorFromString(@"_slsConnection");
    SEL widSel = NSSelectorFromString(@"_slsWindowID");
    if (![self.window respondsToSelector:cidSel] || ![self.window respondsToSelector:widSel])
        return NO;

    static PLSLSGetWindowBoundsFn sGetBounds = NULL;
    static BOOL sLookedUp = NO;
    if (!sLookedUp) {
        sLookedUp = YES;
        sGetBounds = (PLSLSGetWindowBoundsFn)dlsym(RTLD_DEFAULT, "SLSGetWindowBounds");
    }
    if (!sGetBounds)
        return NO;

    int cid = ((int (*)(id, SEL))[self.window methodForSelector:cidSel])(self.window, cidSel);
    unsigned int wid =
        ((unsigned int (*)(id, SEL))[self.window methodForSelector:widSel])(self.window, widSel);
    if (cid == 0 || wid == 0)
        return NO;

    CGRect slBounds = CGRectZero;
    if (sGetBounds(cid, wid, &slBounds) != 0)
        return NO;
    if (slBounds.size.width < 1.0 || slBounds.size.height < 1.0)
        return NO;

    double scale = (double)[self.window backingScaleFactor];
    if (scale < 1.0 || scale > 4.0)
        scale = 1.0;

    double newW = round((double)slBounds.size.width / scale);
    double newH = round((double)slBounds.size.height / scale);
    NSSize minSz = [self.window minSize];
    if (minSz.width > 0.0 && newW < minSz.width)
        newW = minSz.width;
    if (minSz.height > 0.0 && newH < minSz.height)
        newH = minSz.height;

    NSRect curFrame = [self.window frame];
    if (fabs(newW - (double)curFrame.size.width) < 1.0 &&
        fabs(newH - (double)curFrame.size.height) < 1.0) {
        return NO;
    }

    double physScreenH = 0.0;
    SEL shSel = NSSelectorFromString(@"_slsScreenHeight");
    if ([self.window respondsToSelector:shSel]) {
        PLScreenHeightImp imp = (PLScreenHeightImp)[self.window methodForSelector:shSel];
        physScreenH = (double)imp(self.window, shSel);
    }
    if (physScreenH <= 0.0) {
        NSScreen *scr = [self.window screen] ?: [NSScreen mainScreen];
        physScreenH = scr ? ((double)[scr frame].size.height * scale) : 800.0;
    }

    double logX = (double)slBounds.origin.x / scale;
    double logY = (physScreenH - (double)slBounds.origin.y) / scale - newH;
    NSRect newFrame = NSMakeRect((CGFloat)logX, (CGFloat)logY, (CGFloat)newW, (CGFloat)newH);
    _inResizeSync = YES;
    [self.window setFrame:newFrame display:NO];
    NSPoint postOrigin = [self.window frame].origin;
    if (fabs(postOrigin.x - newFrame.origin.x) > 0.5 ||
        fabs(postOrigin.y - newFrame.origin.y) > 0.5) {
        [self.window setFrameOrigin:newFrame.origin];
    }
    _inResizeSync = NO;
    return YES;
}

- (pl_overview_visual_key_t)_visualKeyForSnapshot:(PLSystemSnapshot *)snap {
    pl_overview_visual_key_t key;
    pl_overview_visual_key_init(&key);
    if (!snap)
        return key;
    NSUInteger procCount = (snap.processCount > 0) ? snap.processCount : snap.processes.count;
    key.valid = true;
    key.cpu_total_tenths = (int32_t)llround(snap.cpuTotalPercent * 10.0);
    key.cpu_user_tenths = (int32_t)llround(snap.cpuUserPercent * 10.0);
    key.cpu_sys_tenths = (int32_t)llround(snap.cpuSystemPercent * 10.0);
    key.mem_used_mb = snap.memUsedBytes / (1024ULL * 1024ULL);
    key.mem_active_mb = snap.memActiveBytes / (1024ULL * 1024ULL);
    key.mem_wired_mb = snap.memWiredBytes / (1024ULL * 1024ULL);
    key.mem_compressed_mb = snap.memCompressedBytes / (1024ULL * 1024ULL);
    key.disk_used_mb = snap.diskUsedBytes / (1024ULL * 1024ULL);
    key.uptime_minutes = snap.uptimeSeconds / 60ULL;
    key.process_count = (uint32_t)procCount;
    key.load1_hundredths = (int32_t)llround(snap.loadAvg1 * 100.0);
    return key;
}

- (void)_sampleAndUpdateUIForce:(BOOL)force {
    @autoreleasepool {
        BOOL hasWin = (self.window != nil);
        BOOL visible = hasWin && [self.window isVisible];
        BOOL mini = hasWin && [self.window isMiniaturized];
        if (!pl_idle_should_redraw_on_sample(&_idleState, hasWin, visible, mini, force)) {
            return;
        }
        if (pl_idle_should_sync_window_on_sample(force)) {
            [self _syncWindowSizeFromSkyLightIfNeeded];
        }
        if (pl_idle_should_poll_theme_on_sample(force)) {
            [self _refreshThemeFromSystem];
        }
        BOOL needProcs = pl_idle_should_collect_process_details((int)self.activeTab, force);
        PLSystemSnapshot *snap = [self.collector collectSnapshotWithProcessDetails:needProcs];
        self.latestSnapshot = snap;

        [self.cpuHistory addObject:@(snap.cpuTotalPercent)];
        while (self.cpuHistory.count > kPLHistoryCapacity) {
            [self.cpuHistory removeObjectAtIndex:0];
        }

        NSUInteger procCount = (snap.processCount > 0) ? snap.processCount : snap.processes.count;
        NSString *newSubtitle =
            [NSString stringWithFormat:@"Uptime: %@  ·  %u cores  ·  %lu processes",
                                       [PLMetricsCollector formatUptime:snap.uptimeSeconds],
                                       snap.cpuCoreCount, (unsigned long)procCount];
        if (force || !_lastSubtitle || ![newSubtitle isEqualToString:_lastSubtitle]) {
            _lastSubtitle = [newSubtitle copy];
            [self.subtitleLabel setStringValue:newSubtitle];
            [self.headerView setNeedsDisplayInRect:[self.subtitleLabel frame]];
        }

        if (self.activeTab == 0) {
            pl_overview_visual_key_t curKey = [self _visualKeyForSnapshot:snap];
            if (force || pl_overview_visual_needs_redraw(&_lastOverviewKey, &curKey)) {
                _lastOverviewKey = curKey;
                self.overviewView.snapshot = snap;
                self.overviewView.cpuHistory = self.cpuHistory;
                [self.overviewView setNeedsDisplay:YES];
            } else {
                _idleState.skipped_unchanged_redraws++;
            }
        } else {
            self.overviewView.snapshot = snap;
            self.overviewView.cpuHistory = self.cpuHistory;
            [self _reloadProcessList];
        }
    }
}

- (void)_sampleAndUpdateUI {
    [self _sampleAndUpdateUIForce:NO];
}

/* ---- Actions ---- */

- (void)_switchToTab:(NSInteger)idx {
    [self _syncWindowSizeFromSkyLightIfNeeded];
    self.activeTab = (idx == 1) ? 1 : 0;
    [self.tabControl setSelectedSegment:self.activeTab];
    NSView *content = [self.window contentView];
    if (self.activeTab == 0) {
        [self.processesContainer removeFromSuperview];
        if (content && [self.overviewView superview] != content) {
            [content addSubview:self.overviewView];
        }
        [self.overviewView setHidden:NO];
        _lastOverviewKey.valid = false;
    } else {
        [self.overviewView removeFromSuperview];
        if (content && [self.processesContainer superview] != content) {
            [content addSubview:self.processesContainer];
        }
        [self.processesContainer setHidden:NO];
        if (!self.latestSnapshot || self.latestSnapshot.processes.count == 0) {
            self.latestSnapshot = [self.collector collectSnapshotWithProcessDetails:YES];
        }
    }
    [self _layoutSubviews];
    if (self.activeTab == 1) {
        [self _reloadProcessList];
        NSClipView *clip = [self.processScrollView contentView];
        if (clip) {
            [clip scrollToPoint:NSZeroPoint];
            [self.processScrollView reflectScrolledClipView:clip];
        }
    }
    [self _presentWindowImmediately];
}

- (void)tabSelectionChanged:(NSSegmentedControl *)sender {
    [self _switchToTab:[sender selectedSegment]];
}

- (void)showOverviewTab:(id)sender {
    (void)sender;
    [self _switchToTab:0];
}

- (void)showProcessesTab:(id)sender {
    (void)sender;
    [self _switchToTab:1];
}

- (void)refreshNow:(id)sender {
    BOOL force = (sender == nil || sender != self.refreshTimer);
    [self _sampleAndUpdateUIForce:force];
}

- (void)searchChanged:(id)sender {
    (void)sender;
    self.searchQuery = [self.searchField stringValue] ?: @"";
    [self _reloadProcessList];
}

- (void)searchTextDidChange:(NSNotification *)note {
    (void)note;
    self.searchQuery = [self.searchField stringValue] ?: @"";
    [self _reloadProcessList];
}

- (void)sortChanged:(NSSegmentedControl *)sender {
    self.sortColumn = (PLSortColumn)[sender selectedSegment];
    [self _reloadProcessList];
}

- (void)processRowSelected:(id)sender {
    (void)sender;
    pid_t sel = self.processListView.selectedPID;
    BOOL canEnd = (sel > 1 && sel != getpid());
    [self.endProcessButton setEnabled:canEnd];
    if (sel > 0) {
        [self.statusLabel setStringValue:[NSString stringWithFormat:@"Selected PID %d", (int)sel]];
        [self.processesContainer setNeedsDisplayInRect:[self.statusLabel frame]];
    }
}

- (void)endSelectedProcess:(id)sender {
    (void)sender;
    pid_t pid = self.processListView.selectedPID;
    NSString *err = nil;
    if ([PLMetricsCollector terminateProcessWithPID:pid error:&err]) {
        [self.statusLabel
            setStringValue:[NSString stringWithFormat:@"Sent SIGTERM to PID %d", (int)pid]];
        self.processListView.selectedPID = 0;
        [self _sampleAndUpdateUIForce:YES];
    } else {
        [self.statusLabel setStringValue:(err ?: @"Unable to end process")];
    }
    [self.processesContainer setNeedsDisplayInRect:[self.statusLabel frame]];
}

/* ---- NSWindowDelegate & NSApplicationDelegate ---- */

- (void)windowDidResize:(NSNotification *)notification {
    (void)notification;
    [self _syncWindowSizeFromSkyLightIfNeeded];
    [self _layoutSubviews];
    [self _reloadProcessList];
    [self _presentWindowImmediately];
    if (getenv("PULSE_DEBUG_RESIZE") != NULL) {
        NSView *c = [self.window contentView];
        fprintf(stderr,
                "PULSE_RESIZE win=%.0fx%.0f content=%.0fx%.0f vis=%.0fx%.0f "
                "hdrVis=%.0fx%.0f tblVis=%.0fx%.0f svVis=%.0fx%.0f\n",
                [self.window frame].size.width, [self.window frame].size.height,
                [c frame].size.width, [c frame].size.height, [c visibleRect].size.width,
                [c visibleRect].size.height, [self.headerView visibleRect].size.width,
                [self.headerView visibleRect].size.height,
                [self.tableHeaderView visibleRect].size.width,
                [self.tableHeaderView visibleRect].size.height,
                [self.processScrollView visibleRect].size.width,
                [self.processScrollView visibleRect].size.height);
        fflush(stderr);
    }
}

- (void)windowDidMove:(NSNotification *)notification {
    (void)notification;
    [self _syncWindowSizeFromSkyLightIfNeeded];
}

- (void)windowDidEndLiveResize:(NSNotification *)notification {
    (void)notification;
    [self _syncWindowSizeFromSkyLightIfNeeded];
    [self _layoutSubviews];
    [self _reloadProcessList];
    [self _presentWindowImmediately];
}

- (void)windowDidBecomeKey:(NSNotification *)notification {
    (void)notification;
    [self _syncWindowSizeFromSkyLightIfNeeded];
    BOOL hasWin = (self.window != nil);
    BOOL visible = hasWin && [self.window isVisible];
    BOOL mini = hasWin && [self.window isMiniaturized];
    if (pl_idle_consume_deferred_on_reveal(&_idleState, hasWin, visible, mini)) {
        [self _sampleAndUpdateUIForce:YES];
    }
}

- (void)windowDidDeminiaturize:(NSNotification *)notification {
    (void)notification;
    [self _syncWindowSizeFromSkyLightIfNeeded];
    [self _sampleAndUpdateUIForce:YES];
}

- (void)applicationDidUnhide:(NSNotification *)notification {
    (void)notification;
    [self _syncWindowSizeFromSkyLightIfNeeded];
    [self _sampleAndUpdateUIForce:YES];
}

- (void)_registerThemeNotifications {
    [[NSDistributedNotificationCenter defaultCenter]
        addObserver:self
           selector:@selector(_onDistributedThemeChanged:)
               name:kPLAppleThemeChangedNotification
             object:nil];
    if (_harmonyNotifyToken == -1) {
        __weak PLAppController *weakSelf = self;
        notify_register_dispatch("org.edenos.harmony.themeChanged", &_harmonyNotifyToken,
                                 dispatch_get_main_queue(), ^(int token) {
                                     (void)token;
                                     [weakSelf _refreshThemeFromSystemForce:YES];
                                 });
    }
}

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;
    [self _buildMainMenu];
    [self _buildWindow];
    [self _registerThemeNotifications];

    /* Prime baseline CPU counters, then take initial sample. */
    [self.collector collectSnapshot];
    [self _sampleAndUpdateUIForce:YES];

    [self.window center];
    [NSApp activateIgnoringOtherApps:YES];
    [self.window makeKeyAndOrderFront:nil];
    [self.window makeMainWindow];
    [self _presentWindowImmediately];
    if (getenv("PULSE_START_MINIATURIZED") != NULL) {
        [self.window miniaturize:nil];
    }

    __weak PLAppController *weakLaunchSelf = self;
    dispatch_async(dispatch_get_main_queue(), ^{
        [weakLaunchSelf _refreshThemeFromSystem];
    });
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(300 * NSEC_PER_MSEC)),
                   dispatch_get_main_queue(), ^{
                       [weakLaunchSelf _sampleAndUpdateUI];
                   });

    self.refreshTimer = [NSTimer scheduledTimerWithTimeInterval:2.0
                                                         target:self
                                                       selector:@selector(refreshNow:)
                                                       userInfo:nil
                                                        repeats:YES];
}

- (pl_idle_state_t)_idleStateSnapshot {
    return _idleState;
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {
    (void)sender;
    return YES;
}

@end

/* ---- Deterministic Headless Self-Test ---- */

static BOOL PLViewInsideSuperview(NSView *v) {
    if (!v || ![v superview])
        return NO;
    NSRect f = [v frame];
    NSRect sb = [[v superview] bounds];
    return (f.size.width > 0.0 && f.size.height > 0.0 && NSMinX(f) >= -0.5 && NSMinY(f) >= -0.5 &&
            NSMaxX(f) <= sb.size.width + 0.5 && NSMaxY(f) <= sb.size.height + 0.5);
}

static BOOL PLVerifyProcessesLayout(PLAppController *ctrl) {
    if (!ctrl || !ctrl.processScrollView || !ctrl.processListView)
        return NO;
    if ([ctrl.processScrollView documentView] != ctrl.processListView)
        return NO;
    if (![ctrl.processListView isFlipped])
        return NO;
    NSClipView *clip = [ctrl.processScrollView contentView];
    CGFloat clipW = clip ? clip.bounds.size.width : 0.0;
    CGFloat docW = ctrl.processListView.frame.size.width;
    if (docW < 320.0 || docW + 0.5 < clipW)
        return NO;
    PLProcessColumns cols = PLComputeProcessColumns(docW);
    CGFloat scrollerW = 16.0;
    NSScroller *vs = [ctrl.processScrollView verticalScroller];
    if (vs && vs.frame.size.width > scrollerW)
        scrollerW = vs.frame.size.width;
    if (cols.memX + cols.memW > docW - scrollerW - HM_SPACING_SM_PT + 0.5)
        return NO;
    if (!PLViewInsideSuperview(ctrl.tableHeaderView))
        return NO;
    if (!PLViewInsideSuperview(ctrl.endProcessButton))
        return NO;
    if (!PLViewInsideSuperview(ctrl.refreshButton))
        return NO;
    if (!PLViewInsideSuperview(ctrl.processScrollView))
        return NO;
    return YES;
}

static double PLLinearChannel(double c) {
    return (c <= 0.03928) ? (c / 12.92) : pow((c + 0.055) / 1.055, 2.4);
}

static double PLRelativeLuminance(double r, double g, double b) {
    return 0.2126 * PLLinearChannel(r) + 0.7152 * PLLinearChannel(g) + 0.0722 * PLLinearChannel(b);
}

static double PLContrastRatioRGB(double r1, double g1, double b1, double r2, double g2, double b2) {
    double l1 = PLRelativeLuminance(r1, g1, b1);
    double l2 = PLRelativeLuminance(r2, g2, b2);
    if (l1 < l2) {
        double tmp = l1;
        l1 = l2;
        l2 = tmp;
    }
    return (l1 + 0.05) / (l2 + 0.05);
}

static BOOL PLVerifySelectedRowContrast(PLAppController *ctrl, double *outLightCR,
                                        double *outDarkCR) {
    if (!ctrl || !ctrl.processListView || ctrl.processListView.rows.count == 0)
        return NO;
    PLTheme *savedTheme = ctrl.theme;
    pid_t savedSel = ctrl.processListView.selectedPID;
    ctrl.processListView.selectedPID = ctrl.processListView.rows[0].pid;

    BOOL ok = YES;
    double lightMinCR = 0.0;
    double darkMinCR = 0.0;
    NSRect docF = [ctrl.processListView frame];
    NSInteger bmpW = (NSInteger)MIN(1200.0, MAX(320.0, floor(docF.size.width)));
    NSInteger bmpH = (NSInteger)MAX(64.0, kPLRowHeightPt * 2.0);
    PLProcessColumns cols = PLComputeProcessColumns((CGFloat)bmpW);

    for (int pass = 0; pass < 2; pass++) {
        PLTheme *t = [PLTheme themeForDark:(pass == 1)];
        ctrl.processListView.theme = t;
        BOOL opaqueSel = ([t.rowSelectedBg alphaComponent] >= 0.99);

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
        double minCR = 0.0;
        if (rep) {
            NSGraphicsContext *prevCtx = [NSGraphicsContext currentContext];
            NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
            if (ctx) {
                [NSGraphicsContext setCurrentContext:ctx];
                [ctrl.processListView drawRect:NSMakeRect(0, 0, (CGFloat)bmpW, (CGFloat)bmpH)];
                [ctx flushGraphics];
                [NSGraphicsContext setCurrentContext:prevCtx];

                const unsigned char *px = [rep bitmapData];
                if (px) {
                    NSInteger sx =
                        MIN(bmpW - 4, MAX(4, (NSInteger)floor(cols.nameX + cols.nameW - 4.0)));
                    NSInteger sy = (NSInteger)floor(kPLRowHeightPt * 0.5);
                    const unsigned char *bg = px + (sy * bmpW + sx) * 4;
                    double bgR = (double)bg[0] / 255.0;
                    double bgG = (double)bg[1] / 255.0;
                    double bgB = (double)bg[2] / 255.0;
                    /* If translucent fill was written via NSRectFill Copy, un-premultiply RGB
                       or fall back to raw color RGB to measure actual opaque-surface contrast. */
                    if (!opaqueSel) {
                        NSColor *rgb =
                            [t.rowSelectedBg colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
                        if (rgb) {
                            bgR = [rgb redComponent];
                            bgG = [rgb greenComponent];
                            bgB = [rgb blueComponent];
                        }
                    }
                    NSColor *pCol =
                        [t.primaryText colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
                    NSColor *sCol =
                        [t.secondaryText colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
                    double pCR = PLContrastRatioRGB(bgR, bgG, bgB, [pCol redComponent],
                                                    [pCol greenComponent], [pCol blueComponent]);
                    double sCR = PLContrastRatioRGB(bgR, bgG, bgB, [sCol redComponent],
                                                    [sCol greenComponent], [sCol blueComponent]);
                    minCR = MIN(pCR, sCR);
                }
            }
        }
        if (pass == 0)
            lightMinCR = minCR;
        else
            darkMinCR = minCR;
        if (!opaqueSel || minCR < 4.5)
            ok = NO;
    }

    ctrl.processListView.selectedPID = savedSel;
    ctrl.processListView.theme = savedTheme;
    if (outLightCR)
        *outLightCR = lightMinCR;
    if (outDarkCR)
        *outDarkCR = darkMinCR;
    return ok;
}

static BOOL PLVerifyNoResizeOcclusion(PLAppController *ctrl, CGFloat expectedWinW) {
    if (!PLVerifyProcessesLayout(ctrl))
        return NO;
    NSView *content = [ctrl.window contentView];
    if (!content)
        return NO;
    /* Inactive Overview tab must be detached so no hidden sibling can occlude Processes. */
    if ([ctrl.overviewView superview] != nil)
        return NO;
    if ([ctrl.processesContainer superview] != content)
        return NO;
    if ([content subviews].count != 2)
        return NO;

    NSRect cb = [content bounds];
    if (fabs(cb.size.width - expectedWinW) > 4.0)
        return NO;
    NSRect pcFrame = [ctrl.processesContainer frame];
    if (fabs(pcFrame.size.width - cb.size.width) > 1.0)
        return NO;

    CGFloat expectedListW = MAX(320.0, cb.size.width - HM_SPACING_LG_PT * 2.0);
    NSRect hdrFrame = [ctrl.tableHeaderView frame];
    NSRect svFrame = [ctrl.processScrollView frame];
    if (fabs(hdrFrame.size.width - expectedListW) > 1.0 ||
        fabs(svFrame.size.width - expectedListW) > 1.0)
        return NO;

    NSClipView *clip = [ctrl.processScrollView contentView];
    if (!clip)
        return NO;
    NSRect cf = [clip frame];
    NSRect clipB = [clip bounds];
    if (fabs(cf.size.width - clipB.size.width) > 1.0 ||
        fabs(cf.size.height - clipB.size.height) > 1.0)
        return NO;
    if (fabs(clipB.origin.x) > 0.5)
        return NO;
    NSRect docF = [ctrl.processListView frame];
    if (fabs(docF.size.width - clipB.size.width) > 1.0)
        return NO;
    if (ctrl.processListView.rows.count > 0 && docF.size.height + 0.5 < clipB.size.height)
        return NO;

    /* Offscreen repaint verification: draw processListView at resized bounds and confirm
       the pre-resize left/top region (rows 1..14, PID/Name columns) paints non-blank pixels. */
    NSInteger bmpW = (NSInteger)MIN(1200.0, MAX(320.0, floor(docF.size.width)));
    NSInteger bmpH = (NSInteger)MIN(420.0, MAX(120.0, floor(clipB.size.height)));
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
    if (!rep)
        return NO;
    NSGraphicsContext *prevCtx = [NSGraphicsContext currentContext];
    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    if (!ctx)
        return NO;
    [NSGraphicsContext setCurrentContext:ctx];
    [ctrl.processListView drawRect:NSMakeRect(0, 0, (CGFloat)bmpW, (CGFloat)bmpH)];
    [ctx flushGraphics];
    [NSGraphicsContext setCurrentContext:prevCtx];

    const unsigned char *px = [rep bitmapData];
    if (!px)
        return NO;
    /* Sample pixel variance in the left/top region (x in [10..340], y in [0..bmpH-1]). */
    unsigned char r0 = px[0], g0 = px[1], b0 = px[2];
    NSUInteger diffPixels = 0;
    NSInteger sampleMaxX = MIN(bmpW, 340);
    for (NSInteger y = 0; y < bmpH; y += 2) {
        const unsigned char *row = px + y * (bmpW * 4);
        for (NSInteger x = 10; x < sampleMaxX; x += 2) {
            const unsigned char *p = row + x * 4;
            int dr = (int)p[0] - (int)r0;
            int dg = (int)p[1] - (int)g0;
            int db = (int)p[2] - (int)b0;
            if (dr * dr + dg * dg + db * db > 200) {
                diffPixels++;
            }
        }
    }
    return (diffPixels >= 40);
}

static void PLBurnBriefCPU(void) {
    /* Deterministic ~45ms user-space work so self-PID delta CPU % is measurably > 0. */
    struct timeval t0, t1;
    gettimeofday(&t0, NULL);
    volatile uint64_t acc = 0;
    for (;;) {
        for (int i = 0; i < 200000; i++) {
            acc = (acc * 1103515245ULL + (uint64_t)i + 12345ULL);
        }
        gettimeofday(&t1, NULL);
        int64_t elapsedUs = ((int64_t)t1.tv_sec - (int64_t)t0.tv_sec) * 1000000LL +
                            ((int64_t)t1.tv_usec - (int64_t)t0.tv_usec);
        if (elapsedUs >= 45000LL) {
            break;
        }
    }
    (void)acc;
}

static BOOL PLVerifyLiveThemeSwitch(PLAppController *ctrl, uint32_t *outNotifyRc) {
    if (!ctrl || !ctrl.window)
        return NO;
    NSString *tmpPlist =
        [NSString stringWithFormat:@"/tmp/pulse-theme-selftest-%d.plist", (int)getpid()];
    NSFileManager *fm = [NSFileManager defaultManager];
    [fm removeItemAtPath:tmpPlist error:nil];

    /* Start in Light Mode with window unfocused; register Darwin themeChanged notification. */
    [@{} writeToFile:tmpPlist atomically:YES];
    [PLTheme setTestGlobalPrefsPath:tmpPlist];
    [ctrl _registerThemeNotifications];
    ctrl.theme = [PLTheme themeForDark:NO];
    [ctrl _applyThemeNow];
    NSUInteger flushBeforeDark = ctrl.themeFlushCount;

    /* Live Light -> Dark without focusing window. */
    [@{@"AppleInterfaceStyle" : @"Dark"} writeToFile:tmpPlist atomically:YES];
    uint32_t postDark = notify_post("org.edenos.harmony.themeChanged");
    if (outNotifyRc)
        *outNotifyRc = postDark;
    if (postDark != NOTIFY_STATUS_OK) {
        [ctrl _onDistributedThemeChanged:nil];
    }
    for (int i = 0; i < 20 && !ctrl.theme.dark; i++) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    }
    NSString *darkAppName = [[ctrl.window appearance] name] ?: @"";
    BOOL switchedToDark =
        (ctrl.theme.dark && ctrl.overviewView.theme.dark && ctrl.processListView.theme.dark &&
         ctrl.tableHeaderView.theme.dark && ctrl.themeFlushCount > flushBeforeDark &&
         [darkAppName rangeOfString:@"Dark" options:NSCaseInsensitiveSearch].location !=
             NSNotFound);

    /* Live Dark -> Light without focusing window. */
    NSUInteger flushBeforeLight = ctrl.themeFlushCount;
    [@{} writeToFile:tmpPlist atomically:YES];
    uint32_t postLight = notify_post("org.edenos.harmony.themeChanged");
    if (postLight != NOTIFY_STATUS_OK) {
        [ctrl _onDistributedThemeChanged:nil];
    }
    for (int i = 0; i < 20 && ctrl.theme.dark; i++) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    }
    BOOL switchedToLight =
        (!ctrl.theme.dark && !ctrl.overviewView.theme.dark && !ctrl.processListView.theme.dark &&
         !ctrl.tableHeaderView.theme.dark && ctrl.themeFlushCount > flushBeforeLight);

    [PLTheme setTestGlobalPrefsPath:nil];
    [fm removeItemAtPath:tmpPlist error:nil];
    return (switchedToDark && switchedToLight);
}

static int PLRunSelfTest(void) {
    @autoreleasepool {
        int fails = 0;
        PLMetricsCollector *collector = [[PLMetricsCollector alloc] init];
        (void)[collector collectSnapshot];
        PLBurnBriefCPU();
        PLSystemSnapshot *snap = [collector collectSnapshot];

        int cpuOk = (snap.cpuOK && snap.cpuCoreCount >= 1) ? 1 : 0;
        int memOk = (snap.memOK && snap.memTotalBytes > 0) ? 1 : 0;
        NSUInteger procCount = snap.processes.count;
        int diskOk = (snap.diskOK && snap.diskTotalBytes > 0) ? 1 : 0;
        int uptimeOk = snap.uptimeOK ? 1 : 0;

        pid_t selfPid = getpid();
        double selfCpu = 0.0;
        uint64_t selfRss = 0;
        NSUInteger nonZeroRssCount = 0;
        for (PLProcessInfo *p in snap.processes) {
            if (p.rssBytes > 0) {
                nonZeroRssCount++;
            }
            if (p.pid == selfPid) {
                selfCpu = p.cpuPercent;
                selfRss = p.rssBytes;
            }
        }
        int procMetricsOk = (selfCpu > 0.0 && selfRss > 0 && nonZeroRssCount >= 1) ? 1 : 0;

        PLTheme *light = [PLTheme themeForDark:NO];
        PLTheme *dark = [PLTheme themeForDark:YES];
        int themeOk = (light && dark && !light.dark && dark.dark && light.accent && dark.accent &&
                       hm_clamp_scale(2.0) == 2.0 && hm_pixel_align(12.3, 2.0) == 12.5)
                          ? 1
                          : 0;

        (void)[NSApplication sharedApplication];
        PLAppController *ctrl = [[PLAppController alloc] init];
        [ctrl _buildWindow];
        ctrl.latestSnapshot = snap;
        [ctrl _switchToTab:1];
        BOOL layoutOk = PLVerifyProcessesLayout(ctrl);
        BOOL noOcclusionOk = PLVerifyNoResizeOcclusion(ctrl, 880.0);
        NSNotification *resizeNote =
            [NSNotification notificationWithName:NSWindowDidResizeNotification object:ctrl.window];
        if (layoutOk) {
            [ctrl.window setFrame:NSMakeRect(100, 90, 720, 500) display:NO];
            [ctrl windowDidResize:resizeNote];
            layoutOk = PLVerifyProcessesLayout(ctrl);
            noOcclusionOk = noOcclusionOk && PLVerifyNoResizeOcclusion(ctrl, 720.0);
        }
        if (layoutOk) {
            [ctrl.window setFrame:NSMakeRect(100, 90, 1100, 700) display:NO];
            [ctrl windowDidResize:resizeNote];
            layoutOk = PLVerifyProcessesLayout(ctrl);
            noOcclusionOk = noOcclusionOk && PLVerifyNoResizeOcclusion(ctrl, 1100.0);
        }
        if (layoutOk) {
            [ctrl refreshNow:nil];
            noOcclusionOk = noOcclusionOk && PLVerifyNoResizeOcclusion(ctrl, 1100.0);
        }
        double lightSelCR = 0.0;
        double darkSelCR = 0.0;
        int selContrastOk = PLVerifySelectedRowContrast(ctrl, &lightSelCR, &darkSelCR) ? 1 : 0;
        uint32_t themeNotifyRc = 0;
        int liveThemeOk = PLVerifyLiveThemeSwitch(ctrl, &themeNotifyRc) ? 1 : 0;

        /* Verify hidden/miniaturized periodic ticks skip sampling/redraws and latch deferred. */
        [ctrl.window orderOut:nil];
        pl_idle_state_t preIdle = [ctrl _idleStateSnapshot];
        for (int i = 0; i < 6; i++) {
            [ctrl _sampleAndUpdateUI];
        }
        pl_idle_state_t postIdle = [ctrl _idleStateSnapshot];
        int hiddenMiniIdleOk =
            (postIdle.skipped_redraws == preIdle.skipped_redraws + 6 &&
             postIdle.performed_redraws == preIdle.performed_redraws && postIdle.deferred_refresh)
                ? 1
                : 0;

        [ctrl.window setDelegate:nil];
        [ctrl.window orderOut:nil];
        int procsLayoutOk = layoutOk ? 1 : 0;
        int resizeNoOcclusionOk = noOcclusionOk ? 1 : 0;

        printf("CHECK PULSE_CPU_OK: %d\n", cpuOk);
        printf("CHECK PULSE_MEM_OK: %d\n", memOk);
        printf("CHECK PULSE_PROCS_COUNT: %lu\n", (unsigned long)procCount);
        printf("CHECK PULSE_DISK_OK: %d\n", diskOk);
        printf("CHECK PULSE_UPTIME_OK: %d\n", uptimeOk);
        printf("CHECK PULSE_THEME_OK: %d\n", themeOk);
        printf("CHECK PULSE_PROCESSES_LAYOUT_OK: %d\n", procsLayoutOk);
        printf("CHECK PULSE_RESIZE_NO_OCCLUSION_OK: %d\n", resizeNoOcclusionOk);
        printf("CHECK PULSE_SELECTED_ROW_CONTRAST_OK: %d (light_cr=%.2f dark_cr=%.2f)\n",
               selContrastOk, lightSelCR, darkSelCR);
        printf("CHECK PULSE_LIVE_THEME_SWITCH_OK: %d (notify_rc=%u)\n", liveThemeOk, themeNotifyRc);
        printf("CHECK PULSE_HIDDEN_MINI_IDLE_OK: %d (skipped=%llu)\n", hiddenMiniIdleOk,
               (unsigned long long)(postIdle.skipped_redraws - preIdle.skipped_redraws));
        printf("CHECK PULSE_PROC_METRICS_OK: %d (self_cpu=%.1f%% self_rss=%llu nonzero_rss=%lu)\n",
               procMetricsOk, selfCpu, (unsigned long long)selfRss, (unsigned long)nonZeroRssCount);

        if (!cpuOk)
            fails++;
        if (!memOk)
            fails++;
        if (procCount < 5)
            fails++;
        if (!diskOk)
            fails++;
        if (!uptimeOk)
            fails++;
        if (!themeOk)
            fails++;
        if (!procsLayoutOk)
            fails++;
        if (!resizeNoOcclusionOk)
            fails++;
        if (!selContrastOk)
            fails++;
        if (!liveThemeOk)
            fails++;
        if (!hiddenMiniIdleOk)
            fails++;
        if (!procMetricsOk)
            fails++;

        printf("PULSE_SELF_TEST_RESULT=%s FAILS=%d\n", (fails == 0) ? "PASS" : "FAIL", fails);
        fflush(stdout);
        return (fails == 0) ? 0 : 1;
    }
}

int main(int argc, const char *argv[]) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--self-test") == 0) {
            return PLRunSelfTest();
        }
    }
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        PLAppController *controller = [[PLAppController alloc] init];
        [app setDelegate:controller];
        [app run];
    }
    return 0;
}
