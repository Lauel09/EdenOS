// SPDX-License-Identifier: GPL-3.0-only
// Additional permission: LICENSES/EdenOS-app-exception.txt
// FLSidebarView.m -- Frosted NSVisualEffectView sidebar + shared semantic theme & CoreGlyphs helpers.

#import "FLSidebarView.h"
#include "FLWindowGeometry.h"
#import <CoreFoundation/CoreFoundation.h>

NSString *const FLThemeChangedNotification = @"FLThemeChangedNotification";
NSString *const FLAppleInterfaceThemeChangedNotification =
    @"AppleInterfaceThemeChangedNotification";

BOOL FLIsDarkMode(void) {
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFPreferencesAppSynchronize(kCFPreferencesAnyApplication);
    CFPreferencesSynchronize(CFSTR("org.edenos.Harmony"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);

    SEL refSel = NSSelectorFromString(@"_refreshSystemAppearance");
    if ([NSAppearance respondsToSelector:refSel]) {
        ((void (*)(id, SEL))[(id)[NSAppearance class] methodForSelector:refSel])(
            [NSAppearance class], refSel);
    }

    /* Read live on-disk .GlobalPreferences.plist first to bypass stale in-process
     * CFPreferences caches when SystemUIServer toggles Appearance while Atlas is open. */
    NSString *homeDir = NSHomeDirectory();
    if (homeDir.length > 0) {
        NSString *globalPrefsPath = [homeDir
            stringByAppendingPathComponent:@"Library/Preferences/.GlobalPreferences.plist"];
        NSDictionary *prefs = [NSDictionary dictionaryWithContentsOfFile:globalPrefsPath];
        if ([prefs isKindOfClass:[NSDictionary class]]) {
            id styleObj = prefs[@"AppleInterfaceStyle"];
            if ([styleObj isKindOfClass:[NSString class]]) {
                return ([(NSString *)styleObj caseInsensitiveCompare:@"Dark"] == NSOrderedSame);
            }
            /* Key absent in .GlobalPreferences.plist means Light Mode. */
            return NO;
        }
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

    /* AppleInterfaceStyle is absent (NULL) in Light Mode when toggled via SystemUIServer. */
    return NO;
}

static NSCache<NSString *, NSImage *> *FLSymbolBaseCache(void) {
    static NSCache<NSString *, NSImage *> *cache = nil;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        cache = [[NSCache alloc] init];
        cache.countLimit = 64;
    });
    return cache;
}

static NSCache<NSString *, NSImage *> *FLSymbolConfiguredCache(void) {
    static NSCache<NSString *, NSImage *> *cache = nil;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        cache = [[NSCache alloc] init];
        cache.countLimit = 128;
    });
    return cache;
}

static BOOL gFLLastAppearanceInit = NO;
static BOOL gFLLastAppearanceDark = NO;

void FLApplyAppearance(BOOL dark, NSWindow *_Nullable window) {
    if (!gFLLastAppearanceInit || gFLLastAppearanceDark != dark) {
        gFLLastAppearanceInit = YES;
        gFLLastAppearanceDark = dark;
        [FLSymbolConfiguredCache() removeAllObjects];
    }
    NSAppearance *app =
        [NSAppearance appearanceNamed:(dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua)];
    if (!app)
        return;
    [NSAppearance setCurrentAppearance:app];
    if (NSApp && ![[[NSApp appearance] name] isEqualToString:app.name]) {
        [NSApp setAppearance:app];
    }
    if (window && ![[[window appearance] name] isEqualToString:app.name]) {
        [window setAppearance:app];
    }
}

static NSString *FLSymbolCacheKey(NSString *symbolName, CGFloat pointSize,
                                  NSColor *_Nullable tintColor) {
    int halfPt = (int)llround(pointSize * 2.0);
    int darkBit = 0;
    NSAppearance *curApp = [NSAppearance currentAppearance];
    if (curApp && [curApp.name rangeOfString:@"Dark"].location != NSNotFound) {
        darkBit = 1;
    } else if (gFLLastAppearanceInit && gFLLastAppearanceDark) {
        darkBit = 1;
    }

    if (!tintColor) {
        return [NSString stringWithFormat:@"%@|%d|%d|none", symbolName, halfPt, darkBit];
    }

    NSColor *rgb = [tintColor colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
    if (!rgb && [tintColor respondsToSelector:@selector(colorUsingColorSpace:)]) {
        rgb = [tintColor colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
    }
    if (rgb) {
        CGFloat r = 0.0, g = 0.0, b = 0.0, a = 1.0;
        [rgb getRed:&r green:&g blue:&b alpha:&a];
        int ri = (int)llround(r * 255.0);
        int gi = (int)llround(g * 255.0);
        int bi = (int)llround(b * 255.0);
        int ai = (int)llround(a * 255.0);
        return [NSString stringWithFormat:@"%@|%d|%d|%02x%02x%02x%02x",
                                          symbolName, halfPt, darkBit, ri, gi, bi, ai];
    }
    return [NSString stringWithFormat:@"%@|%d|%d|%lu",
                                      symbolName, halfPt, darkBit, (unsigned long)[tintColor hash]];
}

NSImage *_Nullable FLSystemSymbolImage(NSString *symbolName, CGFloat pointSize,
                                       NSColor *_Nullable tintColor) {
    if (!symbolName || symbolName.length == 0)
        return nil;
    if (![NSImage
            respondsToSelector:@selector(imageWithSystemSymbolName:accessibilityDescription:)]) {
        return nil;
    }

    NSString *key = FLSymbolCacheKey(symbolName, pointSize, tintColor);
    NSCache<NSString *, NSImage *> *cfgCache = FLSymbolConfiguredCache();
    NSImage *cached = [cfgCache objectForKey:key];
    if (cached)
        return cached;

    NSCache<NSString *, NSImage *> *baseCache = FLSymbolBaseCache();
    NSImage *base = [baseCache objectForKey:symbolName];
    if (!base) {
        base = [NSImage imageWithSystemSymbolName:symbolName
                         accessibilityDescription:symbolName];
        if (!base)
            return nil;
        [baseCache setObject:base forKey:symbolName];
    }

    NSImage *result = base;
    if ([base respondsToSelector:@selector(imageWithSymbolConfiguration:)]) {
        NSImageSymbolConfiguration *cfg =
            [NSImageSymbolConfiguration configurationWithPointSize:pointSize
                                                            weight:NSFontWeightMedium];
        if (tintColor) {
            SEL hierSel = NSSelectorFromString(@"configurationWithHierarchicalColor:");
            if ([NSImageSymbolConfiguration respondsToSelector:hierSel]) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
                NSImageSymbolConfiguration *colorCfg =
                    [NSImageSymbolConfiguration performSelector:hierSel withObject:tintColor];
#pragma clang diagnostic pop
                if (colorCfg) {
                    SEL applySel = NSSelectorFromString(@"configurationByApplyingConfiguration:");
                    if ([cfg respondsToSelector:applySel]) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
                        NSImageSymbolConfiguration *merged = [cfg performSelector:applySel
                                                                       withObject:colorCfg];
#pragma clang diagnostic pop
                        if (merged)
                            cfg = merged;
                    }
                }
            }
        }
        NSImage *configured = [base imageWithSymbolConfiguration:cfg];
        if (configured)
            result = configured;
    }

    [cfgCache setObject:result forKey:key];
    return result;
}

NSColor *FLIconTintColor(FLIconCategory category) {
    switch (category) {
    case FLIconCategoryFolder:
        return [NSColor systemBlueColor];
    case FLIconCategoryApplication:
        return [NSColor controlAccentColor];
    case FLIconCategoryDiskImage:
        return [NSColor systemIndigoColor];
    case FLIconCategoryPackage:
        return [NSColor systemOrangeColor];
    case FLIconCategoryArchive:
        return [NSColor systemPurpleColor];
    case FLIconCategoryText:
        return [NSColor systemTealColor];
    case FLIconCategoryExecutable:
        return [NSColor systemGreenColor];
    case FLIconCategoryVolume:
        return [NSColor systemGrayColor];
    case FLIconCategoryTrash:
        return [NSColor secondaryLabelColor];
    case FLIconCategoryDocument:
    default:
        return [NSColor secondaryLabelColor];
    }
}

/* ---- Non-flipped Section Header (clean 11pt semibold secondary label) ---- */

@interface FLSidebarHeaderView : NSView
@property (nonatomic, copy) NSString *title;
@end

@implementation FLSidebarHeaderView

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (BOOL)isOpaque {
    return NO;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    NSDictionary *attrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:11.0 weight:NSFontWeightSemibold],
        NSForegroundColorAttributeName : [NSColor secondaryLabelColor],
    };
    NSString *t = self.title ?: @"";
    NSSize sz = [t sizeWithAttributes:attrs];
    CGFloat y = floor((b.size.height - sz.height) * 0.5);
    [t drawAtPoint:NSMakePoint(16.0, y) withAttributes:attrs];
}

@end

/* ---- Non-flipped Sidebar Row (upright CoreGlyphs vector symbols + inset rounded selection pill) ---- */

@interface FLSidebarRowView : NSView
@property (nonatomic, strong) FLSidebarItem *item;
@property (nonatomic, assign) BOOL selected;
@property (nonatomic, weak) id target;
@property (nonatomic, assign) SEL selectAction;
@property (nonatomic, assign) SEL ejectAction;
@end

@implementation FLSidebarRowView

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (BOOL)isOpaque {
    return NO;
}

- (NSRect)_ejectButtonRect {
    NSRect b = [self bounds];
    return NSMakeRect(b.size.width - 30.0, floor((b.size.height - 18.0) * 0.5), 18.0, 18.0);
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];

    if (self.selected) {
        NSRect pill = NSInsetRect(b, 8.0, 1.0);
        NSBezierPath *bg = [NSBezierPath bezierPathWithRoundedRect:pill xRadius:7.0 yRadius:7.0];
        [[NSColor selectedContentBackgroundColor] setFill];
        [bg fill];
    }

    /* Crisp 15pt CoreGlyphs vector symbol */
    NSColor *iconColor = self.selected ? [NSColor whiteColor]
                                       : (self.item.isTrash ? [NSColor secondaryLabelColor]
                                                            : [NSColor controlAccentColor]);
    NSImage *sym = FLSystemSymbolImage(self.item.symbolName, 15.0, iconColor);
    if (sym) {
        CGFloat symSz = 16.0;
        NSRect symRect = NSMakeRect(17.0, floor((b.size.height - symSz) * 0.5), symSz, symSz);
        [sym drawInRect:symRect
               fromRect:NSZeroRect
              operation:NSCompositingOperationSourceOver
               fraction:1.0];
    }

    /* Row label */
    CGFloat rightPad = self.item.isEjectable ? 34.0 : 14.0;
    CGFloat textX = 41.0;
    CGFloat textW = MAX(20.0, b.size.width - textX - rightPad);

    NSMutableParagraphStyle *ps = [[NSMutableParagraphStyle alloc] init];
    [ps setLineBreakMode:NSLineBreakByTruncatingTail];
    NSFont *font = self.selected ? [NSFont systemFontOfSize:13.0 weight:NSFontWeightMedium]
                                 : [NSFont systemFontOfSize:13.0];
    NSColor *textColor = self.selected ? [NSColor whiteColor] : [NSColor labelColor];
    NSDictionary *attrs = @{
        NSFontAttributeName : font,
        NSForegroundColorAttributeName : textColor,
        NSParagraphStyleAttributeName : ps,
    };

    NSString *title = self.item.title ?: @"";
    NSSize sz = [title sizeWithAttributes:attrs];
    CGFloat ty = floor((b.size.height - sz.height) * 0.5);
    [title drawInRect:NSMakeRect(textX, ty, textW, sz.height + 2.0) withAttributes:attrs];

    /* Eject glyph for removable / DMG volumes */
    if (self.item.isEjectable) {
        NSRect er = [self _ejectButtonRect];
        NSColor *ejColor = self.selected ? [NSColor whiteColor] : [NSColor secondaryLabelColor];
        NSImage *ejSym = FLSystemSymbolImage(@"xmark.circle.fill", 12.0, ejColor);
        if (ejSym) {
            NSRect ir = NSMakeRect(floor(NSMidX(er) - 6.0), floor(NSMidY(er) - 6.0), 12.0, 12.0);
            [ejSym drawInRect:ir
                     fromRect:NSZeroRect
                    operation:NSCompositingOperationSourceOver
                     fraction:0.9];
        }
    }
}

- (void)mouseDown:(NSEvent *)event {
    FLSidebarRowView *keepAlive = self;
    NSPoint pt = [keepAlive convertPoint:[event locationInWindow] fromView:nil];
    if (keepAlive.item.isEjectable && NSPointInRect(pt, [keepAlive _ejectButtonRect])) {
        if (keepAlive.target && keepAlive.ejectAction) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
            [keepAlive.target performSelector:keepAlive.ejectAction withObject:keepAlive];
#pragma clang diagnostic pop
        }
        return;
    }
    if (keepAlive.target && keepAlive.selectAction) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [keepAlive.target performSelector:keepAlive.selectAction withObject:keepAlive];
#pragma clang diagnostic pop
    }
}

@end

/* ---- Flipped transparent container inside NSVisualEffectView for top-down layout ---- */

@interface FLSidebarStackView : NSView
@end

@implementation FLSidebarStackView
- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}
- (BOOL)isFlipped {
    return YES;
}
- (BOOL)isOpaque {
    return NO;
}
- (nullable NSView *)hitTest:(NSPoint)point {
    NSView *hit = [super hitTest:point];
    if (hit != self) {
        return hit;
    }
    NSPoint local = [self convertPoint:point fromView:[self superview]];
    if (!NSPointInRect(local, [self bounds])) {
        return hit;
    }
    for (NSView *sub in self.subviews) {
        if (![sub isKindOfClass:[FLSidebarRowView class]] || [sub isHidden]) {
            continue;
        }
        NSRect f = [sub frame];
        if (local.x >= f.origin.x && local.x < NSMaxX(f) && local.y >= f.origin.y &&
            local.y < f.origin.y + FL_SIDEBAR_ROW_PITCH_PT) {
            return sub;
        }
    }
    return hit;
}
@end

/* ---- FLSidebarView ---- */

@interface FLSidebarView ()
@property (nonatomic, strong) FLSidebarStackView *stackView;
@end

@implementation FLSidebarView

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        [self setMaterial:NSVisualEffectMaterialSidebar];
        [self setBlendingMode:NSVisualEffectBlendingModeBehindWindow];
        [self setState:NSVisualEffectStateFollowsWindowActiveState];

        _stackView = [[FLSidebarStackView alloc] initWithFrame:[self bounds]];
        [_stackView setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
        [self addSubview:_stackView];
        [self reloadSidebar];
    }
    return self;
}

- (void)setSelectedPath:(NSString *)selectedPath {
    _selectedPath = [selectedPath copy];
    NSString *stdSel = [_selectedPath stringByStandardizingPath];
    for (NSView *sub in self.stackView.subviews) {
        if ([sub isKindOfClass:[FLSidebarRowView class]]) {
            FLSidebarRowView *row = (FLSidebarRowView *)sub;
            NSString *rowPath = [row.item.path stringByStandardizingPath];
            BOOL match = (stdSel && rowPath && [stdSel isEqualToString:rowPath]);
            if (row.selected != match) {
                row.selected = match;
                [row setNeedsDisplay:YES];
            }
        }
    }
    [self.stackView setNeedsDisplay:YES];
    [self setNeedsDisplay:YES];
}

- (void)reloadSidebar {
    NSArray *subs = [[self.stackView subviews] copy];
    for (NSView *v in subs)
        [v removeFromSuperview];

    CGFloat w = MAX(180.0, self.bounds.size.width);
    CGFloat y = FL_SIDEBAR_TOP_PAD_PT;

    /* Favorites section */
    FLSidebarHeaderView *favHdr = [[FLSidebarHeaderView alloc]
        initWithFrame:NSMakeRect(0, y, w, FL_SIDEBAR_HEADER_HEIGHT_PT)];
    favHdr.title = @"Favorites";
    [favHdr setAutoresizingMask:NSViewWidthSizable];
    [self.stackView addSubview:favHdr];
    y += FL_SIDEBAR_HEADER_PITCH_PT;

    NSString *stdSel = [self.selectedPath stringByStandardizingPath];
    NSArray<FLSidebarItem *> *favs = [FLFileModel favoriteSidebarItems];
    for (FLSidebarItem *it in favs) {
        FLSidebarRowView *row =
            [[FLSidebarRowView alloc] initWithFrame:NSMakeRect(0, y, w, FL_SIDEBAR_ROW_HEIGHT_PT)];
        row.item = it;
        row.selected = (stdSel && [[it.path stringByStandardizingPath] isEqualToString:stdSel]);
        row.target = self;
        row.selectAction = @selector(_rowClicked:);
        row.ejectAction = @selector(_rowEjectClicked:);
        [row setAutoresizingMask:NSViewWidthSizable];
        [self.stackView addSubview:row];
        y += FL_SIDEBAR_ROW_PITCH_PT;
    }

    y += FL_SIDEBAR_SECTION_GAP_PT;

    /* Locations section */
    FLSidebarHeaderView *locHdr = [[FLSidebarHeaderView alloc]
        initWithFrame:NSMakeRect(0, y, w, FL_SIDEBAR_HEADER_HEIGHT_PT)];
    locHdr.title = @"Locations";
    [locHdr setAutoresizingMask:NSViewWidthSizable];
    [self.stackView addSubview:locHdr];
    y += FL_SIDEBAR_HEADER_PITCH_PT;

    NSArray<FLSidebarItem *> *locs = [FLFileModel locationSidebarItems];
    for (FLSidebarItem *it in locs) {
        FLSidebarRowView *row =
            [[FLSidebarRowView alloc] initWithFrame:NSMakeRect(0, y, w, FL_SIDEBAR_ROW_HEIGHT_PT)];
        row.item = it;
        row.selected = (stdSel && [[it.path stringByStandardizingPath] isEqualToString:stdSel]);
        row.target = self;
        row.selectAction = @selector(_rowClicked:);
        row.ejectAction = @selector(_rowEjectClicked:);
        [row setAutoresizingMask:NSViewWidthSizable];
        [self.stackView addSubview:row];
        y += FL_SIDEBAR_ROW_PITCH_PT;
    }

    [self applyTheme];
}

- (void)syncLayoutAfterWindowMove {
    if (!self.stackView)
        return;
    NSRect b = [self bounds];
    CGFloat w = MAX(120.0, b.size.width);
    NSRect wantStack = NSMakeRect(0.0, 0.0, w, b.size.height);
    if (!NSEqualRects(self.stackView.frame, wantStack)) {
        [self.stackView setFrame:wantStack];
    }
    for (NSView *v in self.stackView.subviews) {
        NSRect f = [v frame];
        if (fabs(f.size.width - w) > 0.5) {
            f.size.width = w;
            [v setFrame:f];
        }
        [v setNeedsDisplay:YES];
    }
    [self.stackView setNeedsDisplay:YES];
    [self setNeedsDisplay:YES];
}

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    [self syncLayoutAfterWindowMove];
}

- (nullable FLSidebarRowView *)_rowViewAtStackPoint:(NSPoint)localPt {
    for (NSView *sub in self.stackView.subviews) {
        if (![sub isKindOfClass:[FLSidebarRowView class]] || [sub isHidden])
            continue;
        NSRect f = [sub frame];
        if (localPt.x >= f.origin.x && localPt.x < NSMaxX(f) && localPt.y >= f.origin.y &&
            localPt.y < f.origin.y + FL_SIDEBAR_ROW_PITCH_PT) {
            return (FLSidebarRowView *)sub;
        }
    }
    return nil;
}

- (void)mouseDown:(NSEvent *)event {
    if (!self.stackView) {
        [super mouseDown:event];
        return;
    }
    NSPoint local = [self.stackView convertPoint:[event locationInWindow] fromView:nil];
    FLSidebarRowView *row = [self _rowViewAtStackPoint:local];
    if (row) {
        [self _rowClicked:row];
        return;
    }
    [super mouseDown:event];
}

- (void)applyTheme {
    NSAppearance *app = [NSAppearance currentAppearance];
    if (app && ![[[self appearance] name] isEqualToString:app.name]) {
        [self setAppearance:app];
    }
    [self setMaterial:NSVisualEffectMaterialSidebar];
    [self setNeedsDisplay:YES];
    [self.stackView setNeedsDisplay:YES];
    for (NSView *v in self.stackView.subviews) {
        [v setNeedsDisplay:YES];
    }
}

- (void)_rowClicked:(FLSidebarRowView *)row {
    if (!row.item.path)
        return;
    if ([self.delegate respondsToSelector:@selector(sidebarView:didSelectPath:)]) {
        [self.delegate sidebarView:self didSelectPath:row.item.path];
    } else {
        self.selectedPath = row.item.path;
    }
}

- (BOOL)simulateClickForPath:(NSString *)path {
    if (!path || path.length == 0)
        return NO;
    NSString *stdTarget = [path stringByStandardizingPath];
    for (NSView *sub in self.stackView.subviews) {
        if ([sub isKindOfClass:[FLSidebarRowView class]]) {
            FLSidebarRowView *row = (FLSidebarRowView *)sub;
            if (row.item.path &&
                [[row.item.path stringByStandardizingPath] isEqualToString:stdTarget]) {
                [self _rowClicked:row];
                return YES;
            }
        }
    }
    FLSidebarRowView *synthetic = [[FLSidebarRowView alloc] initWithFrame:NSZeroRect];
    synthetic.item = [FLSidebarItem itemWithTitle:[stdTarget lastPathComponent] ?: stdTarget
                                             path:stdTarget
                                       symbolName:@"folder.fill"
                                          section:FLSidebarSectionFavorites
                                      isEjectable:NO
                                          isTrash:NO];
    [self _rowClicked:synthetic];
    return NO;
}

- (BOOL)simulateHitTestClickForPath:(NSString *)path atPitchGap:(BOOL)atPitchGap {
    if (!path || path.length == 0 || !self.stackView)
        return NO;
    NSString *stdTarget = [path stringByStandardizingPath];
    FLSidebarRowView *targetRow = nil;
    for (NSView *sub in self.stackView.subviews) {
        if ([sub isKindOfClass:[FLSidebarRowView class]]) {
            FLSidebarRowView *row = (FLSidebarRowView *)sub;
            if (row.item.path &&
                [[row.item.path stringByStandardizingPath] isEqualToString:stdTarget]) {
                targetRow = row;
                break;
            }
        }
    }
    if (!targetRow)
        return NO;
    NSRect rf = [targetRow frame];
    CGFloat clickY = atPitchGap ? (rf.origin.y + FL_SIDEBAR_ROW_HEIGHT_PT + 1.0)
                                : (rf.origin.y + rf.size.height * 0.5);
    NSPoint ptInStack = NSMakePoint(rf.origin.x + rf.size.width * 0.5, clickY);
    NSPoint ptInSelf = [self convertPoint:ptInStack fromView:self.stackView];
    NSPoint ptInSuper = [[self superview] convertPoint:ptInSelf fromView:self];
    NSView *hit = [self hitTest:ptInSuper];
    if (hit == targetRow) {
        [self _rowClicked:targetRow];
        return YES;
    }
    return NO;
}

- (void)_rowEjectClicked:(FLSidebarRowView *)row {
    if (!row.item.path)
        return;
    if ([self.delegate respondsToSelector:@selector(sidebarView:didRequestEjectPath:)]) {
        [self.delegate sidebarView:self didRequestEjectPath:row.item.path];
    }
}

@end
