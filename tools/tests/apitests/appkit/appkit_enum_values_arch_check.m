/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Compile-time enum value checks for both arm64 and x86_64, AppKit and macOS SDK. */
#import <AppKit/AppKit.h>

#if defined(EDEN_GUEST_BUILD)
#define EDEN_BP_ELEMENT_MOVE NSMoveToBezierPathElement
#define EDEN_BP_ELEMENT_LINE NSLineToBezierPathElement
#define EDEN_BP_ELEMENT_CURVE NSCurveToBezierPathElement
#define EDEN_BP_ELEMENT_CLOSE NSClosePathBezierPathElement
#define EDEN_BP_CAP_BUTT NSButtLineCapStyle
#define EDEN_BP_CAP_ROUND NSRoundLineCapStyle
#define EDEN_BP_CAP_SQUARE NSSquareLineCapStyle
#define EDEN_BP_JOIN_MITER NSMiterLineJoinStyle
#define EDEN_BP_JOIN_ROUND NSRoundLineJoinStyle
#define EDEN_BP_JOIN_BEVEL NSBevelLineJoinStyle
#define EDEN_BP_WINDING_NONZERO NSNonZeroWindingRule
#define EDEN_BP_WINDING_EVENODD NSEvenOddWindingRule
#else
#define EDEN_BP_ELEMENT_MOVE NSBezierPathElementMoveTo
#define EDEN_BP_ELEMENT_LINE NSBezierPathElementLineTo
#define EDEN_BP_ELEMENT_CURVE NSBezierPathElementCurveTo
#define EDEN_BP_ELEMENT_CLOSE NSBezierPathElementClosePath
#define EDEN_BP_CAP_BUTT NSLineCapStyleButt
#define EDEN_BP_CAP_ROUND NSLineCapStyleRound
#define EDEN_BP_CAP_SQUARE NSLineCapStyleSquare
#define EDEN_BP_JOIN_MITER NSLineJoinStyleMiter
#define EDEN_BP_JOIN_ROUND NSLineJoinStyleRound
#define EDEN_BP_JOIN_BEVEL NSLineJoinStyleBevel
#define EDEN_BP_WINDING_NONZERO NSWindingRuleNonZero
#define EDEN_BP_WINDING_EVENODD NSWindingRuleEvenOdd
#endif

_Static_assert(EDEN_BP_ELEMENT_MOVE == 0, "NSBezierPathElement move value");
_Static_assert(EDEN_BP_ELEMENT_LINE == 1, "NSBezierPathElement line value");
_Static_assert(EDEN_BP_ELEMENT_CURVE == 2, "NSBezierPathElement curve value");
_Static_assert(EDEN_BP_ELEMENT_CLOSE == 3, "NSBezierPathElement close value");
_Static_assert(EDEN_BP_CAP_BUTT == 0 && EDEN_BP_CAP_ROUND == 1 && EDEN_BP_CAP_SQUARE == 2,
               "NSLineCapStyle values");
_Static_assert(EDEN_BP_JOIN_MITER == 0 && EDEN_BP_JOIN_ROUND == 1 && EDEN_BP_JOIN_BEVEL == 2,
               "NSLineJoinStyle values");
_Static_assert(EDEN_BP_WINDING_NONZERO == 0 && EDEN_BP_WINDING_EVENODD == 1,
               "NSWindingRule values");
_Static_assert(NSGradientDrawsBeforeStartingLocation == 1 &&
                   NSGradientDrawsAfterEndingLocation == 2,
               "NSGradientDrawingOptions values");
_Static_assert(NSTextListPrependEnclosingMarker == 1, "NSTextListOptions value");
_Static_assert(NSLeftTabStopType == 0 && NSRightTabStopType == 1 && NSCenterTabStopType == 2 &&
                   NSDecimalTabStopType == 3,
               "NSTextTabType values");
_Static_assert(NSTextAlignmentLeft == 0 && NSTextAlignmentJustified == 3 &&
                   NSTextAlignmentNatural == 4,
               "NSTextAlignment common values");
#if defined(__arm64__) || defined(__aarch64__)
_Static_assert(NSTextAlignmentCenter == 1 && NSTextAlignmentRight == 2,
               "arm64 NSTextAlignment values");
#else
_Static_assert(NSTextAlignmentRight == 1 && NSTextAlignmentCenter == 2,
               "x86_64 NSTextAlignment values");
#endif
_Static_assert(sizeof(NSBezierPathElement) == sizeof(NSUInteger) &&
                   sizeof(NSLineCapStyle) == sizeof(NSUInteger) &&
                   sizeof(NSLineJoinStyle) == sizeof(NSUInteger) &&
                   sizeof(NSWindingRule) == sizeof(NSUInteger) &&
                   sizeof(NSGradientDrawingOptions) == sizeof(NSUInteger) &&
                   sizeof(NSTextListOptions) == sizeof(NSUInteger) &&
                   sizeof(NSTextTabType) == sizeof(NSUInteger) &&
                   sizeof(NSTextAlignment) == sizeof(NSInteger),
               "enum underlying widths");

int main(void) {
    return 0;
}
