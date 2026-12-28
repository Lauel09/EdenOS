/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSAppKitModernAdditions.h -- Modern AppKit constants and classes for macOS ABI parity. */
#import <AppKit/AppKitExport.h>
#import <AppKit/NSView.h>
#import <AppKit/NSViewController.h>
#import <Foundation/Foundation.h>

@class NSColor, NSImage, NSToolbar;

/* Exported AppKit string constants */
APPKIT_EXPORT NSString *const NSAccessibilityLayoutChangedNotification;
APPKIT_EXPORT NSString *const NSAccessibilityRequiredAttribute;
APPKIT_EXPORT NSString *const NSImageHintCTM;
APPKIT_EXPORT NSString *const NSMenuDidBeginTrackingNotification;
APPKIT_EXPORT NSString *const NSWindowDidChangeBackingPropertiesNotification;
APPKIT_EXPORT NSString *const NSWorkspaceScreensDidSleepNotification;
APPKIT_EXPORT NSString *const NSWorkspaceScreensDidWakeNotification;

APPKIT_EXPORT NSArray *NSAccessibilityUnignoredChildren(NSArray *originalChildren);

/* NSAccessibilityRemoteUIElement */
@interface NSAccessibilityRemoteUIElement : NSObject {
    void *_elementRef;
    pid_t _processIdentifier;
    id _windowUIElement;
    id _topLevelUIElement;
    NSView *_presenterView;
}
+ (BOOL)isRemoteUIApp;
+ (void)setRemoteUIApp:(BOOL)flag;
+ (void)registerRemoteUIProcessIdentifier:(pid_t)pid;
+ (void)unregisterRemoteUIProcessIdentifier:(pid_t)pid;
+ (NSData *)remoteTokenForLocalUIElement:(id)element;
- (instancetype)initWithRemoteToken:(NSData *)token;
- (instancetype)initWithAXUIElement:(void *)element;
- (void *)AXUIElement;
- (pid_t)processIdentifier;
- (id)topLevelUIElement;
- (void)setTopLevelUIElement:(id)element;
- (id)windowUIElement;
- (void)setWindowUIElement:(id)element;
- (NSView *)presenterView;
- (void)setPresenterView:(NSView *)view;
- (BOOL)accessibilityIsIgnored;
- (NSArray *)accessibilityAttributeNames;
- (id)accessibilityAttributeValue:(NSString *)attribute;
- (BOOL)accessibilityIsAttributeSettable:(NSString *)attribute;
- (id)accessibilityHitTest:(NSPoint)point;
- (id)accessibilityFocusedUIElement;
@end

typedef NS_ENUM(NSInteger, NSTextLayoutOrientation) {
    NSTextLayoutOrientationHorizontal = 0,
    NSTextLayoutOrientationVertical = 1,
};

/* Writing Tools (macOS 15+) */
typedef NS_ENUM(NSInteger, NSWritingToolsBehavior) {
    NSWritingToolsBehaviorNone = -1,
    NSWritingToolsBehaviorDefault = 0,
    NSWritingToolsBehaviorComplete,
    NSWritingToolsBehaviorLimited,
};

typedef NS_OPTIONS(NSUInteger, NSWritingToolsResultOptions) {
    NSWritingToolsResultDefault = 0,
    NSWritingToolsResultPlainText = 1 << 0,
    NSWritingToolsResultRichText = 1 << 1,
    NSWritingToolsResultList = 1 << 2,
    NSWritingToolsResultTable = 1 << 3,
    NSWritingToolsResultPresentationIntent = 1 << 4,
};

/* NSGlassEffectContainerView */
@interface NSGlassEffectContainerView : NSView {
    NSView *_contentView;
    CGFloat _spacing;
}
- (NSView *)contentView;
- (void)setContentView:(NSView *)contentView;
- (CGFloat)spacing;
- (void)setSpacing:(CGFloat)spacing;
@end

/* NSSplitViewItemAccessoryViewController */
@interface NSSplitViewItemAccessoryViewController : NSViewController {
    BOOL _hidden;
    BOOL _automaticallyAppliesContentInsets;
}
- (BOOL)isHidden;
- (void)setHidden:(BOOL)hidden;
- (BOOL)automaticallyAppliesContentInsets;
- (void)setAutomaticallyAppliesContentInsets:(BOOL)flag;
@end

/* NSWritingToolsCoordinator */
typedef NS_ENUM(NSInteger, NSWritingToolsCoordinatorState) {
    NSWritingToolsCoordinatorStateInactive = 0,
    NSWritingToolsCoordinatorStateNoninteractive = 1,
    NSWritingToolsCoordinatorStateInteractiveResting = 2,
    NSWritingToolsCoordinatorStateInteractiveStreaming = 3
};

@interface NSWritingToolsCoordinator : NSObject {
    id _delegate;
    NSView *_view;
    NSView *_effectContainerView;
    NSView *_decorationContainerView;
    NSWritingToolsCoordinatorState _state;
    NSInteger _preferredBehavior;
    NSUInteger _preferredResultOptions;
    BOOL _includesTextListMarkers;
}
+ (BOOL)isWritingToolsAvailable;
- (instancetype)initWithDelegate:(id)delegate;
- (id)delegate;
- (NSView *)view;
- (NSView *)effectContainerView;
- (void)setEffectContainerView:(NSView *)view;
- (NSView *)decorationContainerView;
- (void)setDecorationContainerView:(NSView *)view;
- (NSWritingToolsCoordinatorState)state;
- (void)stopWritingTools;
- (NSInteger)preferredBehavior;
- (void)setPreferredBehavior:(NSInteger)behavior;
- (NSInteger)behavior;
- (NSUInteger)preferredResultOptions;
- (void)setPreferredResultOptions:(NSUInteger)options;
- (NSUInteger)resultOptions;
- (BOOL)includesTextListMarkers;
- (void)setIncludesTextListMarkers:(BOOL)flag;
- (void)updateRange:(NSRange)range
           withText:(NSAttributedString *)replacementText
             reason:(NSInteger)reason
    forContextWithIdentifier:(id)contextID;
- (void)updateForReflowedTextInContextWithIdentifier:(id)contextID;
@end
