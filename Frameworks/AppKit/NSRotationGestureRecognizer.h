/* SPDX-License-Identifier: MPL-2.0 */
/* NSRotationGestureRecognizer — rotation gesture recognizer in radians. */
#ifndef EDEN_NS_ROTATION_GESTURE_RECOGNIZER_H
#define EDEN_NS_ROTATION_GESTURE_RECOGNIZER_H

#import "NSGestureRecognizer.h"

NS_ASSUME_NONNULL_BEGIN

@interface NSRotationGestureRecognizer : NSGestureRecognizer
@property CGFloat rotation;
@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_ROTATION_GESTURE_RECOGNIZER_H */
