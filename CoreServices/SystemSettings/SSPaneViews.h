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

/* Optional in-pane tab sections (Appearance: Theme / Desktop). count <= 1: no strip. */
- (NSUInteger)tabCount;
- (NSString *)tabTitleAtIndex:(NSUInteger)index;
- (NSUInteger)selectedTabIndex;
- (void)selectTabIndex:(NSUInteger)index;
@end

/* One UI font helper for every label, header, tile and control text. */
extern NSFont *SSUIFont(CGFloat size, NSFontWeight weight);

/* Cross-SDK pixel-accurate aligned label (shared by panes and the grid). */
@interface SSAlignedLabelView : NSView
@property (nonatomic, copy) NSString *text;
@property (nonatomic, strong) NSFont *font;
@property (nonatomic, strong) NSColor *textColor;
@property (nonatomic, assign) NSInteger alignMode; /* 0=left, 1=center, 2=right */
- (void)setStringValue:(NSString *)str;
@end

/* Key/value row used by every pane: the key (left) and value (right) must
 * share one vertical centre line (issue #100). */
extern void SSAddKeyValueRow(NSView *card, CGFloat y, CGFloat cardW, NSString *key, NSString *value,
                             BOOL addDivider);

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

@interface SSPowerPaneController : SSBasePaneController
@end

@interface SSDateTimePaneController : SSBasePaneController
@end

@interface SSDockPaneController : SSBasePaneController
@end
