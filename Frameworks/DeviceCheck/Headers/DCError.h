/* SPDX-License-Identifier: MPL-2.0 */
/* DeviceCheck error domain and codes matching macOS MacOSX.sdk. */

#ifndef DEVICECHECK_DCERROR_H
#define DEVICECHECK_DCERROR_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

extern NSString *const DCErrorDomain;

#ifdef NS_ERROR_ENUM
typedef NS_ERROR_ENUM(DCErrorDomain, DCError) {
#else
typedef NS_ENUM(NSInteger, DCError) {
#endif
    DCErrorUnknownSystemFailure = 0,
    DCErrorFeatureUnsupported = 1,
    DCErrorInvalidInput = 2,
    DCErrorInvalidKey = 3,
    DCErrorServerUnavailable = 4,
};

NS_ASSUME_NONNULL_END

#endif /* DEVICECHECK_DCERROR_H */
