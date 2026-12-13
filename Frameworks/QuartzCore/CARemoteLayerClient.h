/* SPDX-License-Identifier: MPL-2.0
 * CARemoteLayerClient.h -- Public CoreAnimation remote layer client API.
 * Clean-room declaration from macOS SDK headers.
 */
#ifndef _CAREMOTELAYERCLIENT_H_
#define _CAREMOTELAYERCLIENT_H_

#ifdef __OBJC__
#import <QuartzCore/CABase.h>
#import <Foundation/NSObject.h>
#import <mach/mach.h>

@class CALayer;

@interface CARemoteLayerClient : NSObject {
    id _impl;
    mach_port_t _serverPort;
    uint32_t _clientId;
    CALayer *_layer;
    BOOL _invalidated;
}

- (instancetype)initWithServerPort:(mach_port_t)port;
- (void)invalidate;

@property(readonly) uint32_t clientId;
@property(retain) CALayer *layer;

@end
#endif

#endif /* _CAREMOTELAYERCLIENT_H_ */
