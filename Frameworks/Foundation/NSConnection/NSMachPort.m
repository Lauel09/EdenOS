// SPDX-License-Identifier: MPL-2.0
// NSMachPort: NSPort backed by a Mach receive right. Sending/receiving
// components (NSData and NSMachPort) uses a Mach complex message whose
// OOL payload carries the data components and whose port descriptors
// carry reply/component port send rights.
#import <Foundation/NSPort.h>
#import <Foundation/NSPortMessage.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSException.h>
#import <Foundation/NSNotification.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSRunLoop.h>
#import <Foundation/NSString.h>
#import <Foundation/NSTimer.h>
#import <CoreFoundation/CFMachPort.h>
#import <CoreFoundation/CFRunLoop.h>
#import <dispatch/dispatch.h>
#include <mach/mach.h>
#include <mach/message.h>
#include <stddef.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    mach_msg_header_t header;
    mach_msg_body_t body;
    mach_msg_descriptor_t descriptors[1];
} F73MachComplexMessage;

static NSMutableDictionary *F73MachPortCache(void)
{
    static NSMutableDictionary *cache = nil;
    if (cache == nil)
        cache = [[NSMutableDictionary alloc] init];
    return cache;
}

static void F73MachPortCacheStore(NSMachPort *port, unsigned int machPort)
{
    if (machPort == MACH_PORT_NULL)
        return;
    @synchronized([NSMachPort class]) {
        NSNumber *key = [NSNumber numberWithUnsignedInt:machPort];
        if ([F73MachPortCache() objectForKey:key] == nil)
            [F73MachPortCache() setObject:port forKey:key];
    }
}

static void F73MachPortCacheRemove(NSMachPort *port, unsigned int machPort)
{
    if (machPort == MACH_PORT_NULL)
        return;
    @synchronized([NSMachPort class]) {
        NSNumber *key = [NSNumber numberWithUnsignedInt:machPort];
        if ([F73MachPortCache() objectForKey:key] == port)
            [F73MachPortCache() removeObjectForKey:key];
    }
}

static NSMachPort *F73MachPortWrapperFor(unsigned int machPort)
{
    NSMachPort *cached = nil;
    @synchronized([NSMachPort class]) {
        cached = [F73MachPortCache() objectForKey:[NSNumber numberWithUnsignedInt:machPort]];
    }
    if (cached != nil)
        return cached;
    return (NSMachPort *)[NSMachPort portWithMachPort:machPort];
}

@interface NSMachPort (F73MachPortPrivate)
- (void)_deliverMachMessage:(void *)msg size:(CFIndex)size;
- (void)_drainReceivedMessages;
- (void)_unscheduleAll;
@end

@interface F73MachPortTimerTarget : NSObject {
    NSMachPort *_port;
}
- (id)initWithPort:(NSMachPort *)port;
- (void)fire:(NSTimer *)timer;
@end

@implementation F73MachPortTimerTarget
- (id)initWithPort:(NSMachPort *)port
{
    self = [super init];
    if (self != nil)
        _port = port;
    return self;
}
- (void)fire:(NSTimer *)timer
{
    (void)timer;
    [_port _drainReceivedMessages];
}
@end

@implementation NSMachPort

- (instancetype)init
{
    mach_port_t name = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &name) != KERN_SUCCESS)
        return nil;
    mach_port_insert_right(mach_task_self(), name, name, MACH_MSG_TYPE_MAKE_SEND);
    _machPort = name;
    _options = NSMachPortDeallocateNone;
    _valid = YES;
    _ownsRights = YES;
    _schedules = [[NSMutableArray alloc] init];
    F73MachPortCacheStore(self, _machPort);
    return self;
}

- (instancetype)initWithMachPort:(unsigned int)machPort
{
    NSMachPort *port = [self initWithMachPort:machPort options:NSMachPortDeallocateNone];
    if (port != nil) {
        mach_port_type_t types = 0;
        BOOL hadSend = mach_port_type(mach_task_self(), machPort, &types) == KERN_SUCCESS && (types & MACH_PORT_TYPE_SEND) != 0;
        mach_port_insert_right(mach_task_self(), machPort, machPort, MACH_MSG_TYPE_MAKE_SEND);
        port->_plainInit = YES;
        port->_hadSendRightAtWrap = hadSend;
    }
    return port;
}

- (instancetype)initWithMachPort:(unsigned int)machPort options:(NSMachPortOptions)options
{
    if (machPort == MACH_PORT_NULL) {
        return nil;
    }
    _machPort = machPort;
    _options = options;
    _valid = YES;
    _ownsRights = NO;
    _schedules = [[NSMutableArray alloc] init];
    F73MachPortCacheStore(self, _machPort);
    return self;
}

+ (NSPort *)portWithMachPort:(unsigned int)machPort
{
    if (machPort == MACH_PORT_NULL)
        return nil;
    NSMachPort *cached = nil;
    @synchronized([NSMachPort class]) {
        cached = [F73MachPortCache() objectForKey:[NSNumber numberWithUnsignedInt:machPort]];
    }
    if (cached != nil)
        return [[cached retain] autorelease];
    return [[[self alloc] initWithMachPort:machPort] autorelease];
}

+ (NSPort *)portWithMachPort:(unsigned int)machPort options:(NSMachPortOptions)options
{
    if (machPort == MACH_PORT_NULL)
        return nil;
    NSMachPort *cached = nil;
    @synchronized([NSMachPort class]) {
        cached = [F73MachPortCache() objectForKey:[NSNumber numberWithUnsignedInt:machPort]];
    }
    if (cached != nil)
        return [[cached retain] autorelease];
    return [[[self alloc] initWithMachPort:machPort options:options] autorelease];
}

- (unsigned int)machPort
{
    return _machPort;
}

- (unsigned int)_machPort
{
    return _machPort;
}

- (void)_setMachPort:(unsigned int)machPort
{
    F73MachPortCacheRemove(self, _machPort);
    _machPort = machPort;
    F73MachPortCacheStore(self, _machPort);
}

- (NSUInteger)_flags
{
    return _options;
}

- (void)_setFlags:(NSUInteger)flags
{
    _options = flags;
}

- (unsigned long)_cfTypeID
{
    return CFMachPortGetTypeID();
}

- (BOOL)_isDeallocating
{
    return NO;
}

- (BOOL)_tryRetain
{
    [self retain];
    return YES;
}

- (NSUInteger)_retainCount
{
    return [self retainCount];
}

- (void)_increaseRetainCountWithLock:(void *)lock
{
    (void)lock;
    [self retain];
}

- (void)_decreaseRetainCountAndMaybeDeallocWithLock:(void *)lock andPerformWhenZero:(void (^)(void))block
{
    (void)lock;
    if ([self retainCount] == 1 && block != nil)
        block();
    [self release];
}

- (id)_delegate
{
    return _delegate;
}

- (void)_setDelegate:(id)delegate
{
    [self setDelegate:delegate];
}

+ (void)_fixNSMachPortLeak
{
}

+ (void)resetAllPorts
{
}

+ (id)parseMachMessage:(void *)message localPort:(id)local remotePort:(id)remote msgid:(NSUInteger *)msgid components:(id)components
{
    (void)message;
    (void)local;
    (void)remote;
    (void)msgid;
    (void)components;
    NSLog(@"[NSMachPort parseMachMessage:localPort:remotePort:msgid:components:] unimplemented");
    return nil;
}

- (id <NSMachPortDelegate>)delegate
{
    return _delegate;
}

- (void)setDelegate:(id <NSMachPortDelegate>)anObject
{
    _delegate = anObject;
}

- (BOOL)isValid
{
    return _valid;
}

- (NSUInteger)reservedSpaceLength
{
    return 0;
}

- (void)_unscheduleAll
{
    NSUInteger i;
    for (i = 0; i < [_schedules count]; i++) {
        NSDictionary *entry = [_schedules objectAtIndex:i];
        NSTimer *timer = [entry objectForKey:@"timer"];
        [timer invalidate];
    }
    [_schedules removeAllObjects];
}

- (void)invalidate
{
    if (!_valid)
        return;
    _valid = NO;
    [[NSNotificationCenter defaultCenter] postNotificationName:NSPortDidBecomeInvalidNotification object:self];
    [self _unscheduleAll];
    F73MachPortCacheRemove(self, _machPort);
    if (_plainInit) {
        if (_hadSendRightAtWrap)
            mach_port_deallocate(mach_task_self(), _machPort);
        else
            mach_port_destroy(mach_task_self(), _machPort);
    } else if ((_options & NSMachPortDeallocateReceiveRight) != 0) {
        mach_port_destroy(mach_task_self(), _machPort);
    } else {
        if ((_options & NSMachPortDeallocateSendRight) != 0)
            mach_port_mod_refs(mach_task_self(), _machPort, MACH_PORT_RIGHT_SEND, -1);
    }
}

- (void)dealloc
{
    F73MachPortCacheRemove(self, _machPort);
    if (_valid) {
        [[NSNotificationCenter defaultCenter] postNotificationName:NSPortDidBecomeInvalidNotification object:self];
        [self _unscheduleAll];
        if (_ownsRights)
            mach_port_destroy(mach_task_self(), _machPort);
    }
    [_schedules release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone
{
    NSMachPort *copy = [[NSMachPort allocWithZone:zone] initWithMachPort:_machPort options:_options];
    if (copy != nil && !_valid)
        copy->_valid = NO;
    return copy;
}

- (void)encodeWithCoder:(NSCoder *)coder
{
    [coder encodeObject:[NSNumber numberWithUnsignedInt:_machPort] forKey:@"machPort"];
}

- (id)initWithCoder:(NSCoder *)coder
{
    NSNumber *number = [coder decodeObjectForKey:@"machPort"];
    unsigned int machPort = number != nil ? [number unsignedIntValue] : MACH_PORT_NULL;
    if (machPort == MACH_PORT_NULL)
        return [self init];
    return [self initWithMachPort:machPort];
}

- (void)scheduleInRunLoop:(NSRunLoop *)runLoop forMode:(NSString *)mode
{
    if (!_valid || runLoop == nil)
        return;
    NSUInteger i;
    for (i = 0; i < [_schedules count]; i++) {
        NSDictionary *entry = [_schedules objectAtIndex:i];
        if ([entry objectForKey:@"runLoop"] == runLoop && [[entry objectForKey:@"mode"] isEqualToString:mode])
            return;
    }
    F73MachPortTimerTarget *target = [[F73MachPortTimerTarget alloc] initWithPort:self];
    NSTimer *timer = [NSTimer timerWithTimeInterval:0.005 target:target selector:@selector(fire:) userInfo:nil repeats:YES];
    [target release];
    if (timer == nil)
        return;
    [runLoop addTimer:timer forMode:mode];
    NSDictionary *entry = [NSDictionary dictionaryWithObjectsAndKeys:
        runLoop, @"runLoop", mode, @"mode",
        timer, @"timer", nil];
    [_schedules addObject:entry];
}

- (void)removeFromRunLoop:(NSRunLoop *)runLoop forMode:(NSString *)mode
{
    NSUInteger i;
    for (i = 0; i < [_schedules count]; i++) {
        NSDictionary *entry = [_schedules objectAtIndex:i];
        if ([entry objectForKey:@"runLoop"] == runLoop && [[entry objectForKey:@"mode"] isEqualToString:mode]) {
            NSTimer *timer = [entry objectForKey:@"timer"];
            [timer invalidate];
            [_schedules removeObjectAtIndex:i];
            return;
        }
    }
}

- (void)addConnection:(NSConnection *)connection toRunLoop:(NSRunLoop *)runLoop forMode:(NSString *)mode
{
    [self scheduleInRunLoop:runLoop forMode:mode];
}

- (void)removeConnection:(NSConnection *)connection toRunLoop:(NSRunLoop *)runLoop forMode:(NSString *)mode
{
    [self removeFromRunLoop:runLoop forMode:mode];
}

- (BOOL)sendBeforeDate:(NSDate *)limitDate components:(NSMutableArray *)components from:(NSPort *)receivePort reserved:(NSUInteger)headerSpaceReserved
{
    return [self sendBeforeDate:limitDate msgid:0 components:components from:receivePort reserved:headerSpaceReserved];
}

- (BOOL)sendBeforeDate:(NSDate *)limitDate msgid:(NSUInteger)msgID components:(NSMutableArray *)components from:(NSPort *)fromPort reserved:(NSUInteger)headerSpaceReserved
{
    {
        mach_port_type_t types = 0;
        if (mach_port_type(mach_task_self(), _machPort, &types) != KERN_SUCCESS) {
            [NSException raise:NSInvalidSendPortException format:@"[NSMachPort sendBeforeDate:] destination port invalid"];
            return NO;
        }
    }
    if (headerSpaceReserved > [self reservedSpaceLength]) {
        [NSException raise:NSPortSendException format:@"[NSMachPort sendBeforeDate:] Cannot send ((ipc/send) invalid memory)"];
        return NO;
    }
    NSMutableData *blob = [NSMutableData dataWithCapacity:64];
    unsigned int magic = 0x4d37464d;
    unsigned int msgid = (unsigned int)msgID;
    unsigned int hasReply = 0;
    NSMutableArray *portComponents = [NSMutableArray array];
    NSUInteger i;
    if (fromPort != nil && [fromPort isKindOfClass:[NSMachPort class]])
        hasReply = 1;
    for (i = 0; i < [components count]; i++) {
        id component = [components objectAtIndex:i];
        if ([component isKindOfClass:[NSData class]]) {
            unsigned char kind = 1;
            unsigned int length = (unsigned int)[component length];
            [blob appendBytes:&kind length:1];
            [blob appendBytes:&length length:4];
            [blob appendData:component];
        } else if ([component isKindOfClass:[NSMachPort class]]) {
            unsigned char kind = 2;
            unsigned int length = 0;
            [blob appendBytes:&kind length:1];
            [blob appendBytes:&length length:4];
            [portComponents addObject:component];
        } else {
            NSLog(@"*** D.O. message send ignoring unknown component type '%s'", class_getName([component class]));
        }
    }
    NSMutableData *wire = [NSMutableData dataWithCapacity:64];
    [wire appendBytes:&magic length:4];
    [wire appendBytes:&msgid length:4];
    [wire appendBytes:&hasReply length:4];
    [wire appendData:blob];

    NSUInteger descCount = 1 + ((hasReply || [portComponents count] > 0) ? 1 : 0);
    mach_msg_size_t msgSize = (mach_msg_size_t)(offsetof(F73MachComplexMessage, descriptors) + descCount * sizeof(mach_msg_descriptor_t));
    void *buffer = calloc(1, msgSize);
    if (buffer == NULL)
        return NO;
    F73MachComplexMessage *message = (F73MachComplexMessage *)buffer;
    mach_msg_header_t *header = &message->header;
    mach_msg_body_t *body = &message->body;
    mach_msg_descriptor_t *descriptors = message->descriptors;
    header->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_COPY_SEND, 0, 0, MACH_MSGH_BITS_COMPLEX);
    header->msgh_size = msgSize;
    header->msgh_remote_port = _machPort;
    header->msgh_local_port = MACH_PORT_NULL;
    header->msgh_voucher_port = MACH_PORT_NULL;
    header->msgh_id = 0;
    body->msgh_descriptor_count = (mach_msg_type_number_t)descCount;
    descriptors[0].out_of_line.address = [wire mutableBytes];
    descriptors[0].out_of_line.size = (mach_msg_size_t)[wire length];
    descriptors[0].out_of_line.deallocate = FALSE;
    descriptors[0].out_of_line.copy = MACH_MSG_VIRTUAL_COPY;
    descriptors[0].out_of_line.type = MACH_MSG_OOL_DESCRIPTOR;
    mach_port_t *portNamesBuffer = NULL;
    NSUInteger d = 1;
    if (hasReply || [portComponents count] > 0) {
        NSMutableArray *allPorts = [NSMutableArray array];
        if (hasReply)
            [allPorts addObject:[NSNumber numberWithUnsignedInt:[(NSMachPort *)fromPort machPort]]];
        for (i = 0; i < [portComponents count]; i++)
            [allPorts addObject:[NSNumber numberWithUnsignedInt:[[portComponents objectAtIndex:i] machPort]]];
        mach_port_t *names = malloc(sizeof(mach_port_t) * [allPorts count]);
        portNamesBuffer = names;
        if (names != NULL) {
            for (i = 0; i < [allPorts count]; i++)
                names[i] = [[allPorts objectAtIndex:i] unsignedIntValue];
            descriptors[d].ool_ports.address = names;
            descriptors[d].ool_ports.count = (mach_msg_size_t)[allPorts count];
            descriptors[d].ool_ports.disposition = MACH_MSG_TYPE_COPY_SEND;
            descriptors[d].ool_ports.deallocate = FALSE;
            descriptors[d].ool_ports.type = MACH_MSG_OOL_PORTS_DESCRIPTOR;
            d++;
        }
    }
    mach_msg_option_t options = MACH_SEND_MSG;
    mach_msg_timeout_t timeout = 0;
    if (limitDate != nil) {
        NSTimeInterval remain = [limitDate timeIntervalSinceNow];
        timeout = remain > 0 ? (mach_msg_timeout_t)(remain * 1000.0) : 0;
        options |= MACH_SEND_TIMEOUT;
    }
    kern_return_t kr = mach_msg(header, options, msgSize, 0, MACH_PORT_NULL, timeout, MACH_PORT_NULL);
    free(portNamesBuffer);
    free(buffer);
    return kr == KERN_SUCCESS;
}

- (void)handlePortMessage:(NSPortMessage *)portMessage
{
    if (_delegate != nil && [_delegate respondsToSelector:@selector(handlePortMessage:)])
        [_delegate handlePortMessage:portMessage];
}

- (BOOL)sendBeforeTime:(double)time streamData:(id)data components:(id)components from:(id)from msgid:(NSUInteger)msgid
{
    if (data != nil) {
        NSLog(@"[NSMachPort sendBeforeTime:streamData:components:from:msgid:] streamData unimplemented");
        return NO;
    }
    NSDate *date = [NSDate dateWithTimeIntervalSinceReferenceDate:time];
    return [self sendBeforeDate:date msgid:msgid components:components from:from reserved:0];
}

+ (BOOL)sendBeforeTime:(double)time streamData:(id)data components:(id)components to:(id)port from:(id)from msgid:(NSUInteger)msgid reserved:(NSUInteger)reserved
{
    if (data != nil) {
        NSLog(@"[NSMachPort sendBeforeTime:streamData:components:to:from:msgid:reserved:] streamData unimplemented");
        return NO;
    }
    if (port == nil || ![port isKindOfClass:[NSMachPort class]])
        return NO;
    NSDate *date = [NSDate dateWithTimeIntervalSinceReferenceDate:time];
    return [(NSMachPort *)port sendBeforeDate:date msgid:msgid components:components from:from reserved:reserved];
}

- (void)_deliverMachMessage:(void *)msg size:(CFIndex)size
{
    (void)size;
    if (!_valid)
        return;
    id delegate = _delegate;
    if (delegate != nil && [delegate respondsToSelector:@selector(handleMachMessage:)]) {
        [delegate handleMachMessage:msg];
        return;
    }
    mach_msg_header_t *header = (mach_msg_header_t *)msg;
    if ((header->msgh_bits & MACH_MSGH_BITS_COMPLEX) == 0) {
        fprintf(stderr, "NSMachPort: dropping undecodable Mach message\n");
        return;
    }
    F73MachComplexMessage *complexMessage = (F73MachComplexMessage *)msg;
    mach_msg_body_t *body = &complexMessage->body;
    mach_msg_descriptor_t *descriptors = complexMessage->descriptors;
    NSData *blobData = nil;
    NSMutableArray *portNames = [NSMutableArray array];
    if (body->msgh_descriptor_count > 0 && descriptors[0].out_of_line.type == MACH_MSG_OOL_DESCRIPTOR && descriptors[0].out_of_line.address != NULL) {
        blobData = [NSData dataWithBytes:descriptors[0].out_of_line.address length:descriptors[0].out_of_line.size];
        mach_msg_type_number_t i;
        for (i = 1; i < body->msgh_descriptor_count; i++) {
            if (descriptors[i].ool_ports.type == MACH_MSG_OOL_PORTS_DESCRIPTOR) {
                mach_port_t *names = (mach_port_t *)descriptors[i].ool_ports.address;
                mach_msg_size_t n;
                for (n = 0; n < descriptors[i].ool_ports.count; n++)
                    [portNames addObject:[NSNumber numberWithUnsignedInt:names[n]]];
            }
        }
    }
    if (blobData == nil || [blobData length] < 12) {
        fprintf(stderr, "NSMachPort: dropping undecodable Mach message\n");
        return;
    }
    const unsigned char *bytes = [blobData bytes];
    unsigned int magic = 0;
    unsigned int msgid = 0;
    unsigned int hasReply = 0;
    memcpy(&magic, bytes, 4);
    memcpy(&msgid, bytes + 4, 4);
    memcpy(&hasReply, bytes + 8, 4);
    if (magic != 0x4d37464d) {
        fprintf(stderr, "NSMachPort: dropping undecodable Mach message\n");
        return;
    }
    NSUInteger portIndex = 0;
    NSPort *sendPort = nil;
    if (hasReply && portIndex < [portNames count]) {
        sendPort = F73MachPortWrapperFor([[portNames objectAtIndex:portIndex] unsignedIntValue]);
        portIndex++;
    }
    NSMutableArray *components = [NSMutableArray array];
    NSUInteger pos = 12;
    NSUInteger total = [blobData length];
    while (pos + 5 <= total) {
        unsigned char kind = bytes[pos];
        unsigned int length = 0;
        memcpy(&length, bytes + pos + 1, 4);
        pos += 5;
        if (pos + length > total)
            break;
        if (kind == 1) {
            dispatch_data_t data = NULL;
            if (length > 0) {
                void *copy = malloc(length);
                if (copy != NULL) {
                    memcpy(copy, bytes + pos, length);
                    data = dispatch_data_create(copy, length, NULL, DISPATCH_DATA_DESTRUCTOR_FREE);
                }
            } else {
                data = dispatch_data_create("", 0, NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
            }
            if (data != NULL)
                [components addObject:data];
            else if (length == 0)
                [components addObject:[NSData data]];
            else
                [components addObject:[NSData dataWithBytes:bytes + pos length:length]];
        } else if (kind == 2) {
            if (portIndex < [portNames count]) {
                NSPort *port = F73MachPortWrapperFor([[portNames objectAtIndex:portIndex] unsignedIntValue]);
                portIndex++;
                if (port != nil)
                    [components addObject:port];
            }
        }
        pos += length;
    }
    NSPortMessage *message = [[NSPortMessage alloc] initWithSendPort:sendPort receivePort:self components:components];
    [message setMsgid:msgid];
    if (delegate != nil && [delegate respondsToSelector:@selector(handlePortMessage:)])
        [delegate handlePortMessage:message];
    [message release];
}

- (void)_drainReceivedMessages
{
    if (!_valid)
        return;
    mach_msg_size_t capacity = 1048576;
    void *buffer = malloc(capacity);
    if (buffer == NULL)
        return;
    for (;;) {
        mach_msg_header_t *header = (mach_msg_header_t *)buffer;
        header->msgh_size = capacity;
        kern_return_t kr = mach_msg(header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, capacity, _machPort, 0, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS)
            break;
        void *copy = malloc(header->msgh_size != 0 ? header->msgh_size : sizeof(mach_msg_header_t));
        if (copy != NULL) {
            memcpy(copy, buffer, header->msgh_size);
            [self _deliverMachMessage:copy size:(CFIndex)header->msgh_size];
            free(copy);
        }
        if (!_valid)
            break;
    }
    free(buffer);
}

@end
