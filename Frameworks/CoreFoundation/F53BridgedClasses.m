// SPDX-License-Identifier: MPL-2.0
// F53: ObjC faces for classes host CoreFoundation exports and ravyn's
// Foundation does not define. Only the reexports link step, which links
// Foundation, pulls this object into CoreFoundation; the base dylib has no
// Foundation dependency. Surface pinned by tools/tests/F53-cf-classes.c.

#import <Foundation/NSObject.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSString.h>
#import <Foundation/NSEnumerator.h>
#import <Foundation/NSInvocation.h>
#import <Foundation/NSPort.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSRunLoop.h>
#import <Foundation/NSConnection.h>
#import <Foundation/NSMethodSignature.h>
#import <Foundation/NSNumber.h>
#import <objc/runtime.h>
#import <mach/mach.h>
#include <stdlib.h>
#include <string.h>
#include "../../Libraries/Libsystem/eden_unimpl.h"

extern unsigned long CFFileSecurityGetTypeID(void);
extern unsigned long CFMachPortGetTypeID(void);

#pragma mark - __NSFastEnumerationEnumerator

@interface __NSFastEnumerationEnumerator : NSEnumerator {
    id _object;
    NSFastEnumerationState _state;
    id _buffer[16];
    id *_items;
    unsigned long _index;
    unsigned long _count;
}
- (id)initWithObject:(id)object;
@end

@implementation __NSFastEnumerationEnumerator
- (id)initWithObject:(id)object {
    _object = [object retain];
    return self;
}
- (id)nextObject {
    if (_index >= _count) {
        _count = [(id<NSFastEnumeration>)_object countByEnumeratingWithState:&_state objects:_buffer count:16];
        if (_count == 0) return nil;
        _items = _state.itemsPtr ? _state.itemsPtr : _buffer;
        _index = 0;
    }
    return _items[_index++];
}
- (void)dealloc {
    [_object release];
    [super dealloc];
}
@end

#pragma mark - NSConstantData

@interface NSConstantData : NSData
@end

@implementation NSConstantData
- (id)init { return self; }
- (NSUInteger)length { return 0; }
- (const void *)bytes { return NULL; }
- (BOOL)_isCompact { return YES; }
- (BOOL)_providesConcreteBacking { return YES; }
- (BOOL)_copyWillRetain { return YES; }
- (BOOL)_isDeallocating { return NO; }
- (BOOL)_tryRetain { return YES; }
- (id)initWithBytes:(const void *)bytes length:(NSUInteger)length {
    if (length == 0) return self;
    [self release];
    return (id)[[NSData alloc] initWithBytes:bytes length:length];
}
- (id)initWithBytesNoCopy:(void *)bytes length:(NSUInteger)length freeWhenDone:(BOOL)freeWhenDone {
    if (length == 0) return self;
    [self release];
    return (id)[[NSData alloc] initWithBytesNoCopy:bytes length:length freeWhenDone:freeWhenDone];
}
- (id)initWithBytesNoCopy:(void *)bytes length:(NSUInteger)length {
    return [self initWithBytesNoCopy:bytes length:length freeWhenDone:YES];
}
- (id)initWithBytes:(const void *)bytes length:(NSUInteger)length copy:(BOOL)copy deallocator:(void (^)(void *, NSUInteger))deallocator {
    if (length == 0) return self;
    id data = [[NSData alloc] initWithBytes:bytes length:length];
    if (deallocator) deallocator((void *)bytes, length);
    [self release];
    return data;
}
- (id)initWithData:(NSData *)data {
    if ([data length] == 0) return self;
    [self release];
    return (id)[[NSData alloc] initWithData:data];
}
- (id)copy { return [self retain]; }
- (id)copyWithZone:(NSZone *)zone { return [self retain]; }
@end

#pragma mark - NSConstantDate

@interface NSConstantDate : NSDate
@end

@implementation NSConstantDate
- (NSTimeInterval)timeIntervalSinceReferenceDate {
    return [NSDate timeIntervalSinceReferenceDate];
}
- (BOOL)_isDeallocating { return NO; }
- (BOOL)_tryRetain { return YES; }
@end

#pragma mark - NSFileSecurity

@interface NSFileSecurity : NSObject <NSCopying, NSCoding> {
    NSData *_acls;
    NSNumber *_ownerID;
}
- (NSData *)__sfl_acls;
- (NSNumber *)__sfl_ownerID;
- (unsigned long)_cfTypeID;
@end

@implementation NSFileSecurity
- (id)init { return [super init]; }
- (void)dealloc { [_acls release]; [_ownerID release]; [super dealloc]; }
- (NSData *)__sfl_acls { return _acls; }
- (NSNumber *)__sfl_ownerID { return _ownerID; }
- (unsigned long)_cfTypeID { return CFFileSecurityGetTypeID(); }
- (id)copyWithZone:(NSZone *)zone {
    NSFileSecurity *copy = [[NSFileSecurity allocWithZone:zone] init];
    copy->_acls = [_acls copy];
    copy->_ownerID = [_ownerID copy];
    return copy;
}
- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_acls forKey:@"acls"];
    [coder encodeObject:_ownerID forKey:@"owner"];
}
- (id)initWithCoder:(NSCoder *)coder {
    if ((self = [super init])) {
        _acls = [[coder decodeObjectForKey:@"acls"] retain];
        _ownerID = [[coder decodeObjectForKey:@"owner"] retain];
    }
    return self;
}
+ (BOOL)supportsSecureCoding { return YES; }
@end

#pragma mark - Tagged pointer string faces

@interface NSString (F53Locale)
- (NSString *)lowercaseStringWithLocale:(id)locale;
- (NSString *)uppercaseStringWithLocale:(id)locale;
@end

@interface NSTaggedPointerString : NSString {
    NSString *_storage;
}
@end

@interface NSIndirectTaggedPointerString : NSString {
    NSString *_storage;
}
+ (id)newIndirectTaggedNSStringWithConstantNullTerminatedASCIIBytes_:(const char *)bytes length_:(NSUInteger)length;
@end

#define F53_STRING_PRIMITIVES(cls) \
- (id)init { if ((self = [super init])) _storage = [@"" retain]; return self; } \
- (id)initWithString:(NSString *)s { if ((self = [super init])) _storage = [s copy]; return self; } \
- (void)dealloc { [_storage release]; [super dealloc]; } \
- (NSUInteger)length { return _storage ? [_storage length] : 0; } \
- (unsigned short)characterAtIndex:(NSUInteger)index { return [_storage characterAtIndex:index]; } \
- (void)getCharacters:(unsigned short *)buffer range:(NSRange)range { [_storage getCharacters:buffer range:range]; } \
- (const char *)UTF8String { return _storage ? [_storage UTF8String] : ""; } \
- (const char *)_fastCStringContents:(BOOL)nullTerminated { return NULL; } \
- (const unsigned short *)_fastCharacterContents { return NULL; } \
- (BOOL)getCString:(char *)buffer maxLength:(NSUInteger)maxLength encoding:(NSStringEncoding)encoding { \
    return _storage ? [_storage getCString:buffer maxLength:maxLength encoding:encoding] : NO; } \
- (BOOL)_getCString:(char *)buffer maxLength:(NSUInteger)maxLength encoding:(NSStringEncoding)encoding { \
    return [self getCString:buffer maxLength:maxLength encoding:encoding]; } \
- (BOOL)_isCString { return NO; } \
- (NSStringEncoding)fastestEncoding { return _storage ? [_storage fastestEncoding] : NSASCIIStringEncoding; } \
- (NSStringEncoding)smallestEncoding { return _storage ? [_storage smallestEncoding] : NSASCIIStringEncoding; } \
- (BOOL)isNSString__ { return YES; } \
- (NSString *)substringWithRange:(NSRange)range { return [_storage substringWithRange:range]; } \
- (NSComparisonResult)compare:(NSString *)string options:(NSUInteger)mask range:(NSRange)range locale:(id)locale { \
    return [_storage compare:string options:mask range:range locale:locale]; } \
- (NSUInteger)hash { return _storage ? [_storage hash] : 0; } \
- (BOOL)isEqual:(id)other { return _storage ? [_storage isEqual:other] : [super isEqual:other]; } \
- (BOOL)isEqualToString:(NSString *)other { return _storage ? [_storage isEqualToString:other] : NO; } \
- (const char *)cStringUsingEncoding:(NSStringEncoding)encoding { return [_storage cStringUsingEncoding:encoding]; } \
- (BOOL)getBytes:(void *)buffer maxLength:(NSUInteger)maxLength usedLength:(NSUInteger *)usedLength \
    encoding:(NSStringEncoding)encoding options:(NSUInteger)options range:(NSRange)range remainingRange:(NSRangePointer)remainingRange { \
    return [_storage getBytes:buffer maxLength:maxLength usedLength:usedLength encoding:encoding options:options \
        range:range remainingRange:remainingRange]; } \
- (id)copyWithZone:(NSZone *)zone { return [self retain]; }

@implementation NSTaggedPointerString
F53_STRING_PRIMITIVES(NSTaggedPointerString)
- (NSString *)lowercaseStringWithLocale:(id)locale {
    if ([_storage respondsToSelector:@selector(lowercaseStringWithLocale:)]) return [_storage lowercaseStringWithLocale:locale];
    return [_storage lowercaseString];
}
- (NSString *)uppercaseStringWithLocale:(id)locale {
    if ([_storage respondsToSelector:@selector(uppercaseStringWithLocale:)]) return [_storage uppercaseStringWithLocale:locale];
    return [_storage uppercaseString];
}
+ (void)_setAsTaggedStringClass { }
@end

@implementation NSIndirectTaggedPointerString
F53_STRING_PRIMITIVES(NSIndirectTaggedPointerString)
+ (id)newIndirectTaggedNSStringWithConstantNullTerminatedASCIIBytes_:(const char *)bytes length_:(NSUInteger)length {
    NSString *s = [[NSString alloc] initWithBytes:bytes length:length encoding:NSASCIIStringEncoding];
    id result = [[self alloc] initWithString:s];
    [s release];
    return result;
}
@end

#pragma mark - NSBlockInvocation

@interface NSBlockInvocation : NSInvocation {
    void *_block;
    SEL _blockSelector;
}
@end

struct F53BlockLayout {
    void *isa;
    int flags;
    int reserved;
    void *invoke;
    void *descriptor;
};

@implementation NSBlockInvocation
- (void)dealloc { [super dealloc]; }
- (BOOL)_isDeallocating { return NO; }
- (BOOL)_tryRetain { return YES; }
- (SEL)selector { return _blockSelector; }
- (void)setSelector:(SEL)selector { _blockSelector = selector; }
- (void)invokeUsingIMP:(IMP)imp {
    id target = [self target];
    SEL sel = [self selector];
    uint64_t args[6] = {0};
    NSInteger count = [[self methodSignature] numberOfArguments];
    for (NSInteger i = 2; i < count && i < 8; i++) {
        [self getArgument:&args[i - 2] atIndex:i];
    }
    ((void (*)(id, SEL, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))imp)(
        target, sel, args[0], args[1], args[2], args[3], args[4], args[5]);
}
- (void)invoke {
    if (_block == NULL) { [super invoke]; return; }
    struct F53BlockLayout *layout = (struct F53BlockLayout *)_block;
    uint64_t args[6] = {0};
    NSInteger count = [[self methodSignature] numberOfArguments];
    for (NSInteger i = 1; i < count && i < 7; i++) {
        [self getArgument:&args[i - 1] atIndex:i];
    }
    ((void (*)(void *, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))layout->invoke)(
        _block, args[0], args[1], args[2], args[3], args[4], args[5]);
}
- (void)invokeSuper {
    id target = [self target];
    SEL sel = [self selector];
    Class superclass = class_getSuperclass(object_getClass(target));
    IMP imp = class_getMethodImplementation(superclass, sel);
    [self invokeUsingIMP:imp];
}
@end

#pragma mark - NSMachPort

@interface NSMachPort : NSPort {
    mach_port_t _machPort;
    id _delegate;
    NSUInteger _flags;
}
+ (NSPort *)port;
+ (NSPort *)portWithMachPort:(uint32_t)port;
+ (NSPort *)portWithMachPort:(uint32_t)port options:(NSUInteger)options;
- (id)initWithMachPort:(uint32_t)port;
- (id)initWithMachPort:(uint32_t)port options:(NSUInteger)options;
- (uint32_t)machPort;
- (uint32_t)_machPort;
- (void)_setMachPort:(uint32_t)port;
- (NSUInteger)_flags;
- (void)_setFlags:(NSUInteger)flags;
- (id)_delegate;
- (void)_setDelegate:(id)delegate;
- (NSUInteger)_retainCount;
- (void)_increaseRetainCountWithLock:(void *)lock;
- (void)_decreaseRetainCountAndMaybeDeallocWithLock:(void *)lock andPerformWhenZero:(void (^)(void))block;
@end

@implementation NSMachPort
+ (NSPort *)port { return [[[self alloc] initWithMachPort:MACH_PORT_NULL] autorelease]; }
+ (NSPort *)portWithMachPort:(uint32_t)port { return [[[self alloc] initWithMachPort:port] autorelease]; }
+ (NSPort *)portWithMachPort:(uint32_t)port options:(NSUInteger)options {
    return [[[self alloc] initWithMachPort:port options:options] autorelease];
}
+ (void)resetAllPorts { }
+ (void)_fixNSMachPortLeak { }
+ (id)parseMachMessage:(void *)message localPort:(id)local remotePort:(id)remote msgid:(NSUInteger *)msgid components:(id)components {
    EDEN_UNIMPL_LOG("CoreFoundation", NSMachPort_parseMachMessage);
    return nil;
}
+ (BOOL)sendBeforeTime:(double)time streamData:(id)data components:(id)components to:(id)port from:(id)from msgid:(NSUInteger)msgid reserved:(NSUInteger)reserved {
    EDEN_UNIMPL_LOG("CoreFoundation", NSMachPort_sendBeforeTime);
    return NO;
}
- (id)init { return [self initWithMachPort:MACH_PORT_NULL]; }
- (id)initWithMachPort:(uint32_t)port { return [self initWithMachPort:port options:0]; }
- (id)initWithMachPort:(uint32_t)port options:(NSUInteger)options {
    if ((self = [super init])) {
        _machPort = port;
        _flags = options;
    }
    return self;
}
- (void)dealloc {
    [_delegate release];
    [super dealloc];
}
- (BOOL)_isDeallocating { return NO; }
- (BOOL)_tryRetain { return YES; }
- (uint32_t)machPort { return _machPort; }
- (uint32_t)_machPort { return _machPort; }
- (void)_setMachPort:(uint32_t)port { _machPort = port; }
- (NSUInteger)_flags { return _flags; }
- (void)_setFlags:(NSUInteger)flags { _flags = flags; }
- (id)delegate { return _delegate; }
- (id)_delegate { return _delegate; }
- (void)setDelegate:(id)delegate { [delegate retain]; [_delegate release]; _delegate = delegate; }
- (void)_setDelegate:(id)delegate { [self setDelegate:delegate]; }
- (NSUInteger)_retainCount { return [self retainCount]; }
- (void)_increaseRetainCountWithLock:(void *)lock { [self retain]; }
- (void)_decreaseRetainCountAndMaybeDeallocWithLock:(void *)lock andPerformWhenZero:(void (^)(void))block {
    if ([self retainCount] == 1 && block) block();
    [self release];
}
- (void)invalidate { _machPort = MACH_PORT_NULL; }
- (BOOL)isValid { return _machPort != MACH_PORT_NULL; }
- (unsigned long)_cfTypeID { return CFMachPortGetTypeID(); }
- (NSUInteger)hash { return (NSUInteger)_machPort; }
- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (![other isKindOfClass:[NSMachPort class]]) return NO;
    return _machPort == [(NSMachPort *)other _machPort];
}
- (BOOL)isKindOfClass:(Class)cls { return [super isKindOfClass:cls]; }
- (BOOL)isMemberOfClass:(Class)cls { return [super isMemberOfClass:cls]; }
- (void)scheduleInRunLoop:(NSRunLoop *)runLoop forMode:(NSString *)mode { [super scheduleInRunLoop:runLoop forMode:mode]; }
- (void)removeFromRunLoop:(NSRunLoop *)runLoop forMode:(NSString *)mode { [super removeFromRunLoop:runLoop forMode:mode]; }
- (void)addConnection:(NSConnection *)connection toRunLoop:(NSRunLoop *)runLoop forMode:(NSString *)mode {
    [super addConnection:connection toRunLoop:runLoop forMode:mode];
}
- (void)handlePortMessage:(id)message { if ([_delegate respondsToSelector:@selector(handlePortMessage:)]) [_delegate handlePortMessage:message]; }
- (BOOL)sendBeforeDate:(NSDate *)date components:(NSMutableArray *)components from:(NSPort *)from reserved:(NSUInteger)reserved {
    return [super sendBeforeDate:date components:components from:from reserved:reserved];
}
- (BOOL)sendBeforeDate:(NSDate *)date msgid:(NSUInteger)msgid components:(NSMutableArray *)components from:(NSPort *)from reserved:(NSUInteger)reserved {
    return [super sendBeforeDate:date msgid:msgid components:components from:from reserved:reserved];
}
- (BOOL)sendBeforeTime:(double)time streamData:(id)data components:(id)components from:(id)from msgid:(NSUInteger)msgid {
    EDEN_UNIMPL_LOG("CoreFoundation", NSMachPort_sendBeforeTime_streamData);
    return NO;
}
@end

#pragma mark - NSSharedKeySet

@interface NSSharedKeySet : NSObject <NSCopying, NSCoding> {
    NSArray *_keys;
    NSDictionary *_index;
    unsigned _M, _factor, _g, _select, _numKey;
    unsigned *_rankTable;
    unsigned *_seeds;
    NSSharedKeySet *_subSharedKeySet;
}
+ (id)keySetWithKeys:(NSArray *)keys;
- (id)initWithKeys:(id *)keys count:(NSUInteger)count;
@end

@implementation NSSharedKeySet
+ (id)keySetWithKeys:(NSArray *)keys {
    NSUInteger count = [keys count];
    id *buffer = malloc(sizeof(id) * (count ? count : 1));
    [keys getObjects:buffer range:NSMakeRange(0, count)];
    id result = [[self alloc] initWithKeys:buffer count:count];
    free(buffer);
    return [result autorelease];
}
- (id)init { return [self initWithKeys:NULL count:0]; }
- (id)initWithKeys:(id *)keys count:(NSUInteger)count {
    if ((self = [super init])) {
        _numKey = (unsigned)count;
        _M = _numKey ? _numKey : 1;
        _factor = 1;
        NSMutableArray *list = [NSMutableArray arrayWithCapacity:count];
        NSMutableDictionary *index = [NSMutableDictionary dictionaryWithCapacity:count];
        for (NSUInteger i = 0; i < count; i++) {
            [list addObject:keys[i]];
            [index setObject:[NSNumber numberWithUnsignedInteger:i] forKey:keys[i]];
        }
        _keys = [list copy];
        _index = [index copy];
        _rankTable = calloc(_M, sizeof(unsigned));
        _seeds = calloc(_M, sizeof(unsigned));
    }
    return self;
}
- (void)dealloc {
    [_keys release];
    [_index release];
    [_subSharedKeySet release];
    free(_rankTable);
    free(_seeds);
    [super dealloc];
}
- (NSUInteger)count { return [_keys count]; }
- (NSUInteger)keySetCount { return _M; }
- (NSUInteger)maximumIndex { return _M ? _M - 1 : 0; }
- (BOOL)isEmpty { return [_keys count] == 0; }
- (id)allKeys { return _keys; }
- (id)keys { return _keys; }
- (NSUInteger)indexForKey:(id)key { return [(NSNumber *)[_index objectForKey:key] unsignedIntegerValue]; }
- (id)keyAtIndex:(NSUInteger)index { return index < [_keys count] ? [_keys objectAtIndex:index] : nil; }
- (unsigned)M { return _M; }
- (unsigned)factor { return _factor; }
- (unsigned)g { return _g; }
- (unsigned)select { return _select; }
- (unsigned)numKey { return _numKey; }
- (unsigned *)rankTable { return _rankTable; }
- (unsigned *)seeds { return _seeds; }
- (id)subSharedKeySet { return _subSharedKeySet; }
- (void)setM:(unsigned)value { _M = value; }
- (void)setFactor:(unsigned)value { _factor = value; }
- (void)setG:(unsigned)value { _g = value; }
- (void)setSelect:(unsigned)value { _select = value; }
- (void)setNumKey:(unsigned)value { _numKey = value; }
- (void)setRankTable:(unsigned *)table { _rankTable = table; }
- (void)setSeeds:(unsigned *)seeds { _seeds = seeds; }
- (void)setKeys:(id)keys { [_keys release]; _keys = [keys copy]; }
- (void)setSubSharedKeySet:(id)keySet { [_subSharedKeySet release]; _subSharedKeySet = [keySet retain]; }
- (NSUInteger)hash { return [_keys count]; }
- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (![other isKindOfClass:[NSSharedKeySet class]]) return NO;
    return [_keys isEqual:[(NSSharedKeySet *)other allKeys]];
}
- (id)copyWithZone:(NSZone *)zone {
    NSSharedKeySet *copy = [[NSSharedKeySet allocWithZone:zone] init];
    [copy setKeys:_keys];
    return copy;
}
- (void)encodeWithCoder:(NSCoder *)coder { [coder encodeObject:_keys forKey:@"keys"]; }
- (id)initWithCoder:(NSCoder *)coder {
    NSArray *keys = [coder decodeObjectForKey:@"keys"];
    self = [self init];
    [self setKeys:keys];
    return self;
}
+ (BOOL)supportsSecureCoding { return YES; }
- (NSUInteger)countByEnumeratingWithState:(NSFastEnumerationState *)state objects:(id *)buffer count:(NSUInteger)length {
    return [_keys countByEnumeratingWithState:state objects:buffer count:length];
}
- (NSString *)debugDescription {
    return [NSString stringWithFormat:@"<%@ %p> keys=%@", [self class], self, _keys];
}
@end
