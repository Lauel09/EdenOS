/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/NSGestureRecognizer.h>

@interface NSPanGestureRecognizer : NSGestureRecognizer {
    NSUInteger _buttonMask;
    NSInteger _numberOfTouchesRequired;
    NSPoint _initialLocationInWindow;
    NSPoint _translationInWindow;
    NSPoint _velocityInWindow;
    NSTimeInterval _lastEventTimestamp;
    BOOL _trackingPan;
}

- (NSUInteger)buttonMask;
- (void)setButtonMask:(NSUInteger)buttonMask;

- (NSInteger)numberOfTouchesRequired;
- (void)setNumberOfTouchesRequired:(NSInteger)count;

- (NSPoint)translationInView:(NSView *)view;
- (void)setTranslation:(NSPoint)translation inView:(NSView *)view;
- (NSPoint)velocityInView:(NSView *)view;

@end
