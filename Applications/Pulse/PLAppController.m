/* SPDX-License-Identifier: MPL-2.0 */
#import "PLMetrics.h"
#import <Cocoa/Cocoa.h>
#import <CoreFoundation/CoreFoundation.h>
#import <eden/HarmonyMetrics.h>
#import <notify.h>
#import <stdatomic.h>
#include <stdio.h>
#include <string.h>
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
+ (BOOL)systemIsDarkMode;
+ (instancetype)themeForDark:(BOOL)dark;
@end

@implementation PLTheme

+ (BOOL)systemIsDarkMode {
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFPreferencesSynchronize(CFSTR("org.edenos.Harmony"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    SEL refSel = NSSelectorFromString(@"_refreshSystemAppearance");
    if ([NSAppearance respondsToSelector:refSel]) {
        ((void (*)(id, SEL))[(id)[NSAppearance class] methodForSelector:refSel])(
            [NSAppearance class], refSel);
    }
    CFPropertyListRef styleVal =
        CFPreferencesCopyValue(CFSTR("AppleInterfaceStyle"), kCFPreferencesAnyApplication,
                               kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    if (styleVal) {
        BOOL isDark = NO;
        if (CFGetTypeID(styleVal) == CFStringGetTypeID()) {
            isDark = (CFStringCompare((CFStringRef)styleVal, CFSTR("Dark"),
                                      kCFCompareCaseInsensitive) == kCFCompareEqualTo);
        }
        CFRelease(styleVal);
        return isDark;
    }
    return NO;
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
        t.rowSelectedBg = PLColorHex(HM_COLOR_JADE_HEX, 0.28);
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
        t.rowSelectedBg = PLColorHex(HM_COLOR_EMERALD_HEX, 0.16);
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
    NSUInteger procCount = s ? s.processes.count : 0;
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

/* ---- Custom Process List Rows View (crisp Light/Dark rendering + hit-testing) ---- */

@interface PLProcessListView : NSView
@property (nonatomic, strong) PLTheme *theme;
@property (nonatomic, copy) NSArray<PLProcessInfo *> *rows;
@property (nonatomic, assign) pid_t selectedPID;
@property (nonatomic, weak) id target;
@property (nonatomic, assign) SEL selectionAction;
@end

@implementation PLProcessListView

- (BOOL)isOpaque {
    return YES;
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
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
    for (NSUInteger i = 0; i < count; i++) {
        CGFloat y = b.size.height - (CGFloat)(i + 1) * kPLRowHeightPt;
        if (y + kPLRowHeightPt < dirtyRect.origin.y || y > NSMaxY(dirtyRect))
            continue;

        PLProcessInfo *p = self.rows[i];
        NSRect rRect = NSMakeRect(0, y, w, kPLRowHeightPt);
        if (p.pid == self.selectedPID && self.selectedPID > 0) {
            [t.rowSelectedBg setFill];
            NSRectFill(rRect);
        } else if ((i % 2) == 1) {
            [t.rowAltBg setFill];
            NSRectFill(rRect);
        }

        CGFloat ty = y + 6.0;
        NSString *pidStr = [NSString stringWithFormat:@"%d", (int)p.pid];
        [pidStr drawInRect:NSMakeRect(16.0, ty, 64.0, 18.0) withAttributes:monoAttrs];
        [p.name drawInRect:NSMakeRect(86.0, ty, MAX(120.0, w - 360.0), 18.0)
            withAttributes:nameAttrs];
        [p.state drawInRect:NSMakeRect(w - 266.0, ty, 84.0, 18.0) withAttributes:secAttrs];
        NSString *cpuStr = [NSString stringWithFormat:@"%.1f%%", p.cpuPercent];
        [cpuStr drawInRect:NSMakeRect(w - 176.0, ty, 70.0, 18.0) withAttributes:monoAttrs];
        NSString *memStr = [PLMetricsCollector formatBytes:p.rssBytes];
        [memStr drawInRect:NSMakeRect(w - 100.0, ty, 88.0, 18.0) withAttributes:monoAttrs];
    }
}

- (void)mouseDown:(NSEvent *)event {
    NSPoint pt = [self convertPoint:[event locationInWindow] fromView:nil];
    NSRect b = [self bounds];
    CGFloat fromTop = b.size.height - pt.y;
    if (fromTop < 0.0)
        return;
    NSUInteger idx = (NSUInteger)(fromTop / kPLRowHeightPt);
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
@property (nonatomic, strong) PLSolidView *tableHeaderView;
@property (nonatomic, strong) NSScrollView *processScrollView;
@property (nonatomic, strong) PLProcessListView *processListView;

@property (nonatomic, assign) NSInteger activeTab;
@property (nonatomic, assign) PLSortColumn sortColumn;
@property (nonatomic, copy) NSString *searchQuery;
@end

@implementation PLAppController

- (instancetype)init {
    self = [super init];
    if (self) {
        _harmonyNotifyToken = -1;
        atomic_init(&_themeRefreshPending, false);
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
    [self.window setDelegate:self];

    NSView *content = [self.window contentView];
    NSRect cb = [content bounds];

    /* Top Header Bar (58pt) */
    CGFloat headerH = 58.0;
    self.headerView = [[PLSolidView alloc]
        initWithFrame:NSMakeRect(0, cb.size.height - headerH, cb.size.width, headerH)];
    [self.headerView setAutoresizingMask:(NSViewWidthSizable | NSViewMinYMargin)];

    self.titleLabel = [self _makeLabel:@"Pulse"
                                  font:[NSFont systemFontOfSize:HM_FONT_TITLE2_PT
                                                         weight:NSFontWeightBold]
                                 color:self.theme.primaryText];
    [self.titleLabel setFrame:NSMakeRect(HM_SPACING_LG_PT, 26.0, 220.0, 24.0)];
    [self.headerView addSubview:self.titleLabel];

    self.subtitleLabel = [self _makeLabel:@"Live System Monitor"
                                     font:[NSFont systemFontOfSize:HM_FONT_CAPTION_PT]
                                    color:self.theme.secondaryText];
    [self.subtitleLabel setFrame:NSMakeRect(HM_SPACING_LG_PT, 8.0, 320.0, 16.0)];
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
    [self.tabControl setAutoresizingMask:(NSViewMinXMargin | NSViewMaxXMargin)];
    [self.headerView addSubview:self.tabControl];

    self.refreshButton =
        [[NSButton alloc] initWithFrame:NSMakeRect(cb.size.width - 96.0, 15.0, 80.0, 28.0)];
    [self.refreshButton setTitle:@"Refresh"];
    [self.refreshButton setBezelStyle:NSBezelStyleRounded];
    [self.refreshButton setTarget:self];
    [self.refreshButton setAction:@selector(refreshNow:)];
    [self.refreshButton setAutoresizingMask:NSViewMinXMargin];
    [self.headerView addSubview:self.refreshButton];

    [content addSubview:self.headerView];

    /* Overview View */
    NSRect bodyRect = NSMakeRect(0, 0, cb.size.width, cb.size.height - headerH);
    self.overviewView = [[PLOverviewView alloc] initWithFrame:bodyRect];
    self.overviewView.theme = self.theme;
    [self.overviewView setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
    [content addSubview:self.overviewView];

    /* Processes Container */
    self.processesContainer = [[PLSolidView alloc] initWithFrame:bodyRect];
    [self.processesContainer setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
    [self.processesContainer setHidden:YES];

    CGFloat barY = bodyRect.size.height - 44.0;
    self.searchField =
        [[NSSearchField alloc] initWithFrame:NSMakeRect(HM_SPACING_LG_PT, barY, 240.0, 28.0)];
    [[self.searchField cell] setPlaceholderString:@"Filter processes by name or PID"];
    [self.searchField setTarget:self];
    [self.searchField setAction:@selector(searchChanged:)];
    [self.searchField setAutoresizingMask:NSViewMinYMargin];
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
    [self.sortControl setAutoresizingMask:NSViewMinYMargin];
    [self.processesContainer addSubview:self.sortControl];

    self.endProcessButton =
        [[NSButton alloc] initWithFrame:NSMakeRect(bodyRect.size.width - 132.0, barY, 116.0, 28.0)];
    [self.endProcessButton setTitle:@"End Process"];
    [self.endProcessButton setBezelStyle:NSBezelStyleRounded];
    [self.endProcessButton setEnabled:NO];
    [self.endProcessButton setTarget:self];
    [self.endProcessButton setAction:@selector(endSelectedProcess:)];
    [self.endProcessButton setAutoresizingMask:(NSViewMinXMargin | NSViewMinYMargin)];
    [self.processesContainer addSubview:self.endProcessButton];

    self.statusLabel = [self _makeLabel:@""
                                   font:[NSFont systemFontOfSize:HM_FONT_CAPTION_PT]
                                  color:self.theme.secondaryText];
    [self.statusLabel
        setFrame:NSMakeRect(502.0, barY + 6.0, MAX(100.0, bodyRect.size.width - 644.0), 16.0)];
    [self.statusLabel setAutoresizingMask:(NSViewWidthSizable | NSViewMinYMargin)];
    [self.processesContainer addSubview:self.statusLabel];

    /* Column Header Strip */
    CGFloat colH = 26.0;
    CGFloat colY = barY - colH - 8.0;
    self.tableHeaderView = [[PLSolidView alloc]
        initWithFrame:NSMakeRect(HM_SPACING_LG_PT, colY,
                                 bodyRect.size.width - HM_SPACING_LG_PT * 2.0, colH)];
    [self.tableHeaderView setAutoresizingMask:(NSViewWidthSizable | NSViewMinYMargin)];
    [self _populateTableHeaderLabels];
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
    [self.processScrollView setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];

    self.processListView = [[PLProcessListView alloc]
        initWithFrame:NSMakeRect(0, 0, self.processScrollView.bounds.size.width, 200.0)];
    self.processListView.theme = self.theme;
    self.processListView.target = self;
    self.processListView.selectionAction = @selector(processRowSelected:);
    [self.processScrollView setDocumentView:self.processListView];
    [self.processesContainer addSubview:self.processScrollView];

    [content addSubview:self.processesContainer];
    [self _applyThemeNow];
}

- (void)_populateTableHeaderLabels {
    for (NSView *v in [[self.tableHeaderView subviews] copy]) {
        [v removeFromSuperview];
    }
    CGFloat w = self.tableHeaderView.bounds.size.width;
    NSFont *f = [NSFont systemFontOfSize:HM_FONT_CAPTION_PT weight:NSFontWeightSemibold];
    NSColor *c = self.theme.secondaryText;

    NSTextField *hPid = [self _makeLabel:@"PID" font:f color:c];
    [hPid setFrame:NSMakeRect(16.0, 5.0, 64.0, 16.0)];
    NSTextField *hName = [self _makeLabel:@"PROCESS NAME" font:f color:c];
    [hName setFrame:NSMakeRect(86.0, 5.0, 180.0, 16.0)];
    NSTextField *hState = [self _makeLabel:@"STATE" font:f color:c];
    [hState setFrame:NSMakeRect(w - 266.0, 5.0, 84.0, 16.0)];
    [hState setAutoresizingMask:NSViewMinXMargin];
    NSTextField *hCpu = [self _makeLabel:@"CPU %" font:f color:c];
    [hCpu setFrame:NSMakeRect(w - 176.0, 5.0, 70.0, 16.0)];
    [hCpu setAutoresizingMask:NSViewMinXMargin];
    NSTextField *hMem = [self _makeLabel:@"MEMORY" font:f color:c];
    [hMem setFrame:NSMakeRect(w - 100.0, 5.0, 88.0, 16.0)];
    [hMem setAutoresizingMask:NSViewMinXMargin];

    [self.tableHeaderView addSubview:hPid];
    [self.tableHeaderView addSubview:hName];
    [self.tableHeaderView addSubview:hState];
    [self.tableHeaderView addSubview:hCpu];
    [self.tableHeaderView addSubview:hMem];
}

- (void)_presentWindowImmediately {
    if (!self.window)
        return;
    if (self.theme.appearance) {
        [NSAppearance setCurrentAppearance:self.theme.appearance];
    }
    if ([self.window isVisible]) {
        [self.window disableFlushWindow];
        [[self.window contentView] setNeedsDisplay:YES];
        [self.headerView setNeedsDisplay:YES];
        [self.overviewView setNeedsDisplay:YES];
        [self.processesContainer setNeedsDisplay:YES];
        [self.processListView setNeedsDisplay:YES];
        [self.window display];
        [self.window enableFlushWindow];
        [self.window flushWindow];
        [self.window setViewsNeedDisplay:NO];
    }
}

- (void)_applyThemeNow {
    PLTheme *t = self.theme;
    if (t.appearance) {
        [NSAppearance setCurrentAppearance:t.appearance];
        if (NSApp) {
            [NSApp setAppearance:t.appearance];
        }
        [self.window setAppearance:t.appearance];
    }
    [self.window setBackgroundColor:t.windowBg];
    self.headerView.fillColor = t.headerBg;
    self.headerView.bottomBorderColor = t.cardBorder;
    [self.titleLabel setTextColor:t.primaryText];
    [self.subtitleLabel setTextColor:t.secondaryText];
    [self.statusLabel setTextColor:t.secondaryText];

    self.overviewView.theme = t;
    self.processesContainer.fillColor = t.windowBg;
    self.tableHeaderView.fillColor = t.headerBg;
    self.tableHeaderView.bottomBorderColor = t.cardBorder;
    [self _populateTableHeaderLabels];

    [self.processScrollView setBackgroundColor:t.cardBg];
    NSClipView *clip = [self.processScrollView contentView];
    if ([clip isKindOfClass:[NSClipView class]]) {
        [clip setDrawsBackground:YES];
        [clip setBackgroundColor:t.cardBg];
    }
    self.processListView.theme = t;
    [self _presentWindowImmediately];
}

- (void)_refreshThemeFromSystem {
    BOOL dark = [PLTheme systemIsDarkMode];
    if (dark != self.theme.dark) {
        self.theme = [PLTheme themeForDark:dark];
        [self _applyThemeNow];
    }
}

- (void)_onDistributedThemeChanged:(NSNotification *)note {
    (void)note;
    if ([NSThread isMainThread]) {
        atomic_store(&_themeRefreshPending, false);
        [self _refreshThemeFromSystem];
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
        [strongSelf _refreshThemeFromSystem];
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
    CGFloat w = MAX(320.0, self.processScrollView.bounds.size.width);
    CGFloat h =
        MAX(self.processScrollView.bounds.size.height, (CGFloat)rows.count * kPLRowHeightPt);
    [self.processListView setFrame:NSMakeRect(0, 0, w, h)];
    [self.processListView setNeedsDisplay:YES];

    pid_t sel = self.processListView.selectedPID;
    BOOL canEnd = (sel > 1 && sel != getpid());
    [self.endProcessButton setEnabled:canEnd];
}

- (void)_sampleAndUpdateUI {
    [self _refreshThemeFromSystem];
    PLSystemSnapshot *snap = [self.collector collectSnapshot];
    self.latestSnapshot = snap;

    [self.cpuHistory addObject:@(snap.cpuTotalPercent)];
    while (self.cpuHistory.count > kPLHistoryCapacity) {
        [self.cpuHistory removeObjectAtIndex:0];
    }

    [self.subtitleLabel
        setStringValue:[NSString
                           stringWithFormat:@"Uptime: %@  ·  %u cores  ·  %lu processes",
                                            [PLMetricsCollector formatUptime:snap.uptimeSeconds],
                                            snap.cpuCoreCount,
                                            (unsigned long)snap.processes.count]];

    self.overviewView.snapshot = snap;
    self.overviewView.cpuHistory = self.cpuHistory;
    [self.overviewView setNeedsDisplay:YES];

    [self _reloadProcessList];
    [self _presentWindowImmediately];
}

/* ---- Actions ---- */

- (void)_switchToTab:(NSInteger)idx {
    self.activeTab = (idx == 1) ? 1 : 0;
    [self.tabControl setSelectedSegment:self.activeTab];
    [self.overviewView setHidden:(self.activeTab != 0)];
    [self.processesContainer setHidden:(self.activeTab != 1)];
    if (self.activeTab == 1) {
        [self _reloadProcessList];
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
    (void)sender;
    [self _sampleAndUpdateUI];
}

- (void)searchChanged:(id)sender {
    (void)sender;
    self.searchQuery = [self.searchField stringValue] ?: @"";
    [self _reloadProcessList];
    [self _presentWindowImmediately];
}

- (void)searchTextDidChange:(NSNotification *)note {
    (void)note;
    self.searchQuery = [self.searchField stringValue] ?: @"";
    [self _reloadProcessList];
    [self _presentWindowImmediately];
}

- (void)sortChanged:(NSSegmentedControl *)sender {
    self.sortColumn = (PLSortColumn)[sender selectedSegment];
    [self _reloadProcessList];
    [self _presentWindowImmediately];
}

- (void)processRowSelected:(id)sender {
    (void)sender;
    pid_t sel = self.processListView.selectedPID;
    BOOL canEnd = (sel > 1 && sel != getpid());
    [self.endProcessButton setEnabled:canEnd];
    if (sel > 0) {
        [self.statusLabel setStringValue:[NSString stringWithFormat:@"Selected PID %d", (int)sel]];
    }
    [self _presentWindowImmediately];
}

- (void)endSelectedProcess:(id)sender {
    (void)sender;
    pid_t pid = self.processListView.selectedPID;
    NSString *err = nil;
    if ([PLMetricsCollector terminateProcessWithPID:pid error:&err]) {
        [self.statusLabel
            setStringValue:[NSString stringWithFormat:@"Sent SIGTERM to PID %d", (int)pid]];
        self.processListView.selectedPID = 0;
        [self _sampleAndUpdateUI];
    } else {
        [self.statusLabel setStringValue:(err ?: @"Unable to end process")];
    }
    [self _presentWindowImmediately];
}

/* ---- NSWindowDelegate & NSApplicationDelegate ---- */

- (void)windowDidResize:(NSNotification *)notification {
    (void)notification;
    [self _reloadProcessList];
    [self _presentWindowImmediately];
}

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;
    [self _buildMainMenu];
    [self _buildWindow];

    [[NSDistributedNotificationCenter defaultCenter]
        addObserver:self
           selector:@selector(_onDistributedThemeChanged:)
               name:kPLAppleThemeChangedNotification
             object:nil];
    {
        __weak PLAppController *weakSelf = self;
        notify_register_dispatch("org.edenos.harmony.themeChanged", &_harmonyNotifyToken,
                                 dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^(int token) {
                                     (void)token;
                                     [weakSelf _onDistributedThemeChanged:nil];
                                 });
    }

    /* Prime baseline CPU counters, then take initial sample. */
    [self.collector collectSnapshot];
    [self _sampleAndUpdateUI];

    [self.window center];
    [NSApp activateIgnoringOtherApps:YES];
    [self.window makeKeyAndOrderFront:nil];
    [self.window makeMainWindow];
    [self _presentWindowImmediately];

    __weak PLAppController *weakLaunchSelf = self;
    dispatch_async(dispatch_get_main_queue(), ^{
        [weakLaunchSelf _refreshThemeFromSystem];
        [weakLaunchSelf _presentWindowImmediately];
    });
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(120 * NSEC_PER_MSEC)),
                   dispatch_get_main_queue(), ^{
                       [weakLaunchSelf _presentWindowImmediately];
                   });

    self.refreshTimer = [NSTimer scheduledTimerWithTimeInterval:1.5
                                                         target:self
                                                       selector:@selector(refreshNow:)
                                                       userInfo:nil
                                                        repeats:YES];
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {
    (void)sender;
    return YES;
}

@end

/* ---- Deterministic Headless Self-Test ---- */

static int PLRunSelfTest(void) {
    @autoreleasepool {
        int fails = 0;
        PLMetricsCollector *collector = [[PLMetricsCollector alloc] init];
        (void)[collector collectSnapshot];
        usleep(60000);
        PLSystemSnapshot *snap = [collector collectSnapshot];

        int cpuOk = (snap.cpuOK && snap.cpuCoreCount >= 1) ? 1 : 0;
        int memOk = (snap.memOK && snap.memTotalBytes > 0) ? 1 : 0;
        NSUInteger procCount = snap.processes.count;
        int diskOk = (snap.diskOK && snap.diskTotalBytes > 0) ? 1 : 0;
        int uptimeOk = snap.uptimeOK ? 1 : 0;

        PLTheme *light = [PLTheme themeForDark:NO];
        PLTheme *dark = [PLTheme themeForDark:YES];
        int themeOk = (light && dark && !light.dark && dark.dark && light.accent && dark.accent &&
                       hm_clamp_scale(2.0) == 2.0 && hm_pixel_align(12.3, 2.0) == 12.5)
                          ? 1
                          : 0;

        printf("CHECK PULSE_CPU_OK: %d\n", cpuOk);
        printf("CHECK PULSE_MEM_OK: %d\n", memOk);
        printf("CHECK PULSE_PROCS_COUNT: %lu\n", (unsigned long)procCount);
        printf("CHECK PULSE_DISK_OK: %d\n", diskOk);
        printf("CHECK PULSE_UPTIME_OK: %d\n", uptimeOk);
        printf("CHECK PULSE_THEME_OK: %d\n", themeOk);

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
