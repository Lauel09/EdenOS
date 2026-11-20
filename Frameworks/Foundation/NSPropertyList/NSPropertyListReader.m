/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

// Original - Christopher Lloyd <cjwl@objc.net>
#include <stdio.h>

#import <Foundation/NSPropertyListReader.h>
#import <Foundation/NSPropertyList.h>
#import <Foundation/NSData.h>
#import <Foundation/NSString.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSException.h>
#import <Foundation/NSArray.h>

@implementation NSPropertyListReader

+propertyListFromData:(NSData *)data {
   /* Apple's Foundation parses property lists through CFPropertyList; the
    * GNUstep readers (and their fprintf on parse failure) are ravyn-only and
    * produce a stderr line macOS never emits.  NSPropertyListSerialization is
    * now the CF-backed implementation, so use it here as well: binary, XML
    * and old-style inputs all get Apple's result, and malformed input simply
    * returns nil without writing to stderr.  Apple: CFPropertyList.c
    * CFPropertyListCreateWithData. */
   return [NSPropertyListSerialization propertyListFromData:data
                                          mutabilityOption:NSPropertyListImmutable
                                                    format:NULL
                                          errorDescription:NULL];
}

+propertyListFromString:(NSString *)string {
// FIX
   NSData *data=[string dataUsingEncoding:NSNEXTSTEPStringEncoding];

   return [self propertyListFromData:data];
}

+(NSObject *)propertyListWithContentsOfFile:(NSString *)path {
   NSData *data=[NSData dataWithContentsOfFile:path];

   return [self propertyListFromData:data];
}

+(NSDictionary *)dictionaryWithContentsOfFile:(NSString *)path {
   NSObject *result=[self propertyListWithContentsOfFile:path];

   if([result isKindOfClass:[NSDictionary class]])
    return (NSDictionary *)result;

   return nil;
}

+(NSArray *)arrayWithContentsOfFile:(NSString *)path {
   NSObject *result=[self propertyListWithContentsOfFile:path];

   if([result isKindOfClass:[NSArray class]])
    return (NSArray *)result;

   return nil;
}

@end
