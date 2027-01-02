/* SPDX-License-Identifier: MPL-2.0 */
#import "SSTheme.h"
#import <CoreFoundation/CoreFoundation.h>
#import <dlfcn.h>

NSString *const SSThemeChangedNotification = @"SSThemeChangedNotification";
NSString *const SSAppleInterfaceThemeChangedNotification =
    @"AppleInterfaceThemeChangedNotification";
NSString *const SSDesktopPictureChangedNotification = @"com.apple.desktop.pictureChanged";

static SSTheme *gCurrentTheme = nil;

static NSMutableDictionary<NSString *, NSImage *> *gSymbolCache = nil;

NSImage *SSSystemSymbolImage(NSString *symbolName, CGFloat pointSize, NSColor *tintColor) {
    if (!symbolName || symbolName.length == 0)
        return nil;
    if (![NSImage
            respondsToSelector:@selector(imageWithSystemSymbolName:accessibilityDescription:)]) {
        return nil;
    }

    NSString *tintKey = @"default";
    if (tintColor) {
        NSColor *rgb = [tintColor colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
        if (!rgb)
            rgb = tintColor;
        CGFloat r = 0, g = 0, b = 0, a = 1;
        [rgb getRed:&r green:&g blue:&b alpha:&a];
        tintKey = [NSString stringWithFormat:@"%.3f,%.3f,%.3f,%.3f", r, g, b, a];
    }
    NSString *cacheKey =
        [NSString stringWithFormat:@"%@|%.1f|%@", symbolName, (double)pointSize, tintKey];
    if (!gSymbolCache) {
        gSymbolCache = [NSMutableDictionary dictionary];
    }
    NSImage *cached = gSymbolCache[cacheKey];
    if (cached) {
        return cached;
    }

    NSImage *base = [NSImage imageWithSystemSymbolName:symbolName
                              accessibilityDescription:symbolName];
    if (!base)
        return nil;

    NSImage *resolved = base;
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
            resolved = configured;
    }

    /* Wrap pre-rasterized bitmap reps in a plain NSImage (_symbolName == nil) so
       NSImage drawInRect: never re-invokes CoreUI CUICopySystemSymbolImageEx on every frame. */
    NSSize targetSize = NSMakeSize(pointSize, pointSize);
    NSImage *plain = [[NSImage alloc] initWithSize:targetSize];
    for (NSImageRep *rep in [resolved representations]) {
        if ([rep isKindOfClass:[NSBitmapImageRep class]]) {
            [plain addRepresentation:rep];
        }
    }
    NSImage *result = ([plain representations].count > 0) ? plain : resolved;
    gSymbolCache[cacheKey] = result;
    return result;
}

@interface SSTheme ()
@property (nonatomic, readwrite) BOOL dark;
@property (nonatomic, readwrite) NSInteger themeFamily;
@property (nonatomic, readwrite, copy) NSString *themeId;
@property (nonatomic, readwrite) NSInteger accentIndex;
@property (nonatomic, readwrite) NSInteger glassStyle;
@property (nonatomic, readwrite) BOOL backdropBlurEnabled;
@property (nonatomic, readwrite) BOOL reduceTransparencyEnabled;
@property (nonatomic, readwrite, strong) NSAppearance *appearance;
@property (nonatomic, readwrite, strong) NSColor *windowBackground;
@property (nonatomic, readwrite, strong) NSColor *sidebarBackground;
@property (nonatomic, readwrite, strong) NSColor *detailBackground;
@property (nonatomic, readwrite, strong) NSColor *cardBackground;
@property (nonatomic, readwrite, strong) NSColor *cardBorder;
@property (nonatomic, readwrite, strong) NSColor *dividerColor;
@property (nonatomic, readwrite, strong) NSColor *primaryText;
@property (nonatomic, readwrite, strong) NSColor *secondaryText;
@property (nonatomic, readwrite, strong) NSColor *accentColor;
@property (nonatomic, readwrite, strong) NSColor *selectedRowBackground;
@property (nonatomic, readwrite, strong) NSColor *selectedRowText;
@property (nonatomic, readwrite, strong) NSColor *bannerBackground;
@property (nonatomic, readwrite, strong) NSColor *bannerText;
@end

@implementation SSTheme

+ (BOOL)isDarkMode {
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

static void *SSResolveCoreUISymbol(const char *name) {
    void *sym = dlsym(RTLD_DEFAULT, name);
    if (sym)
        return sym;
    static void *sCUIHandle = NULL;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sCUIHandle = dlopen("/System/Library/PrivateFrameworks/CoreUI.framework/CoreUI",
                            RTLD_LAZY | RTLD_LOCAL);
    });
    return sCUIHandle ? dlsym(sCUIHandle, name) : NULL;
}

+ (NSString *)harmonyThemeId {
    CFPreferencesSynchronize(CFSTR("org.edenos.Harmony"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    NSString *rawId = nil;
    CFPropertyListRef v = CFPreferencesCopyValue(CFSTR("ThemeId"), CFSTR("org.edenos.Harmony"),
                                                 kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    if (v) {
        if (CFGetTypeID(v) == CFStringGetTypeID()) {
            char buf[64] = {0};
            if (CFStringGetCString((CFStringRef)v, buf, (CFIndex)sizeof(buf),
                                   kCFStringEncodingUTF8) &&
                buf[0] != '\0') {
                rawId = [NSString stringWithUTF8String:buf];
            }
        }
        CFRelease(v);
    }
    if (!rawId) {
        CFPropertyListRef fv =
            CFPreferencesCopyValue(CFSTR("ThemeFamily"), CFSTR("org.edenos.Harmony"),
                                   kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
        if (fv) {
            if (CFGetTypeID(fv) == CFStringGetTypeID()) {
                char buf[64] = {0};
                if (CFStringGetCString((CFStringRef)fv, buf, (CFIndex)sizeof(buf),
                                       kCFStringEncodingUTF8) &&
                    buf[0] != '\0') {
                    rawId = [NSString stringWithUTF8String:buf];
                }
            }
            CFRelease(fv);
        }
    }
    if (!rawId) {
        rawId = @"modern";
    }
    typedef bool (*resolve_fn_t)(const char *, char *, size_t);
    resolve_fn_t resolveFn = (resolve_fn_t)SSResolveCoreUISymbol("CUIHarmonyThemeResolveId");
    if (resolveFn) {
        char resolved[64] = {0};
        resolveFn([rawId UTF8String], resolved, sizeof(resolved));
        if (resolved[0] != '\0') {
            return [NSString stringWithUTF8String:resolved];
        }
    }
    return [[rawId lowercaseString] isEqualToString:@"classic"] ? @"classic" : @"modern";
}

+ (NSArray<NSDictionary<NSString *, NSString *> *> *)installedThemes {
    typedef uint32_t (*count_fn_t)(void);
    typedef bool (*info_fn_t)(uint32_t, char *, size_t, char *, size_t);
    count_fn_t countFn = (count_fn_t)SSResolveCoreUISymbol("CUIHarmonyThemeGetThemeCount");
    info_fn_t infoFn = (info_fn_t)SSResolveCoreUISymbol("CUIHarmonyThemeGetThemeInfo");
    NSMutableArray<NSDictionary<NSString *, NSString *> *> *list = [NSMutableArray array];
    if (countFn && infoFn) {
        uint32_t n = countFn();
        for (uint32_t i = 0; i < n; i++) {
            char tid[64] = {0};
            char tname[64] = {0};
            if (infoFn(i, tid, sizeof(tid), tname, sizeof(tname)) && tid[0] != '\0') {
                NSString *idStr = [NSString stringWithUTF8String:tid];
                NSString *nameStr = tname[0] ? [NSString stringWithUTF8String:tname] : idStr;
                [list addObject:@{@"id" : idStr, @"name" : nameStr}];
            }
        }
    }
    if (list.count == 0) {
        [list addObject:@{@"id" : @"modern", @"name" : @"Modern"}];
        [list addObject:@{@"id" : @"classic", @"name" : @"Classic"}];
    }
    return list;
}

+ (BOOL)activeThemeSupportsOption:(NSString *)optionName {
    if (!optionName || optionName.length == 0)
        return NO;
    typedef bool (*opt_fn_t)(const char *, const char *);
    opt_fn_t optFn = (opt_fn_t)SSResolveCoreUISymbol("CUIHarmonyThemeSupportsOptionForId");
    if (optFn) {
        NSString *tid = [self harmonyThemeId];
        return optFn([tid UTF8String], [optionName UTF8String]) ? YES : NO;
    }
    return YES;
}

+ (NSInteger)harmonyThemeFamily {
    NSString *tid = [self harmonyThemeId];
    return [tid isEqualToString:@"classic"] ? 1 : 0;
}

+ (NSInteger)harmonyAccentColor {
    CFPreferencesSynchronize(CFSTR("org.edenos.Harmony"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    SEL sel = NSSelectorFromString(@"_harmonyAccent");
    if ([NSAppearance respondsToSelector:sel]) {
        return ((NSInteger (*)(id, SEL))[(id)[NSAppearance class] methodForSelector:sel])(
            [NSAppearance class], sel);
    }
    CFPropertyListRef v = CFPreferencesCopyValue(CFSTR("AccentColor"), CFSTR("org.edenos.Harmony"),
                                                 kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    NSInteger idx = 0;
    if (v) {
        if (CFGetTypeID(v) == CFStringGetTypeID()) {
            CFStringRef s = (CFStringRef)v;
            if (CFStringCompare(s, CFSTR("Sage"), kCFCompareCaseInsensitive) == kCFCompareEqualTo)
                idx = 1;
            else if (CFStringCompare(s, CFSTR("Amber"), kCFCompareCaseInsensitive) ==
                     kCFCompareEqualTo)
                idx = 2;
            else if (CFStringCompare(s, CFSTR("Terracotta"), kCFCompareCaseInsensitive) ==
                     kCFCompareEqualTo)
                idx = 3;
            else if (CFStringCompare(s, CFSTR("Indigo"), kCFCompareCaseInsensitive) ==
                     kCFCompareEqualTo)
                idx = 4;
            else if (CFStringCompare(s, CFSTR("Graphite"), kCFCompareCaseInsensitive) ==
                     kCFCompareEqualTo)
                idx = 5;
        }
        CFRelease(v);
    }
    return idx;
}

+ (NSInteger)glassStyle {
    CFPreferencesSynchronize(CFSTR("org.edenos.Harmony"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    if (![self activeThemeSupportsOption:@"backdropBlur"]) {
        return 0;
    }
    NSString *tid = [self harmonyThemeId];
    typedef bool (*def_blur_fn_t)(const char *);
    def_blur_fn_t defFn =
        (def_blur_fn_t)SSResolveCoreUISymbol("CUIHarmonyThemeDefaultBackdropBlurForId");
    NSInteger level = (defFn && defFn([tid UTF8String])) ? 1 : 0;
    CFPropertyListRef gv = CFPreferencesCopyValue(CFSTR("GlassStyle"), CFSTR("org.edenos.Harmony"),
                                                  kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    if (gv) {
        if (CFGetTypeID(gv) == CFNumberGetTypeID()) {
            int32_t num = 0;
            if (CFNumberGetValue((CFNumberRef)gv, kCFNumberSInt32Type, &num)) {
                level = (num <= 0) ? 0 : ((num >= 2) ? 2 : 1);
            }
        }
        CFRelease(gv);
        return level;
    }
    CFPropertyListRef v =
        CFPreferencesCopyValue(CFSTR("EnableBackdropBlur"), CFSTR("org.edenos.Harmony"),
                               kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    if (v) {
        if (CFGetTypeID(v) == CFBooleanGetTypeID())
            level = CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0;
        CFRelease(v);
    }
    return level;
}

+ (BOOL)isBackdropBlurEnabled {
    return ([self glassStyle] > 0);
}

+ (BOOL)isReduceTransparencyEnabled {
    CFPreferencesSynchronize(CFSTR("org.edenos.Harmony"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    if (![self activeThemeSupportsOption:@"increaseContrast"]) {
        return NO;
    }
    BOOL en = NO;
    CFPropertyListRef v =
        CFPreferencesCopyValue(CFSTR("IncreaseContrast"), CFSTR("org.edenos.Harmony"),
                               kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    if (v) {
        if (CFGetTypeID(v) == CFBooleanGetTypeID())
            en = CFBooleanGetValue((CFBooleanRef)v) ? YES : NO;
        CFRelease(v);
    }
    return en;
}

- (void)_applyDark:(BOOL)dark
               themeId:(NSString *)themeId
           themeFamily:(NSInteger)fam
           accentIndex:(NSInteger)acc
            glassStyle:(NSInteger)glassStyle
    reduceTransparency:(BOOL)reduceTrans {
    self.dark = dark;
    self.themeId = themeId ?: @"modern";
    self.themeFamily = fam;
    self.accentIndex = acc;
    self.glassStyle = (glassStyle <= 0) ? 0 : ((glassStyle >= 2) ? 2 : 1);
    self.backdropBlurEnabled = (self.glassStyle > 0);
    self.reduceTransparencyEnabled = reduceTrans;
    NSAppearance *app =
        [NSAppearance appearanceNamed:(dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua)];
    self.appearance = app;

    if (app) {
        [NSAppearance setCurrentAppearance:app];
        if (NSApp && ![[NSApp appearance] isEqual:app]) {
            [NSApp setAppearance:app];
        }
    }

    /* Canonical semantic AppKit NSColor tokens — zero hardcoded RGB palette tables. */
    self.windowBackground = [NSColor windowBackgroundColor];
    self.sidebarBackground = [NSColor underPageBackgroundColor];
    self.detailBackground = [NSColor windowBackgroundColor];
    self.cardBackground = [NSColor controlBackgroundColor];
    self.cardBorder = [NSColor separatorColor];
    self.dividerColor = [NSColor separatorColor];
    self.primaryText = [NSColor labelColor];
    self.secondaryText = [NSColor secondaryLabelColor];
    self.accentColor = [NSColor controlAccentColor];
    self.selectedRowBackground = [NSColor controlAccentColor];
    self.selectedRowText = [NSColor whiteColor];
    self.bannerBackground =
        [[NSColor systemOrangeColor] colorWithAlphaComponent:(dark ? 0.22 : 0.14)];
    self.bannerText = [NSColor labelColor];
}

- (void)applyDark:(BOOL)dark {
    [self _applyDark:dark
                   themeId:[SSTheme harmonyThemeId]
               themeFamily:[SSTheme harmonyThemeFamily]
               accentIndex:[SSTheme harmonyAccentColor]
                glassStyle:[SSTheme glassStyle]
        reduceTransparency:[SSTheme isReduceTransparencyEnabled]];
}

+ (instancetype)currentTheme {
    if (!gCurrentTheme) {
        gCurrentTheme = [[SSTheme alloc] init];
        [gCurrentTheme applyDark:[self isDarkMode]];
    }
    return gCurrentTheme;
}

+ (NSAppearance *)currentAppearance {
    return [self currentTheme].appearance;
}

+ (void)applyAppearanceToWindow:(NSWindow *)window {
    NSAppearance *app = [self currentAppearance];
    if (!app)
        return;
    [NSAppearance setCurrentAppearance:app];
    if (NSApp && ![[NSApp appearance] isEqual:app]) {
        [NSApp setAppearance:app];
    }
    if (window) {
        if (![[window appearance] isEqual:app]) {
            [window setAppearance:app];
        }
        NSView *content = [window contentView];
        if (content && [content respondsToSelector:@selector(setAppearance:)] &&
            ![[content appearance] isEqual:app]) {
            [content setAppearance:app];
        }
    }
}

+ (NSColor *)titlebarBackgroundColor {
    SSTheme *theme = [self currentTheme];
    NSString *tid = theme.themeId ?: @"modern";
    NSInteger acc = theme.accentIndex;
    BOOL dark = theme.dark;

    static NSColor *sCachedColor = nil;
    static NSString *sCachedTid = nil;
    static NSInteger sCachedAcc = -1;
    static BOOL sCachedDark = NO;
    if (sCachedColor != nil && sCachedDark == dark && sCachedAcc == acc &&
        sCachedTid != nil && [sCachedTid isEqualToString:tid]) {
        return sCachedColor;
    }

    double r = dark ? 0.129 : 0.937;
    double g = dark ? 0.122 : 0.925;
    double b = dark ? 0.110 : 0.898;
    double a = 1.0;
    static bool (*copyColorId)(const char *, int, int, const char *, double *, double *, double *,
                               double *) = NULL;
    static BOOL resolved = NO;
    if (!resolved) {
        resolved = YES;
        copyColorId = (bool (*)(const char *, int, int, const char *, double *, double *, double *,
                                double *))SSResolveCoreUISymbol("CUIHarmonyThemeCopyColorForId");
    }
    if (copyColorId) {
        copyColorId([tid UTF8String], dark ? 1 : 0, (int)acc,
                    "titlebarBackgroundColor", &r, &g, &b, &a);
    }
    NSColor *c = [NSColor colorWithSRGBRed:(CGFloat)r green:(CGFloat)g blue:(CGFloat)b alpha:(CGFloat)a];
    sCachedColor = c;
    sCachedTid = [tid copy];
    sCachedAcc = acc;
    sCachedDark = dark;
    return c;
}

+ (NSColor *)gridBandBackgroundColorAtIndex:(NSUInteger)index {
    BOOL dark = [self currentTheme].dark;
    BOOL odd = (index % 2) == 1;
    if (dark) {
        return odd ? [NSColor colorWithSRGBRed:0.098 green:0.094 blue:0.086 alpha:1.0]
                   : [NSColor colorWithSRGBRed:0.118 green:0.114 blue:0.106 alpha:1.0];
    }
    return odd ? [NSColor colorWithSRGBRed:0.918 green:0.902 blue:0.867 alpha:1.0]
               : [NSColor colorWithSRGBRed:0.949 green:0.937 blue:0.910 alpha:1.0];
}

+ (void)refreshFromSystem {
    if (![NSThread isMainThread]) {
        dispatch_async(dispatch_get_main_queue(), ^{
            [self refreshFromSystem];
        });
        return;
    }
    SSTheme *theme = [self currentTheme];
    BOOL newDark = [self isDarkMode];
    NSString *newTid = [self harmonyThemeId];
    NSInteger newFam = [self harmonyThemeFamily];
    NSInteger newAcc = [self harmonyAccentColor];
    NSInteger newGlass = [self glassStyle];
    BOOL newRedTrans = [self isReduceTransparencyEnabled];
    NSAppearance *expectedApp =
        [NSAppearance appearanceNamed:(newDark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua)];
    BOOL appOutOfSync = (NSApp && expectedApp && ![[NSApp appearance] isEqual:expectedApp]);
    BOOL tidSame = (theme.themeId && [theme.themeId isEqualToString:newTid]);
    if (newDark == theme.dark && tidSame && newFam == theme.themeFamily &&
        newAcc == theme.accentIndex && newGlass == theme.glassStyle &&
        newRedTrans == theme.reduceTransparencyEnabled && !appOutOfSync) {
        return;
    }
    [theme _applyDark:newDark
                   themeId:newTid
               themeFamily:newFam
               accentIndex:newAcc
                glassStyle:newGlass
        reduceTransparency:newRedTrans];
    [[NSNotificationCenter defaultCenter] postNotificationName:SSThemeChangedNotification
                                                        object:theme];
}

+ (void)refreshWithExplicitDarkMode:(BOOL)dark {
    if (![NSThread isMainThread]) {
        dispatch_async(dispatch_get_main_queue(), ^{
            [self refreshWithExplicitDarkMode:dark];
        });
        return;
    }
    SSTheme *theme = [self currentTheme];
    [theme applyDark:dark];
    [[NSNotificationCenter defaultCenter] postNotificationName:SSThemeChangedNotification
                                                        object:theme];
}

@end

@implementation SSFlippedView

- (BOOL)isFlipped {
    return YES;
}

- (BOOL)isOpaque {
    return (self.fillColor != nil && self.cornerRadius <= 0.0 &&
            [self.fillColor alphaComponent] >= 0.999);
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (void)mouseDown:(NSEvent *)event {
    (void)event;
}

- (void)mouseUp:(NSEvent *)event {
    (void)event;
}

- (void)rightMouseDown:(NSEvent *)event {
    (void)event;
}

- (void)rightMouseUp:(NSEvent *)event {
    (void)event;
}

- (void)drawRect:(NSRect)dirtyRect {
    NSRect bounds = [self bounds];
    if (self.fillColor) {
        [self.fillColor setFill];
        if (self.cornerRadius > 0.0) {
            NSRect inset = NSInsetRect(bounds, 0.5, 0.5);
            CGFloat r = MIN(self.cornerRadius, MIN(inset.size.width, inset.size.height) * 0.5);
            if ([self.fillColor alphaComponent] >= 0.999 && inset.size.width > r * 2.0 &&
                inset.size.height > r * 2.0) {
                /* Fast opaque rounded-rect fill: 3 NSRectFill strips + 4 small corner ovals
                   avoids software Bezier scanlining across hundreds of thousands of interior
                   pixels on Retina displays. */
                NSRectFill(NSMakeRect(inset.origin.x, inset.origin.y + r, inset.size.width,
                                      inset.size.height - r * 2.0));
                NSRectFill(
                    NSMakeRect(inset.origin.x + r, inset.origin.y, inset.size.width - r * 2.0, r));
                NSRectFill(NSMakeRect(inset.origin.x + r, NSMaxY(inset) - r,
                                      inset.size.width - r * 2.0, r));
                CGFloat d = r * 2.0;
                [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(inset.origin.x, inset.origin.y,
                                                                   d, d)] fill];
                [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(NSMaxX(inset) - d,
                                                                   inset.origin.y, d, d)] fill];
                [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(inset.origin.x,
                                                                   NSMaxY(inset) - d, d, d)] fill];
                [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(NSMaxX(inset) - d,
                                                                   NSMaxY(inset) - d, d, d)] fill];
            } else {
                NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:inset
                                                                     xRadius:r
                                                                     yRadius:r];
                [path fill];
            }
            if (self.borderColor) {
                NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:inset
                                                                     xRadius:r
                                                                     yRadius:r];
                [self.borderColor setStroke];
                [path setLineWidth:(self.borderWidth > 0.0 ? self.borderWidth : 1.0)];
                [path stroke];
            }
        } else {
            NSRect fillRect = NSIntersectionRect(bounds, dirtyRect);
            if (!NSIsEmptyRect(fillRect)) {
                if ([self.fillColor alphaComponent] >= 0.999) {
                    NSRectFill(fillRect);
                } else {
                    NSRectFillUsingOperation(fillRect, NSCompositingOperationSourceOver);
                }
            }
            if (self.borderColor) {
                [self.borderColor setStroke];
                NSFrameRect(bounds);
            }
        }
    } else if (self.borderColor) {
        NSRect inset = NSInsetRect(bounds, 0.5, 0.5);
        NSBezierPath *path = (self.cornerRadius > 0.0)
                                 ? [NSBezierPath bezierPathWithRoundedRect:inset
                                                                   xRadius:self.cornerRadius
                                                                   yRadius:self.cornerRadius]
                                 : [NSBezierPath bezierPathWithRect:inset];
        [self.borderColor setStroke];
        [path setLineWidth:(self.borderWidth > 0.0 ? self.borderWidth : 1.0)];
        [path stroke];
    }
}

@end
