/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _LOCALAUTHENTICATION_LABIOMETRYTYPE_H_
#define _LOCALAUTHENTICATION_LABIOMETRYTYPE_H_

#import <Foundation/Foundation.h>
#import <LocalAuthentication/LAPublicDefines.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, LABiometryType) {
    LABiometryTypeNone = kLABiometryTypeNone,
    LABiometryNone = LABiometryTypeNone,
    LABiometryTypeTouchID = kLABiometryTypeTouchID,
    LABiometryTypeFaceID = kLABiometryTypeFaceID,
    LABiometryTypeOpticID = kLABiometryTypeOpticID,
};

NS_ASSUME_NONNULL_END

#endif /* _LOCALAUTHENTICATION_LABIOMETRYTYPE_H_ */
