/* SPDX-License-Identifier: MPL-2.0 */
/* DCDevice interface matching macOS DeviceCheck. */

#ifndef DEVICECHECK_DCDEVICE_H
#define DEVICECHECK_DCDEVICE_H

#import <Foundation/Foundation.h>

#ifndef _DC_EXPORT
#define _DC_EXPORT __attribute__((visibility("default")))
#endif

NS_ASSUME_NONNULL_BEGIN

_DC_EXPORT
@interface DCDevice : NSObject

@property (class, readonly) DCDevice *currentDevice;
@property (getter=isSupported, readonly) BOOL supported;

- (void)generateTokenWithCompletionHandler:
    (void (^)(NSData *_Nullable token, NSError *_Nullable error))completion;

@end

NS_ASSUME_NONNULL_END

#endif /* DEVICECHECK_DCDEVICE_H */
