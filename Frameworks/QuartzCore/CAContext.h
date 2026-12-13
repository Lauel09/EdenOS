/* SPDX-License-Identifier: MPL-2.0
 * CAContext.h -- CoreAnimation remote/local layer-tree render context.
 * Clean-room declaration from macOS QuartzCore.tbd exports.
 */
#ifndef _CACONTEXT_H_
#define _CACONTEXT_H_

#ifdef __OBJC__
#import <QuartzCore/CABase.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSDictionary.h>
#import <mach/mach.h>

@class CALayer;

CA_EXPORT NSString *const kCAContextDisplayId;
CA_EXPORT NSString *const kCAContextDisplayName;
CA_EXPORT NSString *const kCAContextName;
CA_EXPORT NSString *const kCAContextPortNumber;
CA_EXPORT NSString *const kCAContextDisplayable;

@interface CAContext : NSObject {
    mach_port_t _serverPort;
    uint32_t _contextId;
    CALayer *_layer;
    float _level;
    BOOL _local;
    BOOL _invalidated;
}

+ (CAContext *)remoteContext;
+ (CAContext *)remoteContextWithOptions:(NSDictionary *)options;
+ (CAContext *)localContext;
+ (CAContext *)localContextWithOptions:(NSDictionary *)options;

- (void)invalidate;

@property(readonly) uint32_t contextId;
@property(retain) CALayer *layer;
@property float level;

@end
#endif

#endif /* _CACONTEXT_H_ */
