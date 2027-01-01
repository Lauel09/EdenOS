/* SPDX-License-Identifier: MPL-2.0 */
#import <Cocoa/Cocoa.h>

extern NSString *const SSThemeChangedNotification;
extern NSString *const SSAppleInterfaceThemeChangedNotification;
extern NSString *const SSDesktopPictureChangedNotification;

/* Shared symbol loader with clean white/tinted support for macOS & EdenOS CoreGlyphs. */
NSImage *SSSystemSymbolImage(NSString *symbolName, CGFloat pointSize, NSColor *tintColor);

@interface SSTheme : NSObject

+ (instancetype)currentTheme;
+ (BOOL)isDarkMode;
+ (NSInteger)harmonyThemeFamily;
+ (NSString *)harmonyThemeId;
+ (NSArray<NSDictionary<NSString *, NSString *> *> *)installedThemes;
+ (BOOL)activeThemeSupportsOption:(NSString *)optionName;
+ (NSInteger)harmonyAccentColor;
+ (NSInteger)glassStyle;
+ (BOOL)isBackdropBlurEnabled;
+ (BOOL)isReduceTransparencyEnabled;
+ (void)refreshFromSystem;
+ (void)refreshWithExplicitDarkMode:(BOOL)dark;
+ (NSAppearance *)currentAppearance;
+ (void)applyAppearanceToWindow:(NSWindow *)window;
/* Exact Harmony titlebar fill (same token NSThemeFrame paints) for seamless
   in-window header rows, plus alternating grid band tints. */
+ (NSColor *)titlebarBackgroundColor;
+ (NSColor *)gridBandBackgroundColorAtIndex:(NSUInteger)index;

@property (nonatomic, readonly) BOOL dark;
@property (nonatomic, readonly) NSInteger themeFamily;
@property (nonatomic, readonly, copy) NSString *themeId;
@property (nonatomic, readonly) NSInteger accentIndex;
@property (nonatomic, readonly) NSInteger glassStyle;
@property (nonatomic, readonly) BOOL backdropBlurEnabled;
@property (nonatomic, readonly) BOOL reduceTransparencyEnabled;
@property (nonatomic, readonly, strong) NSAppearance *appearance;
@property (nonatomic, readonly) NSColor *windowBackground;
@property (nonatomic, readonly) NSColor *sidebarBackground;
@property (nonatomic, readonly) NSColor *detailBackground;
@property (nonatomic, readonly) NSColor *cardBackground;
@property (nonatomic, readonly) NSColor *cardBorder;
@property (nonatomic, readonly) NSColor *dividerColor;
@property (nonatomic, readonly) NSColor *primaryText;
@property (nonatomic, readonly) NSColor *secondaryText;
@property (nonatomic, readonly) NSColor *accentColor;
@property (nonatomic, readonly) NSColor *selectedRowBackground;
@property (nonatomic, readonly) NSColor *selectedRowText;
@property (nonatomic, readonly) NSColor *bannerBackground;
@property (nonatomic, readonly) NSColor *bannerText;

@end

/* Flipped container view with semantic background, optional rounded card border,
   and transparent pass-through when fillColor is nil (for NSVisualEffectView). */
@interface SSFlippedView : NSView
@property (nonatomic, strong) NSColor *fillColor;
@property (nonatomic, strong) NSColor *borderColor;
@property (nonatomic, assign) CGFloat cornerRadius;
@property (nonatomic, assign) CGFloat borderWidth;
@end
