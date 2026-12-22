/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _CORELOCATION_CLERROR_H_
#define _CORELOCATION_CLERROR_H_

#import <Foundation/Foundation.h>

#ifdef __cplusplus
#define CL_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define CL_EXTERN extern __attribute__((visibility("default")))
#endif

NS_ASSUME_NONNULL_BEGIN

CL_EXTERN NSString *const kCLErrorDomain;
CL_EXTERN NSString *const kCLErrorUserInfoAlternateRegionKey;

typedef NS_ENUM(NSInteger, CLError) {
    kCLErrorLocationUnknown = 0,
    kCLErrorDenied,
    kCLErrorNetwork,
    kCLErrorHeadingFailure,
    kCLErrorRegionMonitoringDenied,
    kCLErrorRegionMonitoringFailure,
    kCLErrorRegionMonitoringSetupDelayed,
    kCLErrorRegionMonitoringResponseDelayed,
    kCLErrorGeocodeFoundNoResult,
    kCLErrorGeocodeFoundPartialResult,
    kCLErrorGeocodeCanceled,
    kCLErrorDeferredFailed,
    kCLErrorDeferredNotUpdatingLocation,
    kCLErrorDeferredAccuracyTooLow,
    kCLErrorDeferredDistanceFiltered,
    kCLErrorDeferredCanceled,
    kCLErrorRangingUnavailable,
    kCLErrorRangingFailure,
    kCLErrorPromptDeclined,
    kCLErrorHistoricalLocationError
};

NS_ASSUME_NONNULL_END

#endif /* _CORELOCATION_CLERROR_H_ */
