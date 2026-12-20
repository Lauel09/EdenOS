/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/NSGestureRecognizer.h>

@interface NSClickGestureRecognizer : NSGestureRecognizer {
    NSUInteger _buttonMask;
    NSInteger _numberOfClicksRequired;
    NSInteger _numberOfTouchesRequired;
    BOOL _trackingClick;
}

- (NSUInteger)buttonMask;
- (void)setButtonMask:(NSUInteger)buttonMask;

- (NSInteger)numberOfClicksRequired;
- (void)setNumberOfClicksRequired:(NSInteger)count;

- (NSInteger)numberOfTouchesRequired;
- (void)setNumberOfTouchesRequired:(NSInteger)count;

@end
