/* Copyright (c) 2007 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import "NSExpression_constant.h"
#import <Foundation/NSArray.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSNull.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSPredicate.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSString.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSUUID.h>
#import <Foundation/NSValue.h>

/* Predicate-format rendering of a constant: strings are double-quoted with
   backslash escaping, arrays are brace-delimited with each element rendered
   the same way (host-pinned by F145-iso). */
static NSString *constantDescription(id value) {
   if (value == nil || [value isKindOfClass:[NSNull class]])
    return @"nil";

   if ([value isKindOfClass:[NSString class]]) {
    NSMutableString *result = [NSMutableString stringWithString:@"\""];
    NSUInteger i, length = [value length];

    for (i = 0; i < length; i++) {
     unichar c = [value characterAtIndex:i];
     if (c == '"' || c == '\\')
      [result appendString:@"\\"];
     [result appendFormat:@"%C", c];
    }
    [result appendString:@"\""];
    return result;
   }

   if ([value isKindOfClass:[NSDate class]])
    return [NSString stringWithFormat:@"CAST(%f, \"NSDate\")",
            [(NSDate *)value timeIntervalSinceReferenceDate]];

   if ([value isKindOfClass:[NSArray class]]) {
    NSMutableString *result = [NSMutableString stringWithString:@"{"];
    NSUInteger i, count = [value count];

    for (i = 0; i < count; i++) {
     if (i > 0)
      [result appendString:@", "];
     [result appendString:constantDescription([value objectAtIndex:i])];
    }
    [result appendString:@"}"];
    return result;
   }

   return [value description];
}

@implementation NSExpression_constant

+ (BOOL)supportsSecureCoding {
   return YES;
}

- initWithValue:value {
   [super initWithExpressionType:NSConstantValueExpressionType];
   _value = [value retain]; // not copy despite the object being "constant"
   return self;
}

- (id)initWithCoder:(NSCoder *)coder {
   self = [super initWithCoder:coder];
   if (self == nil)
      return nil;
   _type = NSConstantValueExpressionType;
   if ([coder allowsKeyedCoding]) {
      NSSet *allowed = [NSSet setWithObjects:
          [NSString class], [NSNumber class], [NSDate class], [NSData class],
          [NSNull class], [NSArray class], [NSDictionary class], [NSSet class],
          [NSURL class], [NSUUID class], [NSValue class],
          [NSExpression class], [NSPredicate class], nil];
      _value = [[coder decodeObjectOfClasses:allowed forKey:@"NSConstantValue"] retain];
   } else {
      _value = [[coder decodeObject] retain];
   }
   return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
   [super encodeWithCoder:coder];
   if ([coder allowsKeyedCoding]) {
      [coder encodeObject:_value forKey:@"NSConstantValue"];
   } else {
      [coder encodeObject:_value];
   }
}

- (void)dealloc {
   [_value release];
   [super dealloc];
}

-constantValue {
   return _value;
}

-expressionValueWithObject:object context:(NSMutableDictionary *)context {
   return _value;
}

-(NSString *)description {
   return constantDescription(_value);
}

@end
