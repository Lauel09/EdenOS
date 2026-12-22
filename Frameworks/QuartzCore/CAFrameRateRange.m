/* SPDX-License-Identifier: MPL-2.0 */
#import <QuartzCore/CAFrameRateRange.h>

/* CAFrameRateRangeDefault is defined and exported in CADisplayLink.m. */

CAFrameRateRange CAFrameRateRangeMake(float minimum,
                                      float maximum,
                                      float preferred) {
    CAFrameRateRange range;
    range.minimum = minimum;
    range.maximum = maximum;
    range.preferred = preferred;
    return range;
}

bool CAFrameRateRangeIsEqualToRange(CAFrameRateRange range,
                                    CAFrameRateRange other) {
    return (range.minimum == other.minimum) &&
           (range.maximum == other.maximum) &&
           (range.preferred == other.preferred);
}
