/* Objective-C faces of CoreFoundation objects (all 18 canonical CF<->NS pairs).
 *
 * CF objects are allocated by the CF runtime and their isa is looked up in
 * __CFRuntimeObjCClassTable.  Foundation registers these classes there
 * (CFSetupFoundationBridging), so CF keeps treating the instances as CF
 * (CF_IS_OBJC is false) while ordinary ObjC messages reach real classes.
 * The classes are thin: primitive methods forward to the CF accessors, so
 * both views see the same storage.
 */
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

extern CFTypeID _CFRuntimeGetTypeID(CFTypeRef cf);
extern unsigned long _CFArrayFastEnumeration(CFArrayRef array, NSFastEnumerationState *state,
                                             id *stackbuffer, unsigned long count);
extern id objc_autorelease(id obj);

@interface __NSCFType : NSObject
@end
@interface __NSCFArray : NSMutableArray
@end
@interface __NSCFDictionary : NSMutableDictionary
@end
@interface __NSCFSet : NSMutableSet
@end
@interface __NSCFData : NSMutableData
@end
@interface __NSCFNumber : NSNumber
@end
@interface __NSCFDate : NSDate
@end
@interface __NSCFURL : NSURL
@end
@interface __NSCFLocale : NSLocale
@end
@interface __NSCFCalendar : NSCalendar
@end
@interface __NSCFTimeZone : NSTimeZone
@end
@interface __NSCFError : NSError
@end
@interface __NSCFCharacterSet : NSMutableCharacterSet
@end
@interface __NSCFAttributedString : NSMutableAttributedString
@end
@interface __NSCFInputStream : NSInputStream
@end
@interface __NSCFOutputStream : NSOutputStream
@end
@interface __NSCFTimer : NSTimer
@end

#define NSCF_BRIDGE_REFCOUNT \
- (id)retain { return (id)CFRetain((CFTypeRef)self); } \
- (oneway void)release { CFRelease((CFTypeRef)self); } \
- (id)autorelease { return [super autorelease]; } \
- (NSUInteger)retainCount { return (NSUInteger)CFGetRetainCount((CFTypeRef)self); }

/* Helper to read CFRuntimeBase._cfinfo[0] on little-endian (arm64 / x86_64). */
static inline uint8_t _nscf_info_bits(id obj) {
    return *((const uint8_t *)obj + sizeof(uintptr_t));
}

static inline BOOL _nscf_array_is_immutable(id obj) {
    /* CFArray.c: __kCFArrayImmutable == 0 in bits 1..0 of _cfinfo[CF_INFO_BITS]. */
    return (_nscf_info_bits(obj) & 0x3) == 0;
}

static void _nscf_raise_immutable(id obj, SEL cmd) {
    [NSException raise:NSInternalInconsistencyException
                format:@"-[%@ %@]: mutating method sent to immutable object",
                       NSStringFromClass([obj class]), NSStringFromSelector(cmd)];
}

/* Exact Apple cross-type numeric comparison helper:
 * Handles int64_t, uint64_t (including > 2^53), double, NaN, and CFBoolean. */
static NSComparisonResult _nscf_compare_int64_double(int64_t s, double d) {
    if (isnan(d)) return NSOrderedDescending;
    if (d < -9223372036854775808.0) return NSOrderedDescending;
    if (d >= 9223372036854775808.0) return NSOrderedAscending;
    double fl = floor(d);
    int64_t di = (int64_t)fl;
    if (s < di) return NSOrderedAscending;
    if (s > di) return NSOrderedDescending;
    if (d > fl) return NSOrderedAscending;
    return NSOrderedSame;
}

static NSComparisonResult _nscf_compare_uint64_double(uint64_t u, double d) {
    if (isnan(d)) return NSOrderedDescending;
    if (d < 0.0) return NSOrderedDescending;
    if (d >= 18446744073709551616.0) return NSOrderedAscending;
    double tr = trunc(d);
    uint64_t di = (uint64_t)tr;
    if (u < di) return NSOrderedAscending;
    if (u > di) return NSOrderedDescending;
    if (d > tr) return NSOrderedAscending;
    return NSOrderedSame;
}

static NSComparisonResult _nscf_compare_numbers(NSNumber *a, NSNumber *b) {
    if (a == b) {
        const char *ta = [a objCType];
        if (ta && (ta[0] == 'f' || ta[0] == 'd') && isnan([a doubleValue])) {
            return NSOrderedSame;
        }
        return NSOrderedSame;
    }
    const char *ta = [a objCType];
    const char *tb = [b objCType];
    char ca = ta ? ta[0] : 'q';
    char cb = tb ? tb[0] : 'q';

    BOOL aFloat = (ca == 'f' || ca == 'd');
    BOOL bFloat = (cb == 'f' || cb == 'd');
    BOOL aUnsigned = (ca == 'Q' || ca == 'L' || ca == 'I' || ca == 'S' || ca == 'C' || ca == 'B');
    BOOL bUnsigned = (cb == 'Q' || cb == 'L' || cb == 'I' || cb == 'S' || cb == 'C' || cb == 'B');

    if (aFloat && bFloat) {
        double da = [a doubleValue];
        double db = [b doubleValue];
        BOOL na = isnan(da), nb = isnan(db);
        if (na && nb) return NSOrderedSame;
        if (na) return NSOrderedAscending;
        if (nb) return NSOrderedDescending;
        if (da < db) return NSOrderedAscending;
        if (da > db) return NSOrderedDescending;
        return NSOrderedSame;
    }
    if (aFloat) {
        double da = [a doubleValue];
        if (isnan(da)) return NSOrderedAscending;
        NSComparisonResult r = bUnsigned ? _nscf_compare_uint64_double([b unsignedLongLongValue], da)
                                         : _nscf_compare_int64_double([b longLongValue], da);
        return (r == NSOrderedAscending) ? NSOrderedDescending
             : (r == NSOrderedDescending) ? NSOrderedAscending : NSOrderedSame;
    }
    if (bFloat) {
        double db = [b doubleValue];
        if (isnan(db)) return NSOrderedDescending;
        return aUnsigned ? _nscf_compare_uint64_double([a unsignedLongLongValue], db)
                         : _nscf_compare_int64_double([a longLongValue], db);
    }
    if (aUnsigned && bUnsigned) {
        uint64_t ua = [a unsignedLongLongValue];
        uint64_t ub = [b unsignedLongLongValue];
        if (ua < ub) return NSOrderedAscending;
        if (ua > ub) return NSOrderedDescending;
        return NSOrderedSame;
    }
    if (aUnsigned && !bUnsigned) {
        int64_t sb = [b longLongValue];
        if (sb < 0) return NSOrderedDescending;
        uint64_t ua = [a unsignedLongLongValue];
        uint64_t ub = (uint64_t)sb;
        if (ua < ub) return NSOrderedAscending;
        if (ua > ub) return NSOrderedDescending;
        return NSOrderedSame;
    }
    if (!aUnsigned && bUnsigned) {
        int64_t sa = [a longLongValue];
        if (sa < 0) return NSOrderedAscending;
        uint64_t ua = (uint64_t)sa;
        uint64_t ub = [b unsignedLongLongValue];
        if (ua < ub) return NSOrderedAscending;
        if (ua > ub) return NSOrderedDescending;
        return NSOrderedSame;
    }
    int64_t sa = [a longLongValue];
    int64_t sb = [b longLongValue];
    if (sa < sb) return NSOrderedAscending;
    if (sa > sb) return NSOrderedDescending;
    return NSOrderedSame;
}

static BOOL _nscf_numbers_equal(NSNumber *a, NSNumber *b) {
    if (!b || ![b isKindOfClass:[NSNumber class]]) return NO;
    const char *ta = [a objCType];
    const char *tb = [b objCType];
    if (ta && (ta[0] == 'f' || ta[0] == 'd') && isnan([a doubleValue])) return NO;
    if (tb && (tb[0] == 'f' || tb[0] == 'd') && isnan([b doubleValue])) return NO;
    return _nscf_compare_numbers(a, b) == NSOrderedSame;
}

#pragma mark - __NSCFType

@implementation __NSCFType
NSCF_BRIDGE_REFCOUNT
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (!other) return NO;
    return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other);
}
- (id)copy { return (id)CFRetain((CFTypeRef)self); }
- (id)copyWithZone:(NSZone *)zone { return (id)CFRetain((CFTypeRef)self); }
- (NSString *)description { return [(NSString *)CFCopyDescription((CFTypeRef)self) autorelease]; }
- (unsigned)_cfTypeID { return (unsigned)_CFRuntimeGetTypeID((CFTypeRef)self); }
@end

#pragma mark - __NSCFArray

@implementation __NSCFArray
NSCF_BRIDGE_REFCOUNT
- (NSUInteger)count { return (NSUInteger)CFArrayGetCount((CFArrayRef)self); }
- (id)objectAtIndex:(NSUInteger)index { return (id)CFArrayGetValueAtIndex((CFArrayRef)self, (CFIndex)index); }
- (void)getObjects:(id *)objects range:(NSRange)range {
    CFArrayGetValues((CFArrayRef)self, CFRangeMake((CFIndex)range.location, (CFIndex)range.length), (const void **)objects);
}
- (NSUInteger)countByEnumeratingWithState:(NSFastEnumerationState *)state
                                  objects:(id *)stackbuf
                                    count:(NSUInteger)len {
    return (NSUInteger)_CFArrayFastEnumeration((CFArrayRef)self, state, stackbuf, (unsigned long)len);
}
- (id)copyWithZone:(NSZone *)zone {
    if (_nscf_array_is_immutable(self)) {
        return [self retain];
    }
    return (id)CFArrayCreateCopy(kCFAllocatorDefault, (CFArrayRef)self);
}
- (id)mutableCopyWithZone:(NSZone *)zone {
    return (id)CFArrayCreateMutableCopy(kCFAllocatorDefault, 0, (CFArrayRef)self);
}
- (void)insertObject:(id)object atIndex:(NSUInteger)index {
    if (_nscf_array_is_immutable(self)) _nscf_raise_immutable(self, _cmd);
    CFArrayInsertValueAtIndex((CFMutableArrayRef)self, (CFIndex)index, (const void *)object);
}
- (void)addObject:(id)object {
    if (_nscf_array_is_immutable(self)) _nscf_raise_immutable(self, _cmd);
    CFArrayAppendValue((CFMutableArrayRef)self, (const void *)object);
}
- (void)removeObjectAtIndex:(NSUInteger)index {
    if (_nscf_array_is_immutable(self)) _nscf_raise_immutable(self, _cmd);
    CFArrayRemoveValueAtIndex((CFMutableArrayRef)self, (CFIndex)index);
}
- (void)replaceObjectAtIndex:(NSUInteger)index withObject:(id)object {
    if (_nscf_array_is_immutable(self)) _nscf_raise_immutable(self, _cmd);
    CFArraySetValueAtIndex((CFMutableArrayRef)self, (CFIndex)index, (const void *)object);
}
- (void)removeAllObjects {
    if (_nscf_array_is_immutable(self)) _nscf_raise_immutable(self, _cmd);
    CFArrayRemoveAllValues((CFMutableArrayRef)self);
}
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (!other) return NO;
    return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other);
}
- (unsigned)_cfTypeID { return (unsigned)CFArrayGetTypeID(); }
@end

#pragma mark - __NSCFDictionary

@implementation __NSCFDictionary
NSCF_BRIDGE_REFCOUNT
- (NSUInteger)count { return (NSUInteger)CFDictionaryGetCount((CFDictionaryRef)self); }
- (id)objectForKey:(id)key { return (id)CFDictionaryGetValue((CFDictionaryRef)self, (const void *)key); }
- (void)setObject:(id)object forKey:(id)key { CFDictionarySetValue((CFMutableDictionaryRef)self, (const void *)key, (const void *)object); }
- (void)removeObjectForKey:(id)key { CFDictionaryRemoveValue((CFMutableDictionaryRef)self, (const void *)key); }
- (NSEnumerator *)keyEnumerator {
    CFIndex count = CFDictionaryGetCount((CFDictionaryRef)self);
    if (count == 0) return [[NSArray array] objectEnumerator];
    id stackKeys[64];
    id *keys = (count <= 64) ? stackKeys : (id *)malloc(sizeof(id) * (size_t)count);
    CFDictionaryGetKeysAndValues((CFDictionaryRef)self, (const void **)keys, NULL);
    NSArray *array = [[[NSArray alloc] initWithObjects:keys count:(NSUInteger)count] autorelease];
    if (keys != stackKeys) free(keys);
    return [array objectEnumerator];
}
- (id)copyWithZone:(NSZone *)zone {
    return (id)CFDictionaryCreateCopy(kCFAllocatorDefault, (CFDictionaryRef)self);
}
- (id)mutableCopyWithZone:(NSZone *)zone {
    return (id)CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, (CFDictionaryRef)self);
}
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (!other) return NO;
    return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other);
}
- (unsigned)_cfTypeID { return (unsigned)CFDictionaryGetTypeID(); }
@end

#pragma mark - __NSCFSet

@implementation __NSCFSet
NSCF_BRIDGE_REFCOUNT
- (NSUInteger)count { return (NSUInteger)CFSetGetCount((CFSetRef)self); }
- (id)member:(id)object { return (id)CFSetGetValue((CFSetRef)self, (const void *)object); }
- (void)addObject:(id)object { CFSetAddValue((CFMutableSetRef)self, (const void *)object); }
- (void)removeObject:(id)object { CFSetRemoveValue((CFMutableSetRef)self, (const void *)object); }
- (NSEnumerator *)objectEnumerator {
    CFIndex count = CFSetGetCount((CFSetRef)self);
    if (count == 0) return [[NSArray array] objectEnumerator];
    id stackVals[64];
    id *values = (count <= 64) ? stackVals : (id *)malloc(sizeof(id) * (size_t)count);
    CFSetGetValues((CFSetRef)self, (const void **)values);
    NSArray *array = [[[NSArray alloc] initWithObjects:values count:(NSUInteger)count] autorelease];
    if (values != stackVals) free(values);
    return [array objectEnumerator];
}
- (id)copyWithZone:(NSZone *)zone {
    return (id)CFSetCreateCopy(kCFAllocatorDefault, (CFSetRef)self);
}
- (id)mutableCopyWithZone:(NSZone *)zone {
    return (id)CFSetCreateMutableCopy(kCFAllocatorDefault, 0, (CFSetRef)self);
}
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (!other) return NO;
    return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other);
}
- (unsigned)_cfTypeID { return (unsigned)CFSetGetTypeID(); }
@end

#pragma mark - __NSCFData

@implementation __NSCFData
NSCF_BRIDGE_REFCOUNT
- (NSUInteger)length { return (NSUInteger)CFDataGetLength((CFDataRef)self); }
- (const void *)bytes { return CFDataGetBytePtr((CFDataRef)self); }
- (void *)mutableBytes { return CFDataGetMutableBytePtr((CFMutableDataRef)self); }
- (void)setLength:(NSUInteger)length { CFDataSetLength((CFMutableDataRef)self, (CFIndex)length); }
- (void)getBytes:(void *)buffer range:(NSRange)range {
    CFDataGetBytes((CFDataRef)self, CFRangeMake((CFIndex)range.location, (CFIndex)range.length), (UInt8 *)buffer);
}
- (void)appendBytes:(const void *)bytes length:(NSUInteger)length {
    CFDataAppendBytes((CFMutableDataRef)self, (const UInt8 *)bytes, (CFIndex)length);
}
- (void)replaceBytesInRange:(NSRange)range withBytes:(const void *)replacementBytes length:(NSUInteger)replacementLength {
    CFDataReplaceBytes((CFMutableDataRef)self,
                       CFRangeMake((CFIndex)range.location, (CFIndex)range.length),
                       (const UInt8 *)replacementBytes,
                       (CFIndex)replacementLength);
}
- (void)replaceBytesInRange:(NSRange)range withBytes:(const void *)bytes {
    [self replaceBytesInRange:range withBytes:bytes length:range.length];
}
- (id)copyWithZone:(NSZone *)zone {
    return (id)CFDataCreateCopy(kCFAllocatorDefault, (CFDataRef)self);
}
- (id)mutableCopyWithZone:(NSZone *)zone {
    return (id)CFDataCreateMutableCopy(kCFAllocatorDefault, 0, (CFDataRef)self);
}
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (!other) return NO;
    return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other);
}
- (unsigned)_cfTypeID { return (unsigned)CFDataGetTypeID(); }
@end

#pragma mark - __NSCFNumber

@implementation __NSCFNumber
NSCF_BRIDGE_REFCOUNT
- (const char *)objCType {
    switch (CFNumberGetType((CFNumberRef)self)) {
        case kCFNumberSInt8Type: return @encode(char);
        case kCFNumberSInt16Type: return @encode(short);
        case kCFNumberSInt32Type: return @encode(int);
        case kCFNumberSInt64Type: return @encode(long long);
        case kCFNumberFloat32Type: return @encode(float);
        case kCFNumberFloat64Type: return @encode(double);
        case kCFNumberCharType: return @encode(char);
        case kCFNumberShortType: return @encode(short);
        case kCFNumberIntType: return @encode(int);
        case kCFNumberLongType: return @encode(long);
        case kCFNumberLongLongType: return @encode(long long);
        case kCFNumberFloatType: return @encode(float);
        case kCFNumberDoubleType: return @encode(double);
        case kCFNumberCFIndexType: return @encode(long);
        case kCFNumberNSIntegerType: return @encode(long);
        case kCFNumberCGFloatType: return @encode(double);
        default: return @encode(long long);
    }
}
- (char)charValue { return (char)[self longLongValue]; }
- (unsigned char)unsignedCharValue { return (unsigned char)[self unsignedLongLongValue]; }
- (short)shortValue { return (short)[self longLongValue]; }
- (unsigned short)unsignedShortValue { return (unsigned short)[self unsignedLongLongValue]; }
- (int)intValue { return (int)[self longLongValue]; }
- (unsigned int)unsignedIntValue { return (unsigned int)[self unsignedLongLongValue]; }
- (long)longValue { return (long)[self longLongValue]; }
- (unsigned long)unsignedLongValue { return (unsigned long)[self unsignedLongLongValue]; }
- (long long)longLongValue {
    long long v = 0;
    CFNumberGetValue((CFNumberRef)self, kCFNumberLongLongType, &v);
    return v;
}
- (unsigned long long)unsignedLongLongValue {
    /* CFNumber stores 64-bit integers in SInt64; bit-preserving cast recovers uint64_t. */
    long long v = 0;
    if (CFNumberGetValue((CFNumberRef)self, kCFNumberSInt64Type, &v)) {
        return (unsigned long long)v;
    }
    double d = 0.0;
    CFNumberGetValue((CFNumberRef)self, kCFNumberFloat64Type, &d);
    return (unsigned long long)d;
}
- (float)floatValue {
    float v = 0.0f;
    CFNumberGetValue((CFNumberRef)self, kCFNumberFloat32Type, &v);
    return v;
}
- (double)doubleValue {
    double v = 0.0;
    CFNumberGetValue((CFNumberRef)self, kCFNumberFloat64Type, &v);
    return v;
}
- (NSInteger)integerValue { return (NSInteger)[self longLongValue]; }
- (NSUInteger)unsignedIntegerValue { return (NSUInteger)[self unsignedLongLongValue]; }
- (BOOL)boolValue {
    CFNumberType type = CFNumberGetType((CFNumberRef)self);
    if (type == kCFNumberFloat32Type || type == kCFNumberFloat64Type ||
        type == kCFNumberFloatType || type == kCFNumberDoubleType ||
        type == kCFNumberCGFloatType) {
        return [self doubleValue] != 0.0;
    }
    return [self longLongValue] != 0;
}
- (NSString *)stringValue {
    CFNumberType type = CFNumberGetType((CFNumberRef)self);
    if (type == kCFNumberFloat32Type || type == kCFNumberFloat64Type ||
        type == kCFNumberFloatType || type == kCFNumberDoubleType ||
        type == kCFNumberCGFloatType) {
        return [NSString stringWithFormat:@"%g", [self doubleValue]];
    }
    return [NSString stringWithFormat:@"%lld", [self longLongValue]];
}
- (NSString *)description { return [self stringValue]; }
- (NSComparisonResult)compare:(NSNumber *)other {
    if (!other) return NSOrderedDescending;
    return _nscf_compare_numbers(self, other);
}
- (BOOL)isEqualToNumber:(NSNumber *)other {
    return _nscf_numbers_equal(self, other);
}
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other {
    if (self == other) {
        CFNumberType t = CFNumberGetType((CFNumberRef)self);
        if ((t == kCFNumberFloat32Type || t == kCFNumberFloat64Type ||
             t == kCFNumberFloatType || t == kCFNumberDoubleType) &&
            isnan([self doubleValue])) {
            return NO;
        }
        return YES;
    }
    if (!other || ![other isKindOfClass:[NSNumber class]]) return NO;
    return [self isEqualToNumber:(NSNumber *)other];
}
- (id)copyWithZone:(NSZone *)zone { return [self retain]; }
- (unsigned)_cfTypeID { return (unsigned)CFNumberGetTypeID(); }
@end

#pragma mark - __NSCFDate

@implementation __NSCFDate
NSCF_BRIDGE_REFCOUNT
- (NSTimeInterval)timeIntervalSinceReferenceDate {
    return (NSTimeInterval)CFDateGetAbsoluteTime((CFDateRef)self);
}
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (!other) return NO;
    return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other);
}
- (id)copyWithZone:(NSZone *)zone { return [self retain]; }
- (unsigned)_cfTypeID { return (unsigned)CFDateGetTypeID(); }
@end

#pragma mark - __NSCFURL

@implementation __NSCFURL
NSCF_BRIDGE_REFCOUNT
- (NSString *)absoluteString {
    CFURLRef absURL = CFURLCopyAbsoluteURL((CFURLRef)self);
    CFStringRef s = absURL ? CFURLGetString(absURL) : CFURLGetString((CFURLRef)self);
    NSString *res = s ? [NSString stringWithString:(NSString *)s] : @"";
    if (absURL) CFRelease(absURL);
    return res;
}
- (NSString *)relativeString {
    CFStringRef s = CFURLGetString((CFURLRef)self);
    return s ? (NSString *)s : @"";
}
- (NSURL *)baseURL {
    return (NSURL *)CFURLGetBaseURL((CFURLRef)self);
}
- (NSURL *)absoluteURL {
    return [(NSURL *)CFURLCopyAbsoluteURL((CFURLRef)self) autorelease];
}
- (NSString *)scheme {
    return [(NSString *)CFURLCopyScheme((CFURLRef)self) autorelease];
}
- (NSString *)host {
    return [(NSString *)CFURLCopyHostName((CFURLRef)self) autorelease];
}
- (NSNumber *)port {
    SInt32 p = CFURLGetPortNumber((CFURLRef)self);
    return (p >= 0) ? [NSNumber numberWithInt:(int)p] : nil;
}
- (NSString *)path {
    return [(NSString *)CFURLCopyFileSystemPath((CFURLRef)self, kCFURLPOSIXPathStyle) autorelease];
}
- (NSString *)query {
    return [(NSString *)CFURLCopyQueryString((CFURLRef)self, NULL) autorelease];
}
- (NSString *)fragment {
    return [(NSString *)CFURLCopyFragment((CFURLRef)self, NULL) autorelease];
}
- (BOOL)isFileURL {
    CFStringRef scheme = CFURLCopyScheme((CFURLRef)self);
    BOOL isFile = (scheme && CFStringCompare(scheme, CFSTR("file"), kCFCompareCaseInsensitive) == kCFCompareEqualTo);
    if (scheme) CFRelease(scheme);
    return isFile;
}
- (const char *)fileSystemRepresentation {
    NSString *p = [self path];
    return p ? [p UTF8String] : "";
}
- (NSString *)description {
    return [self absoluteString];
}
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (!other) return NO;
    return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other);
}
- (id)copyWithZone:(NSZone *)zone { return [self retain]; }
- (CFURLRef)_cfurl { return (CFURLRef)self; }
- (unsigned)_cfTypeID { return (unsigned)CFURLGetTypeID(); }
@end

#pragma mark - __NSCFLocale

@implementation __NSCFLocale
NSCF_BRIDGE_REFCOUNT
- (NSString *)localeIdentifier {
    CFStringRef ident = CFLocaleGetIdentifier((CFLocaleRef)self);
    return ident ? (NSString *)ident : @"";
}
- (id)objectForKey:(id)key {
    return (id)CFLocaleGetValue((CFLocaleRef)self, (CFStringRef)key);
}
- (NSString *)displayNameForKey:(id)key value:(id)value {
    return [(NSString *)CFLocaleCopyDisplayNameForPropertyValue((CFLocaleRef)self, (CFStringRef)key, (CFStringRef)value) autorelease];
}
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (!other) return NO;
    return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other);
}
- (id)copyWithZone:(NSZone *)zone { return [self retain]; }
- (unsigned)_cfTypeID { return (unsigned)CFLocaleGetTypeID(); }
@end

#pragma mark - __NSCFCalendar

@implementation __NSCFCalendar
NSCF_BRIDGE_REFCOUNT
- (NSString *)calendarIdentifier {
    CFStringRef ident = CFCalendarGetIdentifier((CFCalendarRef)self);
    return ident ? (NSString *)ident : @"";
}
- (NSLocale *)locale {
    return [(NSLocale *)CFCalendarCopyLocale((CFCalendarRef)self) autorelease];
}
- (void)setLocale:(NSLocale *)locale {
    CFCalendarSetLocale((CFCalendarRef)self, (CFLocaleRef)locale);
}
- (NSTimeZone *)timeZone {
    return [(NSTimeZone *)CFCalendarCopyTimeZone((CFCalendarRef)self) autorelease];
}
- (void)setTimeZone:(NSTimeZone *)tz {
    CFCalendarSetTimeZone((CFCalendarRef)self, (CFTimeZoneRef)tz);
}
- (NSUInteger)firstWeekday {
    return (NSUInteger)CFCalendarGetFirstWeekday((CFCalendarRef)self);
}
- (void)setFirstWeekday:(NSUInteger)weekday {
    CFCalendarSetFirstWeekday((CFCalendarRef)self, (CFIndex)weekday);
}
- (NSUInteger)minimumDaysInFirstWeek {
    return (NSUInteger)CFCalendarGetMinimumDaysInFirstWeek((CFCalendarRef)self);
}
- (void)setMinimumDaysInFirstWeek:(NSUInteger)mdw {
    CFCalendarSetMinimumDaysInFirstWeek((CFCalendarRef)self, (CFIndex)mdw);
}
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (!other) return NO;
    return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other);
}
- (id)copyWithZone:(NSZone *)zone { return [self retain]; }
- (unsigned)_cfTypeID { return (unsigned)CFCalendarGetTypeID(); }
@end

#pragma mark - __NSCFTimeZone

@implementation __NSCFTimeZone
NSCF_BRIDGE_REFCOUNT
- (NSString *)name {
    CFStringRef n = CFTimeZoneGetName((CFTimeZoneRef)self);
    return n ? (NSString *)n : @"";
}
- (NSData *)data {
    return (NSData *)CFTimeZoneGetData((CFTimeZoneRef)self);
}
- (NSInteger)secondsFromGMTForDate:(NSDate *)aDate {
    CFAbsoluteTime at = aDate ? [aDate timeIntervalSinceReferenceDate] : CFAbsoluteTimeGetCurrent();
    return (NSInteger)CFTimeZoneGetSecondsFromGMT((CFTimeZoneRef)self, at);
}
- (NSString *)abbreviationForDate:(NSDate *)aDate {
    CFAbsoluteTime at = aDate ? [aDate timeIntervalSinceReferenceDate] : CFAbsoluteTimeGetCurrent();
    return [(NSString *)CFTimeZoneCopyAbbreviation((CFTimeZoneRef)self, at) autorelease];
}
- (BOOL)isDaylightSavingTimeForDate:(NSDate *)aDate {
    CFAbsoluteTime at = aDate ? [aDate timeIntervalSinceReferenceDate] : CFAbsoluteTimeGetCurrent();
    return (BOOL)CFTimeZoneIsDaylightSavingTime((CFTimeZoneRef)self, at);
}
- (NSTimeInterval)daylightSavingTimeOffsetForDate:(NSDate *)aDate {
    CFAbsoluteTime at = aDate ? [aDate timeIntervalSinceReferenceDate] : CFAbsoluteTimeGetCurrent();
    return (NSTimeInterval)CFTimeZoneGetDaylightSavingTimeOffset((CFTimeZoneRef)self, at);
}
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (!other) return NO;
    return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other);
}
- (id)copyWithZone:(NSZone *)zone { return [self retain]; }
- (unsigned)_cfTypeID { return (unsigned)CFTimeZoneGetTypeID(); }
@end

#pragma mark - __NSCFError

@implementation __NSCFError
NSCF_BRIDGE_REFCOUNT
- (NSString *)domain {
    CFStringRef d = CFErrorGetDomain((CFErrorRef)self);
    return d ? (NSString *)d : @"";
}
- (NSInteger)code {
    return (NSInteger)CFErrorGetCode((CFErrorRef)self);
}
- (NSDictionary *)userInfo {
    return [(NSDictionary *)CFErrorCopyUserInfo((CFErrorRef)self) autorelease];
}
- (NSString *)localizedDescription {
    return [(NSString *)CFErrorCopyDescription((CFErrorRef)self) autorelease];
}
- (NSString *)localizedFailureReason {
    return [(NSString *)CFErrorCopyFailureReason((CFErrorRef)self) autorelease];
}
- (NSString *)localizedRecoverySuggestion {
    return [(NSString *)CFErrorCopyRecoverySuggestion((CFErrorRef)self) autorelease];
}
- (NSString *)description {
    return [NSString stringWithFormat:@"Error Domain=%@ Code=%ld UserInfo=%@",
            [self domain], (long)[self code], [self userInfo]];
}
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (!other) return NO;
    return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other);
}
- (id)copyWithZone:(NSZone *)zone { return [self retain]; }
- (unsigned)_cfTypeID { return (unsigned)CFErrorGetTypeID(); }
@end

#pragma mark - __NSCFCharacterSet

@implementation __NSCFCharacterSet
NSCF_BRIDGE_REFCOUNT
- (BOOL)characterIsMember:(unichar)aCharacter {
    return (BOOL)CFCharacterSetIsCharacterMember((CFCharacterSetRef)self, (UniChar)aCharacter);
}
- (BOOL)longCharacterIsMember:(UTF32Char)theLongChar {
    return (BOOL)CFCharacterSetIsLongCharacterMember((CFCharacterSetRef)self, theLongChar);
}
- (NSData *)bitmapRepresentation {
    return [(NSData *)CFCharacterSetCreateBitmapRepresentation(kCFAllocatorDefault, (CFCharacterSetRef)self) autorelease];
}
- (NSCharacterSet *)invertedSet {
    return [(NSCharacterSet *)CFCharacterSetCreateInvertedSet(kCFAllocatorDefault, (CFCharacterSetRef)self) autorelease];
}
- (void)addCharactersInRange:(NSRange)aRange {
    CFCharacterSetAddCharactersInRange((CFMutableCharacterSetRef)self, CFRangeMake((CFIndex)aRange.location, (CFIndex)aRange.length));
}
- (void)removeCharactersInRange:(NSRange)aRange {
    CFCharacterSetRemoveCharactersInRange((CFMutableCharacterSetRef)self, CFRangeMake((CFIndex)aRange.location, (CFIndex)aRange.length));
}
- (void)addCharactersInString:(NSString *)aString {
    CFCharacterSetAddCharactersInString((CFMutableCharacterSetRef)self, (CFStringRef)aString);
}
- (void)removeCharactersInString:(NSString *)aString {
    CFCharacterSetRemoveCharactersInString((CFMutableCharacterSetRef)self, (CFStringRef)aString);
}
- (void)formUnionWithCharacterSet:(NSCharacterSet *)otherSet {
    CFCharacterSetUnion((CFMutableCharacterSetRef)self, (CFCharacterSetRef)otherSet);
}
- (void)formIntersectionWithCharacterSet:(NSCharacterSet *)otherSet {
    CFCharacterSetIntersect((CFMutableCharacterSetRef)self, (CFCharacterSetRef)otherSet);
}
- (void)invert {
    CFCharacterSetInvert((CFMutableCharacterSetRef)self);
}
- (id)copyWithZone:(NSZone *)zone {
    return (id)CFCharacterSetCreateCopy(kCFAllocatorDefault, (CFCharacterSetRef)self);
}
- (id)mutableCopyWithZone:(NSZone *)zone {
    return (id)CFCharacterSetCreateMutableCopy(kCFAllocatorDefault, (CFCharacterSetRef)self);
}
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (!other) return NO;
    return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other);
}
- (unsigned)_cfTypeID { return (unsigned)CFCharacterSetGetTypeID(); }
@end

#pragma mark - __NSCFAttributedString

@implementation __NSCFAttributedString
NSCF_BRIDGE_REFCOUNT
- (NSString *)string {
    CFStringRef s = CFAttributedStringGetString((CFAttributedStringRef)self);
    return s ? (NSString *)s : @"";
}
- (NSUInteger)length {
    return (NSUInteger)CFAttributedStringGetLength((CFAttributedStringRef)self);
}
- (NSDictionary *)attributesAtIndex:(NSUInteger)location effectiveRange:(NSRangePointer)range {
    CFRange cfRange = CFRangeMake(0, 0);
    CFDictionaryRef attrs = CFAttributedStringGetAttributes((CFAttributedStringRef)self, (CFIndex)location, range ? &cfRange : NULL);
    if (range) {
        range->location = (NSUInteger)cfRange.location;
        range->length = (NSUInteger)cfRange.length;
    }
    return attrs ? (NSDictionary *)attrs : [NSDictionary dictionary];
}
- (id)attribute:(NSString *)attrName atIndex:(NSUInteger)location effectiveRange:(NSRangePointer)range {
    CFRange cfRange = CFRangeMake(0, 0);
    CFTypeRef val = CFAttributedStringGetAttribute((CFAttributedStringRef)self, (CFIndex)location, (CFStringRef)attrName, range ? &cfRange : NULL);
    if (range) {
        range->location = (NSUInteger)cfRange.location;
        range->length = (NSUInteger)cfRange.length;
    }
    return (id)val;
}
- (void)replaceCharactersInRange:(NSRange)range withString:(NSString *)str {
    CFAttributedStringReplaceString((CFMutableAttributedStringRef)self,
                                    CFRangeMake((CFIndex)range.location, (CFIndex)range.length),
                                    (CFStringRef)str);
}
- (void)setAttributes:(NSDictionary *)attrs range:(NSRange)range {
    CFAttributedStringSetAttributes((CFMutableAttributedStringRef)self,
                                    CFRangeMake((CFIndex)range.location, (CFIndex)range.length),
                                    (CFDictionaryRef)attrs, true);
}
- (void)addAttribute:(NSString *)name value:(id)value range:(NSRange)range {
    CFAttributedStringSetAttribute((CFMutableAttributedStringRef)self,
                                   CFRangeMake((CFIndex)range.location, (CFIndex)range.length),
                                   (CFStringRef)name, (CFTypeRef)value);
}
- (void)addAttributes:(NSDictionary *)attrs range:(NSRange)range {
    CFAttributedStringSetAttributes((CFMutableAttributedStringRef)self,
                                    CFRangeMake((CFIndex)range.location, (CFIndex)range.length),
                                    (CFDictionaryRef)attrs, false);
}
- (void)removeAttribute:(NSString *)name range:(NSRange)range {
    CFAttributedStringRemoveAttribute((CFMutableAttributedStringRef)self,
                                      CFRangeMake((CFIndex)range.location, (CFIndex)range.length),
                                      (CFStringRef)name);
}
- (void)replaceCharactersInRange:(NSRange)range withAttributedString:(NSAttributedString *)attrString {
    CFAttributedStringReplaceAttributedString((CFMutableAttributedStringRef)self,
                                              CFRangeMake((CFIndex)range.location, (CFIndex)range.length),
                                              (CFAttributedStringRef)attrString);
}
- (id)copyWithZone:(NSZone *)zone {
    return (id)CFAttributedStringCreateCopy(kCFAllocatorDefault, (CFAttributedStringRef)self);
}
- (id)mutableCopyWithZone:(NSZone *)zone {
    return (id)CFAttributedStringCreateMutableCopy(kCFAllocatorDefault, 0, (CFAttributedStringRef)self);
}
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (!other) return NO;
    return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other);
}
- (unsigned)_cfTypeID { return (unsigned)CFAttributedStringGetTypeID(); }
@end

#pragma mark - __NSCFInputStream / __NSCFOutputStream

@implementation __NSCFInputStream
NSCF_BRIDGE_REFCOUNT
- (void)open { CFReadStreamOpen((CFReadStreamRef)self); }
- (void)close { CFReadStreamClose((CFReadStreamRef)self); }
- (NSStreamStatus)streamStatus { return (NSStreamStatus)CFReadStreamGetStatus((CFReadStreamRef)self); }
- (NSError *)streamError { return [(NSError *)CFReadStreamCopyError((CFReadStreamRef)self) autorelease]; }
- (id)propertyForKey:(NSString *)key { return [(id)CFReadStreamCopyProperty((CFReadStreamRef)self, (CFStringRef)key) autorelease]; }
- (BOOL)setProperty:(id)property forKey:(NSString *)key { return (BOOL)CFReadStreamSetProperty((CFReadStreamRef)self, (CFStringRef)key, (CFTypeRef)property); }
- (NSInteger)read:(uint8_t *)buffer maxLength:(NSUInteger)len { return (NSInteger)CFReadStreamRead((CFReadStreamRef)self, buffer, (CFIndex)len); }
- (BOOL)getBuffer:(uint8_t **)buffer length:(NSUInteger *)len {
    CFIndex n = 0;
    const UInt8 *p = CFReadStreamGetBuffer((CFReadStreamRef)self, 0, &n);
    if (!p) return NO;
    if (buffer) *buffer = (uint8_t *)p;
    if (len) *len = (NSUInteger)n;
    return YES;
}
- (BOOL)hasBytesAvailable { return (BOOL)CFReadStreamHasBytesAvailable((CFReadStreamRef)self); }
- (void)scheduleInRunLoop:(NSRunLoop *)aRunLoop forMode:(NSString *)mode {
    CFRunLoopRef rl = [aRunLoop getCFRunLoop];
    if (rl) CFReadStreamScheduleWithRunLoop((CFReadStreamRef)self, rl, (CFStringRef)mode);
}
- (void)removeFromRunLoop:(NSRunLoop *)aRunLoop forMode:(NSString *)mode {
    CFRunLoopRef rl = [aRunLoop getCFRunLoop];
    if (rl) CFReadStreamUnscheduleFromRunLoop((CFReadStreamRef)self, rl, (CFStringRef)mode);
}
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (!other) return NO;
    return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other);
}
- (unsigned)_cfTypeID { return (unsigned)CFReadStreamGetTypeID(); }
@end

@implementation __NSCFOutputStream
NSCF_BRIDGE_REFCOUNT
- (void)open { CFWriteStreamOpen((CFWriteStreamRef)self); }
- (void)close { CFWriteStreamClose((CFWriteStreamRef)self); }
- (NSStreamStatus)streamStatus { return (NSStreamStatus)CFWriteStreamGetStatus((CFWriteStreamRef)self); }
- (NSError *)streamError { return [(NSError *)CFWriteStreamCopyError((CFWriteStreamRef)self) autorelease]; }
- (id)propertyForKey:(NSString *)key { return [(id)CFWriteStreamCopyProperty((CFWriteStreamRef)self, (CFStringRef)key) autorelease]; }
- (BOOL)setProperty:(id)property forKey:(NSString *)key { return (BOOL)CFWriteStreamSetProperty((CFWriteStreamRef)self, (CFStringRef)key, (CFTypeRef)property); }
- (NSInteger)write:(const uint8_t *)buffer maxLength:(NSUInteger)len { return (NSInteger)CFWriteStreamWrite((CFWriteStreamRef)self, buffer, (CFIndex)len); }
- (BOOL)hasSpaceAvailable { return (BOOL)CFWriteStreamCanAcceptBytes((CFWriteStreamRef)self); }
- (void)scheduleInRunLoop:(NSRunLoop *)aRunLoop forMode:(NSString *)mode {
    CFRunLoopRef rl = [aRunLoop getCFRunLoop];
    if (rl) CFWriteStreamScheduleWithRunLoop((CFWriteStreamRef)self, rl, (CFStringRef)mode);
}
- (void)removeFromRunLoop:(NSRunLoop *)aRunLoop forMode:(NSString *)mode {
    CFRunLoopRef rl = [aRunLoop getCFRunLoop];
    if (rl) CFWriteStreamUnscheduleFromRunLoop((CFWriteStreamRef)self, rl, (CFStringRef)mode);
}
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (!other) return NO;
    return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other);
}
- (unsigned)_cfTypeID { return (unsigned)CFWriteStreamGetTypeID(); }
@end

#pragma mark - __NSCFTimer

@implementation __NSCFTimer
NSCF_BRIDGE_REFCOUNT
- (NSDate *)fireDate {
    return [NSDate dateWithTimeIntervalSinceReferenceDate:
            (NSTimeInterval)CFRunLoopTimerGetNextFireDate((CFRunLoopTimerRef)self)];
}
- (void)setFireDate:(NSDate *)date {
    CFRunLoopTimerSetNextFireDate((CFRunLoopTimerRef)self,
                                  (CFAbsoluteTime)[date timeIntervalSinceReferenceDate]);
}
- (NSTimeInterval)timeInterval {
    return (NSTimeInterval)CFRunLoopTimerGetInterval((CFRunLoopTimerRef)self);
}
- (NSTimeInterval)tolerance {
    return (NSTimeInterval)CFRunLoopTimerGetTolerance((CFRunLoopTimerRef)self);
}
- (void)setTolerance:(NSTimeInterval)tolerance {
    CFRunLoopTimerSetTolerance((CFRunLoopTimerRef)self, (CFTimeInterval)tolerance);
}
- (BOOL)isValid {
    return (BOOL)CFRunLoopTimerIsValid((CFRunLoopTimerRef)self);
}
- (void)invalidate {
    CFRunLoopTimerInvalidate((CFRunLoopTimerRef)self);
}
- (id)userInfo {
    CFRunLoopTimerContext ctx = {0};
    CFRunLoopTimerGetContext((CFRunLoopTimerRef)self, &ctx);
    return (id)ctx.info;
}
- (void)fire {
    if (![self isValid]) return;
    CFRunLoopTimerSetNextFireDate((CFRunLoopTimerRef)self, CFAbsoluteTimeGetCurrent() - 1.0);
}
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (!other) return NO;
    return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other);
}
- (unsigned)_cfTypeID { return (unsigned)CFRunLoopTimerGetTypeID(); }
@end

#pragma mark - NS -> CF _cfTypeID Categories (Bidirectional Toll-Free Bridging)

@interface NSCFString : NSMutableString
@end
@implementation NSCFString (EdenCFHash)
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
@end

@implementation NSDate (EdenCFTypeID)
- (unsigned)_cfTypeID { return (unsigned)CFDateGetTypeID(); }
@end
@implementation NSURL (EdenCFTypeID)
- (unsigned)_cfTypeID { return (unsigned)CFURLGetTypeID(); }
@end
@implementation NSLocale (EdenCFTypeID)
- (unsigned)_cfTypeID { return (unsigned)CFLocaleGetTypeID(); }
@end
@implementation NSCalendar (EdenCFTypeID)
- (unsigned)_cfTypeID { return (unsigned)CFCalendarGetTypeID(); }
@end
@implementation NSTimeZone (EdenCFTypeID)
- (unsigned)_cfTypeID { return (unsigned)CFTimeZoneGetTypeID(); }
@end
@implementation NSError (EdenCFTypeID)
- (unsigned)_cfTypeID { return (unsigned)CFErrorGetTypeID(); }
@end
@implementation NSCharacterSet (EdenCFTypeID)
- (unsigned)_cfTypeID { return (unsigned)CFCharacterSetGetTypeID(); }
@end
@implementation NSAttributedString (EdenCFTypeID)
- (unsigned)_cfTypeID { return (unsigned)CFAttributedStringGetTypeID(); }
@end
@implementation NSInputStream (EdenCFTypeID)
- (unsigned)_cfTypeID { return (unsigned)CFReadStreamGetTypeID(); }
@end
@implementation NSOutputStream (EdenCFTypeID)
- (unsigned)_cfTypeID { return (unsigned)CFWriteStreamGetTypeID(); }
@end
@implementation NSTimer (EdenCFTypeID)
- (unsigned)_cfTypeID { return (unsigned)CFRunLoopTimerGetTypeID(); }
@end
