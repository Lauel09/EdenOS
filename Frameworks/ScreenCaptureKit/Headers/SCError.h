/* SPDX-License-Identifier: MPL-2.0 */
/* ScreenCaptureKit error domain and codes matching macOS MacOSX.sdk. */

#ifndef SCREENCAPTUREKIT_SCERROR_H
#define SCREENCAPTUREKIT_SCERROR_H

#import <Foundation/Foundation.h>

extern NSString *const __nonnull SCStreamErrorDomain;

NS_ASSUME_NONNULL_BEGIN

#ifdef NS_ERROR_ENUM
typedef NS_ERROR_ENUM(SCStreamErrorDomain, SCStreamErrorCode) {
#else
typedef NS_ENUM(NSInteger, SCStreamErrorCode) {
#endif
    SCStreamErrorUserDeclined = -3801,
    SCStreamErrorFailedToStart = -3802,
    SCStreamErrorMissingEntitlements = -3803,
    SCStreamErrorFailedApplicationConnectionInvalid = -3804,
    SCStreamErrorFailedApplicationConnectionInterrupted = -3805,
    SCStreamErrorFailedNoMatchingApplicationContext = -3806,
    SCStreamErrorAttemptToStartStreamState = -3807,
    SCStreamErrorAttemptToStopStreamState = -3808,
    SCStreamErrorAttemptToUpdateFilterState = -3809,
    SCStreamErrorAttemptToConfigState = -3810,
    SCStreamErrorInternalError = -3811,
    SCStreamErrorInvalidParameter = -3812,
    SCStreamErrorNoWindowList = -3813,
    SCStreamErrorNoDisplayList = -3814,
    SCStreamErrorNoCaptureSource = -3815,
    SCStreamErrorRemovingStream = -3816,
    SCStreamErrorUserStopped = -3817,
    SCStreamErrorFailedToStartAudioCapture = -3818,
    SCStreamErrorFailedToStopAudioCapture = -3819,
    SCStreamErrorFailedToStartMicrophoneCapture = -3820,
    SCStreamErrorSystemStoppedStream = -3821,
};

NS_ASSUME_NONNULL_END

#endif /* SCREENCAPTUREKIT_SCERROR_H */
