/* SPDX-License-Identifier: MPL-2.0 */
/* DCAppAttestService interface matching macOS DeviceCheck. */

#ifndef DEVICECHECK_DCAPPATTESTSERVICE_H
#define DEVICECHECK_DCAPPATTESTSERVICE_H

#import <Foundation/Foundation.h>

#ifndef _DC_EXPORT
#define _DC_EXPORT __attribute__((visibility("default")))
#endif

NS_ASSUME_NONNULL_BEGIN

_DC_EXPORT
@interface DCAppAttestService : NSObject

@property (class, readonly) DCAppAttestService *sharedService;
@property (getter=isSupported, readonly) BOOL supported;

- (void)generateKeyWithCompletionHandler:
    (void (^)(NSString *_Nullable keyId, NSError *_Nullable error))completionHandler;
- (void)attestKey:(NSString *)keyId
       clientDataHash:(NSData *)clientDataHash
    completionHandler:
        (void (^)(NSData *_Nullable attestationObject, NSError *_Nullable error))completionHandler;
- (void)generateAssertion:(NSString *)keyId
           clientDataHash:(NSData *)clientDataHash
        completionHandler:
            (void (^)(NSData *_Nullable assertionObject,
                      NSError *_Nullable error))completionHandler;

@end

NS_ASSUME_NONNULL_END

#endif /* DEVICECHECK_DCAPPATTESTSERVICE_H */
