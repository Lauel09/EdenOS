/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSAppearance.h — Public AppKit appearance & customization protocol
 * Copyright (C) 2026 EdenOS Contributors
 */

#import <Foundation/Foundation.h>
#import <AppKit/AppKitExport.h>

typedef NSString *NSAppearanceName;

APPKIT_EXPORT NSAppearanceName const NSAppearanceNameAqua;
APPKIT_EXPORT NSAppearanceName const NSAppearanceNameDarkAqua;
APPKIT_EXPORT NSAppearanceName const NSAppearanceNameVibrantLight;
APPKIT_EXPORT NSAppearanceName const NSAppearanceNameVibrantDark;
APPKIT_EXPORT NSAppearanceName const NSAppearanceNameAccessibilityHighContrastAqua;
APPKIT_EXPORT NSAppearanceName const NSAppearanceNameAccessibilityHighContrastDarkAqua;
APPKIT_EXPORT NSAppearanceName const NSAppearanceNameAccessibilityHighContrastVibrantLight;
APPKIT_EXPORT NSAppearanceName const NSAppearanceNameAccessibilityHighContrastVibrantDark;

@interface NSAppearance : NSObject {
    NSString *_name;
}

@property (class, strong) NSAppearance *currentAppearance;
@property (class, readonly, strong) NSAppearance *currentDrawingAppearance;

@property (readonly, copy) NSAppearanceName name;
@property (readonly) BOOL allowsVibrancy;

+ (NSAppearance *)appearanceNamed:(NSAppearanceName)name;
+ (NSAppearance *)currentAppearance;
+ (NSAppearance *)currentDrawingAppearance;
+ (void)setCurrentAppearance:(NSAppearance *)appearance;

- (instancetype)initWithName:(NSAppearanceName)name;
- (NSAppearanceName)name;
- (BOOL)allowsVibrancy;
- (NSAppearanceName)bestMatchFromAppearancesWithNames:(NSArray *)appearances;
- (void)performAsCurrentDrawingAppearance:(void (^)(void))block;

@end

@protocol NSAppearanceCustomization <NSObject>

@property (strong) NSAppearance *appearance;
@property (readonly, strong) NSAppearance *effectiveAppearance;

- (NSAppearance *)appearance;
- (void)setAppearance:(NSAppearance *)appearance;
- (NSAppearance *)effectiveAppearance;

@end

/* Cached per-appearance control theme tokens populated once per theme generation. */
typedef struct NSHarmonyControlTheme {
    BOOL buttonClassic;
    BOOL menuClassic;
    BOOL popoverClassic;
    BOOL windowClassic;
    CGFloat controlCornerRadius;
    CGFloat menuCornerRadius;
    CGFloat popoverCornerRadius;
    CGFloat borderWidth;
    CGFloat buttonTop[4];
    CGFloat buttonBottom[4];
    CGFloat buttonPressedTop[4];
    CGFloat buttonPressedBottom[4];
    CGFloat buttonBorder[4];
    CGFloat buttonAccentTop[4];
    CGFloat buttonAccentBottom[4];
    CGFloat buttonAccentBorder[4];
    CGFloat checkTop[4];
    CGFloat checkBottom[4];
    CGFloat checkGlyph[4];
    CGFloat focusGlowInner[4];
    CGFloat focusGlowOuter[4];
    CGFloat menuBg[4];
    CGFloat menuSelTop[4];
    CGFloat menuSelBottom[4];
    CGFloat popoverBg[4];
    CGFloat switchOffTop[4];
    CGFloat switchOffBottom[4];
    CGFloat switchThumbTop[4];
    CGFloat switchThumbBottom[4];
    CGFloat titlebarTop[4];
    CGFloat titlebarBottom[4];
    CGFloat titlebarSep[4];
    CGFloat sidebarBg[4];
    CGFloat separator[4];
    CGFloat windowBg[4];
    CGFloat selContentBg[4];
    CGFloat unemphSelContentBg[4];
    CGFloat menuBarTop[4];
    CGFloat menuBarSep[4];
    CGFloat menuBarLabel[4];
    CGFloat menuBarSelTop[4];
    CGFloat menuBarSelText[4];
} NSHarmonyControlTheme;

/* EdenOS Harmony theme-engine hooks (values match CoreUI CUIHarmony* enums). */
@interface NSAppearance (EdenHarmony)
+ (void)_refreshSystemAppearance;
+ (NSAppearance *)_systemAppearance;
+ (NSInteger)_harmonyThemeFamily;
+ (NSString *)_harmonyThemeId;
+ (uint32_t)_harmonyThemeGeneration;
+ (CGFloat)_harmonyMenuBarHeight;
+ (CGFloat)_harmonyMenuBarSelectionRadius;
+ (CGFloat)_harmonyMenuBarSelectionInsetY;
+ (NSInteger)_harmonyAccent;
+ (BOOL)_harmonyBackdropBlurEnabled;
+ (BOOL)_harmonyIncreaseContrastEnabled;
- (NSInteger)_harmonyAppearanceCode;
+ (void)_getHarmonyControlTheme:(NSHarmonyControlTheme *)outTheme
                  forAppearance:(NSAppearance *)appearance;
@end
