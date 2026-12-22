/* SPDX-License-Identifier: MPL-2.0 */
#pragma once

#include <QuartzCore/CABase.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

struct CAFrameRateRange {
    float minimum;
    float maximum;
    float preferred;
};

typedef struct CAFrameRateRange CAFrameRateRange;

CA_EXPORT const CAFrameRateRange CAFrameRateRangeDefault;

CA_EXPORT CAFrameRateRange CAFrameRateRangeMake(float minimum,
                                                float maximum,
                                                float preferred);

CA_EXPORT bool CAFrameRateRangeIsEqualToRange(CAFrameRateRange range,
                                              CAFrameRateRange other);

#ifdef __cplusplus
}
#endif
