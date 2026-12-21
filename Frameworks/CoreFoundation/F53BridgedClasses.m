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
#import <Foundation/NSException.h>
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

#pragma mark - Tagged pointer string faces (dual-arch arm64 + x86_64)

#define F53_OBJC_TAG_NSString 2

extern uintptr_t objc_debug_taggedpointer_obfuscator;
extern uintptr_t objc_debug_taggedpointer_mask;
extern void _objc_registerTaggedPointerClass(uint16_t tag, Class cls);
extern Class _objc_getClassForTag(uint16_t tag);
extern unsigned long CFStringGetTypeID(void);

#if defined(__x86_64__)
#define F53_TAG_MASK           1UL
#define F53_TAG_INDEX_SHIFT    1
#define F53_TAG_PAYLOAD_LSHIFT 0
#define F53_TAG_PAYLOAD_RSHIFT 4
#else /* arm64 / MSB tagged pointers */
#define F53_TAG_MASK           (1UL << 63)
#define F53_TAG_INDEX_SHIFT    60
#define F53_TAG_PAYLOAD_LSHIFT 4
#define F53_TAG_PAYLOAD_RSHIFT 4
#endif

static inline BOOL f53_is_tagged_ptr(const void *ptr) {
    return (objc_debug_taggedpointer_mask != 0) &&
           (((uintptr_t)ptr & F53_TAG_MASK) == F53_TAG_MASK);
}

static inline id f53_make_tagged_string(uintptr_t payload60) {
    if (objc_debug_taggedpointer_mask == 0) return nil;
    uintptr_t raw = F53_TAG_MASK |
                    ((uintptr_t)F53_OBJC_TAG_NSString << F53_TAG_INDEX_SHIFT) |
                    ((payload60 << F53_TAG_PAYLOAD_RSHIFT) >> F53_TAG_PAYLOAD_LSHIFT);
    return (id)(raw ^ objc_debug_taggedpointer_obfuscator);
}

static inline uintptr_t f53_get_tagged_payload(const void *ptr) {
    uintptr_t val = (uintptr_t)ptr ^ objc_debug_taggedpointer_obfuscator;
    return (val << F53_TAG_PAYLOAD_LSHIFT) >> F53_TAG_PAYLOAD_RSHIFT;
}

/* Apple 6-bit (len 8..9) and 5-bit (len 10..11) tagged string alphabets. */
static const char kF53TagAlphabet6[64] =
    "eilotrm.apdnsIc ufkMShjTRxgC4013bDNvwyUL2O856P-B79AFKEWV_zGJ/HYX";

static NSUInteger f53_decode_tagged_bytes(const void *ptr, uint8_t out[12]) {
    uintptr_t payload = f53_get_tagged_payload(ptr);
    NSUInteger len = (NSUInteger)(payload & 0xFU);
    uint64_t data = (uint64_t)(payload >> 4);
    if (len <= 7) {
        for (NSUInteger i = 0; i < len; i++) {
            out[i] = (uint8_t)((data >> (i * 8)) & 0xFFU);
        }
    } else if (len <= 9) {
        for (NSUInteger i = 0; i < len; i++) {
            unsigned idx = (unsigned)((data >> ((len - 1 - i) * 6)) & 0x3FU);
            out[i] = (uint8_t)kF53TagAlphabet6[idx];
        }
    } else if (len <= 11) {
        for (NSUInteger i = 0; i < len; i++) {
            unsigned idx = (unsigned)((data >> ((len - 1 - i) * 5)) & 0x1FU);
            out[i] = (uint8_t)kF53TagAlphabet6[idx];
        }
    } else {
        len = 0;
    }
    out[len] = '\0';
    return len;
}

static id f53_try_encode_tagged_ascii(const char *bytes, NSUInteger len) {
    if (objc_debug_taggedpointer_mask == 0 || !bytes || len > 11) return nil;
    uint64_t data = 0;
    if (len <= 7) {
        for (NSUInteger i = 0; i < len; i++) {
            uint8_t c = (uint8_t)bytes[i];
            if (c >= 0x80) return nil;
            data |= ((uint64_t)c << (i * 8));
        }
    } else if (len <= 9) {
        for (NSUInteger i = 0; i < len; i++) {
            const char *p = memchr(kF53TagAlphabet6, bytes[i], 64);
            if (!p) return nil;
            data = (data << 6) | (uint64_t)(p - kF53TagAlphabet6);
        }
    } else {
        for (NSUInteger i = 0; i < len; i++) {
            const char *p = memchr(kF53TagAlphabet6, bytes[i], 32);
            if (!p) return nil;
            data = (data << 5) | (uint64_t)(p - kF53TagAlphabet6);
        }
    }
    uintptr_t payload = (uintptr_t)((data << 4) | (len & 0xFU));
    return f53_make_tagged_string(payload);
}

__attribute__((visibility("default")))
id _NSTaggedPointerStringCreateWithASCIIBytes(const char *bytes, NSUInteger length) {
    return f53_try_encode_tagged_ascii(bytes, length);
}

@interface NSString (F53Locale)
- (NSString *)lowercaseStringWithLocale:(id)locale;
- (NSString *)uppercaseStringWithLocale:(id)locale;
@end

@interface NSTaggedPointerString : NSString {
    NSString *_storage;
}
+ (void)_setAsTaggedStringClass;
+ (NSString *)_taggedStringWithASCIIBytes:(const char *)bytes length:(NSUInteger)length;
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
+ (void)load {
    [self _setAsTaggedStringClass];
}
+ (void)_setAsTaggedStringClass {
    if (objc_debug_taggedpointer_mask != 0 && _objc_getClassForTag(F53_OBJC_TAG_NSString) == Nil) {
        _objc_registerTaggedPointerClass(F53_OBJC_TAG_NSString, self);
    }
}
+ (NSString *)_taggedStringWithASCIIBytes:(const char *)bytes length:(NSUInteger)length {
    id tagged = f53_try_encode_tagged_ascii(bytes, length);
    if (tagged) return (NSString *)tagged;
    return [[[NSString alloc] initWithBytes:bytes length:length encoding:NSASCIIStringEncoding] autorelease];
}
- (id)init {
    if (f53_is_tagged_ptr(self)) return self;
    if ((self = [super init])) _storage = [@"" retain];
    return self;
}
- (id)initWithString:(NSString *)s {
    if (f53_is_tagged_ptr(self)) return self;
    if ((self = [super init])) _storage = [s copy];
    return self;
}
- (id)retain { return f53_is_tagged_ptr(self) ? self : [super retain]; }
- (oneway void)release { if (!f53_is_tagged_ptr(self)) [super release]; }
- (id)autorelease { return f53_is_tagged_ptr(self) ? self : [super autorelease]; }
- (NSUInteger)retainCount { return f53_is_tagged_ptr(self) ? NSUIntegerMax : [super retainCount]; }
- (void)dealloc {
    if (f53_is_tagged_ptr(self)) return;
    [_storage release];
    [super dealloc];
}
- (NSUInteger)length {
    if (f53_is_tagged_ptr(self)) {
        return (NSUInteger)(f53_get_tagged_payload(self) & 0xFU);
    }
    return _storage ? [_storage length] : 0;
}
- (unsigned short)characterAtIndex:(NSUInteger)index {
    if (f53_is_tagged_ptr(self)) {
        uint8_t buf[12];
        NSUInteger len = f53_decode_tagged_bytes(self, buf);
        if (index >= len) {
            [NSException raise:NSRangeException format:@"Index %lu out of bounds for tagged string of length %lu",
             (unsigned long)index, (unsigned long)len];
        }
        return (unsigned short)buf[index];
    }
    return [_storage characterAtIndex:index];
}
- (void)getCharacters:(unsigned short *)buffer range:(NSRange)range {
    if (f53_is_tagged_ptr(self)) {
        uint8_t buf[12];
        NSUInteger len = f53_decode_tagged_bytes(self, buf);
        if (range.location + range.length > len) {
            [NSException raise:NSRangeException format:@"Range {%lu,%lu} out of bounds for length %lu",
             (unsigned long)range.location, (unsigned long)range.length, (unsigned long)len];
        }
        for (NSUInteger i = 0; i < range.length; i++) {
            buffer[i] = (unsigned short)buf[range.location + i];
        }
        return;
    }
    [_storage getCharacters:buffer range:range];
}
- (const char *)UTF8String {
    if (f53_is_tagged_ptr(self)) {
        uint8_t buf[12];
        NSUInteger len = f53_decode_tagged_bytes(self, buf);
        NSData *d = [NSData dataWithBytes:buf length:len + 1];
        return (const char *)[d bytes];
    }
    return _storage ? [_storage UTF8String] : "";
}
- (const char *)_fastCStringContents:(BOOL)nullTerminated { return NULL; }
- (const unsigned short *)_fastCharacterContents { return NULL; }
- (BOOL)getCString:(char *)buffer maxLength:(NSUInteger)maxLength encoding:(NSStringEncoding)encoding {
    if (f53_is_tagged_ptr(self)) {
        uint8_t buf[12];
        NSUInteger len = f53_decode_tagged_bytes(self, buf);
        if (maxLength <= len) return NO;
        memcpy(buffer, buf, len + 1);
        return YES;
    }
    return _storage ? [_storage getCString:buffer maxLength:maxLength encoding:encoding] : NO;
}
- (BOOL)_getCString:(char *)buffer maxLength:(NSUInteger)maxLength encoding:(NSStringEncoding)encoding {
    return [self getCString:buffer maxLength:maxLength encoding:encoding];
}
- (BOOL)_isCString { return NO; }
- (NSStringEncoding)fastestEncoding {
    return f53_is_tagged_ptr(self) ? NSASCIIStringEncoding : (_storage ? [_storage fastestEncoding] : NSASCIIStringEncoding);
}
- (NSStringEncoding)smallestEncoding {
    return f53_is_tagged_ptr(self) ? NSASCIIStringEncoding : (_storage ? [_storage smallestEncoding] : NSASCIIStringEncoding);
}
- (BOOL)isNSString__ { return YES; }
- (unsigned)_cfTypeID { return (unsigned)CFStringGetTypeID(); }
- (NSString *)substringWithRange:(NSRange)range {
    if (f53_is_tagged_ptr(self)) {
        uint8_t buf[12];
        NSUInteger len = f53_decode_tagged_bytes(self, buf);
        if (range.location + range.length > len) {
            [NSException raise:NSRangeException format:@"Range out of bounds"];
        }
        return [NSTaggedPointerString _taggedStringWithASCIIBytes:(const char *)(buf + range.location) length:range.length];
    }
    return [_storage substringWithRange:range];
}
- (NSComparisonResult)compare:(NSString *)string options:(NSUInteger)mask range:(NSRange)range locale:(id)locale {
    if (f53_is_tagged_ptr(self)) {
        return [super compare:string options:mask range:range locale:locale];
    }
    return [_storage compare:string options:mask range:range locale:locale];
}
- (NSUInteger)hash {
    if (f53_is_tagged_ptr(self)) {
        return [super hash];
    }
    return _storage ? [_storage hash] : 0;
}
- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (f53_is_tagged_ptr(self)) {
        if (!other || ![other isKindOfClass:[NSString class]]) return NO;
        return [self isEqualToString:(NSString *)other];
    }
    return _storage ? [_storage isEqual:other] : [super isEqual:other];
}
- (BOOL)isEqualToString:(NSString *)other {
    if (self == other) return YES;
    if (!other) return NO;
    if (f53_is_tagged_ptr(self)) {
        uint8_t buf[12];
        NSUInteger len = f53_decode_tagged_bytes(self, buf);
        if ([other length] != len) return NO;
        unichar otherChars[12];
        [other getCharacters:otherChars range:NSMakeRange(0, len)];
        for (NSUInteger i = 0; i < len; i++) {
            if (otherChars[i] != (unichar)buf[i]) return NO;
        }
        return YES;
    }
    return _storage ? [_storage isEqualToString:other] : NO;
}
- (const char *)cStringUsingEncoding:(NSStringEncoding)encoding {
    if (f53_is_tagged_ptr(self)) return [self UTF8String];
    return [_storage cStringUsingEncoding:encoding];
}
- (BOOL)getBytes:(void *)buffer maxLength:(NSUInteger)maxLength usedLength:(NSUInteger *)usedLength
        encoding:(NSStringEncoding)encoding options:(NSUInteger)options range:(NSRange)range remainingRange:(NSRangePointer)remainingRange {
    if (f53_is_tagged_ptr(self)) {
        return [super getBytes:buffer maxLength:maxLength usedLength:usedLength encoding:encoding
                       options:options range:range remainingRange:remainingRange];
    }
    return [_storage getBytes:buffer maxLength:maxLength usedLength:usedLength encoding:encoding
                      options:options range:range remainingRange:remainingRange];
}
- (id)copyWithZone:(NSZone *)zone { return [self retain]; }
- (NSString *)lowercaseStringWithLocale:(id)locale {
    if (f53_is_tagged_ptr(self)) return [super lowercaseString];
    if ([_storage respondsToSelector:@selector(lowercaseStringWithLocale:)]) return [_storage lowercaseStringWithLocale:locale];
    return [_storage lowercaseString];
}
- (NSString *)uppercaseStringWithLocale:(id)locale {
    if (f53_is_tagged_ptr(self)) return [super uppercaseString];
    if ([_storage respondsToSelector:@selector(uppercaseStringWithLocale:)]) return [_storage uppercaseStringWithLocale:locale];
    return [_storage uppercaseString];
}
@end

@implementation NSIndirectTaggedPointerString
F53_STRING_PRIMITIVES(NSIndirectTaggedPointerString)
+ (id)newIndirectTaggedNSStringWithConstantNullTerminatedASCIIBytes_:(const char *)bytes length_:(NSUInteger)length {
    id tagged = f53_try_encode_tagged_ascii(bytes, length);
    if (tagged) return tagged;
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
        _factor = 1;
        NSMutableArray *list = [NSMutableArray arrayWithCapacity:count];
        NSMutableDictionary *index = [NSMutableDictionary dictionaryWithCapacity:count];
        for (NSUInteger i = 0; i < count; i++) {
            if ([index objectForKey:keys[i]] != nil)
                continue;
            [index setObject:[NSNumber numberWithUnsignedInteger:[list count]] forKey:keys[i]];
            [list addObject:keys[i]];
        }
        _numKey = (unsigned)[list count];
        _M = _numKey ? _numKey : 1;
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
- (NSUInteger)indexForKey:(id)key { NSNumber *index = [_index objectForKey:key]; return index ? [index unsignedIntegerValue] : NSNotFound; }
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
