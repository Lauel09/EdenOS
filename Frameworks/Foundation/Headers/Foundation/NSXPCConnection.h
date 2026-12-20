/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSError.h>
#include <sys/types.h>
#include <bsm/audit.h>

typedef NSUInteger NSXPCConnectionOptions;
enum {
    NSXPCConnectionPrivileged = (1UL << 12)
};

@class NSMutableDictionary;
@class NSXPCInterface;
@class NSXPCListenerEndpoint;

@interface NSXPCInterface : NSObject {
    Protocol *_protocol;
    NSMutableDictionary *_classesMap;
    NSMutableDictionary *_interfacesMap;
}

+ (NSXPCInterface *)interfaceWithProtocol:(Protocol *)protocol;

@property (assign) Protocol *protocol;

- (void)setClasses:(NSSet *)classes forSelector:(SEL)sel argumentIndex:(NSUInteger)arg ofReply:(BOOL)ofReply;
- (NSSet *)classesForSelector:(SEL)sel argumentIndex:(NSUInteger)arg ofReply:(BOOL)ofReply;

- (void)setInterface:(NSXPCInterface *)ifc forSelector:(SEL)sel argumentIndex:(NSUInteger)arg ofReply:(BOOL)ofReply;
- (NSXPCInterface *)interfaceForSelector:(SEL)sel argumentIndex:(NSUInteger)arg ofReply:(BOOL)ofReply;

@end

@interface NSXPCListenerEndpoint : NSObject <NSSecureCoding> {
    id _targetObject;
    void *_xpcEndpoint;
}
@end

@interface NSXPCConnection : NSObject {
    NSString *_serviceName;
    NSXPCConnectionOptions _options;
    NSXPCListenerEndpoint *_endpoint;
    NSXPCInterface *_exportedInterface;
    id _exportedObject;
    NSXPCInterface *_remoteObjectInterface;
    void (^_interruptionHandler)(void);
    void (^_invalidationHandler)(void);
    BOOL _resumed;
    BOOL _invalidated;
    BOOL _suspended;
    unsigned int _machPort;
    void *_xpcConnection;
    void *_queue;
    BOOL _isListenerPeer;
}

+ (NSXPCConnection *)currentConnection;

- (instancetype)initWithServiceName:(NSString *)serviceName;
- (instancetype)initWithMachServiceName:(NSString *)name options:(NSXPCConnectionOptions)options;
- (instancetype)initWithListenerEndpoint:(NSXPCListenerEndpoint *)endpoint;

@property (readonly, copy) NSString *serviceName;
@property (readonly, retain) NSXPCListenerEndpoint *endpoint;

@property (retain) NSXPCInterface *exportedInterface;
@property (retain) id exportedObject;

@property (retain) NSXPCInterface *remoteObjectInterface;
@property (readonly, retain) id remoteObjectProxy;
- (id)remoteObjectProxyWithErrorHandler:(void (^)(NSError *error))handler;
- (id)synchronousRemoteObjectProxyWithErrorHandler:(void (^)(NSError *error))handler;

@property (copy) void (^interruptionHandler)(void);
@property (copy) void (^invalidationHandler)(void);

- (void)resume;
- (void)suspend;
- (void)invalidate;
- (void)activate;

@property (readonly) au_asid_t auditSessionIdentifier;
@property (readonly) pid_t processIdentifier;
@property (readonly) uid_t effectiveUserIdentifier;
@property (readonly) gid_t effectiveGroupIdentifier;

@end
