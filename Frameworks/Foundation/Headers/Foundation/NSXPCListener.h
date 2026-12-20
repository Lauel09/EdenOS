/* SPDX-License-Identifier: MPL-2.0
 * NSXPCListener.h -- Objective-C XPC listener backed by libxpc.
 */
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSXPCConnection.h>

@class NSXPCListener;

@protocol NSXPCListenerDelegate <NSObject>
@optional
- (BOOL)listener:(NSXPCListener *)listener shouldAcceptNewConnection:(NSXPCConnection *)newConnection;
@end

@interface NSXPCListener : NSObject {
    void *_xpcListener;
    void *_queue;
    NSString *_serviceName;
    id<NSXPCListenerDelegate> _delegate;
    NSXPCListenerEndpoint *_endpoint;
    BOOL _resumed;
    BOOL _invalidated;
    BOOL _suspended;
    BOOL _isServiceListener;
}

+ (NSXPCListener *)serviceListener;
+ (NSXPCListener *)anonymousListener;

- (instancetype)initWithMachServiceName:(NSString *)name;

@property (assign) id<NSXPCListenerDelegate> delegate;
@property (readonly, retain) NSXPCListenerEndpoint *endpoint;

- (void)resume;
- (void)suspend;
- (void)invalidate;
- (void)activate;

@end
