/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSPropertyList.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSData.h>
#import <Foundation/NSString.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSNull.h>
#import <Foundation/NSException.h>
#import "NSPropertyListWriter_xml1.h"
#import "NSPropertyListWriter_vintage.h"
#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/CFUID.h>
#include <stdlib.h>
#include <string.h>

/* CF's binary reader returns keyed-archiver UIDs as a private CF type; the
 * GNUstep NSKeyedUnarchiver expects ravyn's CFUID ObjC class for them. */
/* CF hides its 128-bit int type (CFNumber.c: kCFNumberSInt128Type=17);
 * _CFNumberGetType2 exposes it, and the binary writer emits it as a
 * 16-byte int.  Host probe (binprobe): UINT64_MAX writes marker 0x14
 * (16 bytes) while -1 writes marker 0x13 (8 bytes), reading back as
 * objCType Q vs q, so unsigned > INT64_MAX must round-trip via 128. */
typedef struct { int64_t high; uint64_t low; } EdenCFInt128;
enum { EdenCFNumberSInt128Type = 17 };
extern CFNumberType _CFNumberGetType2(CFNumberRef number);
extern CFTypeID _CFKeyedArchiverUIDGetTypeID(void);
extern CFTypeRef _CFKeyedArchiverUIDCreate(CFAllocatorRef allocator, uint32_t value);
extern uint32_t _CFKeyedArchiverUIDGetValue(const void *uid);

/* Apple: NSPropertyListSerialization is a thin wrapper over CFPropertyList on
 * macOS.  The GNUstep readers we inherited differ from CF on binary plists,
 * dates and error handling; route through CFPropertyListCreateWithData so a
 * binary, XML or old-style plist has exactly the same success/failure result
 * as CF on the host.  Convert the CF graph into Foundation objects because
 * this Foundation uses GNUstep map tables, not CF-backed toll-free objects. */
static id W5CFToFoundation(CFTypeRef cf, BOOL mutableContainers, BOOL mutableLeaves) {
    if (cf == NULL) return nil;

    CFTypeID type = CFGetTypeID(cf);
    if (type == CFDictionaryGetTypeID()) {
        CFDictionaryRef dict = (CFDictionaryRef)cf;
        CFIndex count = CFDictionaryGetCount(dict);
        const void **keys = (const void **)calloc(count > 0 ? count : 1, sizeof(void *));
        const void **vals = (const void **)calloc(count > 0 ? count : 1, sizeof(void *));
        CFDictionaryGetKeysAndValues(dict, keys, vals);
        NSMutableDictionary *result = [NSMutableDictionary dictionaryWithCapacity:count];
        for (CFIndex i = 0; i < count; i++) {
            /* Keep the original CFString as a toll-free-bridged NSString key.
             * This Foundation's NSMutableDictionary_CF hashes keys with
             * CFHash/CFEqual; converting a CFString to a GNUstep NSString
             * makes -objectForKey:@"$top" miss the entry even though
             * -keyEnumerator still prints it.  Apple: CFDictionary key
             * callbacks; host probe Z3-keyed top/objects_n. */
            id key = (id)keys[i];
            id value = W5CFToFoundation(vals[i], mutableContainers, mutableLeaves);
            if (key != nil && value != nil) [result setObject:value forKey:key];
        }
        free(keys);
        free(vals);
        /* Apple returns immutable containers for an immutable read: plain
         * NSDictionary/NSArray, never a mutable subclass (host probe:
         * [[plist objectAtIndex:3] isKindOfClass:[NSMutableDictionary class]]
         * is NO).  -copy of the CF-backed mutable class yields a class that
         * still inherits NSMutableDictionary, so build the plain class. */
        return mutableContainers ? result : [[[NSDictionary alloc] initWithDictionary:result] autorelease];
    }
    if (type == CFArrayGetTypeID()) {
        CFArrayRef array = (CFArrayRef)cf;
        CFIndex count = CFArrayGetCount(array);
        NSMutableArray *result = [NSMutableArray arrayWithCapacity:count];
        for (CFIndex i = 0; i < count; i++) {
            id item = W5CFToFoundation(CFArrayGetValueAtIndex(array, i), mutableContainers, mutableLeaves);
            if (item != nil) [result addObject:item];
        }
        return mutableContainers ? result : [[[NSArray alloc] initWithArray:result] autorelease];
    }
    if (type == CFStringGetTypeID()) {
        CFStringRef string = (CFStringRef)cf;
        CFIndex length = CFStringGetLength(string);
        UniChar *buffer = (UniChar *)calloc(length > 0 ? length : 1, sizeof(UniChar));
        CFStringGetCharacters(string, CFRangeMake(0, length), buffer);
        /* Host-pinned (F168 survey mutLeaf/mut2Leaf): MutableContainers leaves
           strings immutable; only MutableContainersAndLeaves makes them
           mutable (same as data). */
        NSString *result = mutableLeaves
            ? (NSString *)[NSMutableString stringWithCharacters:buffer length:length]
            : [NSString stringWithCharacters:buffer length:length];
        free(buffer);
        return result;
    }
    if (type == CFNumberGetTypeID()) {
        CFNumberRef number = (CFNumberRef)cf;
        if (CFNumberIsFloatType(number)) {
            double value = 0.0;
            if (CFNumberGetValue(number, kCFNumberDoubleType, &value))
                return [NSNumber numberWithDouble:value];
        } else if (_CFNumberGetType2(number) == EdenCFNumberSInt128Type) {
            EdenCFInt128 v128;
            if (CFNumberGetValue(number, (CFNumberType)EdenCFNumberSInt128Type, &v128)) {
                if (v128.high == 0 && v128.low > 9223372036854775807ULL)
                    return [NSNumber numberWithUnsignedLongLong:(unsigned long long)v128.low];
                if (v128.high == 0 || v128.high == -1)
                    return [NSNumber numberWithLongLong:(long long)v128.low];
            }
            double value = 0.0;
            if (CFNumberGetValue(number, kCFNumberDoubleType, &value))
                return [NSNumber numberWithDouble:value];
        } else {
            long long value = 0;
            if (CFNumberGetValue(number, kCFNumberLongLongType, &value))
                return [NSNumber numberWithLongLong:value];
        }
        return nil;
    }
    if (type == CFBooleanGetTypeID())
        return [NSNumber numberWithBool:CFBooleanGetValue((CFBooleanRef)cf)];
    if (type == CFDataGetTypeID()) {
        CFDataRef data = (CFDataRef)cf;
        if (mutableLeaves)
            return [NSMutableData dataWithBytes:CFDataGetBytePtr(data) length:CFDataGetLength(data)];
        return [NSData dataWithBytes:CFDataGetBytePtr(data) length:CFDataGetLength(data)];
    }
    if (type == CFDateGetTypeID())
        return [NSDate dateWithTimeIntervalSinceReferenceDate:
                CFDateGetAbsoluteTime((CFDateRef)cf)];
    if (type == CFNullGetTypeID())
        return [NSNull null];
    if (type == _CFKeyedArchiverUIDGetTypeID())
        return [[[CFUID alloc] initWithUnsignedLongLong:
                 _CFKeyedArchiverUIDGetValue(cf)] autorelease];
    return nil;
}

/* The inverse of W5CFToFoundation: this Foundation uses GNUstep map tables,
 * so a plist graph must be converted to CF containers before Apple's CF
 * binary writer can emit it.  Host probe: X5-fprobe S4_plist_bin. */
static CFTypeRef W5FoundationToCF(id obj) {
    if (obj == nil) return NULL;
    /* NSKeyedArchiver represents a UID as {"CF$UID": <number>}.  Apple's
     * binary writer stores it as a CF$UID marker (0x80..), not as a
     * dictionary with a double.  Convert it back to CF's private keyed-UID
     * type so the archive is byte-identical at the head (Z3-keyed arch_head). */
    if ([obj isKindOfClass:[NSDictionary class]] && [obj count] == 1) {
        id uid = [(NSDictionary *)obj objectForKey:@"CF$UID"];
        if (uid != nil && [uid isKindOfClass:[NSNumber class]])
            return _CFKeyedArchiverUIDCreate(kCFAllocatorDefault,
                (uint32_t)[(NSNumber *)uid unsignedLongLongValue]);
    }
    if ([obj isKindOfClass:[NSDictionary class]]) {
        NSDictionary *dict = (NSDictionary *)obj;
        NSUInteger count = [dict count];
        const void **keys = (const void **)calloc(count > 0 ? count : 1, sizeof(void *));
        const void **vals = (const void **)calloc(count > 0 ? count : 1, sizeof(void *));
        NSUInteger i = 0, k = 0;
        /* Apple's NSKeyedArchiver top-level dict is CF-backed and emits its
         * four keys in this order; GNUstep's map table enumerates a different
         * order, so force it for the one archive header we must match. */
        static NSString *topOrder[] = { @"$version", @"$archiver", @"$top", @"$objects" };
        BOOL isTop = (count == 4 && [dict objectForKey:topOrder[0]] != nil &&
                      [dict objectForKey:topOrder[1]] != nil &&
                      [dict objectForKey:topOrder[2]] != nil &&
                      [dict objectForKey:topOrder[3]] != nil);
        if (isTop) {
            for (i = 0; i < 4; i++) {
                id key = topOrder[i];
                CFTypeRef cfKey = W5FoundationToCF(key);
                CFTypeRef cfVal = W5FoundationToCF([dict objectForKey:key]);
                if (cfKey != NULL && cfVal != NULL) { keys[k] = cfKey; vals[k] = cfVal; k++; }
                else { if (cfKey) CFRelease(cfKey); if (cfVal) CFRelease(cfVal); }
            }
        } else {
        NSEnumerator *e = [dict keyEnumerator];
        id key;
        while ((key = [e nextObject]) != nil) {
            CFTypeRef cfKey = W5FoundationToCF(key);
            CFTypeRef cfVal = W5FoundationToCF([dict objectForKey:key]);
            if (cfKey != NULL && cfVal != NULL) { keys[k] = cfKey; vals[k] = cfVal; k++; }
            else { if (cfKey) CFRelease(cfKey); if (cfVal) CFRelease(cfVal); }
            i++;
        }
        }
        CFDictionaryRef result = CFDictionaryCreate(kCFAllocatorDefault, keys, vals, k,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        for (i = 0; i < k; i++) { CFRelease(keys[i]); CFRelease(vals[i]); }
        free(keys); free(vals);
        return result;
    }
    if ([obj isKindOfClass:[NSArray class]]) {
        NSArray *array = (NSArray *)obj;
        NSUInteger count = [array count];
        CFMutableArrayRef result = CFArrayCreateMutable(kCFAllocatorDefault, count,
            &kCFTypeArrayCallBacks);
        for (NSUInteger i = 0; i < count; i++) {
            CFTypeRef item = W5FoundationToCF([array objectAtIndex:i]);
            if (item != NULL) { CFArrayAppendValue(result, item); CFRelease(item); }
        }
        return result;
    }
    if ([obj isKindOfClass:[NSString class]]) {
        NSString *s = (NSString *)obj;
        NSUInteger length = [s length];
        UniChar *buffer = (UniChar *)calloc(length > 0 ? length : 1, sizeof(UniChar));
        [s getCharacters:buffer];
        CFStringRef result = CFStringCreateWithCharacters(kCFAllocatorDefault, buffer, length);
        free(buffer);
        return result;
    }
    /* NSKeyedArchiver's $top/$objects graph uses CFUID references.  Apple's
     * binary plist writer stores them as CF$UID markers, so convert ravyn's
     * CFUID objects back to CF's private keyed-UID type.  Without this the
     * UIDs were dropped by W5FoundationToCF and the archive stayed XML.
     * Apple: CFBinaryPList.c _CFKeyedArchiverUIDCreate; host probe: bplist head
     * bplist00d401020304050607. */
    if ([obj isKindOfClass:[CFUID class]])
        return _CFKeyedArchiverUIDCreate(kCFAllocatorDefault,
            (uint32_t)[(CFUID *)obj unsignedLongLongValue]);
    if ([obj isKindOfClass:[NSNumber class]]) {
        NSNumber *n = (NSNumber *)obj;
        /* @YES/@NO ARE the CF boolean singletons (NSNumber_BOOL_const.h), and
         * Apple's writer emits them as booleans (0x09/0x08), not integers.
         * objCType is "c" like __NSCFBoolean, so compare identity. */
        if (n == (NSNumber *)kCFBooleanTrue || n == (NSNumber *)kCFBooleanFalse)
            return CFRetain((CFTypeRef)n);
        const char *type = [n objCType];
        if (type != NULL && strcmp(type, @encode(BOOL)) == 0)
            return CFRetain([n boolValue] ? kCFBooleanTrue : kCFBooleanFalse);
        /* Apple's NSKeyedArchiver writes $version and other small integers as
         * CFNumber integers, not doubles; preserve the ObjC type so the
         * binary plist marker matches the host (Z3-keyed arch_head). */
        if (type != NULL && strcmp(type, @encode(double)) != 0 &&
            strcmp(type, @encode(float)) != 0) {
            if (strcmp(type, @encode(unsigned long long)) == 0 ||
                strcmp(type, @encode(unsigned long)) == 0) {
                unsigned long long value = [n unsignedLongLongValue];
                if (value > 9223372036854775807ULL) {
                    EdenCFInt128 v128;
                    v128.high = 0; v128.low = (uint64_t)value;
                    return CFNumberCreate(kCFAllocatorDefault,
                        (CFNumberType)EdenCFNumberSInt128Type, &v128);
                }
                long long svalue = (long long)value;
                return CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &svalue);
            }
            long long value = [n longLongValue];
            return CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &value);
        }
        double d = [n doubleValue];
        return CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &d);
    }
    if ([obj isKindOfClass:[NSData class]]) {
        NSData *d = (NSData *)obj;
        return CFDataCreate(kCFAllocatorDefault, (const UInt8 *)[d bytes], (CFIndex)[d length]);
    }
    if ([obj isKindOfClass:[NSDate class]]) {
        return CFDateCreate(kCFAllocatorDefault,
            (CFAbsoluteTime)[(NSDate *)obj timeIntervalSinceReferenceDate]);
    }
    if ([obj isKindOfClass:[NSNull class]]) {
        return CFRetain(kCFNull);
    }
    return NULL;
}

static BOOL W5ValidPlistValue(id v);
static BOOL W5ValidOpenStepValue(id v);

@implementation NSPropertyListSerialization

+(BOOL)propertyList:propertyList isValidForFormat:(NSPropertyListFormat)format {
   /* Host probe (F163 hostfacts): OpenStep accepts only string, data, array,
      dictionary; XML and binary also accept number and date, never null. */
   if (format == NSPropertyListOpenStepFormat)
      return W5ValidOpenStepValue(propertyList);
   /* Host-pinned (F168 survey validBadFmt): every other format value,
      including unknown ones, validates with the XML/binary rules. */
   return W5ValidPlistValue(propertyList);
}

+(NSData *)dataFromPropertyList:plist format:(NSPropertyListFormat)format errorDescription:(NSString **)errorDescriptionp {
   switch(format){
   
    case NSPropertyListOpenStepFormat:
		return [NSPropertyListWriter_vintage dataWithPropertyList:plist];

    case NSPropertyListXMLFormat_v1_0:
    case NSPropertyListBinaryFormat_v1_0: {
     CFTypeRef cf = W5FoundationToCF(plist);
     if (cf == NULL) {
      if (errorDescriptionp != NULL)
       *errorDescriptionp = @"Property list invalid for format";
      return nil;
     }
     CFPropertyListFormat cfFormat = (format == NSPropertyListXMLFormat_v1_0)
         ? kCFPropertyListXMLFormat_v1_0
         : kCFPropertyListBinaryFormat_v1_0;
     CFErrorRef cfError = NULL;
     CFDataRef data = CFPropertyListCreateData(kCFAllocatorDefault, cf,
         cfFormat, 0, &cfError);
     CFRelease(cf);
     if (data == NULL) {
      if (errorDescriptionp != NULL)
       *errorDescriptionp = @"Property list could not be serialized";
      if (cfError != NULL)
       CFRelease(cfError);
      return nil;
     }
     NSData *result = [NSData dataWithBytes:CFDataGetBytePtr(data)
                                     length:CFDataGetLength(data)];
     CFRelease(data);
     return result;
    }
   }
   return nil;
}

+propertyListFromData:(NSData *)data mutabilityOption:(NSPropertyListMutabilityOptions)mutability format:(NSPropertyListFormat *)format errorDescription:(NSString **)errorDescriptionp {
   if (data == nil) return nil;

   CFDataRef cfData = CFDataCreate(kCFAllocatorDefault,
       (const UInt8 *)[data bytes], (CFIndex)[data length]);
   if (cfData == NULL) return nil;

   CFOptionFlags options = kCFPropertyListImmutable;
   if (mutability & NSPropertyListMutableContainers)
       options = kCFPropertyListMutableContainers;
   if (mutability & NSPropertyListMutableContainersAndLeaves)
       options = kCFPropertyListMutableContainersAndLeaves;

   CFPropertyListFormat cfFormat = kCFPropertyListBinaryFormat_v1_0;
   CFErrorRef error = NULL;
   CFPropertyListRef plist = CFPropertyListCreateWithData(
       kCFAllocatorDefault, cfData, options, &cfFormat, &error);
   CFRelease(cfData);

   id result = nil;
   if (plist != NULL) {
       /* Host probe: XML/OpenStep parses yield mutable containers even with
          the immutable option; binary respects it. */
       BOOL mutableContainers = (mutability & (NSPropertyListMutableContainers|NSPropertyListMutableContainersAndLeaves)) != 0
           || cfFormat != kCFPropertyListBinaryFormat_v1_0;
       BOOL mutableLeaves = (mutability & NSPropertyListMutableContainersAndLeaves) != 0;
        result = W5CFToFoundation(plist, mutableContainers, mutableLeaves);
       CFRelease(plist);
       if (result != nil) {
           if (format) {
               switch (cfFormat) {
                   case kCFPropertyListOpenStepFormat:
                       *format = NSPropertyListOpenStepFormat; break;
                   case kCFPropertyListXMLFormat_v1_0:
                       *format = NSPropertyListXMLFormat_v1_0; break;
                   case kCFPropertyListBinaryFormat_v1_0:
                       *format = NSPropertyListBinaryFormat_v1_0; break;
               }
           }
           return result;
       }
   }

   /* Do not ask CFError for a formatted description here: on a malformed or
    * zero-length plist that path can recurse back into plist loading via CF
    * preferences and stall early boot.  Apple's callers treat the description
    * as diagnostic-only; a fixed string is sufficient and never blocks. */
   if (errorDescriptionp != NULL)
       *errorDescriptionp = @"The data is not a valid property list";
   if (error != NULL) CFRelease(error);
   return nil;
}

static BOOL W5ValidPlistValue(id v) {
    if ([v isKindOfClass:[NSString class]] || [v isKindOfClass:[NSNumber class]] ||
        [v isKindOfClass:[NSData class]] || [v isKindOfClass:[NSDate class]]) return YES;
    if ([v isKindOfClass:[NSArray class]]) {
        for (id e in (NSArray *)v) if (!W5ValidPlistValue(e)) return NO;
        return YES;
    }
    if ([v isKindOfClass:[NSDictionary class]]) {
        for (id k in (NSDictionary *)v) {
            if (![k isKindOfClass:[NSString class]]) return NO;
            if (!W5ValidPlistValue([(NSDictionary *)v objectForKey:k])) return NO;
        }
        return YES;
    }
    return NO;
}

static BOOL W5ValidOpenStepValue(id v) {
    if ([v isKindOfClass:[NSString class]] || [v isKindOfClass:[NSData class]]) return YES;
    if ([v isKindOfClass:[NSArray class]]) {
        for (id e in (NSArray *)v) if (!W5ValidOpenStepValue(e)) return NO;
        return YES;
    }
    if ([v isKindOfClass:[NSDictionary class]]) {
        for (id k in (NSDictionary *)v) {
            if (![k isKindOfClass:[NSString class]]) return NO;
            if (!W5ValidOpenStepValue([(NSDictionary *)v objectForKey:k])) return NO;
        }
        return YES;
    }
    return NO;
}

+(NSData *)dataWithPropertyList:(id)plist format:(NSPropertyListFormat)format options:(NSUInteger)options error:(NSError **)error {
   /* Host: only XML and binary are writable; OpenStep returns nil. */
   if(format==NSPropertyListOpenStepFormat)
    return nil;
   if (!W5ValidPlistValue(plist)) {
       if (error != NULL)
           *error = [NSError errorWithDomain:NSCocoaErrorDomain code:3851
               userInfo:[NSDictionary dictionaryWithObject:@"The data couldn\u2019t be written because of an error in the destination for the data." forKey:NSLocalizedDescriptionKey]];
       return nil;
   }
   NSString *description=nil;
   NSData *result=[self dataFromPropertyList:plist format:format errorDescription:&description];

   if(result==nil && error!=NULL)
    *error=[NSError errorWithDomain:NSCocoaErrorDomain code:3840 userInfo:nil];

   return result;
}

+(id)propertyListWithData:(NSData *)data options:(NSUInteger)options format:(NSPropertyListFormat *)format error:(NSError **)error {
   NSString *description=nil;
   id result=[self propertyListFromData:data mutabilityOption:options format:format errorDescription:&description];

   if(result==nil && error!=NULL)
    *error=[NSError errorWithDomain:NSCocoaErrorDomain code:3840
        userInfo:[NSDictionary dictionaryWithObject:@"The data couldn\u2019t be read because it isn\u2019t in the correct format." forKey:NSLocalizedDescriptionKey]];

   return result;
}

@end
