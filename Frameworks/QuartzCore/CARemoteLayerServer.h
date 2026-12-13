/* SPDX-License-Identifier: MPL-2.0
 * CARemoteLayerServer.h -- Public CoreAnimation remote layer server API.
 * Clean-room declaration from macOS SDK headers.
 */
#ifndef _CAREMOTELAYERSERVER_H_
#define _CAREMOTELAYERSERVER_H_

#ifdef __OBJC__
#import <QuartzCore/CALayer.h>
#import <Foundation/NSObject.h>
#import <mach/mach.h>

@interface CARemoteLayerServer : NSObject {
    mach_port_t _serverPort;
}

+ (CARemoteLayerServer *)sharedServer;

@property(readonly) mach_port_t serverPort;

@end

@interface CALayer (CARemoteLayerServer)

+ (CALayer *)layerWithRemoteClientId:(uint32_t)client_id;

@end
#endif

#endif /* _CAREMOTELAYERSERVER_H_ */
