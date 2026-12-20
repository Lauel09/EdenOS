/* SPDX-License-Identifier: MPL-2.0 */
#import "SSTheme.h"
#import <CoreFoundation/CoreFoundation.h>

NSString *const SSThemeChangedNotification = @"SSThemeChangedNotification";
NSString *const SSAppleInterfaceThemeChangedNotification = @"AppleInterfaceThemeChangedNotification";
NSString *const SSDesktopPictureChangedNotification = @"com.apple.desktop.pictureChanged";

static SSTheme *gCurrentTheme = nil;

NSImage *SSSystemSymbolImage(NSString *symbolName, CGFloat pointSize, NSColor *tintColor) {
    if (!symbolName || symbolName.length == 0) return nil;
    if (![NSImage respondsToSelector:@selector(imageWithSystemSymbolName:accessibilityDescription:)]) {
        return nil;
    }
    NSImage *base = [NSImage imageWithSystemSymbolName:symbolName accessibilityDescription:symbolName];
    if (!base) return nil;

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
                        NSImageSymbolConfiguration *merged = [cfg performSelector:applySel withObject:colorCfg];
#pragma clang diagnostic pop
                        if (merged) cfg = merged;
                    }
                }
            }
        }
        NSImage *configured = [base imageWithSymbolConfiguration:cfg];
        if (configured) return configured;
    }
    return base;
}

@interface SSTheme ()
@property (nonatomic, readwrite) BOOL dark;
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
    CFPreferencesSynchronize(kCFPreferencesAnyApplication,
                             kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFPropertyListRef val = CFPreferencesCopyValue(CFSTR("AppleInterfaceStyle"),
                                                   kCFPreferencesAnyApplication,
                                                   kCFPreferencesCurrentUser,
                                                   kCFPreferencesAnyHost);
    BOOL isDark = NO;
    if (val != NULL) {
        if (CFGetTypeID(val) == CFStringGetTypeID()) {
            isDark = (CFStringCompare((CFStringRef)val, CFSTR("Dark"), kCFCompareCaseInsensitive) == kCFCompareEqualTo);
        }
        CFRelease(val);
    }
    return isDark;
}

- (void)applyDark:(BOOL)dark {
    self.dark = dark;
    NSAppearance *app = [NSAppearance appearanceNamed:(dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua)];
    self.appearance = app;

    if (app) {
        [NSAppearance setCurrentAppearance:app];
        if (NSApp) {
            [NSApp setAppearance:app];
        }
    }

    /* Canonical semantic AppKit NSColor tokens — zero hardcoded RGB palette tables. */
    self.windowBackground      = [NSColor windowBackgroundColor];
    self.sidebarBackground     = [NSColor underPageBackgroundColor];
    self.detailBackground      = [NSColor windowBackgroundColor];
    self.cardBackground        = [NSColor controlBackgroundColor];
    self.cardBorder            = [NSColor separatorColor];
    self.dividerColor          = [NSColor separatorColor];
    self.primaryText           = [NSColor labelColor];
    self.secondaryText         = [NSColor secondaryLabelColor];
    self.accentColor           = [NSColor controlAccentColor];
    self.selectedRowBackground = [NSColor controlAccentColor];
    self.selectedRowText       = [NSColor whiteColor];
    self.bannerBackground      = [[NSColor systemOrangeColor] colorWithAlphaComponent:(dark ? 0.22 : 0.14)];
    self.bannerText            = [NSColor labelColor];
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
    if (!app) return;
    [NSAppearance setCurrentAppearance:app];
    if (NSApp) {
        [NSApp setAppearance:app];
    }
    if (window) {
        [window setAppearance:app];
    }
}

+ (void)refreshFromSystem {
    SSTheme *theme = [self currentTheme];
    [theme applyDark:[self isDarkMode]];
    [[NSNotificationCenter defaultCenter] postNotificationName:SSThemeChangedNotification object:theme];
}

+ (void)refreshWithExplicitDarkMode:(BOOL)dark {
    SSTheme *theme = [self currentTheme];
    [theme applyDark:dark];
    [[NSNotificationCenter defaultCenter] postNotificationName:SSThemeChangedNotification object:theme];
}

@end

@implementation SSFlippedView

- (BOOL)isFlipped {
    return YES;
}

- (BOOL)isOpaque {
    return NO;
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
            ? [NSBezierPath bezierPathWithRoundedRect:inset xRadius:self.cornerRadius yRadius:self.cornerRadius]
            : [NSBezierPath bezierPathWithRect:inset];
        [self.borderColor setStroke];
        [path setLineWidth:(self.borderWidth > 0.0 ? self.borderWidth : 1.0)];
        [path stroke];
    }
}

@end
