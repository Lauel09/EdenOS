/*
 * A2-cgprobe - guest probe for CoreGraphics scroll-event ABI.
 * Host ground truth (reference Mac):
 *   Line units, wheel1=3    -> DeltaAxis1=3, FixedPt=3.0,  Point=30.0
 *   Pixel units, wheel1=25  -> DeltaAxis1=2, FixedPt=2.5,  Point=25.0
 *   CGEventSourceGetPixelsPerLine() == 10.0
 */
#include <CoreGraphics/CGGeometry.h>
#include <CoreGraphics/CGEvent.h>
#include <stdio.h>

int main(void)
{
    CGEventSourceRef src = CGEventSourceCreate(kCGEventSourceStatePrivate);
    printf("A2CG ppl=%.1f\n", CGEventSourceGetPixelsPerLine(src));
    CGEventRef line = CGEventCreateScrollWheelEvent(src, kCGScrollEventUnitLine, 1, 3);
    printf("A2CG line type=%u d=%lld f=%.1f p=%.1f\n",
           CGEventGetType(line),
           (long long)CGEventGetIntegerValueField(line, kCGScrollWheelEventDeltaAxis1),
           CGEventGetDoubleValueField(line, kCGScrollWheelEventFixedPtDeltaAxis1),
           CGEventGetDoubleValueField(line, kCGScrollWheelEventPointDeltaAxis1));
    CGEventRef pixel = CGEventCreateScrollWheelEvent(src, kCGScrollEventUnitPixel, 1, 25);
    printf("A2CG pixel type=%u d=%lld f=%.1f p=%.1f\n",
           CGEventGetType(pixel),
           (long long)CGEventGetIntegerValueField(pixel, kCGScrollWheelEventDeltaAxis1),
           CGEventGetDoubleValueField(pixel, kCGScrollWheelEventFixedPtDeltaAxis1),
           CGEventGetDoubleValueField(pixel, kCGScrollWheelEventPointDeltaAxis1));
    return 0;
}
