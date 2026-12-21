/* SPDX-License-Identifier: MPL-2.0 */
/*
 * PKSignatureVerifier.h -- XAR CMS/X.509 package signature inspection via libxar + OpenSSL 3.5.
 * FREEDOM Policy: Transparently reports signature status and cert chain; NEVER blocks installation.
 */

#ifndef _PACKAGEKIT_PKSIGNATUREVERIFIER_H
#define _PACKAGEKIT_PKSIGNATUREVERIFIER_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, PKSignatureStatus) {
    PKSignatureStatusUnsigned = 0,
    PKSignatureStatusSignedTrusted = 1,
    PKSignatureStatusSignedUntrusted = 2,
    PKSignatureStatusSignedInvalid = 3,
};

@interface PKCertificateInfo : NSObject
@property (nonatomic, copy) NSString *commonName;
@property (nonatomic, copy) NSString *organization;
@property (nonatomic, copy) NSString *organizationalUnit;
@property (nonatomic, copy) NSString *notBefore;
@property (nonatomic, copy) NSString *notAfter;
@property (nonatomic, copy) NSString *sha256Fingerprint;
@property (nonatomic) BOOL isExpired;
@end

@interface PKSignatureInfo : NSObject
@property (nonatomic) PKSignatureStatus status;
@property (nonatomic, copy) NSString *statusDescription;
@property (nonatomic, copy) NSString *signatureType;
@property (nonatomic) BOOL signatureCryptographicallyValid;
@property (nonatomic, copy) NSArray *certificateChain;
- (NSString *)formattedReportForPackagePath:(NSString *)packagePath;
@end

@interface PKSignatureVerifier : NSObject
+ (PKSignatureInfo *)verifyPackageAtPath:(NSString *)packagePath;
@end

NS_ASSUME_NONNULL_END

#endif /* _PACKAGEKIT_PKSIGNATUREVERIFIER_H */
