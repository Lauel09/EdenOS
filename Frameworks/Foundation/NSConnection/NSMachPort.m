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

static inline CFStringRef F73MachPortCFMode(NSString *mode)
{
    if (mode == nil || [mode isEqualToString:NSDefaultRunLoopMode])
        return kCFRunLoopDefaultMode;
    if ([mode isEqualToString:NSRunLoopCommonModes])
        return kCFRunLoopCommonModes;
    return (CFStringRef)mode;
}

static void F73MachPortCFCallback(CFMachPortRef cfmp, void *msg, CFIndex size, void *info)
{
    (void)cfmp;
    NSMachPort *port = (NSMachPort *)info;
    if (port == nil)
        return;
    [port retain];
    [port _deliverMachMessage:msg size:size];
    [port release];
}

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

+ (void)parseMachMessage:(void *)message localPort:(id *)localPort remotePort:(id *)remotePort msgid:(unsigned int *)msgid components:(id *)components
{
    if (message == NULL)
        [NSException raise:NSInternalInconsistencyException format:@"*** D.O. message received NULL msg"];
    mach_msg_header_t *header = (mach_msg_header_t *)message;
    *msgid = header->msgh_id;
    *localPort = header->msgh_local_port != MACH_PORT_NULL ? F73MachPortWrapperFor(header->msgh_local_port) : nil;
    *remotePort = header->msgh_remote_port != MACH_PORT_NULL ? F73MachPortWrapperFor(header->msgh_remote_port) : nil;
    NSMutableArray *parsed = nil;
    if ((header->msgh_bits & MACH_MSGH_BITS_COMPLEX) != 0 && header->msgh_size >= sizeof(mach_msg_header_t) + sizeof(mach_msg_body_t)) {
        mach_msg_body_t *body = (mach_msg_body_t *)((char *)message + sizeof(mach_msg_header_t));
        char *descPtr = (char *)body + sizeof(mach_msg_body_t);
        char *end = (char *)message + header->msgh_size;
        mach_msg_type_number_t i;
        for (i = 0; i < body->msgh_descriptor_count; i++) {
            if (descPtr + sizeof(mach_msg_type_descriptor_t) > end)
                break;
            mach_msg_descriptor_t *desc = (mach_msg_descriptor_t *)descPtr;
            unsigned int type = desc->type.type;
            if (type == MACH_MSG_OOL_DESCRIPTOR) {
                if (descPtr + sizeof(mach_msg_ool_descriptor_t) > end)
                    break;
                if (parsed == nil)
                    parsed = [NSMutableArray array];
                NSData *data = nil;
                if (desc->out_of_line.size > 0 && desc->out_of_line.address != NULL) {
                    data = [NSData dataWithBytes:desc->out_of_line.address length:desc->out_of_line.size];
                    vm_deallocate(mach_task_self(),
                                  (vm_address_t)desc->out_of_line.address,
                                  (vm_size_t)desc->out_of_line.size);
                } else {
                    data = [NSData data];
                }
                if (data != nil)
                    [parsed addObject:data];
                descPtr += sizeof(mach_msg_ool_descriptor_t);
            } else if (type == MACH_MSG_PORT_DESCRIPTOR) {
                if (descPtr + sizeof(mach_msg_port_descriptor_t) > end)
                    break;
                if (parsed == nil)
                    parsed = [NSMutableArray array];
                NSPort *port = F73MachPortWrapperFor(desc->port.name);
                if (port != nil)
                    [parsed addObject:port];
                descPtr += sizeof(mach_msg_port_descriptor_t);
            } else if (type == MACH_MSG_OOL_PORTS_DESCRIPTOR) {
                if (descPtr + sizeof(mach_msg_ool_ports_descriptor_t) > end)
                    break;
                if (parsed == nil)
                    parsed = [NSMutableArray array];
                mach_port_t *names = (mach_port_t *)desc->ool_ports.address;
                mach_msg_size_t n;
                for (n = 0; n < desc->ool_ports.count; n++) {
                    NSPort *port = F73MachPortWrapperFor(names[n]);
                    if (port != nil)
                        [parsed addObject:port];
                }
                descPtr += sizeof(mach_msg_ool_ports_descriptor_t);
            } else {
                break;
            }
        }
    }
    *components = parsed;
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
    NSArray *entries = [_schedules copy];
    [_schedules removeAllObjects];
    NSUInteger i;
    for (i = 0; i < [entries count]; i++) {
        NSDictionary *entry = [entries objectAtIndex:i];
        NSRunLoop *runLoop = [entry objectForKey:@"runLoop"];
        NSString *mode = [entry objectForKey:@"mode"];
        CFRunLoopSourceRef rls = (CFRunLoopSourceRef)[[entry objectForKey:@"rls"] pointerValue];
        CFMachPortRef cfmp = (CFMachPortRef)[[entry objectForKey:@"cfmp"] pointerValue];
        CFRunLoopRef cfRL = runLoop != nil ? [runLoop getCFRunLoop] : NULL;
        if (cfRL != NULL && rls != NULL)
            CFRunLoopRemoveSource(cfRL, rls, F73MachPortCFMode(mode));
        if (rls != NULL)
            CFRelease(rls);
        if (cfmp != NULL) {
            if (i + 1 == [entries count])
                CFMachPortInvalidate(cfmp);
            CFRelease(cfmp);
        }
    }
    [entries release];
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
    if (!_valid || runLoop == nil || mode == nil)
        return;
    NSUInteger i;
    for (i = 0; i < [_schedules count]; i++) {
        NSDictionary *entry = [_schedules objectAtIndex:i];
        if ([entry objectForKey:@"runLoop"] == runLoop && [[entry objectForKey:@"mode"] isEqualToString:mode])
            return;
    }
    mach_port_type_t types = 0;
    if (mach_port_type(mach_task_self(), _machPort, &types) != KERN_SUCCESS ||
        (types & MACH_PORT_TYPE_RECEIVE) == 0)
        return;
    CFRunLoopRef cfRL = [runLoop getCFRunLoop];
    if (cfRL == NULL)
        return;
    CFMachPortContext ctx = { 0, (void *)self, NULL, NULL, NULL };
    Boolean shouldFreeInfo = false;
    CFMachPortRef cfmp = CFMachPortCreateWithPort(kCFAllocatorDefault, _machPort,
                                                  F73MachPortCFCallback, &ctx, &shouldFreeInfo);
    if (cfmp == NULL)
        return;
    CFRunLoopSourceRef rls = CFMachPortCreateRunLoopSource(kCFAllocatorDefault, cfmp, 0);
    if (rls == NULL) {
        CFRelease(cfmp);
        return;
    }
    CFRunLoopAddSource(cfRL, rls, F73MachPortCFMode(mode));
    NSDictionary *entry = [NSDictionary dictionaryWithObjectsAndKeys:
        runLoop, @"runLoop",
        [[mode copy] autorelease], @"mode",
        [NSValue valueWithPointer:cfmp], @"cfmp",
        [NSValue valueWithPointer:rls], @"rls", nil];
    [_schedules addObject:entry];
}

- (void)removeFromRunLoop:(NSRunLoop *)runLoop forMode:(NSString *)mode
{
    NSUInteger i;
    for (i = 0; i < [_schedules count]; i++) {
        NSDictionary *entry = [_schedules objectAtIndex:i];
        if ([entry objectForKey:@"runLoop"] == runLoop && [[entry objectForKey:@"mode"] isEqualToString:mode]) {
            CFRunLoopSourceRef rls = (CFRunLoopSourceRef)[[entry objectForKey:@"rls"] pointerValue];
            CFMachPortRef cfmp = (CFMachPortRef)[[entry objectForKey:@"cfmp"] pointerValue];
            CFRunLoopRef cfRL = runLoop != nil ? [runLoop getCFRunLoop] : NULL;
            [_schedules removeObjectAtIndex:i];
            if (cfRL != NULL && rls != NULL)
                CFRunLoopRemoveSource(cfRL, rls, F73MachPortCFMode(mode));
            if (rls != NULL)
                CFRelease(rls);
            if (cfmp != NULL) {
                if ([_schedules count] == 0)
                    CFMachPortInvalidate(cfmp);
                CFRelease(cfmp);
            }
            return;
        }
    }
}

- (void)addConnection:(NSConnection *)connection toRunLoop:(NSRunLoop *)runLoop forMode:(NSString *)mode
{
    [self scheduleInRunLoop:runLoop forMode:mode];
}

- (void)removeConnection:(NSConnection *)connection fromRunLoop:(NSRunLoop *)runLoop forMode:(NSString *)mode
{
    [self removeFromRunLoop:runLoop forMode:mode];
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
    BOOL hasReply = fromPort != nil && [fromPort isKindOfClass:[NSMachPort class]];
    NSUInteger i;
    NSUInteger descCount = 0;
    NSUInteger descBytes = 0;
    for (i = 0; i < [components count]; i++) {
        id component = [components objectAtIndex:i];
        if ([component isKindOfClass:[NSData class]] || strcmp(class_getName([component class]), "OS_dispatch_data") == 0) {
            descCount++;
            descBytes += sizeof(mach_msg_ool_descriptor_t);
        } else if ([component isKindOfClass:[NSMachPort class]]) {
            descCount++;
            descBytes += sizeof(mach_msg_port_descriptor_t);
        } else {
            NSLog(@"*** D.O. message send ignoring unknown component type '%s'", class_getName([component class]));
        }
    }
    NSMutableArray *oolCopies = [NSMutableArray array];
    BOOL complex = descCount > 0;
    mach_msg_size_t msgSize = (mach_msg_size_t)(sizeof(mach_msg_header_t) + (complex ? sizeof(mach_msg_body_t) : 0) + descBytes);
    void *buffer = calloc(1, msgSize);
    if (buffer == NULL)
        return NO;
    mach_msg_header_t *header = (mach_msg_header_t *)buffer;
    header->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_COPY_SEND, hasReply ? MACH_MSG_TYPE_COPY_SEND : 0, 0, complex ? MACH_MSGH_BITS_COMPLEX : 0);
    header->msgh_size = msgSize;
    header->msgh_remote_port = _machPort;
    header->msgh_local_port = hasReply ? [(NSMachPort *)fromPort machPort] : MACH_PORT_NULL;
    header->msgh_voucher_port = MACH_PORT_NULL;
    header->msgh_id = (mach_msg_id_t)msgID;
    char *descPtr = (char *)buffer + sizeof(mach_msg_header_t);
    if (complex) {
        mach_msg_body_t *body = (mach_msg_body_t *)descPtr;
        body->msgh_descriptor_count = (mach_msg_type_number_t)descCount;
        descPtr += sizeof(mach_msg_body_t);
    }
    for (i = 0; i < [components count]; i++) {
        id component = [components objectAtIndex:i];
        mach_msg_descriptor_t *desc = (mach_msg_descriptor_t *)descPtr;
        if ([component isKindOfClass:[NSData class]]) {
            desc->out_of_line.address = (void *)[component bytes];
            desc->out_of_line.size = (mach_msg_size_t)[component length];
            desc->out_of_line.deallocate = FALSE;
            desc->out_of_line.copy = MACH_MSG_VIRTUAL_COPY;
            desc->out_of_line.type = MACH_MSG_OOL_DESCRIPTOR;
            descPtr += sizeof(mach_msg_ool_descriptor_t);
        } else if (strcmp(class_getName([component class]), "OS_dispatch_data") == 0) {
            dispatch_data_t dd = (dispatch_data_t)component;
            mach_msg_size_t length = (mach_msg_size_t)dispatch_data_get_size(dd);
            void *copy = length > 0 ? malloc(length) : NULL;
            if (length > 0 && copy != NULL)
                dispatch_data_apply(dd, ^bool(dispatch_data_t region, size_t offset, const void *buffer, size_t size) { (void)region; memcpy((char *)copy + offset, buffer, size); return true; });
            if (copy != NULL)
                [oolCopies addObject:[NSValue valueWithPointer:copy]];
            desc->out_of_line.address = copy;
            desc->out_of_line.size = length;
            desc->out_of_line.deallocate = FALSE;
            desc->out_of_line.copy = MACH_MSG_VIRTUAL_COPY;
            desc->out_of_line.type = MACH_MSG_OOL_DESCRIPTOR;
            descPtr += sizeof(mach_msg_ool_descriptor_t);
        } else if ([component isKindOfClass:[NSMachPort class]]) {
            desc->port.name = [(NSMachPort *)component machPort];
            desc->port.disposition = MACH_MSG_TYPE_COPY_SEND;
            desc->port.type = MACH_MSG_PORT_DESCRIPTOR;
            descPtr += sizeof(mach_msg_port_descriptor_t);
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
    NSUInteger c;
    for (c = 0; c < [oolCopies count]; c++)
        free([[oolCopies objectAtIndex:c] pointerValue]);
    free(buffer);
    return kr == KERN_SUCCESS;
}

- (void)handlePortMessage:(NSPortMessage *)portMessage
{
    if (_delegate != nil && [_delegate respondsToSelector:@selector(handlePortMessage:)])
        [_delegate handlePortMessage:portMessage];
}

- (BOOL)sendBeforeTime:(double)time streamData:(void *)streamData components:(id)components from:(id)from msgid:(unsigned int)msgid
{
    id effective = components;
    if (effective == nil && streamData != NULL)
        effective = [NSArray arrayWithObject:(id)streamData];
    NSDate *date = [NSDate dateWithTimeIntervalSinceReferenceDate:time];
    return [self sendBeforeDate:date msgid:msgid components:effective from:from reserved:0];
}

+ (BOOL)sendBeforeTime:(double)time streamData:(id)data components:(id)components to:(id)port from:(id)from msgid:(unsigned int)msgid reserved:(NSUInteger)reserved
{
    id effective = components;
    if (effective == nil && data != nil)
        effective = [NSArray arrayWithObject:data];
    if (port == nil || ![port isKindOfClass:[NSMachPort class]])
        return NO;
    NSDate *date = [NSDate dateWithTimeIntervalSinceReferenceDate:time];
    return [(NSMachPort *)port sendBeforeDate:date msgid:msgid components:effective from:from reserved:reserved];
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
    NSPortMessage *message = [[NSPortMessage alloc] initWithMachMessage:msg];
    if (delegate != nil && [delegate respondsToSelector:@selector(handlePortMessage:)])
        [delegate handlePortMessage:message];
    [message release];
}

- (void)_drainReceivedMessages
{
    if (!_valid)
        return;
    unsigned char stackBuf[4096];
    void *heapBuf = NULL;
    mach_msg_size_t heapCap = 0;
    for (;;) {
        void *buf = heapBuf != NULL ? heapBuf : (void *)stackBuf;
        mach_msg_size_t cap = heapBuf != NULL ? heapCap : (mach_msg_size_t)sizeof(stackBuf);
        mach_msg_header_t *header = (mach_msg_header_t *)buf;
        header->msgh_size = cap;
        kern_return_t kr = mach_msg(header,
                                    MACH_RCV_MSG | MACH_RCV_TIMEOUT | MACH_RCV_LARGE,
                                    0, cap, _machPort, 0, MACH_PORT_NULL);
        if (kr == MACH_RCV_TOO_LARGE) {
            mach_msg_size_t needed = header->msgh_size + (mach_msg_size_t)sizeof(mach_msg_trailer_t) + 64;
            void *grown = realloc(heapBuf, needed);
            if (grown == NULL)
                break;
            heapBuf = grown;
            heapCap = needed;
            continue;
        }
        if (kr != KERN_SUCCESS)
            break;
        mach_msg_size_t msgLen = header->msgh_size != 0 ? header->msgh_size : (mach_msg_size_t)sizeof(mach_msg_header_t);
        void *copy = malloc(msgLen);
        if (copy != NULL) {
            memcpy(copy, buf, msgLen);
            [self _deliverMachMessage:copy size:(CFIndex)msgLen];
            free(copy);
        }
        if (!_valid)
            break;
    }
    if (heapBuf != NULL)
        free(heapBuf);
}

@end
