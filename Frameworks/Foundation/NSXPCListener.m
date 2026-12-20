/* SPDX-License-Identifier: MPL-2.0
 * NSXPCListener.m -- Real NSXPCListener backed by libxpc listener connections.
 */
#import <Foundation/NSXPCListener.h>
#import <Foundation/NSXPCConnection.h>
#import <Foundation/NSString.h>
#include <dispatch/dispatch.h>
#include <xpc/xpc.h>
#include <stdlib.h>

@interface NSXPCListenerEndpoint (NSXPCPrivate)
- (instancetype)_initWithXPCEndpoint:(void *)endpoint;
- (void *)_xpcEndpoint;
@end

@interface NSXPCConnection (NSXPCPrivate)
- (instancetype)_initWithXPCConnection:(void *)xpcConn;
@end

@implementation NSXPCListener

+ (NSXPCListener *)serviceListener
{
    static NSXPCListener *sServiceListener = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        const char *name = getenv("EDEN_XPC_SERVICE_NAME");
        if (name == NULL || name[0] == '\0') {
            name = getenv("XPC_SERVICE_NAME");
        }
        NSString *nsName = (name != NULL && name[0] != '\0')
            ? [NSString stringWithUTF8String:name]
            : nil;
        NSXPCListener *l = [[NSXPCListener alloc] initWithMachServiceName:nsName];
        l->_isServiceListener = YES;
        sServiceListener = l;
    });
    return sServiceListener;
}

+ (NSXPCListener *)anonymousListener
{
    return [[[self alloc] _initAnonymous] autorelease];
}

- (instancetype)_initAnonymous
{
    self = [super init];
    if (self != nil) {
        _queue = dispatch_queue_create("com.eden.nsxpc.listener.anon", DISPATCH_QUEUE_SERIAL);
        _xpcListener = xpc_connection_create(NULL, (dispatch_queue_t)_queue);
        if (_xpcListener != NULL) {
            xpc_endpoint_t ep = xpc_endpoint_create((xpc_connection_t)_xpcListener);
            if (ep != NULL) {
                _endpoint = [[NSXPCListenerEndpoint alloc] _initWithXPCEndpoint:ep];
                xpc_release(ep);
            }
        }
    }
    return self;
}

- (instancetype)initWithMachServiceName:(NSString *)name
{
    self = [super init];
    if (self != nil) {
        _serviceName = [name copy];
        _queue = dispatch_queue_create("com.eden.nsxpc.listener.mach", DISPATCH_QUEUE_SERIAL);
        if (_serviceName != nil && [_serviceName length] > 0) {
            _xpcListener = xpc_connection_create_mach_service(
                [_serviceName UTF8String],
                (dispatch_queue_t)_queue,
                XPC_CONNECTION_MACH_SERVICE_LISTENER);
            if (_xpcListener != NULL) {
                xpc_endpoint_t ep = xpc_endpoint_create((xpc_connection_t)_xpcListener);
                if (ep != NULL) {
                    _endpoint = [[NSXPCListenerEndpoint alloc] _initWithXPCEndpoint:ep];
                    xpc_release(ep);
                }
            }
        }
    }
    return self;
}

- (void)dealloc
{
    if (_xpcListener != NULL) {
        xpc_release((xpc_object_t)_xpcListener);
        _xpcListener = NULL;
    }
    if (_queue != NULL) {
        dispatch_release((dispatch_queue_t)_queue);
        _queue = NULL;
    }
    [_serviceName release];
    [_endpoint release];
    [super dealloc];
}

- (id<NSXPCListenerDelegate>)delegate
{
    return _delegate;
}

- (void)setDelegate:(id<NSXPCListenerDelegate>)delegate
{
    _delegate = delegate;
}

- (NSXPCListenerEndpoint *)endpoint
{
    return _endpoint;
}

- (void)_handleIncomingPeer:(xpc_object_t)event
{
    if (event == NULL || xpc_get_type(event) != XPC_TYPE_CONNECTION) {
        return;
    }
    xpc_connection_t peer = (xpc_connection_t)event;
    NSXPCConnection *conn = [[NSXPCConnection alloc] _initWithXPCConnection:peer];
    BOOL accept = NO;
    id<NSXPCListenerDelegate> del = _delegate;
    if (del != nil && [del respondsToSelector:@selector(listener:shouldAcceptNewConnection:)]) {
        accept = [del listener:self shouldAcceptNewConnection:conn];
    }
    if (!accept) {
        [conn invalidate];
    }
    [conn release];
}

- (void)resume
{
    if (_invalidated) return;
    _suspended = NO;
    if (!_resumed) {
        _resumed = YES;
        if (_xpcListener != NULL) {
            NSXPCListener *unretainedSelf = self;
            xpc_connection_set_event_handler((xpc_connection_t)_xpcListener, ^(xpc_object_t event) {
                [unretainedSelf _handleIncomingPeer:event];
            });
            xpc_connection_resume((xpc_connection_t)_xpcListener);
        }
        if (_isServiceListener) {
            dispatch_main();
        }
    } else if (_xpcListener != NULL) {
        xpc_connection_resume((xpc_connection_t)_xpcListener);
    }
}

- (void)activate
{
    [self resume];
}

- (void)suspend
{
    if (_invalidated) return;
    _suspended = YES;
    if (_xpcListener != NULL) {
        xpc_connection_suspend((xpc_connection_t)_xpcListener);
    }
}

- (void)invalidate
{
    if (_invalidated) return;
    _invalidated = YES;
    if (_xpcListener != NULL) {
        xpc_connection_cancel((xpc_connection_t)_xpcListener);
    }
}

@end
