/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#include <string.h>

#import <Foundation/NSValue.h>
#import <Foundation/NSData.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSException.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSAutoreleasePool-private.h>
#import <Foundation/NSObjCRuntime.h>

#import "NSValue_concrete.h"
#import "NSValue_placeholder.h"
#import "NSValue_nonRetainedObject.h"
#import "NSValue_pointer.h"
#import "../NSData/NSData_concrete.h"

@implementation NSValue

+allocWithZone:(NSZone *)zone {
   if(self==[NSValue class])
    return NSAllocateObject([NSValue_placeholder class],0,NULL);

   return NSAllocateObject(self,0,zone);
}

-initWithBytes:(const void *)value objCType:(const char *)type {
   NSInvalidAbstractInvocation();
   return nil;
}

+(NSValue *)valueWithBytes:(const void *)value objCType:(const char *)type {
   if(self==[NSValue class])
    return NSAutorelease(NSValue_concreteNew(NULL,value,type));

   return [[[self allocWithZone:NULL] initWithBytes:value objCType:type] autorelease];
}

+(NSValue *)value:(const void *)value withObjCType:(const char *)type {
   if(self==[NSValue class])
    return NSAutorelease(NSValue_concreteNew(NULL,value,type));

   return [[[self allocWithZone:NULL] initWithBytes:value objCType:type] autorelease];
}

+(NSValue *)valueWithNonretainedObject:object {
   return [[[NSValue_nonRetainedObject allocWithZone:NULL] initWithObject:object] autorelease];
}

+(NSValue *)valueWithPointer:(const void *)pointer {
   return [[[NSValue_pointer allocWithZone:NULL] initWithPointer:pointer] autorelease];
}

+(NSValue *)valueWithPoint:(NSPoint)point {
   return [NSValue value:&point withObjCType:@encode(NSPoint)];
}


+(NSValue *)valueWithSize:(NSSize)size {
   return [NSValue value:&size withObjCType:@encode(NSSize)];
}


+(NSValue *)valueWithRect:(NSRect)rect {
   return [NSValue value:&rect withObjCType:@encode(NSRect)];
}

+(NSValue *)valueWithRange:(NSRange)range {
   return [NSValue value:&range withObjCType:@encode(NSRange)];
}

-(BOOL)isEqual:other {
   if(![other isKindOfClass:[NSValue class]])
    return NO;

   return [self isEqualToValue:other];
}

-(BOOL)isEqualToValue:(NSValue *)other {
   const char *type=[self objCType];
   NSUInteger    size,alignment;
   void       *selfData,*otherData;

   if(self==other)
    return YES;

   if(strcmp(type,[other objCType])!=0)
    return NO;

   NSGetSizeAndAlignment(type,&size,&alignment);
   selfData=__builtin_alloca(size);
   otherData=__builtin_alloca(size);

   [self getValue:selfData];
   [other getValue:otherData];

   return NSBytesEqual(selfData,otherData,size);
}

-(NSUInteger)hash {
   const char *type=[self objCType];
   NSUInteger    size,alignment,i;
   unsigned char *data;
   NSUInteger    result=0;

   NSGetSizeAndAlignment(type,&size,&alignment);
   data=__builtin_alloca(size);
   [self getValue:data];
   for(i=0;i<size;i++)
    result=result*31+data[i];
   return result;
}

-(void)getValue:(void *)value {
   NSInvalidAbstractInvocation();
}

-(void)getValue:(void *)value size:(NSUInteger)size {
   const char *type = [self objCType];
   NSUInteger actualSize = 0, alignment = 0;
   NSGetSizeAndAlignment(type, &actualSize, &alignment);
   if (size < actualSize) {
      [NSException raise:NSInvalidArgumentException
                  format:@"-[NSValue getValue:size:]: buffer size %lu is smaller than value size %lu for type '%s'",
                         (unsigned long)size, (unsigned long)actualSize, type ? type : ""];
   }
   [self getValue:value];
}

-(const char *)objCType {
   NSInvalidAbstractInvocation();
   return NULL;
}

-copyWithZone:(NSZone *)zone {
   return [self retain];
}

-(Class)classForCoder {
   return objc_lookUpClass("NSValue");
}

+(BOOL)supportsSecureCoding {
   return YES;
}

@end

@interface NSValue (EdenSecureCoding) <NSSecureCoding>
@end

@implementation NSValue (EdenSecureCoding)

-initWithCoder:(NSCoder *)coder {
   if ([coder allowsKeyedCoding]) {
      NSString *typeStr = [coder decodeObjectOfClass:[NSString class] forKey:@"NS.type"];
      NSData *bytesData = [coder decodeObjectOfClass:[NSData class] forKey:@"NS.bytes"];
      if (typeStr == nil || bytesData == nil) {
         [self release];
         return nil;
      }
      const char *type = [typeStr UTF8String];
      NSUInteger expectedSize = 0, alignment = 0;
      NSGetSizeAndAlignment(type, &expectedSize, &alignment);
      if ([bytesData length] < expectedSize) {
         [self release];
         return nil;
      }
      return [self initWithBytes:[bytesData bytes] objCType:type];
   } else {
      char *type = NULL;
      [coder decodeValueOfObjCType:@encode(char *) at:&type];
      if (type == NULL) {
         [self release];
         return nil;
      }
      NSUInteger size = 0, alignment = 0;
      NSGetSizeAndAlignment(type, &size, &alignment);
      void *buf = malloc(size > 0 ? size : 1);
      [coder decodeValueOfObjCType:type at:buf];
      id result = [self initWithBytes:buf objCType:type];
      free(buf);
      return result;
   }
}

-(void)encodeWithCoder:(NSCoder *)coder {
   const char *type = [self objCType];
   NSUInteger size = 0, alignment = 0;
   NSGetSizeAndAlignment(type, &size, &alignment);
   void *buf = malloc(size > 0 ? size : 1);
   [self getValue:buf];
   if ([coder allowsKeyedCoding]) {
      [coder encodeObject:[NSString stringWithUTF8String:type] forKey:@"NS.type"];
      [coder encodeObject:[NSData dataWithBytes:buf length:size] forKey:@"NS.bytes"];
   } else {
      [coder encodeValueOfObjCType:@encode(char *) at:&type];
      [coder encodeValueOfObjCType:type at:buf];
   }
   free(buf);
}

-nonretainedObjectValue {
   const char *type=[self objCType];
   NSUInteger    size,alignment;
   id          value;

   NSGetSizeAndAlignment(type,&size,&alignment);
   if(size!=sizeof(id))
    return nil;

   [self getValue:&value];
   return value;
}

-(void *)pointerValue {
   const char *type=[self objCType];
   NSUInteger    size,alignment;
   void       *value;

   NSGetSizeAndAlignment(type,&size,&alignment);
   if(size!=sizeof(void *))
    return NULL;

   [self getValue:&value];
   return value;
}

-(NSPoint)pointValue {
   NSPoint point;
   [self getValue:&point];
   return point;
}

-(NSSize)sizeValue {
   NSSize size;
   [self getValue:&size];
   return size;
}

-(NSRange)rangeValue {
	NSRange range;
	[self getValue:&range];
	return range;
}

-(NSRect)rectValue {
   NSRect rect;
   [self getValue:&rect];
   return rect;
}

-(id)descriptionWithLocale:(id)locale
{
   return [self description];
}


-(id)description
{
   const char *type=[self objCType];

   /* Host format (F145 probe): geometry types print as Name: {values} with
      %g floats, NSRange with unsigned integers, every other type as the
      byte dump NSData prints. */
   if(strcmp(type,@encode(NSPoint))==0){
    NSPoint value=[self pointValue];

    return [NSString stringWithFormat:@"NSPoint: {%g, %g}",value.x,value.y];
   }
   if(strcmp(type,@encode(NSSize))==0){
    NSSize value=[self sizeValue];

    return [NSString stringWithFormat:@"NSSize: {%g, %g}",value.width,value.height];
   }
   if(strcmp(type,@encode(NSRect))==0){
    NSRect value=[self rectValue];

    return [NSString stringWithFormat:@"NSRect: {{%g, %g}, {%g, %g}}",
      value.origin.x,value.origin.y,value.size.width,value.size.height];
   }
   if(strcmp(type,@encode(NSRange))==0){
    NSRange value=[self rangeValue];

    return [NSString stringWithFormat:@"NSRange: {%lu, %lu}",
      (unsigned long)value.location,(unsigned long)value.length];
   }

   NSUInteger size,alignment;

   NSGetSizeAndAlignment(type,&size,&alignment);
   unsigned char *value=__builtin_alloca(size);
   [self getValue:value];

   return [[NSData dataWithBytes:value length:size] description];
}
@end
