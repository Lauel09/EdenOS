/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

// Original - Christopher Lloyd <cjwl@objc.net>
#import <Foundation/NSException.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSString.h>
#import <Foundation/NSStringFormatter.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSThread-Private.h>
#import <Foundation/NSObjCRuntime.h>
#import <Foundation/NSDebug.h>
#import <Foundation/NSRaiseException.h>
#include <objc/objc.h>
#include <objc/runtime.h>
#include <objc/objc-exception.h>
#include <stdio.h>
#include <stdlib.h>

NSString * const NSGenericException=@"NSGenericException";
NSString * const NSRangeException=@"NSRangeException";

NSString * const NSMallocException=@"NSMallocException";

NSString * const NSParseErrorException=@"NSParseErrorException";
NSString * const NSInconsistentArchiveException=@"NSInconsistentArchiveException";


static NSUncaughtExceptionHandler *uncaughtExceptionHandler = NULL;

NSUncaughtExceptionHandler *NSGetUncaughtExceptionHandler(void) {
    return uncaughtExceptionHandler;
}

void NSSetUncaughtExceptionHandler(NSUncaughtExceptionHandler *proc) {
    uncaughtExceptionHandler = proc;
}

/*
 * With objc4 + libunwind, Foundation does NOT maintain its own
 * exception frame stack. The unwinder and the ObjC personality
 * function discover handlers automatically.
 */

NSExceptionFrame *NSThreadCurrentHandler(void) {
    return NULL;
}

void NSThreadSetCurrentHandler(NSExceptionFrame *handler) {
    (void)handler;
}

NSUncaughtExceptionHandler *NSThreadUncaughtExceptionHandler(void) {
    return NSGetUncaughtExceptionHandler();
}

void NSThreadSetUncaughtExceptionHandler(NSUncaughtExceptionHandler *function) {
    NSSetUncaughtExceptionHandler(function);
}

void __NSPushExceptionFrame(NSExceptionFrame *frame) {
    (void)frame;
}

void __NSPopExceptionFrame(NSExceptionFrame *frame) {
    (void)frame;
}

static void _NSFoundationUncaughtExceptionHandler(id exception) {
    NSUncaughtExceptionHandler *proc = NSGetUncaughtExceptionHandler();
    if (proc) {
        proc(exception);
    }
    if ([exception isKindOfClass:[NSException class]]) {
        NSString *name = [(NSException *)exception name];
        NSString *reason = [(NSException *)exception reason];
        fprintf(stderr, "*** Terminating app due to uncaught exception '%s', reason: '%s'\n",
                name ? [name UTF8String] : "(null)",
                reason ? [reason UTF8String] : "(null)");
    } else {
        fprintf(stderr, "*** Terminating app due to uncaught exception of type %s (%p)\n",
                object_getClassName(exception), exception);
    }
    fflush(stderr);
    abort();
}

static void defaultHandler(id exception) {
    _NSFoundationUncaughtExceptionHandler(exception);
}

id _NSRaiseException(id exception) {
    // doesn't return if a handler exists
    objc_exception_throw(exception);

    // fallback if throw ever returns
    _NSFoundationUncaughtExceptionHandler(exception);
    __builtin_trap();
    return nil;
}


@implementation NSException

+(void)load {
    objc_setUncaughtExceptionHandler(_NSFoundationUncaughtExceptionHandler);
}

+(void)raise:(NSString *)name format:(NSString *)format,... {
   va_list  arguments;

   va_start(arguments,format);

   return [self raise:name format:format arguments:arguments];
}

+(void)raise:(NSString *)name format:(NSString *)format arguments:(va_list)arguments {
   [[self exceptionWithName:name
     reason:NSStringWithFormatArguments(format,arguments) userInfo:nil] raise];
}

-initWithName:(NSString *)name reason:(NSString *)reason
  userInfo:(NSDictionary *)userInfo {
   _name=[name copy];
   _reason=[reason copy];
   _userInfo=[userInfo retain];
   _callStack=nil;
   return self;
}

-(void)dealloc {
   [_name release];
   [_reason release];
   [_userInfo release];
   [_callStack release];
   NSDeallocateObject(self);
   return;
   [super dealloc];
}

+(NSException *)exceptionWithName:(NSString *)name reason:(NSString *)reason
  userInfo:(NSDictionary *)userInfo {
   return [[[self allocWithZone:NULL] initWithName:name reason:reason userInfo:userInfo] autorelease];
}

-(NSString *)description {
   return _reason;
}

-copyWithZone:(NSZone *)zone {
   return [self retain];
}

-initWithCoder:(NSCoder *)coder {
   NSUnimplementedMethod();
   return self;
}

-(void)encodeWithCoder:(NSCoder *)coder {
   NSUnimplementedMethod();
}

-(void)raise {
   if(NSDebugEnabled){
    NSCLog("RAISE %s",[[self description] UTF8String]);
    return;
   }
   [_callStack release];
   _callStack=[[NSThread callStackReturnAddresses] retain];
   /* As on macOS, raising does not log: a caught exception is silent and an
    * uncaught one is reported by the uncaught-exception path.  (This used to
    * print every exception and then release the autoreleased
    * +callStackSymbols array it did not own.) */
   objc_exception_throw(self);
}

-(NSString *)name {
   return _name;
}

-(NSString *)reason {
   return _reason;
}

-(NSDictionary *)userInfo {
   return _userInfo;
}

-(NSArray *)callStackReturnAddresses {
   return _callStack;
}

-(NSArray *)callStackSymbols {
   /* Host: an exception that was never raised returns an empty array.
      Addresses are formatted as hex; the guest libSystem has no
      backtrace_symbols to symbolicate them. */
   if(_callStack==nil)
    return [NSArray array];
   NSUInteger i,count=[_callStack count];
   NSMutableArray *result=[NSMutableArray arrayWithCapacity:count];
   for(i=0;i<count;i++)
    [result addObject:[NSString stringWithFormat:@"0x%p", [[_callStack objectAtIndex:i] pointerValue]]];
   return result;
}

@end
