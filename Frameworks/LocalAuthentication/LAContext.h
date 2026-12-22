/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _LOCALAUTHENTICATION_LACONTEXT_H_
#define _LOCALAUTHENTICATION_LACONTEXT_H_

#import <Foundation/Foundation.h>
#import <LocalAuthentication/LABase.h>
#import <LocalAuthentication/LABiometryType.h>
#import <LocalAuthentication/LAPublicDefines.h>
#import <Security/Security.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, LAPolicy) {
    LAPolicyDeviceOwnerAuthenticationWithBiometrics =
        kLAPolicyDeviceOwnerAuthenticationWithBiometrics,
    LAPolicyDeviceOwnerAuthentication = kLAPolicyDeviceOwnerAuthentication,
    LAPolicyDeviceOwnerAuthenticationWithCompanion =
        kLAPolicyDeviceOwnerAuthenticationWithCompanion,
    LAPolicyDeviceOwnerAuthenticationWithBiometricsOrCompanion =
        kLAPolicyDeviceOwnerAuthenticationWithBiometricsOrCompanion,
    LAPolicyDeviceOwnerAuthenticationWithWristDetection =
        kLAPolicyDeviceOwnerAuthenticationWithWristDetection,
    LAPolicyDeviceOwnerAuthenticationWithWatch = LAPolicyDeviceOwnerAuthenticationWithCompanion,
    LAPolicyDeviceOwnerAuthenticationWithBiometricsOrWatch =
        LAPolicyDeviceOwnerAuthenticationWithBiometricsOrCompanion,
};

LA_EXTERN const NSTimeInterval LATouchIDAuthenticationMaximumAllowableReuseDuration;

typedef NS_ENUM(NSInteger, LACredentialType) {
    LACredentialTypeApplicationPassword = kLACredentialTypeApplicationPassword,
    LACredentialTypeSmartCardPIN = kLACredentialSmartCardPIN,
};

typedef NS_ENUM(NSInteger, LAAccessControlOperation) {
    LAAccessControlOperationCreateItem = kLAAccessControlOperationCreateItem,
    LAAccessControlOperationUseItem = kLAAccessControlOperationUseItem,
    LAAccessControlOperationCreateKey = kLAAccessControlOperationCreateKey,
    LAAccessControlOperationUseKeySign = kLAAccessControlOperationUseKeySign,
    LAAccessControlOperationUseKeyDecrypt = kLAAccessControlOperationUseKeyDecrypt,
    LAAccessControlOperationUseKeyKeyExchange = kLAAccessControlOperationUseKeyKeyExchange,
};

LA_EXPORT
@interface LAContext : NSObject {
@private
    BOOL _invalidated;
    NSTimeInterval _touchIDAuthenticationAllowableReuseDuration;
    NSString *_localizedFallbackTitle;
    NSString *_localizedCancelTitle;
    NSString *_localizedReason;
    BOOL _interactionNotAllowed;
    NSNumber *_maxBiometryFailures;
    NSMutableDictionary *_credentials;
}

- (BOOL)canEvaluatePolicy:(LAPolicy)policy error:(NSError *__autoreleasing _Nullable *)error;

- (void)evaluatePolicy:(LAPolicy)policy
       localizedReason:(NSString *)localizedReason
                 reply:(void (^)(BOOL success, NSError *_Nullable error))reply;

- (void)invalidate;

- (BOOL)setCredential:(nullable NSData *)credential type:(LACredentialType)type;

- (BOOL)isCredentialSet:(LACredentialType)type;

- (void)evaluateAccessControl:(SecAccessControlRef)accessControl
                    operation:(LAAccessControlOperation)operation
              localizedReason:(NSString *)localizedReason
                        reply:(void (^)(BOOL success, NSError *_Nullable error))reply;

@property (nonatomic, nullable, copy) NSString *localizedFallbackTitle;
@property (nonatomic, nullable, strong) NSNumber *maxBiometryFailures;
@property (nonatomic, nullable, copy) NSString *localizedCancelTitle;
@property (nonatomic) NSTimeInterval touchIDAuthenticationAllowableReuseDuration;
@property (nonatomic, copy) NSString *localizedReason;
@property (nonatomic) BOOL interactionNotAllowed;
@property (nonatomic, readonly) LABiometryType biometryType;
@property (nonatomic, nullable, readonly) NSData *evaluatedPolicyDomainState;

@end

NS_ASSUME_NONNULL_END

#endif /* _LOCALAUTHENTICATION_LACONTEXT_H_ */
