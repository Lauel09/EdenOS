/* SPDX-License-Identifier: MPL-2.0 */
/* NSMagnificationGestureRecognizer — pinch magnification gesture recognizer. */
#ifndef EDEN_NS_MAGNIFICATION_GESTURE_RECOGNIZER_H
#define EDEN_NS_MAGNIFICATION_GESTURE_RECOGNIZER_H

#import "NSGestureRecognizer.h"

NS_ASSUME_NONNULL_BEGIN

@interface NSMagnificationGestureRecognizer : NSGestureRecognizer
@property CGFloat magnification;
@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_MAGNIFICATION_GESTURE_RECOGNIZER_H */
