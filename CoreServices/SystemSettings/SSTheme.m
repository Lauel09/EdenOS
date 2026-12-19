/* SPDX-License-Identifier: MPL-2.0 */
#import "SSTheme.h"
#import <CoreFoundation/CoreFoundation.h>

NSString *const SSThemeChangedNotification = @"SSThemeChangedNotification";
NSString *const SSAppleInterfaceThemeChangedNotification = @"AppleInterfaceThemeChangedNotification";
NSString *const SSDesktopPictureChangedNotification = @"com.apple.desktop.pictureChanged";

static SSTheme *gCurrentTheme = nil;

@interface SSTheme ()
@property (nonatomic, readwrite) BOOL dark;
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
    if (dark) {
        self.windowBackground      = [NSColor colorWithCalibratedRed:0.11 green:0.12 blue:0.14 alpha:1.0];
        self.sidebarBackground     = [NSColor colorWithCalibratedRed:0.14 green:0.15 blue:0.18 alpha:1.0];
        self.detailBackground      = [NSColor colorWithCalibratedRed:0.11 green:0.12 blue:0.14 alpha:1.0];
        self.cardBackground        = [NSColor colorWithCalibratedRed:0.16 green:0.17 blue:0.20 alpha:1.0];
        self.cardBorder            = [NSColor colorWithCalibratedRed:0.26 green:0.27 blue:0.31 alpha:1.0];
        self.dividerColor          = [NSColor colorWithCalibratedRed:0.24 green:0.25 blue:0.29 alpha:1.0];
        self.primaryText           = [NSColor colorWithCalibratedRed:0.94 green:0.95 blue:0.97 alpha:1.0];
        self.secondaryText         = [NSColor colorWithCalibratedRed:0.64 green:0.67 blue:0.73 alpha:1.0];
        self.accentColor           = [NSColor colorWithCalibratedRed:0.20 green:0.54 blue:0.98 alpha:1.0];
        self.selectedRowBackground = [NSColor colorWithCalibratedRed:0.18 green:0.46 blue:0.88 alpha:1.0];
        self.selectedRowText       = [NSColor whiteColor];
        self.bannerBackground      = [NSColor colorWithCalibratedRed:0.26 green:0.21 blue:0.10 alpha:1.0];
        self.bannerText            = [NSColor colorWithCalibratedRed:1.00 green:0.86 blue:0.52 alpha:1.0];
    } else {
        self.windowBackground      = [NSColor colorWithCalibratedRed:0.95 green:0.95 blue:0.97 alpha:1.0];
        self.sidebarBackground     = [NSColor colorWithCalibratedRed:0.91 green:0.92 blue:0.94 alpha:1.0];
        self.detailBackground      = [NSColor colorWithCalibratedRed:0.96 green:0.96 blue:0.97 alpha:1.0];
        self.cardBackground        = [NSColor colorWithCalibratedRed:1.00 green:1.00 blue:1.00 alpha:1.0];
        self.cardBorder            = [NSColor colorWithCalibratedRed:0.85 green:0.86 blue:0.89 alpha:1.0];
        self.dividerColor          = [NSColor colorWithCalibratedRed:0.82 green:0.83 blue:0.86 alpha:1.0];
        self.primaryText           = [NSColor colorWithCalibratedRed:0.11 green:0.12 blue:0.15 alpha:1.0];
        self.secondaryText         = [NSColor colorWithCalibratedRed:0.40 green:0.42 blue:0.47 alpha:1.0];
        self.accentColor           = [NSColor colorWithCalibratedRed:0.00 green:0.48 blue:1.00 alpha:1.0];
        self.selectedRowBackground = [NSColor colorWithCalibratedRed:0.00 green:0.48 blue:1.00 alpha:1.0];
        self.selectedRowText       = [NSColor whiteColor];
        self.bannerBackground      = [NSColor colorWithCalibratedRed:1.00 green:0.95 blue:0.80 alpha:1.0];
        self.bannerText            = [NSColor colorWithCalibratedRed:0.45 green:0.29 blue:0.00 alpha:1.0];
    }
}

+ (instancetype)currentTheme {
    if (!gCurrentTheme) {
        gCurrentTheme = [[SSTheme alloc] init];
        [gCurrentTheme applyDark:[self isDarkMode]];
    }
    return gCurrentTheme;
}

+ (void)refreshFromSystem {
    SSTheme *theme = [self currentTheme];
    [theme applyDark:[self isDarkMode]];
    [[NSNotificationCenter defaultCenter] postNotificationName:SSThemeChangedNotification object:theme];
}

@end

@implementation SSFlippedView

- (BOOL)isFlipped {
    return YES;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect bounds = [self bounds];
    if (self.fillColor) {
        [self.fillColor setFill];
        if (self.cornerRadius > 0.0) {
            NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(bounds, 0.5, 0.5)
                                                                 xRadius:self.cornerRadius
                                                                 yRadius:self.cornerRadius];
            [path fill];
            if (self.borderColor) {
                [self.borderColor setStroke];
                [path setLineWidth:1.0];
                [path stroke];
            }
        } else {
            NSRectFill(bounds);
            if (self.borderColor) {
                [self.borderColor setStroke];
                NSFrameRect(bounds);
            }
        }
    }
}

@end
