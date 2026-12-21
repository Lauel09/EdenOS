/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSView+LayoutHosting.h — AppKit NSView hosting hooks for SwiftUI
 * NSHostingView (CADisplayLink factory and NSViewController layout bridging).
 */

#import <AppKit/NSView.h>
#import <QuartzCore/CADisplayLink.h>

@class NSViewController;

NS_ASSUME_NONNULL_BEGIN

@interface NSView (LayoutHosting)

- (CADisplayLink *)displayLinkWithTarget:(id)target selector:(SEL)selector;

- (nullable NSViewController *)_eden_owningViewController;
- (void)_eden_setOwningViewController:(nullable NSViewController *)viewController;

@end

NS_ASSUME_NONNULL_END
