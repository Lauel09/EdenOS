/* SPDX-License-Identifier: MPL-2.0 */
#import "SSTheme.h"
#import <CoreFoundation/CoreFoundation.h>

NSString *const SSThemeChangedNotification = @"SSThemeChangedNotification";
NSString *const SSAppleInterfaceThemeChangedNotification =
    @"AppleInterfaceThemeChangedNotification";
NSString *const SSDesktopPictureChangedNotification = @"com.apple.desktop.pictureChanged";

static SSTheme *gCurrentTheme = nil;

NSImage *SSSystemSymbolImage(NSString *symbolName, CGFloat pointSize, NSColor *tintColor) {
    if (!symbolName || symbolName.length == 0)
        return nil;
    if (![NSImage
            respondsToSelector:@selector(imageWithSystemSymbolName:accessibilityDescription:)]) {
        return nil;
    }
    NSImage *base = [NSImage imageWithSystemSymbolName:symbolName
                              accessibilityDescription:symbolName];
    if (!base)
        return nil;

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
            return configured;
    }
    return base;
}

@interface SSTheme ()
@property (nonatomic, readwrite) BOOL dark;
@property (nonatomic, readwrite) NSInteger themeFamily;
@property (nonatomic, readwrite) NSInteger accentIndex;
@property (nonatomic, readwrite) BOOL backdropBlurEnabled;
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

+ (NSInteger)harmonyThemeFamily {
    CFPreferencesSynchronize(CFSTR("org.edenos.Harmony"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    SEL refSel = NSSelectorFromString(@"_refreshSystemAppearance");
    if ([NSAppearance respondsToSelector:refSel]) {
        ((void (*)(id, SEL))[(id)[NSAppearance class] methodForSelector:refSel])(
            [NSAppearance class], refSel);
    }
    SEL sel = NSSelectorFromString(@"_harmonyThemeFamily");
    if ([NSAppearance respondsToSelector:sel]) {
        return ((NSInteger (*)(id, SEL))[(id)[NSAppearance class] methodForSelector:sel])(
            [NSAppearance class], sel);
    }
    CFPropertyListRef v = CFPreferencesCopyValue(CFSTR("ThemeFamily"), CFSTR("org.edenos.Harmony"),
                                                 kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    NSInteger fam = 0;
    if (v) {
        if (CFGetTypeID(v) == CFStringGetTypeID() &&
            CFStringCompare((CFStringRef)v, CFSTR("Classic"), kCFCompareCaseInsensitive) ==
                kCFCompareEqualTo) {
            fam = 1;
        }
        CFRelease(v);
    }
    return fam;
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

+ (BOOL)isBackdropBlurEnabled {
    CFPreferencesSynchronize(CFSTR("org.edenos.Harmony"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    SEL sel = NSSelectorFromString(@"_harmonyBackdropBlurEnabled");
    if ([NSAppearance respondsToSelector:sel]) {
        return ((BOOL (*)(id, SEL))[(id)[NSAppearance class] methodForSelector:sel])(
            [NSAppearance class], sel);
    }
    CFPropertyListRef v =
        CFPreferencesCopyValue(CFSTR("EnableBackdropBlur"), CFSTR("org.edenos.Harmony"),
                               kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    BOOL en = NO;
    if (v) {
        if (CFGetTypeID(v) == CFBooleanGetTypeID())
            en = CFBooleanGetValue((CFBooleanRef)v) ? YES : NO;
        CFRelease(v);
    }
    return en;
}

- (void)applyDark:(BOOL)dark {
    self.dark = dark;
    self.themeFamily = [SSTheme harmonyThemeFamily];
    self.accentIndex = [SSTheme harmonyAccentColor];
    self.backdropBlurEnabled = [SSTheme isBackdropBlurEnabled];
    NSAppearance *app =
        [NSAppearance appearanceNamed:(dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua)];
    self.appearance = app;

    if (app) {
        [NSAppearance setCurrentAppearance:app];
        if (NSApp) {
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
    if (NSApp) {
        [NSApp setAppearance:app];
    }
    if (window) {
        [window setAppearance:app];
    }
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
    NSInteger newFam = [self harmonyThemeFamily];
    NSInteger newAcc = [self harmonyAccentColor];
    BOOL newBlur = [self isBackdropBlurEnabled];
    if (newDark == theme.dark && newFam == theme.themeFamily && newAcc == theme.accentIndex &&
        newBlur == theme.backdropBlurEnabled) {
        return;
    }
    [theme applyDark:newDark];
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
    return NO;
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
    (void)dirtyRect;
    NSRect bounds = [self bounds];
    if (self.fillColor) {
        [self.fillColor setFill];
        if (self.cornerRadius > 0.0) {
            NSRect inset = NSInsetRect(bounds, 0.5, 0.5);
            NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:inset
                                                                 xRadius:self.cornerRadius
                                                                 yRadius:self.cornerRadius];
            [path fill];
            if (self.borderColor) {
                [self.borderColor setStroke];
                [path setLineWidth:(self.borderWidth > 0.0 ? self.borderWidth : 1.0)];
                [path stroke];
            }
        } else {
            NSRectFillUsingOperation(bounds, NSCompositingOperationSourceOver);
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
