/* SPDX-License-Identifier: MPL-2.0 */
#import <Cocoa/Cocoa.h>

extern NSString *const SSThemeChangedNotification;
extern NSString *const SSAppleInterfaceThemeChangedNotification;
extern NSString *const SSDesktopPictureChangedNotification;

@interface SSTheme : NSObject

+ (instancetype)currentTheme;
+ (BOOL)isDarkMode;
+ (void)refreshFromSystem;

@property (nonatomic, readonly) BOOL dark;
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

/* Flipped container view with themeable background and optional rounded card border. */
@interface SSFlippedView : NSView
@property (nonatomic, strong) NSColor *fillColor;
@property (nonatomic, strong) NSColor *borderColor;
@property (nonatomic, assign) CGFloat cornerRadius;
@end
