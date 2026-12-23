/* SPDX-License-Identifier: MPL-2.0 */
/* Clean-room, privacy-first DeviceCheck implementation (zero cloud phone-home).
 * Reports unsupported on non-attested/VM environments matching host macOS. */

#import "DeviceCheck.h"
#include <dispatch/dispatch.h>

NSString *const DCErrorDomain = @"com.apple.devicecheck.error";

static NSError *dc_unsupported_error(void) {
    return [NSError errorWithDomain:DCErrorDomain
                               code:DCErrorFeatureUnsupported
                           userInfo:@{
                               NSLocalizedDescriptionKey :
                                   @"DeviceCheck is unsupported on this device."
                           }];
}

static dispatch_queue_t dc_callback_queue(void) {
    static dispatch_queue_t s_queue = nil;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        s_queue = dispatch_queue_create("org.edenos.devicecheck", DISPATCH_QUEUE_SERIAL);
    });
    return s_queue;
}

/* ========================================================================
 * DCDevice
 * ======================================================================== */

@implementation DCDevice

+ (DCDevice *)currentDevice {
    static DCDevice *s_device = nil;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        s_device = [[DCDevice alloc] init];
    });
    return s_device;
}

- (BOOL)isSupported {
    return NO;
}

- (void)generateTokenWithCompletionHandler:
    (void (^)(NSData *_Nullable token, NSError *_Nullable error))completion {
    if (!completion) {
        return;
    }
    dispatch_async(dc_callback_queue(), ^{
        completion(nil, dc_unsupported_error());
    });
}

@end

/* ========================================================================
 * DCAppAttestService
 * ======================================================================== */

@implementation DCAppAttestService

+ (DCAppAttestService *)sharedService {
    static DCAppAttestService *s_service = nil;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        s_service = [[DCAppAttestService alloc] init];
    });
    return s_service;
}

- (BOOL)isSupported {
    return NO;
}

- (void)generateKeyWithCompletionHandler:
    (void (^)(NSString *_Nullable keyId, NSError *_Nullable error))completionHandler {
    if (!completionHandler) {
        return;
    }
    dispatch_async(dc_callback_queue(), ^{
        completionHandler(nil, dc_unsupported_error());
    });
}

- (void)attestKey:(NSString *)keyId
       clientDataHash:(NSData *)clientDataHash
    completionHandler:
        (void (^)(NSData *_Nullable attestationObject, NSError *_Nullable error))completionHandler {
    (void)keyId;
    (void)clientDataHash;
    if (!completionHandler) {
        return;
    }
    dispatch_async(dc_callback_queue(), ^{
        completionHandler(nil, dc_unsupported_error());
    });
}

- (void)generateAssertion:(NSString *)keyId
           clientDataHash:(NSData *)clientDataHash
        completionHandler:
            (void (^)(NSData *_Nullable assertionObject,
                      NSError *_Nullable error))completionHandler {
    (void)keyId;
    (void)clientDataHash;
    if (!completionHandler) {
        return;
    }
    dispatch_async(dc_callback_queue(), ^{
        completionHandler(nil, dc_unsupported_error());
    });
}

@end
