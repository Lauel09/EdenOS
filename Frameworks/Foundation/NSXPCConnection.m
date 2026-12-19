/* SPDX-License-Identifier: MPL-2.0
 * NSXPCConnection.m -- NSXPCConnection & NSXPCInterface implementation
 * backed by Mach bootstrap lookup and NSProxy-based remote object proxying.
 */
#import <Foundation/NSXPCConnection.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSError.h>
#import <Foundation/NSInvocation.h>
#import <Foundation/NSMethodSignature.h>
#import <Foundation/NSProxy.h>
#import <Foundation/NSString.h>
#include <objc/runtime.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <unistd.h>

@interface _NSXPCConnectionProxy : NSObject {
    NSXPCConnection *_connection;
    void (^_errorHandler)(NSError *error);
    BOOL _synchronous;
}
- (instancetype)initWithConnection:(NSXPCConnection *)connection
                      errorHandler:(void (^)(NSError *error))handler
                       synchronous:(BOOL)sync;
@end

@implementation _NSXPCConnectionProxy

- (instancetype)initWithConnection:(NSXPCConnection *)connection
                      errorHandler:(void (^)(NSError *error))handler
                       synchronous:(BOOL)sync
{
    self = [super init];
    if (self != nil) {
        _connection = [connection retain];
        _errorHandler = [handler copy];
        _synchronous = sync;
    }
    return self;
}

- (void)dealloc
{
    [_connection release];
    [_errorHandler release];
    [super dealloc];
}

- (NSMethodSignature *)methodSignatureForSelector:(SEL)sel
{
    Protocol *proto = [[_connection remoteObjectInterface] protocol];
    if (proto != NULL) {
        struct objc_method_description desc = protocol_getMethodDescription(proto, sel, YES, YES);
        if (desc.types == NULL) {
            desc = protocol_getMethodDescription(proto, sel, NO, YES);
        }
        if (desc.types != NULL) {
            return [NSMethodSignature signatureWithObjCTypes:desc.types];
        }
    }
    return [NSMethodSignature signatureWithObjCTypes:"v@:"];
}

- (void)forwardInvocation:(NSInvocation *)invocation
{
    (void)invocation;
    if (_errorHandler != nil) {
        NSError *err = [NSError errorWithDomain:NSCocoaErrorDomain
                                           code:4099 /* NSXPCConnectionInvalid */
                                       userInfo:[NSDictionary dictionaryWithObject:@"The connection to service could not be established."
                                                                            forKey:NSLocalizedDescriptionKey]];
        _errorHandler(err);
    }
}

- (BOOL)conformsToProtocol:(Protocol *)aProtocol
{
    Protocol *proto = [[_connection remoteObjectInterface] protocol];
    if (proto != NULL && aProtocol != NULL) {
        return protocol_conformsToProtocol(proto, aProtocol);
    }
    return NO;
}

@end

@implementation NSXPCInterface

+ (NSXPCInterface *)interfaceWithProtocol:(Protocol *)protocol
{
    NSXPCInterface *ifc = [[[self alloc] init] autorelease];
    ifc.protocol = protocol;
    return ifc;
}

- (instancetype)init
{
    self = [super init];
    if (self != nil) {
        _classesMap = [[NSMutableDictionary alloc] init];
        _interfacesMap = [[NSMutableDictionary alloc] init];
    }
    return self;
}

- (void)dealloc
{
    [_classesMap release];
    [_interfacesMap release];
    [super dealloc];
}

- (Protocol *)protocol
{
    return _protocol;
}

- (void)setProtocol:(Protocol *)protocol
{
    _protocol = protocol;
}

- (NSString *)_keyForSelector:(SEL)sel argumentIndex:(NSUInteger)arg ofReply:(BOOL)ofReply
{
    return [NSString stringWithFormat:@"%s:%lu:%d", sel ? sel_getName(sel) : "", (unsigned long)arg, ofReply ? 1 : 0];
}

- (void)setClasses:(NSSet *)classes forSelector:(SEL)sel argumentIndex:(NSUInteger)arg ofReply:(BOOL)ofReply
{
    NSString *key = [self _keyForSelector:sel argumentIndex:arg ofReply:ofReply];
    if (classes != nil) {
        [_classesMap setObject:[[classes copy] autorelease] forKey:key];
    } else {
        [_classesMap removeObjectForKey:key];
    }
}

- (NSSet *)classesForSelector:(SEL)sel argumentIndex:(NSUInteger)arg ofReply:(BOOL)ofReply
{
    return [_classesMap objectForKey:[self _keyForSelector:sel argumentIndex:arg ofReply:ofReply]];
}

- (void)setInterface:(NSXPCInterface *)ifc forSelector:(SEL)sel argumentIndex:(NSUInteger)arg ofReply:(BOOL)ofReply
{
    NSString *key = [self _keyForSelector:sel argumentIndex:arg ofReply:ofReply];
    if (ifc != nil) {
        [_interfacesMap setObject:ifc forKey:key];
    } else {
        [_interfacesMap removeObjectForKey:key];
    }
}

- (NSXPCInterface *)interfaceForSelector:(SEL)sel argumentIndex:(NSUInteger)arg ofReply:(BOOL)ofReply
{
    return [_interfacesMap objectForKey:[self _keyForSelector:sel argumentIndex:arg ofReply:ofReply]];
}

@end

@implementation NSXPCListenerEndpoint

- (void)encodeWithCoder:(NSCoder *)coder
{
    (void)coder;
}

- (instancetype)initWithCoder:(NSCoder *)coder
{
    (void)coder;
    return [super init];
}

@end

@implementation NSXPCConnection

- (instancetype)initWithServiceName:(NSString *)serviceName
{
    return [self initWithMachServiceName:serviceName options:0];
}

- (instancetype)initWithMachServiceName:(NSString *)name options:(NSXPCConnectionOptions)options
{
    self = [super init];
    if (self != nil) {
        _serviceName = [name copy];
        _options = options;
        _machPort = MACH_PORT_NULL;
    }
    return self;
}

- (instancetype)initWithListenerEndpoint:(NSXPCListenerEndpoint *)endpoint
{
    self = [super init];
    if (self != nil) {
        _endpoint = [endpoint retain];
        _machPort = MACH_PORT_NULL;
    }
    return self;
}

- (void)dealloc
{
    if (_machPort != MACH_PORT_NULL) {
        mach_port_deallocate(mach_task_self(), _machPort);
        _machPort = MACH_PORT_NULL;
    }
    [_serviceName release];
    [_endpoint release];
    [_exportedInterface release];
    [_exportedObject release];
    [_remoteObjectInterface release];
    [_interruptionHandler release];
    [_invalidationHandler release];
    [super dealloc];
}

- (NSString *)serviceName
{
    return _serviceName;
}

- (NSXPCListenerEndpoint *)endpoint
{
    return _endpoint;
}

- (NSXPCInterface *)exportedInterface
{
    return _exportedInterface;
}

- (void)setExportedInterface:(NSXPCInterface *)ifc
{
    if (_exportedInterface != ifc) {
        [_exportedInterface release];
        _exportedInterface = [ifc retain];
    }
}

- (id)exportedObject
{
    return _exportedObject;
}

- (void)setExportedObject:(id)obj
{
    if (_exportedObject != obj) {
        [_exportedObject release];
        _exportedObject = [obj retain];
    }
}

- (NSXPCInterface *)remoteObjectInterface
{
    return _remoteObjectInterface;
}

- (void)setRemoteObjectInterface:(NSXPCInterface *)ifc
{
    if (_remoteObjectInterface != ifc) {
        [_remoteObjectInterface release];
        _remoteObjectInterface = [ifc retain];
    }
}

- (void (^)(void))interruptionHandler
{
    return _interruptionHandler;
}

- (void)setInterruptionHandler:(void (^)(void))handler
{
    if (_interruptionHandler != handler) {
        [_interruptionHandler release];
        _interruptionHandler = [handler copy];
    }
}

- (void (^)(void))invalidationHandler
{
    return _invalidationHandler;
}

- (void)setInvalidationHandler:(void (^)(void))handler
{
    if (_invalidationHandler != handler) {
        [_invalidationHandler release];
        _invalidationHandler = [handler copy];
    }
}

- (id)remoteObjectProxy
{
    return [self remoteObjectProxyWithErrorHandler:nil];
}

- (id)remoteObjectProxyWithErrorHandler:(void (^)(NSError *error))handler
{
    return [[[_NSXPCConnectionProxy alloc] initWithConnection:self errorHandler:handler synchronous:NO] autorelease];
}

- (id)synchronousRemoteObjectProxyWithErrorHandler:(void (^)(NSError *error))handler
{
    return [[[_NSXPCConnectionProxy alloc] initWithConnection:self errorHandler:handler synchronous:YES] autorelease];
}

- (void)resume
{
    if (_invalidated) return;
    _suspended = NO;
    if (!_resumed) {
        _resumed = YES;
        if (_serviceName != nil && [_serviceName length] > 0) {
            mach_port_t port = MACH_PORT_NULL;
            if (bootstrap_look_up(bootstrap_port, [_serviceName UTF8String], &port) == KERN_SUCCESS) {
                _machPort = port;
            }
        }
    }
}

- (void)suspend
{
    if (_invalidated) return;
    _suspended = YES;
}

- (void)invalidate
{
    if (_invalidated) return;
    _invalidated = YES;
    if (_machPort != MACH_PORT_NULL) {
        mach_port_deallocate(mach_task_self(), _machPort);
        _machPort = MACH_PORT_NULL;
    }
    void (^handler)(void) = [_invalidationHandler retain];
    [_invalidationHandler release];
    _invalidationHandler = nil;
    [_interruptionHandler release];
    _interruptionHandler = nil;
    if (handler != nil) {
        handler();
        [handler release];
    }
}

- (au_asid_t)auditSessionIdentifier
{
    return 0;
}

- (pid_t)processIdentifier
{
    return getpid();
}

- (uid_t)effectiveUserIdentifier
{
    return geteuid();
}

- (gid_t)effectiveGroupIdentifier
{
    return getegid();
}

@end
