/* SPDX-License-Identifier: MPL-2.0 */
/* NSPressGestureRecognizer — press-and-hold gesture recognizer. */
#ifndef EDEN_NS_PRESS_GESTURE_RECOGNIZER_H
#define EDEN_NS_PRESS_GESTURE_RECOGNIZER_H

#import "NSGestureRecognizer.h"

NS_ASSUME_NONNULL_BEGIN

@interface NSPressGestureRecognizer : NSGestureRecognizer
@property NSTimeInterval minimumPressDuration;
@property CGFloat allowableMovement;
@property NSUInteger buttonMask;
@property NSInteger numberOfTouchesRequired;
@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_PRESS_GESTURE_RECOGNIZER_H */
