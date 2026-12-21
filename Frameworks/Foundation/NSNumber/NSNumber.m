/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#include <string.h>

#import <Foundation/NSValue.h>
#import <Foundation/NSDecimal.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSRaise.h>
#import <CoreFoundation/ForFoundationOnly.h>

#import <Foundation/NSAutoreleasePool-private.h>

#import "NSNumber_char.h"
#import "NSNumber_double.h"
#import "NSNumber_float.h"
#import "NSNumber_int.h"
#import "NSNumber_longLong.h"
#import "NSNumber_long.h"
#import "NSNumber_short.h"
#import "NSNumber_unsignedChar.h"
#import "NSNumber_unsignedInt.h"
#import "NSNumber_unsignedLongLong.h"
#import "NSNumber_unsignedLong.h"
#import "NSNumber_unsignedShort.h"
#import "NSNumber_BOOL.h"
#import "NSNumber_placeholder.h"


@implementation NSNumber

+allocWithZone:(NSZone *)zone {
   if(self==objc_lookUpClass("NSNumber"))
      return [NSNumber_placeholder _sharedInstance];

   return NSAllocateObject(self,0,zone);
}

-initWithBool:(BOOL)value {
   NSInvalidAbstractInvocation();
   return nil;
}

-initWithChar:(char)value {
   NSInvalidAbstractInvocation();
   return nil;
}

-initWithShort:(short)value {
   NSInvalidAbstractInvocation();
   return nil;
}

-initWithInt:(int)value {
   NSInvalidAbstractInvocation();
   return nil;
}

-initWithLong:(long)value {
   NSInvalidAbstractInvocation();
   return nil;
}

-initWithLongLong:(long long)value {
   NSInvalidAbstractInvocation();
   return nil;
}

-initWithFloat:(float)value {
   NSInvalidAbstractInvocation();
   return nil;
}

-initWithDouble:(double)value {
   NSInvalidAbstractInvocation();
   return nil;
}

-initWithInteger:(NSInteger)value {
   NSInvalidAbstractInvocation();
   return nil;
}

-initWithUnsignedChar:(unsigned char)value {
   NSInvalidAbstractInvocation();
   return nil;
}

-initWithUnsignedShort:(unsigned short)value {
   NSInvalidAbstractInvocation();
   return nil;
}

-initWithUnsignedInt:(unsigned int)value {
   NSInvalidAbstractInvocation();
   return nil;
}

-initWithUnsignedLong:(unsigned long)value {
   NSInvalidAbstractInvocation();
   return nil;
}

-initWithUnsignedLongLong:(unsigned long long)value {
   NSInvalidAbstractInvocation();
   return nil;
}

-initWithUnsignedInteger:(NSUInteger)value {
   NSInvalidAbstractInvocation();
   return nil;
}

-copyWithZone:(NSZone *)zone {
   return [self retain];
}

+(void)invalidType:(const char *)type {
   [NSException raise:@"NSNumberCannotInitWithCoderException"
               format:@"NSNumber cannot initWithCoder: type=%s",type];
}

-(Class)classForCoder {
   return objc_lookUpClass("NSNumber");
}

+ (BOOL)supportsSecureCoding {
   return YES;
}

-initWithCoder:(NSCoder *)coder {
   char *type;

   [self dealloc];

   [coder decodeValueOfObjCType:@encode(char *) at:&type];
   if(strlen(type)!=1)
    [NSNumber invalidType:type];

   switch(*type){

    case 'c':{
      char value;

      [coder decodeValueOfObjCType:type at:&value];
      return NSNumber_charNew(NULL,value);
     }
     break;

    case 'C':{
      unsigned char value;

      [coder decodeValueOfObjCType:type at:&value];
      return NSNumber_unsignedCharNew(NULL,value);
     }
     break;

    case 's':{
      short value;

      [coder decodeValueOfObjCType:type at:&value];
      return NSNumber_shortNew (NULL,value);
     }
     break;

    case 'S':{
      unsigned short value;

      [coder decodeValueOfObjCType:type at:&value];
      return NSNumber_unsignedShortNew(NULL,value);
     }
     break;

    case 'i':{
      int value;

      [coder decodeValueOfObjCType:type at:&value];
      return NSNumber_intNew(NULL,value);
     }
     break;

    case 'I':{
      unsigned int value;

      [coder decodeValueOfObjCType:type at:&value];
      return NSNumber_unsignedIntNew(NULL,value);
     }
     break;

    case 'l':{
      long value;

      [coder decodeValueOfObjCType:type at:&value];
      return NSNumber_longNew(NULL,value);
     }
     break;

    case 'L':{
      unsigned long value;

      [coder decodeValueOfObjCType:type at:&value];
      return NSNumber_unsignedLongNew(NULL,value);
     }
     break;

    case 'q':{
      long long value;

      [coder decodeValueOfObjCType:type at:&value];
      return NSNumber_longLongNew(NULL,value);
     }
     break;

    case 'Q':{
      unsigned long long value;

      [coder decodeValueOfObjCType:type at:&value];
      return NSNumber_unsignedLongLongNew(NULL,value);
     }
     break;

    case 'f':{
      float value;

      [coder decodeValueOfObjCType:type at:&value];
      return NSNumber_floatNew(NULL,value);
     }
     break;

    case 'd':{
      double value;

      [coder decodeValueOfObjCType:type at:&value];
      return NSNumber_doubleNew(NULL,value);
     }
     break;

    default:
     [NSNumber invalidType:type];
     break;
   }

   return nil;
}

-(void)encodeWithCoder:(NSCoder *)coder {
   const char *type=[self objCType];

   [coder encodeValueOfObjCType:@encode(char *) at:&type];

   switch(*type){

    case 'c':{
      char value=[self charValue];;

      [coder encodeValueOfObjCType:type at:&value];
     }
     break;

    case 'C':{
      unsigned char value=[self unsignedCharValue];

      [coder encodeValueOfObjCType:type at:&value];
     }
     break;

    case 's':{
      short value=[self shortValue];

      [coder encodeValueOfObjCType:type at:&value];
     }
     break;

    case 'S':{
      unsigned short value=[self unsignedShortValue];

      [coder encodeValueOfObjCType:type at:&value];
     }
     break;

    case 'i':{
      int value=[self intValue];

      [coder encodeValueOfObjCType:type at:&value];
     }
     break;

    case 'I':{
      unsigned int value=[self unsignedIntValue];

      [coder encodeValueOfObjCType:type at:&value];
     }
     break;

    case 'l':{
      long value=[self longValue];

      [coder encodeValueOfObjCType:type at:&value];
     }
     break;

    case 'L':{
      unsigned long value=[self unsignedLongValue];

      [coder encodeValueOfObjCType:type at:&value];
     }
     break;

    case 'q':{
      long long value=[self longLongValue];

      [coder encodeValueOfObjCType:type at:&value];
     }
     break;

    case 'Q':{
      unsigned long long value=[self unsignedLongLongValue];

      [coder encodeValueOfObjCType:type at:&value];
     }
     break;

    case 'f':{
      float value=[self floatValue];

      [coder encodeValueOfObjCType:type at:&value];
     }
     break;

    case 'd':{
      double value=[self doubleValue];

      [coder encodeValueOfObjCType:type at:&value];
     }
     break;
   }
}


+(NSNumber *)numberWithBool:(BOOL)value {
   return NSNumber_BOOLNew(NULL,value);
}

+(NSNumber *)numberWithChar:(char)value {
   return [[[self allocWithZone:NULL] initWithChar:value] autorelease];
}

+(NSNumber *)numberWithShort:(short)value {
   return [[[self allocWithZone:NULL] initWithShort:value] autorelease];
}

+(NSNumber *)numberWithInt:(int)value {
   return [[[self allocWithZone:NULL] initWithInt:value] autorelease];
}

+(NSNumber *)numberWithLong:(long)value {
   return [[[self allocWithZone:NULL] initWithLong:value] autorelease];
}

+(NSNumber *)numberWithLongLong:(long long)value {
   return [[[self allocWithZone:NULL] initWithLongLong:value] autorelease];
}

+(NSNumber *)numberWithFloat:(float)value {
   return [[[self allocWithZone:NULL] initWithFloat:value] autorelease];
}

+(NSNumber *)numberWithDouble:(double)value {
   return [[[self allocWithZone:NULL] initWithDouble:value] autorelease];
}

+(NSNumber *)numberWithInteger:(NSInteger)value {
#if defined(__LP64__)
   return [self numberWithLong:value];
#else
   return [self numberWithInt:value];
#endif
}

+(NSNumber *)numberWithUnsignedChar:(unsigned char)value {
   return [[[self allocWithZone:NULL] initWithUnsignedChar:value] autorelease];
}

+(NSNumber *)numberWithUnsignedShort:(unsigned short)value {
   return [[[self allocWithZone:NULL] initWithUnsignedShort:value] autorelease];
}

+(NSNumber *)numberWithUnsignedInt:(unsigned int)value {
   return [[[self allocWithZone:NULL] initWithUnsignedInt:value] autorelease];
}

+(NSNumber *)numberWithUnsignedLong:(unsigned long)value {
   if (value <= 9223372036854775807UL)
      return [self numberWithLongLong:(long long)value];
   return [self numberWithUnsignedLongLong:(unsigned long long)value];
}

+(NSNumber *)numberWithUnsignedLongLong:(unsigned long long)value {
   return [[[self allocWithZone:NULL] initWithUnsignedLongLong:value] autorelease];
}

+(NSNumber *)numberWithUnsignedInteger:(NSUInteger)value {
#if defined(__LP64__)
   return [self numberWithUnsignedLong:value];
#else
   return [self numberWithUnsignedInt:value];
#endif
}


static BOOL NSNumberIsFloatObjCType(const char *t) {
   return (t && (t[0] == 'f' || t[0] == 'd'));
}

static BOOL NSNumberIsUnsigned64ObjCType(const char *t) {
   return (t && (t[0] == 'Q' || (t[0] == 'L' && sizeof(unsigned long) == 8)));
}

static NSComparisonResult NSNumberCompareSignedDouble(int64_t s, double d) {
   if (isnan(d)) return NSOrderedDescending;
   if (d < -9223372036854775808.0) return NSOrderedDescending;
   if (d >= 9223372036854775808.0) return NSOrderedAscending;
   int64_t di = (int64_t)d;
   if (s < di) return NSOrderedAscending;
   if (s > di) return NSOrderedDescending;
   double frac = d - (double)di;
   if (frac > 0.0) return NSOrderedAscending;
   if (frac < 0.0) return NSOrderedDescending;
   return NSOrderedSame;
}

static NSComparisonResult NSNumberCompareUnsignedDouble(uint64_t u, double d) {
   if (isnan(d)) return NSOrderedDescending;
   if (d < 0.0) return NSOrderedDescending;
   if (d >= 18446744073709551616.0) return NSOrderedAscending;
   uint64_t du = (uint64_t)d;
   if (u < du) return NSOrderedAscending;
   if (u > du) return NSOrderedDescending;
   double frac = d - (double)du;
   if (frac > 0.0) return NSOrderedAscending;
   return NSOrderedSame;
}

-(NSComparisonResult)compare:(NSNumber *)other {
   if (self == other)
      return NSOrderedSame;
   if (other == nil)
      return NSOrderedDescending;

   const char *t1 = [self objCType];
   const char *t2 = [other objCType];
   BOOL f1 = NSNumberIsFloatObjCType(t1);
   BOOL f2 = NSNumberIsFloatObjCType(t2);
   BOOL u1 = NSNumberIsUnsigned64ObjCType(t1);
   BOOL u2 = NSNumberIsUnsigned64ObjCType(t2);

   if (f1 && f2) {
      double d1 = [self doubleValue];
      double d2 = [other doubleValue];
      if (isnan(d1) && isnan(d2)) return NSOrderedSame;
      if (isnan(d1)) return NSOrderedAscending;
      if (isnan(d2)) return NSOrderedDescending;
      if (d1 < d2) return NSOrderedAscending;
      if (d1 > d2) return NSOrderedDescending;
      return NSOrderedSame;
   }
   if (f1) {
      double d1 = [self doubleValue];
      if (isnan(d1)) return NSOrderedAscending;
      NSComparisonResult r = u2 ? NSNumberCompareUnsignedDouble([other unsignedLongLongValue], d1)
                                : NSNumberCompareSignedDouble([other longLongValue], d1);
      return -r;
   }
   if (f2) {
      double d2 = [other doubleValue];
      if (isnan(d2)) return NSOrderedDescending;
      return u1 ? NSNumberCompareUnsignedDouble([self unsignedLongLongValue], d2)
                : NSNumberCompareSignedDouble([self longLongValue], d2);
   }
   if (u1 && u2) {
      uint64_t a = [self unsignedLongLongValue];
      uint64_t b = [other unsignedLongLongValue];
      return (a < b) ? NSOrderedAscending : (a > b) ? NSOrderedDescending : NSOrderedSame;
   }
   if (u1) {
      uint64_t a = [self unsignedLongLongValue];
      int64_t b = [other longLongValue];
      if (b < 0) return NSOrderedDescending;
      uint64_t ub = (uint64_t)b;
      return (a < ub) ? NSOrderedAscending : (a > ub) ? NSOrderedDescending : NSOrderedSame;
   }
   if (u2) {
      int64_t a = [self longLongValue];
      uint64_t b = [other unsignedLongLongValue];
      if (a < 0) return NSOrderedAscending;
      uint64_t ua = (uint64_t)a;
      return (ua < b) ? NSOrderedAscending : (ua > b) ? NSOrderedDescending : NSOrderedSame;
   }
   int64_t a = [self longLongValue];
   int64_t b = [other longLongValue];
   return (a < b) ? NSOrderedAscending : (a > b) ? NSOrderedDescending : NSOrderedSame;
}

-(BOOL)isEqual:other {
   if(other==nil)
    return NO;

   if(![other isKindOfClass:objc_lookUpClass("NSNumber")])
    return NO;

   return [self isEqualToNumber:other];
}

-(BOOL)isEqualToNumber:(NSNumber *)other {
   if(other==nil)
    return NO;
   const char *t1 = [self objCType];
   const char *t2 = [other objCType];
   if (NSNumberIsFloatObjCType(t1) && isnan([self doubleValue]))
      return NO;
   if (NSNumberIsFloatObjCType(t2) && isnan([other doubleValue]))
      return NO;
   if(self==other)
    return YES;

   return ([self compare:other]==NSOrderedSame)?YES:NO;
}


-(NSUInteger)hash {
   /* Apple's NSNumber is CF-backed, so -hash agrees with CFHash: probes pin
    * [@(1) hash] == CFHash(kCFBooleanTrue) (both HASHFACTOR). */
   return (NSUInteger)_CFHashDouble([self doubleValue]);
}

/* CF toll-free interop: CFNumberGetType/CFNumberGetValue dispatch these to
 * ObjC numbers (Apple's __NSCFNumber implements them). */
-(CFNumberType)_cfNumberType {
   const char *type = [self objCType];
   switch (type ? type[0] : 'q') {
    case 'c': case 'C': case 'B': return kCFNumberCharType;
    case 's': case 'S': return kCFNumberShortType;
    case 'i': case 'I': return kCFNumberIntType;
    case 'l': case 'L': return kCFNumberLongType;
    case 'q': case 'Q': return kCFNumberLongLongType;
    case 'f': return kCFNumberFloatType;
    case 'd': return kCFNumberDoubleType;
   }
   return kCFNumberLongLongType;
}

-(Boolean)_getValue:(void *)value forType:(CFNumberType)type {
   if (value == NULL) return false;
   const char *objcT = [self objCType];
   BOOL isU64 = NSNumberIsUnsigned64ObjCType(objcT);
   switch (type) {
    case kCFNumberSInt8Type:
    case kCFNumberCharType: {
       int8_t v = (int8_t)[self longLongValue];
       memcpy(value, &v, sizeof(v));
       return true;
    }
    case kCFNumberSInt16Type:
    case kCFNumberShortType: {
       int16_t v = (int16_t)[self longLongValue];
       memcpy(value, &v, sizeof(v));
       return true;
    }
    case kCFNumberSInt32Type:
    case kCFNumberIntType: {
       int32_t v = (int32_t)[self longLongValue];
       memcpy(value, &v, sizeof(v));
       return true;
    }
    case kCFNumberSInt64Type:
    case kCFNumberLongType:
    case kCFNumberLongLongType:
    case kCFNumberCFIndexType:
    case kCFNumberNSIntegerType: {
       if (isU64) {
          uint64_t u = [self unsignedLongLongValue];
          memcpy(value, &u, sizeof(u));
          return true;
       }
       int64_t v = (int64_t)[self longLongValue];
       memcpy(value, &v, sizeof(v));
       return true;
    }
    case kCFNumberFloat32Type:
    case kCFNumberFloatType: {
       float v = (float)[self doubleValue];
       memcpy(value, &v, sizeof(v));
       return true;
    }
    case kCFNumberFloat64Type:
    case kCFNumberDoubleType:
    case kCFNumberCGFloatType: {
       double v = [self doubleValue];
       memcpy(value, &v, sizeof(v));
       return true;
    }
    default: return false;
   }
}

-(BOOL)boolValue {
   NSInvalidAbstractInvocation();
   return 0;
}

-(char)charValue {
   NSInvalidAbstractInvocation();
   return 0;
}

-(short)shortValue {
   NSInvalidAbstractInvocation();
   return 0;
}

-(int)intValue {
   NSInvalidAbstractInvocation();
   return 0;
}

-(long)longValue {
   NSInvalidAbstractInvocation();
   return 0;
}

-(long long)longLongValue {
   NSInvalidAbstractInvocation();
   return 0;
}

-(float)floatValue {
   NSInvalidAbstractInvocation();
   return 0;
}

-(double)doubleValue {
   NSInvalidAbstractInvocation();
   return 0;
}

-(NSDecimal)decimalValue {
   /* Parse our own decimal text into Apple's NSDecimal (base-65536
      mantissa, base-10 exponent).  The base implementation serves every
      concrete NSNumber subclass. */
   NSDecimal result;
   memset(&result, 0, sizeof(result));
   const char *s = [[self stringValue] UTF8String];
   BOOL negative = NO;
   if (s != NULL && (*s == '-' || *s == '+')) { negative = (*s == '-'); s++; }
   unsigned __int128 mantissa = 0;
   int exponent = 0;
   BOOL fractional = NO;
   for (; s != NULL && *s != 0; s++) {
       if (*s == '.') { fractional = YES; continue; }
       if (*s < '0' || *s > '9') continue;
       mantissa = mantissa * 10 + (unsigned)(*s - '0');
       if (fractional) exponent--;
   }
   result._exponent = exponent;
   result._isNegative = negative ? 1 : 0;
   result._isCompact = 1;
   unsigned length = 0;
   int i;
   for (i = 0; i < 8; i++) {
       result._mantissa[i] = (unsigned short)(mantissa & 0xffff);
       mantissa >>= 16;
       if (result._mantissa[i] != 0) length = (unsigned)(i + 1);
   }
   result._length = length != 0 ? length : 1;
   return result;
}

-(NSInteger)integerValue {
   NSInvalidAbstractInvocation();
   return 0;
}

-(unsigned char)unsignedCharValue {
   NSInvalidAbstractInvocation();
   return 0;
}

-(unsigned short)unsignedShortValue {
   NSInvalidAbstractInvocation();
   return 0;
}

-(unsigned int)unsignedIntValue {
   NSInvalidAbstractInvocation();
   return 0;
}

-(unsigned long)unsignedLongValue {
   NSInvalidAbstractInvocation();
   return 0;
}

-(unsigned long long)unsignedLongLongValue {
   NSInvalidAbstractInvocation();
   return 0;
}

-(NSUInteger)unsignedIntegerValue {
   NSInvalidAbstractInvocation();
   return 0;
}

-(NSString *)stringValue {
   return [self description];
}

-(NSString *)descriptionWithLocale:(NSDictionary *)locale {
   NSInvalidAbstractInvocation();
   return [NSString stringWithFormat:@"<%@ %p>",object_getClass(self),self];
}

-(NSString *)description {
   return [self descriptionWithLocale:nil];
}

@end

#import <Foundation/NSCFTypeID.h>

@implementation NSNumber (CFTypeID)

- (unsigned) _cfTypeID
{
   return kNSCFTypeNumber;
}

@end
