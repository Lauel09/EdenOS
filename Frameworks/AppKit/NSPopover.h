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

typedef NSString *NSPopoverCloseReasonValue;

APPKIT_EXPORT NSString *const NSPopoverCloseReasonKey;
APPKIT_EXPORT NSPopoverCloseReasonValue const NSPopoverCloseReasonStandard;
APPKIT_EXPORT NSPopoverCloseReasonValue const NSPopoverCloseReasonDetachToWindow;

APPKIT_EXPORT NSString *const NSPopoverWillShowNotification;
APPKIT_EXPORT NSString *const NSPopoverDidShowNotification;
APPKIT_EXPORT NSString *const NSPopoverWillCloseNotification;
APPKIT_EXPORT NSString *const NSPopoverDidCloseNotification;

@class NSPopover;

@protocol NSPopoverDelegate <NSObject>
@optional
- (BOOL)popoverShouldClose:(NSPopover *)popover;
- (BOOL)popoverShouldDetach:(NSPopover *)popover;
- (void)popoverDidDetach:(NSPopover *)popover;
- (NSWindow *)detachableWindowForPopover:(NSPopover *)popover;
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
    BOOL _hasFullSizeContent;
    BOOL _observingDismissal;
    id<NSPopoverDelegate> _delegate;
    NSAppearance *_appearance;
    NSRect _positioningRect;
    NSRectEdge _preferredEdge;
    NSRectEdge _effectiveEdge;
    NSView *_positioningView; /* non-retained */
    NSWindow *_popoverWindow;
    NSWindow *_detachedWindow;
}

@property (retain) NSViewController *contentViewController;
@property NSSize contentSize;
@property NSPopoverBehavior behavior;
@property BOOL animates;
@property (readonly, getter=isShown) BOOL shown;
@property (readonly, getter=isDetached) BOOL detached;
@property (assign) id<NSPopoverDelegate> delegate;
@property (retain) NSAppearance *appearance;
@property (readonly, retain) NSAppearance *effectiveAppearance;
@property NSRect positioningRect;
@property BOOL hasFullSizeContent;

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

- (BOOL)hasFullSizeContent;
- (void)setHasFullSizeContent:(BOOL)flag;

- (void)showRelativeToRect:(NSRect)positioningRect
                    ofView:(NSView *)positioningView
             preferredEdge:(NSRectEdge)preferredEdge;

- (void)performClose:(id)sender;
- (void)close;

@end
