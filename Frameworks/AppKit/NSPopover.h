/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/NSResponder.h>
#import <AppKit/AppKitExport.h>
#import <Foundation/NSGeometry.h>

@class NSView, NSViewController, NSWindow, NSAppearance;

enum {
    NSPopoverAppearanceMinimal = 0,
    NSPopoverAppearanceHUD = 1,
};
typedef NSInteger NSPopoverAppearance;

enum {
    NSPopoverBehaviorApplicationDefined = 0,
    NSPopoverBehaviorTransient = 1,
    NSPopoverBehaviorSemitransient = 2,
};
typedef NSInteger NSPopoverBehavior;

APPKIT_EXPORT NSString *const NSPopoverCloseReasonKey;
APPKIT_EXPORT NSString *const NSPopoverCloseReasonStandard;
APPKIT_EXPORT NSString *const NSPopoverCloseReasonDetachToWindow;

APPKIT_EXPORT NSString *const NSPopoverWillShowNotification;
APPKIT_EXPORT NSString *const NSPopoverDidShowNotification;
APPKIT_EXPORT NSString *const NSPopoverWillCloseNotification;
APPKIT_EXPORT NSString *const NSPopoverDidCloseNotification;

@protocol NSPopoverDelegate <NSObject>
@optional
- (BOOL)popoverShouldClose:(id)popover;
- (BOOL)popoverShouldDetach:(id)popover;
- (void)popoverDidDetach:(id)popover;
- (NSWindow *)detachableWindowForPopover:(id)popover;
- (void)popoverWillShow:(NSNotification *)notification;
- (void)popoverDidShow:(NSNotification *)notification;
- (void)popoverWillClose:(NSNotification *)notification;
- (void)popoverDidClose:(NSNotification *)notification;
@end

@interface NSPopover : NSResponder <NSCoding> {
    NSViewController *_contentViewController;
    NSSize _contentSize;
    NSPopoverBehavior _behavior;
    BOOL _animates;
    BOOL _shown;
    BOOL _detached;
    id<NSPopoverDelegate> _delegate;
    NSAppearance *_appearance;
    NSRect _positioningRect;
    NSWindow *_popoverWindow;
}

- (NSViewController *)contentViewController;
- (void)setContentViewController:(NSViewController *)viewController;

- (NSSize)contentSize;
- (void)setContentSize:(NSSize)size;

- (NSPopoverBehavior)behavior;
- (void)setBehavior:(NSPopoverBehavior)behavior;

- (BOOL)animates;
- (void)setAnimates:(BOOL)flag;

- (BOOL)isShown;
- (BOOL)isDetached;

- (id<NSPopoverDelegate>)delegate;
- (void)setDelegate:(id<NSPopoverDelegate>)delegate;

- (NSAppearance *)appearance;
- (void)setAppearance:(NSAppearance *)appearance;
- (NSAppearance *)effectiveAppearance;

- (NSRect)positioningRect;
- (void)setPositioningRect:(NSRect)rect;

- (void)showRelativeToRect:(NSRect)positioningRect
                    ofView:(NSView *)positioningView
             preferredEdge:(NSRectEdge)preferredEdge;

- (void)performClose:(id)sender;
- (void)close;

@end
