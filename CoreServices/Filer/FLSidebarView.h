// SPDX-License-Identifier: GPL-3.0-only
// Additional permission: LICENSES/EdenOS-app-exception.txt
// FLSidebarView.h -- Frosted NSVisualEffectView sidebar + shared semantic theme & CoreGlyphs helpers.

#import <Cocoa/Cocoa.h>
#import "FLFileModel.h"

extern NSString *const FLThemeChangedNotification;
extern NSString *const FLAppleInterfaceThemeChangedNotification;

BOOL FLIsDarkMode(void);
void FLApplyAppearance(BOOL dark, NSWindow * _Nullable window);
NSImage * _Nullable FLSystemSymbolImage(NSString *symbolName, CGFloat pointSize, NSColor * _Nullable tintColor);
NSColor *FLIconTintColor(FLIconCategory category);

@class FLSidebarView;

@protocol FLSidebarViewDelegate <NSObject>
- (void)sidebarView:(FLSidebarView *)sidebarView didSelectPath:(NSString *)path;
- (void)sidebarView:(FLSidebarView *)sidebarView didRequestEjectPath:(NSString *)path;
@end

@interface FLSidebarView : NSVisualEffectView

@property (nonatomic, weak, nullable) id<FLSidebarViewDelegate> delegate;
@property (nonatomic, copy, nullable) NSString *selectedPath;

- (void)reloadSidebar;
- (void)applyTheme;

@end
