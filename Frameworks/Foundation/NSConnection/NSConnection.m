/* SPDX-License-Identifier: MPL-2.0
 * NSConnection.m -- Distributed Objects connection backed by NSMachPort,
 * NSPortMessage, NSMachBootstrapServer, and NSKeyedArchiver.
 */
#import <Foundation/NSConnection.h>
#import <Foundation/NSDistantObject.h>
#import <Foundation/NSProtocolChecker.h>
#import <Foundation/NSPortNameServer.h>
#import <Foundation/NSPort.h>
#import <Foundation/NSPortMessage.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSError.h>
#import <Foundation/NSException.h>
#import <Foundation/NSInvocation.h>
#import <Foundation/NSKeyedArchiver.h>
#import <Foundation/NSMethodSignature.h>
#import <Foundation/NSNotification.h>
#import <Foundation/NSNull.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSRunLoop.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSString.h>
#import <Foundation/NSThread.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSValue.h>
#import <objc/runtime.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

NSString *const NSConnectionReplyMode = @"NSConnection Seeking Reply";
NSString *const NSConnectionDidDieNotification = @"NSConnectionDidDieNotification";

@interface NSMachPort (F73MachPortPrivate)
- (void)_drainReceivedMessages;
@end

@interface NSDistantObject (NSDistantObjectDOPrivate)
- (uint64_t)_wireID;
- (BOOL)_isRemote;
- (id)_localTarget;
@end

enum {
    kDOMsgGetRootRequest = 1001,
    kDOMsgGetRootReply = 1002,
    kDOMsgMethodSigRequest = 1003,
    kDOMsgMethodSigReply = 1004,
    kDOMsgInvokeRequest = 1005,
    kDOMsgInvokeReply = 1006
};

static _Atomic uint64_t s_doNextSeq = 1;
static NSMutableArray *s_allConnections = nil;
static NSConnection *s_defaultConnection = nil;

typedef struct {
    BOOL isOneway;
    BOOL isBycopy;
    BOOL isByref;
    BOOL isOut;
    BOOL isInout;
    char base[16];
} DOTypeInfo;

static const char *_do_parse_one_type(const char *p, DOTypeInfo *out)
{
    memset(out, 0, sizeof(*out));
    if (p == NULL || *p == '\0') return p;
    while (*p == 'r' || *p == 'n' || *p == 'N' || *p == 'o' ||
           *p == 'O' || *p == 'R' || *p == 'V') {
        if (*p == 'V') out->isOneway = YES;
        else if (*p == 'O') out->isBycopy = YES;
        else if (*p == 'R') out->isByref = YES;
        else if (*p == 'o') out->isOut = YES;
        else if (*p == 'N') out->isInout = YES;
        p++;
    }
    const char *start = p;
    if (*p == '^') {
        p++;
        while (*p == 'r' || *p == 'n' || *p == 'N' || *p == 'o' ||
               *p == 'O' || *p == 'R' || *p == 'V') {
            p++;
        }
    }
    if (*p == '@') {
        p++;
        if (*p == '?') p++;
        if (*p == '"') {
            p++;
            while (*p != '\0' && *p != '"') p++;
            if (*p == '"') p++;
        }
    } else if (*p == '{' || *p == '(' || *p == '[') {
        char open = *p;
        char close = (open == '{') ? '}' : (open == '(' ? ')' : ']');
        int depth = 1;
        p++;
        while (*p != '\0' && depth > 0) {
            if (*p == open) depth++;
            else if (*p == close) depth--;
            p++;
        }
    } else if (*p != '\0') {
        p++;
    }

    size_t len = (size_t)(p - start);
    /* Strip @"ClassName" down to @ (or ^@) */
    if (len >= 2 && start[0] == '@' && start[1] == '"') {
        out->base[0] = '@';
        out->base[1] = '\0';
    } else if (len >= 3 && start[0] == '^' && start[1] == '@' && start[2] == '"') {
        out->base[0] = '^';
        out->base[1] = '@';
        out->base[2] = '\0';
    } else {
        if (len >= sizeof(out->base)) len = sizeof(out->base) - 1;
        memcpy(out->base, start, len);
        out->base[len] = '\0';
    }

    /* Skip trailing frame/offset digits (and optional negative sign) */
    if (*p == '-') p++;
    while (*p >= '0' && *p <= '9') p++;
    return p;
}

static NSUInteger _do_parse_raw_types(const char *rawTypes, DOTypeInfo *retInfo, DOTypeInfo *argInfos, NSUInteger maxArgs)
{
    memset(retInfo, 0, sizeof(*retInfo));
    if (rawTypes == NULL || rawTypes[0] == '\0') return 0;
    const char *p = _do_parse_one_type(rawTypes, retInfo);
    NSUInteger idx = 0;
    while (*p != '\0' && idx < maxArgs) {
        const char *next = _do_parse_one_type(p, &argInfos[idx]);
        if (next == p) break;
        p = next;
        idx++;
    }
    return idx;
}

static BOOL _do_obj_is_class(id obj, Class targetCls)
{
    if (obj == nil || targetCls == Nil) return NO;
    Class c = object_getClass(obj);
    while (c != Nil) {
        if (c == targetCls) return YES;
        c = class_getSuperclass(c);
    }
    return NO;
}

static BOOL _do_is_value_object(id obj)
{
    if (obj == nil || obj == [NSNull null]) return YES;
    if ([obj isProxy]) return NO;
    return [obj isKindOfClass:[NSString class]] ||
           [obj isKindOfClass:[NSData class]] ||
           [obj isKindOfClass:[NSNumber class]] ||
           [obj isKindOfClass:[NSArray class]] ||
           [obj isKindOfClass:[NSDictionary class]] ||
           [obj isKindOfClass:[NSDate class]] ||
           [obj isKindOfClass:[NSSet class]] ||
           [obj isKindOfClass:[NSError class]] ||
           [obj isKindOfClass:[NSValue class]] ||
           [obj isKindOfClass:[NSURL class]];
}

@implementation NSConnection

+ (void)initialize
{
    if (self == [NSConnection class]) {
        s_allConnections = [[NSMutableArray alloc] init];
    }
}

+ (NSArray *)allConnections
{
    @synchronized([NSConnection class]) {
        return [NSArray arrayWithArray:s_allConnections];
    }
}

+ (NSConnection *)defaultConnection
{
    @synchronized([NSConnection class]) {
        if (s_defaultConnection == nil || ![s_defaultConnection isValid]) {
            [s_defaultConnection release];
            s_defaultConnection = [[self alloc] initWithReceivePort:[NSPort port] sendPort:nil];
        }
        return s_defaultConnection;
    }
}

- (instancetype)_initWithReceivePort:(NSPort *)receivePort sendPort:(NSPort *)sendPort isPeerChild:(BOOL)isPeerChild
{
    self = [super init];
    if (self == nil) return nil;

    if (receivePort == nil && sendPort == nil) {
        receivePort = [NSPort port];
    }
    _receivePort = [receivePort retain];
    _sendPort = [sendPort retain];
    _isValid = YES;
    _isPeerChild = isPeerChild;
    _independentConversationQueueing = NO;
    _multipleThreadsEnabled = YES;
    _replyTimeout = 10000000000.0;
    _requestTimeout = 10000000000.0;
    _requestModes = [[NSMutableArray alloc] initWithObjects:NSDefaultRunLoopMode, nil];
    _statistics = [[NSMutableDictionary alloc] init];
    _runLoops = [[NSMutableArray alloc] init];
    _localObjects = [[NSMutableDictionary alloc] init];
    _peerConnections = [[NSMutableDictionary alloc] init];
    _pendingReplies = [[NSMutableDictionary alloc] init];
    _nextWireID = 2;

    if (!_isPeerChild && _receivePort != nil) {
        if ([_receivePort delegate] == nil) {
            [_receivePort setDelegate:self];
        }
        [self addRunLoop:[NSRunLoop currentRunLoop]];
    }

    if (_receivePort != nil) {
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(_portDidInvalidate:)
                                                     name:NSPortDidBecomeInvalidNotification
                                                   object:_receivePort];
    }
    if (_sendPort != nil && _sendPort != _receivePort) {
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(_portDidInvalidate:)
                                                     name:NSPortDidBecomeInvalidNotification
                                                   object:_sendPort];
    }

    @synchronized([NSConnection class]) {
        [s_allConnections addObject:self];
    }
    return self;
}

- (instancetype)init
{
    return [self initWithReceivePort:[NSPort port] sendPort:nil];
}

- (instancetype)initWithReceivePort:(NSPort *)receivePort sendPort:(NSPort *)sendPort
{
    return [self _initWithReceivePort:receivePort sendPort:sendPort isPeerChild:NO];
}

- (void)dealloc
{
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    if (!_isPeerChild && _receivePort != nil && [_receivePort delegate] == self) {
        [_receivePort setDelegate:nil];
    }
    [_receivePort release];
    [_sendPort release];
    [_requestModes release];
    [_statistics release];
    [_rootObject release];
    [_registeredName release];
    [_registeredNameServer release];
    [_runLoops release];
    [_localObjects release];
    [_peerConnections release];
    [_pendingReplies release];
    [super dealloc];
}

+ (NSConnection *)connectionWithReceivePort:(NSPort *)receivePort sendPort:(NSPort *)sendPort
{
    return [[[self alloc] initWithReceivePort:receivePort sendPort:sendPort] autorelease];
}

+ (NSConnection *)connectionWithRegisteredName:(NSString *)name
                                          host:(NSString *)hostName
                               usingNameServer:(NSPortNameServer *)nameServer
{
    if (name == nil || [name length] == 0) {
        return nil;
    }
    if (nameServer == nil) {
        nameServer = [NSPortNameServer systemDefaultPortNameServer];
    }
    NSPort *sendPort = [nameServer portForName:name host:hostName];
    if (sendPort == nil) {
        return nil;
    }
    NSPort *receivePort = [NSPort port];
    if (receivePort == nil) {
        return nil;
    }
    return [self connectionWithReceivePort:receivePort sendPort:sendPort];
}

+ (NSConnection *)connectionWithRegisteredName:(NSString *)name host:(NSString *)hostName
{
    return [self connectionWithRegisteredName:name
                                         host:hostName
                              usingNameServer:[NSPortNameServer systemDefaultPortNameServer]];
}

+ (NSConnection *)serviceConnectionWithName:(NSString *)name
                                 rootObject:(id)root
                            usingNameServer:(NSPortNameServer *)server
{
    NSPort *port = [NSPort port];
    if (port == nil) return nil;
    NSConnection *conn = [[self alloc] initWithReceivePort:port sendPort:nil];
    if (conn == nil) return nil;
    [conn setRootObject:root];
    if (![conn registerName:name withNameServer:server]) {
        [conn invalidate];
        [conn release];
        return nil;
    }
    return [conn autorelease];
}

+ (NSConnection *)serviceConnectionWithName:(NSString *)name rootObject:(id)root
{
    return [self serviceConnectionWithName:name
                                rootObject:root
                           usingNameServer:[NSPortNameServer systemDefaultPortNameServer]];
}

+ (NSDistantObject *)rootProxyForConnectionWithRegisteredName:(NSString *)name
                                                         host:(NSString *)hostName
                                              usingNameServer:(NSPortNameServer *)nameServer
{
    return [[self connectionWithRegisteredName:name host:hostName usingNameServer:nameServer] rootProxy];
}

+ (NSDistantObject *)rootProxyForConnectionWithRegisteredName:(NSString *)name host:(NSString *)hostName
{
    return [[self connectionWithRegisteredName:name host:hostName] rootProxy];
}

+ currentConversation
{
    return nil;
}

- delegate { return _delegate; }
- (BOOL)isValid { return _isValid; }
- (BOOL)independentConversationQueueing { return _independentConversationQueueing; }
- (BOOL)multipleThreadsEnabled { return _multipleThreadsEnabled; }
- (NSTimeInterval)replyTimeout { return _replyTimeout; }
- (NSTimeInterval)requestTimeout { return _requestTimeout; }
- (NSPort *)sendPort { return _sendPort; }
- (NSPort *)receivePort { return _receivePort; }
- (NSArray *)requestModes { return [NSArray arrayWithArray:_requestModes]; }
- rootObject { return _rootObject; }

- (void)setDelegate:delegate { _delegate = delegate; }
- (void)setIndependentConversationQueueing:(BOOL)flag { _independentConversationQueueing = flag; }
- (void)enableMultipleThreads { _multipleThreadsEnabled = YES; }
- (void)setReplyTimeout:(NSTimeInterval)seconds { _replyTimeout = seconds; }
- (void)setRequestTimeout:(NSTimeInterval)seconds { _requestTimeout = seconds; }

- (void)setRootObject:(id)rootObject
{
    if (_rootObject != rootObject) {
        [_rootObject release];
        _rootObject = [rootObject retain];
    }
    @synchronized(self) {
        if (_rootObject != nil) {
            [_localObjects setObject:_rootObject forKey:[NSNumber numberWithUnsignedLongLong:1ULL]];
        } else {
            [_localObjects removeObjectForKey:[NSNumber numberWithUnsignedLongLong:1ULL]];
        }
    }
}

- (NSArray *)localObjects
{
    @synchronized(self) {
        return [_localObjects allValues];
    }
}

- (NSArray *)remoteObjects
{
    return [NSArray array];
}

- (void)_scheduleReceivePortOnRunLoop:(NSRunLoop *)rl
{
    if (_isPeerChild || _receivePort == nil || rl == nil) return;
    for (NSUInteger i = 0; i < [_requestModes count]; i++) {
        [_receivePort scheduleInRunLoop:rl forMode:[_requestModes objectAtIndex:i]];
    }
    [_receivePort scheduleInRunLoop:rl forMode:NSConnectionReplyMode];
}

- (void)_unscheduleReceivePortFromRunLoop:(NSRunLoop *)rl
{
    if (_isPeerChild || _receivePort == nil || rl == nil) return;
    for (NSUInteger i = 0; i < [_requestModes count]; i++) {
        [_receivePort removeFromRunLoop:rl forMode:[_requestModes objectAtIndex:i]];
    }
    [_receivePort removeFromRunLoop:rl forMode:NSConnectionReplyMode];
}

- (void)addRequestMode:(NSString *)mode
{
    if (mode == nil) return;
    if (![_requestModes containsObject:mode]) {
        [_requestModes addObject:mode];
        if (!_isPeerChild && _receivePort != nil) {
            for (NSUInteger i = 0; i < [_runLoops count]; i++) {
                [_receivePort scheduleInRunLoop:[_runLoops objectAtIndex:i] forMode:mode];
            }
        }
    }
}

- (void)removeRequestMode:(NSString *)mode
{
    if (mode == nil) return;
    if ([_requestModes containsObject:mode]) {
        [_requestModes removeObject:mode];
        if (!_isPeerChild && _receivePort != nil) {
            for (NSUInteger i = 0; i < [_runLoops count]; i++) {
                [_receivePort removeFromRunLoop:[_runLoops objectAtIndex:i] forMode:mode];
            }
        }
    }
}

- (void)addRunLoop:(NSRunLoop *)runLoop
{
    if (runLoop == nil) return;
    if (![_runLoops containsObject:runLoop]) {
        [_runLoops addObject:runLoop];
        [self _scheduleReceivePortOnRunLoop:runLoop];
    }
}

- (void)removeRunLoop:(NSRunLoop *)runLoop
{
    if (runLoop == nil) return;
    if ([_runLoops containsObject:runLoop]) {
        [self _unscheduleReceivePortFromRunLoop:runLoop];
        [_runLoops removeObject:runLoop];
    }
}

- (void)_runThreadEntry:(id)unused
{
    (void)unused;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSRunLoop *rl = [NSRunLoop currentRunLoop];
    [self addRunLoop:rl];
    while (_isValid) {
        NSAutoreleasePool *inner = [[NSAutoreleasePool alloc] init];
        [rl runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.25]];
        [inner drain];
    }
    [pool drain];
}

- (void)runInNewThread
{
    [NSThread detachNewThreadSelector:@selector(_runThreadEntry:) toTarget:self withObject:nil];
}

- (BOOL)registerName:(NSString *)name withNameServer:(NSPortNameServer *)nameServer
{
    if (!_isValid || _receivePort == nil || name == nil || [name length] == 0) {
        return NO;
    }
    if (nameServer == nil) {
        nameServer = [NSPortNameServer systemDefaultPortNameServer];
    }
    if (nameServer == nil) {
        return NO;
    }
    BOOL ok = [nameServer registerPort:_receivePort name:name];
    if (ok) {
        [_registeredName release];
        _registeredName = [name copy];
        [_registeredNameServer release];
        _registeredNameServer = [nameServer retain];
    }
    return ok;
}

- (BOOL)registerName:(NSString *)name
{
    return [self registerName:name withNameServer:[NSPortNameServer systemDefaultPortNameServer]];
}

- (void)_portDidInvalidate:(NSNotification *)note
{
    (void)note;
    [self invalidate];
}

- (void)invalidate
{
    if (!_isValid) return;
    [self retain];
    _isValid = NO;

    [[NSNotificationCenter defaultCenter] removeObserver:self];

    if (_registeredName != nil && _registeredNameServer != nil) {
        [_registeredNameServer removePortForName:_registeredName];
        [_registeredName release];
        _registeredName = nil;
        [_registeredNameServer release];
        _registeredNameServer = nil;
    }

    if (!_isPeerChild && _receivePort != nil) {
        for (NSUInteger i = 0; i < [_runLoops count]; i++) {
            [self _unscheduleReceivePortFromRunLoop:[_runLoops objectAtIndex:i]];
        }
        if ([_receivePort delegate] == self) {
            [_receivePort setDelegate:nil];
        }
    }

    NSArray *children = nil;
    @synchronized(self) {
        children = [[_peerConnections allValues] copy];
        [_peerConnections removeAllObjects];
        [_localObjects removeAllObjects];
    }
    for (NSUInteger i = 0; i < [children count]; i++) {
        [[children objectAtIndex:i] invalidate];
    }
    [children release];

    @synchronized([NSConnection class]) {
        [s_allConnections removeObject:self];
    }

    [[NSNotificationCenter defaultCenter] postNotificationName:NSConnectionDidDieNotification
                                                        object:self];
    [self release];
}

- (NSDictionary *)statistics
{
    return _statistics;
}

/* -------------------------------------------------------------------------- */
/* Distributed Objects Wire Protocol                                          */
/* -------------------------------------------------------------------------- */

- (uint64_t)_exportLocalObject:(id)obj
{
    if (obj == nil) return 0;
    @synchronized(self) {
        NSArray *keys = [_localObjects allKeys];
        for (NSUInteger i = 0; i < [keys count]; i++) {
            NSNumber *k = [keys objectAtIndex:i];
            if ([_localObjects objectForKey:k] == obj) {
                return [k unsignedLongLongValue];
            }
        }
        uint64_t wid = _nextWireID++;
        [_localObjects setObject:obj forKey:[NSNumber numberWithUnsignedLongLong:wid]];
        return wid;
    }
}

- (id)_localObjectForWireID:(uint64_t)wireID
{
    if (wireID == 1ULL) {
        return _rootObject;
    }
    @synchronized(self) {
        return [_localObjects objectForKey:[NSNumber numberWithUnsignedLongLong:wireID]];
    }
}

- (NSConnection *)_peerConnectionForPort:(NSPort *)remotePort
{
    if (remotePort == nil) return self;
    if (_sendPort != nil) return self;
    NSNumber *key = [remotePort isKindOfClass:[NSMachPort class]]
        ? [NSNumber numberWithUnsignedInt:[(NSMachPort *)remotePort machPort]]
        : [NSNumber numberWithUnsignedLongLong:(uint64_t)(uintptr_t)remotePort];
    @synchronized(self) {
        NSConnection *child = [_peerConnections objectForKey:key];
        if (child != nil && [child isValid]) {
            return child;
        }
        child = [[[NSConnection alloc] _initWithReceivePort:_receivePort
                                                   sendPort:remotePort
                                                isPeerChild:YES] autorelease];
        [child setRootObject:_rootObject];
        [child setDelegate:_delegate];
        [child setRequestTimeout:_requestTimeout];
        [child setReplyTimeout:_replyTimeout];
        [_peerConnections setObject:child forKey:key];
        return child;
    }
}

- (id)_encodeObject:(id)obj asByref:(BOOL)byref asBycopy:(BOOL)bycopy portComponents:(NSMutableArray *)ports
{
    if (obj == nil) return [NSNull null];
    if (_do_obj_is_class(obj, [NSDistantObject class])) {
        NSDistantObject *dobj = (NSDistantObject *)obj;
        if ([dobj _isRemote] && [dobj connectionForProxy] == self) {
            return [NSDictionary dictionaryWithObjectsAndKeys:
                [NSNumber numberWithUnsignedLongLong:[dobj _wireID]], @"__do_remote_back_id",
                nil];
        }
    }
    BOOL sendByRef = byref || (!bycopy && !_do_is_value_object(obj));
    if (sendByRef) {
        uint64_t wid = [self _exportLocalObject:obj];
        NSInteger portIdx = -1;
        if (_receivePort != nil && ports != nil) {
            portIdx = (NSInteger)[ports count];
            [ports addObject:_receivePort];
        }
        return [NSDictionary dictionaryWithObjectsAndKeys:
            [NSNumber numberWithUnsignedLongLong:wid], @"__do_proxy_id",
            [NSNumber numberWithInteger:portIdx], @"__do_proxy_port_idx",
            nil];
    }
    return obj;
}

- (id)_decodeObject:(id)boxed fromComponents:(NSArray *)components replyPort:(NSPort *)replyPort
{
    if (boxed == nil || boxed == [NSNull null]) return nil;
    if ([boxed isKindOfClass:[NSDictionary class]]) {
        NSDictionary *dict = (NSDictionary *)boxed;
        NSNumber *backID = [dict objectForKey:@"__do_remote_back_id"];
        if (backID != nil) {
            return [self _localObjectForWireID:[backID unsignedLongLongValue]];
        }
        NSNumber *proxyID = [dict objectForKey:@"__do_proxy_id"];
        if (proxyID != nil) {
            NSPort *peerPort = replyPort;
            NSNumber *portIdxNum = [dict objectForKey:@"__do_proxy_port_idx"];
            if (portIdxNum != nil) {
                NSInteger idx = [portIdxNum integerValue];
                /* Component 0 is payload NSData, ports start at index 1. */
                if (idx >= 0 && (NSUInteger)(idx + 1) < [components count]) {
                    id maybePort = [components objectAtIndex:(NSUInteger)(idx + 1)];
                    if ([maybePort isKindOfClass:[NSPort class]]) {
                        peerPort = (NSPort *)maybePort;
                    }
                }
            }
            NSConnection *targetConn = (_sendPort == nil && peerPort != nil)
                ? [self _peerConnectionForPort:peerPort]
                : self;
            return [NSDistantObject proxyWithTarget:(id)(uintptr_t)[proxyID unsignedLongLongValue]
                                         connection:targetConn];
        }
    }
    return boxed;
}

- (BOOL)_sendPacket:(NSDictionary *)dict
              msgid:(uint32_t)msgid
             toPort:(NSPort *)destPort
           extraPorts:(NSArray *)extraPorts
{
    if (destPort == nil || ![destPort isValid]) {
        return NO;
    }
    NSData *payload = nil;
    @try {
        payload = [NSKeyedArchiver archivedDataWithRootObject:dict];
    } @catch (NSException *ex) {
        (void)ex;
        return NO;
    }
    if (payload == nil) return NO;

    NSMutableArray *comps = [NSMutableArray arrayWithObject:payload];
    if (extraPorts != nil && [extraPorts count] > 0) {
        [comps addObjectsFromArray:extraPorts];
    }
    NSPortMessage *msg = [[NSPortMessage alloc] initWithSendPort:destPort
                                                     receivePort:_receivePort
                                                      components:comps];
    [msg setMsgid:msgid];
    NSTimeInterval t = (_requestTimeout > 0 && _requestTimeout < 86400.0) ? _requestTimeout : 30.0;
    BOOL ok = NO;
    @try {
        ok = [msg sendBeforeDate:[NSDate dateWithTimeIntervalSinceNow:t]];
    } @catch (NSException *ex) {
        (void)ex;
        ok = NO;
    }
    [msg release];
    return ok;
}

- (NSDictionary *)_sendSyncRequest:(NSMutableDictionary *)req
                             msgid:(uint32_t)msgid
                        extraPorts:(NSArray *)extraPorts
                   outReplyComps:(NSArray **)outReplyComps
{
    if (!_isValid || _sendPort == nil) {
        [NSException raise:NSInvalidSendPortException
                    format:@"NSConnection has no valid sendPort"];
        return nil;
    }
    uint64_t seq = atomic_fetch_add(&s_doNextSeq, 1ULL);
    NSNumber *seqKey = [NSNumber numberWithUnsignedLongLong:seq];
    [req setObject:seqKey forKey:@"seq"];

    NSMutableDictionary *waitBox = [NSMutableDictionary dictionary];
    @synchronized(self) {
        [_pendingReplies setObject:waitBox forKey:seqKey];
    }

    NSRunLoop *rl = [NSRunLoop currentRunLoop];
    if (_receivePort != nil) {
        [_receivePort scheduleInRunLoop:rl forMode:NSConnectionReplyMode];
    }

    if (![self _sendPacket:req msgid:msgid toPort:_sendPort extraPorts:extraPorts]) {
        @synchronized(self) {
            [_pendingReplies removeObjectForKey:seqKey];
        }
        [self invalidate];
        [NSException raise:NSPortSendException
                    format:@"NSConnection failed to send Mach message"];
        return nil;
    }

    NSTimeInterval timeout = (_replyTimeout > 0 && _replyTimeout < 86400.0) ? _replyTimeout : 30.0;
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:timeout];

    while (_isValid) {
        @synchronized(waitBox) {
            if ([waitBox objectForKey:@"done"] != nil) {
                break;
            }
        }
        if ([_receivePort isKindOfClass:[NSMachPort class]]) {
            [(NSMachPort *)_receivePort _drainReceivedMessages];
        }
        @synchronized(waitBox) {
            if ([waitBox objectForKey:@"done"] != nil) {
                break;
            }
        }
        if ([deadline timeIntervalSinceNow] <= 0) {
            @synchronized(self) {
                [_pendingReplies removeObjectForKey:seqKey];
            }
            [NSException raise:NSPortTimeoutException
                        format:@"NSConnection reply timed out"];
            return nil;
        }
        [rl runMode:NSConnectionReplyMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.005]];
    }

    @synchronized(self) {
        [_pendingReplies removeObjectForKey:seqKey];
    }

    NSDictionary *reply = nil;
    NSArray *rcomps = nil;
    @synchronized(waitBox) {
        reply = [[[waitBox objectForKey:@"reply"] retain] autorelease];
        rcomps = [[[waitBox objectForKey:@"components"] retain] autorelease];
    }
    if (outReplyComps != NULL) {
        *outReplyComps = rcomps;
    }
    if (reply == nil) {
        [NSException raise:NSObjectInaccessibleException
                    format:@"NSConnection invalidated while awaiting reply"];
        return nil;
    }
    NSString *excName = [reply objectForKey:@"exceptionName"];
    if (excName != nil) {
        NSString *excReason = [reply objectForKey:@"exceptionReason"];
        [NSException raise:excName format:@"%@", excReason ? excReason : @"Remote exception"];
    }
    return reply;
}

- (NSDistantObject *)rootProxy
{
    if (!_isValid) return nil;
    if (_sendPort == nil) {
        if (_rootObject == nil) return nil;
        return [NSDistantObject proxyWithLocal:_rootObject connection:self];
    }
    NSMutableDictionary *req = [NSMutableDictionary dictionary];
    NSArray *rcomps = nil;
    NSDictionary *reply = [self _sendSyncRequest:req
                                           msgid:kDOMsgGetRootRequest
                                      extraPorts:nil
                                   outReplyComps:&rcomps];
    NSNumber *wid = [reply objectForKey:@"rootID"];
    if (wid == nil || [wid unsignedLongLongValue] == 0) {
        return nil;
    }
    return [NSDistantObject proxyWithTarget:(id)(uintptr_t)[wid unsignedLongLongValue]
                                 connection:self];
}

- (NSString *)_remoteRawTypesForWireID:(uint64_t)wireID selector:(SEL)sel
{
    if (!_isValid || _sendPort == nil || sel == NULL) return nil;
    NSMutableDictionary *req = [NSMutableDictionary dictionaryWithObjectsAndKeys:
        [NSNumber numberWithUnsignedLongLong:wireID], @"wireID",
        [NSString stringWithUTF8String:sel_getName(sel)], @"sel",
        nil];
    NSArray *rcomps = nil;
    NSDictionary *reply = [self _sendSyncRequest:req
                                           msgid:kDOMsgMethodSigRequest
                                      extraPorts:nil
                                   outReplyComps:&rcomps];
    return [reply objectForKey:@"types"];
}

- (id)_boxRawArg:(uintptr_t)raw type:(const DOTypeInfo *)ti portComponents:(NSMutableArray *)ports
{
    const char *b = ti->base;
    if (b[0] == '@' || b[0] == '#') {
        id obj = (id)(void *)raw;
        return [self _encodeObject:obj asByref:ti->isByref asBycopy:ti->isBycopy portComponents:ports];
    }
    if (b[0] == '^') {
        void *ptr = (void *)raw;
        if (ptr == NULL) return [NSNull null];
        id initVal = [NSNull null];
        if (!ti->isOut) {
            if (b[1] == '@') {
                id obj = *(id *)ptr;
                initVal = [self _encodeObject:obj asByref:ti->isByref asBycopy:ti->isBycopy portComponents:ports];
            } else if (b[1] == 'i') {
                initVal = [NSNumber numberWithInt:*(int *)ptr];
            } else if (b[1] == 'I') {
                initVal = [NSNumber numberWithUnsignedInt:*(unsigned int *)ptr];
            } else if (b[1] == 'q') {
                initVal = [NSNumber numberWithLongLong:*(long long *)ptr];
            } else if (b[1] == 'Q') {
                initVal = [NSNumber numberWithUnsignedLongLong:*(unsigned long long *)ptr];
            } else if (b[1] == 'c') {
                initVal = [NSNumber numberWithChar:*(char *)ptr];
            } else if (b[1] == 'B') {
                initVal = [NSNumber numberWithBool:*(bool *)ptr ? YES : NO];
            }
        }
        return [NSDictionary dictionaryWithObjectsAndKeys:
            [NSString stringWithUTF8String:b], @"__do_ptr",
            initVal, @"val",
            nil];
    }
    switch (b[0]) {
        case 'c': return [NSNumber numberWithChar:(char)raw];
        case 'C': return [NSNumber numberWithUnsignedChar:(unsigned char)raw];
        case 'B': return [NSNumber numberWithBool:(raw & 0xff) != 0];
        case 's': return [NSNumber numberWithShort:(short)raw];
        case 'S': return [NSNumber numberWithUnsignedShort:(unsigned short)raw];
        case 'i': return [NSNumber numberWithInt:(int)raw];
        case 'I': return [NSNumber numberWithUnsignedInt:(unsigned int)raw];
        case 'l': return [NSNumber numberWithLong:(long)raw];
        case 'L': return [NSNumber numberWithUnsignedLong:(unsigned long)raw];
        case 'q': return [NSNumber numberWithLongLong:(long long)raw];
        case 'Q': return [NSNumber numberWithUnsignedLongLong:(unsigned long long)raw];
        case ':': return raw ? [NSString stringWithUTF8String:sel_getName((SEL)raw)] : [NSNull null];
        case '*': return raw ? [NSString stringWithUTF8String:(const char *)raw] : [NSNull null];
        default:  return [NSNumber numberWithUnsignedLongLong:(unsigned long long)raw];
    }
}

- (uintptr_t)_unboxGPValue:(id)boxed type:(const DOTypeInfo *)ti fromComponents:(NSArray *)comps replyPort:(NSPort *)replyPort
{
    const char *b = ti->base;
    if (b[0] == 'v') return 0;
    if (b[0] == '@' || b[0] == '#') {
        return (uintptr_t)[self _decodeObject:boxed fromComponents:comps replyPort:replyPort];
    }
    if (boxed == nil || boxed == [NSNull null]) return 0;
    if (b[0] == ':' && [boxed isKindOfClass:[NSString class]]) {
        return (uintptr_t)sel_registerName([(NSString *)boxed UTF8String]);
    }
    if (b[0] == '*' && [boxed isKindOfClass:[NSString class]]) {
        return (uintptr_t)[(NSString *)boxed UTF8String];
    }
    if ([boxed isKindOfClass:[NSNumber class]]) {
        NSNumber *n = (NSNumber *)boxed;
        switch (b[0]) {
            case 'c': return (uintptr_t)(intptr_t)[n charValue];
            case 'C': return (uintptr_t)[n unsignedCharValue];
            case 'B': return (uintptr_t)([n boolValue] ? 1 : 0);
            case 's': return (uintptr_t)(intptr_t)[n shortValue];
            case 'S': return (uintptr_t)[n unsignedShortValue];
            case 'i': return (uintptr_t)(intptr_t)[n intValue];
            case 'I': return (uintptr_t)[n unsignedIntValue];
            case 'l': return (uintptr_t)[n longValue];
            case 'L': return (uintptr_t)[n unsignedLongValue];
            case 'q': return (uintptr_t)(int64_t)[n longLongValue];
            case 'Q': return (uintptr_t)(uint64_t)[n unsignedLongLongValue];
            default:  return (uintptr_t)(uint64_t)[n unsignedLongLongValue];
        }
    }
    return 0;
}

- (void)_writeBackOutArgs:(NSDictionary *)outVals
                 argInfos:(const DOTypeInfo *)argInfos
                 argCount:(NSUInteger)userArgs
                  rawArgs:(const uintptr_t *)rawArgs
           fromComponents:(NSArray *)comps
                replyPort:(NSPort *)replyPort
{
    if (outVals == nil || [outVals count] == 0) return;
    for (NSUInteger i = 0; i < userArgs; i++) {
        if (argInfos[2 + i].base[0] != '^') continue;
        void *ptr = (void *)rawArgs[i];
        if (ptr == NULL) continue;
        id val = [outVals objectForKey:[NSNumber numberWithUnsignedInteger:i]];
        if (val == nil) continue;
        char pt = argInfos[2 + i].base[1];
        if (pt == '@') {
            *(id *)ptr = [self _decodeObject:val fromComponents:comps replyPort:replyPort];
        } else if ([val isKindOfClass:[NSNumber class]]) {
            NSNumber *n = (NSNumber *)val;
            if (pt == 'i') *(int *)ptr = [n intValue];
            else if (pt == 'I') *(unsigned int *)ptr = [n unsignedIntValue];
            else if (pt == 'q') *(long long *)ptr = [n longLongValue];
            else if (pt == 'Q') *(unsigned long long *)ptr = [n unsignedLongLongValue];
            else if (pt == 'c') *(char *)ptr = [n charValue];
            else if (pt == 'B') *(bool *)ptr = [n boolValue] ? true : false;
        }
    }
}

- (uintptr_t)_sendRawSelector:(SEL)sel
                     rawTypes:(const char *)rawTypes
                       wireID:(uint64_t)wireID
                         args:(const uintptr_t *)rawArgs
                     argCount:(NSUInteger)argCount
{
    DOTypeInfo retInfo;
    DOTypeInfo argInfos[16];
    NSUInteger totalArgs = _do_parse_raw_types(rawTypes, &retInfo, argInfos, 16);
    NSUInteger userArgs = (totalArgs > 2) ? (totalArgs - 2) : 0;
    if (userArgs > argCount) userArgs = argCount;

    NSMutableArray *ports = [NSMutableArray array];
    NSMutableArray *packed = [NSMutableArray arrayWithCapacity:userArgs];
    for (NSUInteger i = 0; i < userArgs; i++) {
        [packed addObject:[self _boxRawArg:rawArgs[i] type:&argInfos[2 + i] portComponents:ports]];
    }

    NSMutableDictionary *req = [NSMutableDictionary dictionaryWithObjectsAndKeys:
        [NSNumber numberWithUnsignedLongLong:wireID], @"wireID",
        [NSString stringWithUTF8String:sel_getName(sel)], @"sel",
        [NSString stringWithUTF8String:rawTypes], @"types",
        packed, @"args",
        [NSNumber numberWithBool:retInfo.isOneway], @"oneway",
        nil];

    if (retInfo.isOneway) {
        if (![self _sendPacket:req msgid:kDOMsgInvokeRequest toPort:_sendPort extraPorts:ports]) {
            [self invalidate];
        }
        return 0;
    }

    NSArray *rcomps = nil;
    NSDictionary *reply = [self _sendSyncRequest:req
                                           msgid:kDOMsgInvokeRequest
                                      extraPorts:ports
                                   outReplyComps:&rcomps];
    [self _writeBackOutArgs:[reply objectForKey:@"outArgs"]
                   argInfos:argInfos
                   argCount:userArgs
                    rawArgs:rawArgs
             fromComponents:rcomps
                  replyPort:_sendPort];
    return [self _unboxGPValue:[reply objectForKey:@"ret"]
                          type:&retInfo
                fromComponents:rcomps
                     replyPort:_sendPort];
}

- (double)_sendRawSelectorFP:(SEL)sel
                    rawTypes:(const char *)rawTypes
                      wireID:(uint64_t)wireID
                        args:(const uintptr_t *)rawArgs
                    argCount:(NSUInteger)argCount
{
    DOTypeInfo retInfo;
    DOTypeInfo argInfos[16];
    NSUInteger totalArgs = _do_parse_raw_types(rawTypes, &retInfo, argInfos, 16);
    NSUInteger userArgs = (totalArgs > 2) ? (totalArgs - 2) : 0;
    if (userArgs > argCount) userArgs = argCount;

    NSMutableArray *ports = [NSMutableArray array];
    NSMutableArray *packed = [NSMutableArray arrayWithCapacity:userArgs];
    for (NSUInteger i = 0; i < userArgs; i++) {
        [packed addObject:[self _boxRawArg:rawArgs[i] type:&argInfos[2 + i] portComponents:ports]];
    }

    NSMutableDictionary *req = [NSMutableDictionary dictionaryWithObjectsAndKeys:
        [NSNumber numberWithUnsignedLongLong:wireID], @"wireID",
        [NSString stringWithUTF8String:sel_getName(sel)], @"sel",
        [NSString stringWithUTF8String:rawTypes], @"types",
        packed, @"args",
        [NSNumber numberWithBool:NO], @"oneway",
        nil];

    NSArray *rcomps = nil;
    NSDictionary *reply = [self _sendSyncRequest:req
                                           msgid:kDOMsgInvokeRequest
                                      extraPorts:ports
                                   outReplyComps:&rcomps];
    id retObj = [reply objectForKey:@"ret"];
    return [retObj isKindOfClass:[NSNumber class]] ? [retObj doubleValue] : 0.0;
}

- (void)_sendInvocation:(NSInvocation *)invocation
              forWireID:(uint64_t)wireID
               protocol:(Protocol *)protocol
{
    SEL sel = [invocation selector];
    NSMethodSignature *sig = [invocation methodSignature];
    const char *rawTypes = NULL;
    NSString *fetchedTypes = nil;
    if (protocol != NULL) {
        struct objc_method_description desc = protocol_getMethodDescription(protocol, sel, YES, YES);
        if (desc.types == NULL) desc = protocol_getMethodDescription(protocol, sel, NO, YES);
        rawTypes = desc.types;
    }
    if (rawTypes == NULL) {
        fetchedTypes = [self _remoteRawTypesForWireID:wireID selector:sel];
        rawTypes = fetchedTypes ? [fetchedTypes UTF8String] : NULL;
    }
    if (rawTypes == NULL) {
        /* Reconstruct a minimal type encoding from NSMethodSignature */
        NSMutableString *built = [NSMutableString stringWithUTF8String:[sig methodReturnType]];
        for (NSUInteger i = 0; i < [sig numberOfArguments]; i++) {
            [built appendFormat:@"%s", [sig getArgumentTypeAtIndex:i]];
        }
        fetchedTypes = built;
        rawTypes = [fetchedTypes UTF8String];
    }

    NSUInteger nargs = [sig numberOfArguments];
    NSUInteger userArgs = (nargs > 2) ? (nargs - 2) : 0;
    uintptr_t rawArgs[6] = { 0, 0, 0, 0, 0, 0 };
    if (userArgs > 6) userArgs = 6;
    for (NSUInteger i = 0; i < userArgs; i++) {
        [invocation getArgument:&rawArgs[i] atIndex:2 + i];
    }

    const char *retType = [sig methodReturnType];
    while (*retType == 'r' || *retType == 'n' || *retType == 'N' ||
           *retType == 'o' || *retType == 'O' || *retType == 'R' || *retType == 'V') {
        retType++;
    }
    if (retType[0] == 'd' || retType[0] == 'f') {
        double dv = [self _sendRawSelectorFP:sel rawTypes:rawTypes wireID:wireID args:rawArgs argCount:userArgs];
        if (retType[0] == 'f') {
            float fv = (float)dv;
            [invocation setReturnValue:&fv];
        } else {
            [invocation setReturnValue:&dv];
        }
    } else {
        uintptr_t rv = [self _sendRawSelector:sel rawTypes:rawTypes wireID:wireID args:rawArgs argCount:userArgs];
        if (retType[0] != 'v') {
            [invocation setReturnValue:&rv];
        }
    }
}

/* -------------------------------------------------------------------------- */
/* Incoming Mach Port Message Dispatch                                        */
/* -------------------------------------------------------------------------- */

- (void)_handleInvokeRequest:(NSDictionary *)req
                  components:(NSArray *)components
                   replyPort:(NSPort *)replyPort
{
    NSNumber *seqNum = [req objectForKey:@"seq"];
    uint64_t wireID = [[req objectForKey:@"wireID"] unsignedLongLongValue];
    NSString *selStr = [req objectForKey:@"sel"];
    NSString *typesStr = [req objectForKey:@"types"];
    NSArray *argBoxes = [req objectForKey:@"args"];
    BOOL oneway = [[req objectForKey:@"oneway"] boolValue];

    id target = [self _localObjectForWireID:wireID];
    SEL sel = selStr ? sel_registerName([selStr UTF8String]) : NULL;
    NSMutableDictionary *reply = [NSMutableDictionary dictionary];
    if (seqNum != nil) [reply setObject:seqNum forKey:@"seq"];
    NSMutableArray *replyPorts = [NSMutableArray array];

    if (target == nil || sel == NULL) {
        if (!oneway) {
            [reply setObject:NSObjectNotAvailableException forKey:@"exceptionName"];
            [reply setObject:@"Target object or selector unavailable" forKey:@"exceptionReason"];
            [self _sendPacket:reply msgid:kDOMsgInvokeReply toPort:replyPort extraPorts:nil];
        }
        return;
    }

    /* Unwrap NSProtocolChecker after verifying protocol membership */
    id actualTarget = target;
    if (_do_obj_is_class(target, [NSProtocolChecker class])) {
        NSProtocolChecker *checker = (NSProtocolChecker *)target;
        if ([checker methodSignatureForSelector:sel] == nil) {
            if (!oneway) {
                [reply setObject:NSInvalidArgumentException forKey:@"exceptionName"];
                [reply setObject:@"Selector not in protocol" forKey:@"exceptionReason"];
                [self _sendPacket:reply msgid:kDOMsgInvokeReply toPort:replyPort extraPorts:nil];
            }
            return;
        }
        actualTarget = [checker target];
    }

    const char *rawTypes = (typesStr && [typesStr length] > 0) ? [typesStr UTF8String] : NULL;
    if (rawTypes == NULL) {
        Method m = class_getInstanceMethod(object_getClass(actualTarget), sel);
        if (m != NULL) rawTypes = method_getTypeEncoding(m);
    }
    if (rawTypes == NULL) {
        if (!oneway) {
            [reply setObject:NSInvalidArgumentException forKey:@"exceptionName"];
            [reply setObject:@"Method signature unavailable" forKey:@"exceptionReason"];
            [self _sendPacket:reply msgid:kDOMsgInvokeReply toPort:replyPort extraPorts:nil];
        }
        return;
    }

    DOTypeInfo retInfo;
    DOTypeInfo argInfos[16];
    NSUInteger totalArgs = _do_parse_raw_types(rawTypes, &retInfo, argInfos, 16);
    NSUInteger userArgs = (totalArgs > 2) ? (totalArgs - 2) : 0;
    if (userArgs > 6) userArgs = 6;

    uintptr_t gp[6] = { 0, 0, 0, 0, 0, 0 };
    id outIds[6] = { nil, nil, nil, nil, nil, nil };
    int64_t outInts[6] = { 0, 0, 0, 0, 0, 0 };
    BOOL isOutPtr[6] = { NO, NO, NO, NO, NO, NO };
    char outPtrType[6] = { 0, 0, 0, 0, 0, 0 };

    for (NSUInteger i = 0; i < userArgs; i++) {
        id box = (i < [argBoxes count]) ? [argBoxes objectAtIndex:i] : [NSNull null];
        const DOTypeInfo *ti = &argInfos[2 + i];
        if (ti->base[0] == '^') {
            if (box != nil && box != [NSNull null] && [box isKindOfClass:[NSDictionary class]]) {
                id initVal = [(NSDictionary *)box objectForKey:@"val"];
                isOutPtr[i] = YES;
                outPtrType[i] = ti->base[1];
                if (ti->base[1] == '@') {
                    outIds[i] = [self _decodeObject:initVal fromComponents:components replyPort:replyPort];
                    gp[i] = (uintptr_t)&outIds[i];
                } else {
                    if ([initVal isKindOfClass:[NSNumber class]]) {
                        outInts[i] = [(NSNumber *)initVal longLongValue];
                    }
                    gp[i] = (uintptr_t)&outInts[i];
                }
            } else {
                gp[i] = 0;
            }
        } else {
            gp[i] = [self _unboxGPValue:box type:ti fromComponents:components replyPort:replyPort];
        }
    }

    @try {
        IMP imp = [actualTarget methodForSelector:sel];
        if (imp == NULL) {
            [NSException raise:NSInvalidArgumentException format:@"Selector not implemented"];
        }
        if (retInfo.base[0] == 'd' || retInfo.base[0] == 'f') {
            double dv = 0.0;
            switch (userArgs) {
                case 0: dv = ((double (*)(id, SEL))imp)(actualTarget, sel); break;
                case 1: dv = ((double (*)(id, SEL, uintptr_t))imp)(actualTarget, sel, gp[0]); break;
                case 2: dv = ((double (*)(id, SEL, uintptr_t, uintptr_t))imp)(actualTarget, sel, gp[0], gp[1]); break;
                case 3: dv = ((double (*)(id, SEL, uintptr_t, uintptr_t, uintptr_t))imp)(actualTarget, sel, gp[0], gp[1], gp[2]); break;
                default: dv = ((double (*)(id, SEL, uintptr_t, uintptr_t, uintptr_t, uintptr_t))imp)(actualTarget, sel, gp[0], gp[1], gp[2], gp[3]); break;
            }
            if (!oneway) {
                [reply setObject:[NSNumber numberWithDouble:dv] forKey:@"ret"];
            }
        } else {
            uintptr_t rv = 0;
            switch (userArgs) {
                case 0: rv = ((uintptr_t (*)(id, SEL))imp)(actualTarget, sel); break;
                case 1: rv = ((uintptr_t (*)(id, SEL, uintptr_t))imp)(actualTarget, sel, gp[0]); break;
                case 2: rv = ((uintptr_t (*)(id, SEL, uintptr_t, uintptr_t))imp)(actualTarget, sel, gp[0], gp[1]); break;
                case 3: rv = ((uintptr_t (*)(id, SEL, uintptr_t, uintptr_t, uintptr_t))imp)(actualTarget, sel, gp[0], gp[1], gp[2]); break;
                case 4: rv = ((uintptr_t (*)(id, SEL, uintptr_t, uintptr_t, uintptr_t, uintptr_t))imp)(actualTarget, sel, gp[0], gp[1], gp[2], gp[3]); break;
                case 5: rv = ((uintptr_t (*)(id, SEL, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t))imp)(actualTarget, sel, gp[0], gp[1], gp[2], gp[3], gp[4]); break;
                default: rv = ((uintptr_t (*)(id, SEL, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t))imp)(actualTarget, sel, gp[0], gp[1], gp[2], gp[3], gp[4], gp[5]); break;
            }
            if (!oneway && retInfo.base[0] != 'v') {
                id boxedRet = [self _boxRawArg:rv type:&retInfo portComponents:replyPorts];
                [reply setObject:boxedRet forKey:@"ret"];
            }
        }
        if (!oneway) {
            NSMutableDictionary *outDict = [NSMutableDictionary dictionary];
            for (NSUInteger i = 0; i < userArgs; i++) {
                if (!isOutPtr[i]) continue;
                id encoded = nil;
                if (outPtrType[i] == '@') {
                    encoded = [self _encodeObject:outIds[i]
                                          asByref:argInfos[2 + i].isByref
                                         asBycopy:argInfos[2 + i].isBycopy
                                   portComponents:replyPorts];
                } else {
                    encoded = [NSNumber numberWithLongLong:outInts[i]];
                }
                if (encoded != nil) {
                    [outDict setObject:encoded forKey:[NSNumber numberWithUnsignedInteger:i]];
                }
            }
            if ([outDict count] > 0) {
                [reply setObject:outDict forKey:@"outArgs"];
            }
        }
    } @catch (NSException *ex) {
        if (!oneway) {
            [reply setObject:([ex name] ?: NSGenericException) forKey:@"exceptionName"];
            [reply setObject:([ex reason] ?: @"Exception") forKey:@"exceptionReason"];
        }
    }

    if (!oneway) {
        [self _sendPacket:reply msgid:kDOMsgInvokeReply toPort:replyPort extraPorts:replyPorts];
    }
}

- (void)handlePortMessage:(NSPortMessage *)portMessage
{
    if (!_isValid || portMessage == nil) return;
    NSArray *components = [portMessage components];
    if (components == nil || [components count] == 0) return;
    id first = [components objectAtIndex:0];
    if (![first isKindOfClass:[NSData class]]) return;

    NSDictionary *packet = nil;
    @try {
        packet = [NSKeyedUnarchiver unarchiveObjectWithData:(NSData *)first];
    } @catch (NSException *ex) {
        (void)ex;
        return;
    }
    if (![packet isKindOfClass:[NSDictionary class]]) return;

    uint32_t msgid = [portMessage msgid];
    NSPort *replyPort = [portMessage sendPort];

    /* Replies match a pending synchronous request on self or a peer child. */
    if (msgid == kDOMsgGetRootReply || msgid == kDOMsgMethodSigReply || msgid == kDOMsgInvokeReply) {
        NSNumber *seqNum = [packet objectForKey:@"seq"];
        if (seqNum == nil) return;
        NSMutableDictionary *waitBox = nil;
        @synchronized(self) {
            waitBox = [_pendingReplies objectForKey:seqNum];
            if (waitBox == nil && [_peerConnections count] > 0) {
                NSArray *children = [_peerConnections allValues];
                for (NSUInteger i = 0; i < [children count]; i++) {
                    NSConnection *ch = [children objectAtIndex:i];
                    @synchronized(ch) {
                        waitBox = [ch->_pendingReplies objectForKey:seqNum];
                    }
                    if (waitBox != nil) break;
                }
            }
        }
        if (waitBox != nil) {
            @synchronized(waitBox) {
                [waitBox setObject:packet forKey:@"reply"];
                if (components != nil) {
                    [waitBox setObject:components forKey:@"components"];
                }
                [waitBox setObject:[NSNumber numberWithBool:YES] forKey:@"done"];
            }
        }
        return;
    }

    NSConnection *dispatchConn = (_sendPort == nil && replyPort != nil)
        ? [self _peerConnectionForPort:replyPort]
        : self;

    if (msgid == kDOMsgGetRootRequest) {
        NSNumber *seqNum = [packet objectForKey:@"seq"];
        NSMutableDictionary *reply = [NSMutableDictionary dictionary];
        if (seqNum != nil) [reply setObject:seqNum forKey:@"seq"];
        uint64_t rootID = (dispatchConn->_rootObject != nil) ? 1ULL : 0ULL;
        [reply setObject:[NSNumber numberWithUnsignedLongLong:rootID] forKey:@"rootID"];
        [dispatchConn _sendPacket:reply msgid:kDOMsgGetRootReply toPort:replyPort extraPorts:nil];
        return;
    }

    if (msgid == kDOMsgMethodSigRequest) {
        NSNumber *seqNum = [packet objectForKey:@"seq"];
        uint64_t wireID = [[packet objectForKey:@"wireID"] unsignedLongLongValue];
        NSString *selStr = [packet objectForKey:@"sel"];
        SEL sel = selStr ? sel_registerName([selStr UTF8String]) : NULL;
        id target = [dispatchConn _localObjectForWireID:wireID];
        const char *types = NULL;
        if (target != nil && sel != NULL) {
            if (_do_obj_is_class(target, [NSProtocolChecker class])) {
                NSProtocolChecker *ch = (NSProtocolChecker *)target;
                struct objc_method_description d = protocol_getMethodDescription([ch protocol], sel, YES, YES);
                if (d.types == NULL) d = protocol_getMethodDescription([ch protocol], sel, NO, YES);
                types = d.types;
            } else {
                Method m = class_getInstanceMethod(object_getClass(target), sel);
                if (m != NULL) types = method_getTypeEncoding(m);
            }
        }
        NSMutableDictionary *reply = [NSMutableDictionary dictionary];
        if (seqNum != nil) [reply setObject:seqNum forKey:@"seq"];
        if (types != NULL) {
            [reply setObject:[NSString stringWithUTF8String:types] forKey:@"types"];
        }
        [dispatchConn _sendPacket:reply msgid:kDOMsgMethodSigReply toPort:replyPort extraPorts:nil];
        return;
    }

    if (msgid == kDOMsgInvokeRequest) {
        [dispatchConn _handleInvokeRequest:packet components:components replyPort:replyPort];
    }
}

@end
