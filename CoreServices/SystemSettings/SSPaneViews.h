/* SPDX-License-Identifier: MPL-2.0 */
#import <Cocoa/Cocoa.h>

@protocol SSPaneController <NSObject>
- (NSView *)view;
- (void)reloadData;
- (void)applyTheme;
@optional
- (void)willDisappear;
@end

/* Base flipped pane view controller with macOS-style card builders. */
@interface SSBasePaneController : NSObject <SSPaneController>
@property (nonatomic, strong) NSView *rootView;
@property (nonatomic, copy) NSString *paneTitle;
@property (nonatomic, copy) NSString *paneSubtitle;
- (instancetype)initWithWidth:(CGFloat)width;
- (void)updateLayoutForWidth:(CGFloat)width;
- (void)rebuildUI;
@end

@interface SSAboutPaneController : SSBasePaneController
@end

@interface SSAppearancePaneController : SSBasePaneController
@end

@interface SSDisplaysPaneController : SSBasePaneController
@property (nonatomic, readonly) BOOL isRevertTimerActive;
@property (nonatomic, readonly) NSInteger revertCountdownSeconds;
- (void)triggerRevertTimerForPreviousMode:(id)prevMode previousScale:(double)prevScale;
- (void)confirmDisplayChange:(id)sender;
- (void)revertDisplayChange:(id)sender;
@end

@interface SSSoundPaneController : SSBasePaneController
@end

@interface SSNetworkPaneController : SSBasePaneController
@end

@interface SSKeyboardMousePaneController : SSBasePaneController
@end

@interface SSUsersPaneController : SSBasePaneController
@end

@interface SSPrivacyPaneController : SSBasePaneController
@end
