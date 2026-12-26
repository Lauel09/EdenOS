/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSProxy.h>
#import <Foundation/NSException.h>
#import <Foundation/NSInvocation.h>
#import <Foundation/NSMethodSignature.h>
#import <Foundation/NSString.h>
#import <Foundation/NSStringFormatter.h>
#import <Foundation/NSAutoreleasePool-private.h>
#import <Foundation/NSRaise.h>
#import <objc/message.h>
#include <stdlib.h>

static BOOL _NSProxyShouldLogCaughtUnrecognizedSelector(void) {
   const char *v = getenv("EDEN_LOG_UNRECOGNIZED_SELECTOR");
   return v != NULL && v[0] != '\0' && !(v[0] == '0' && v[1] == '\0');
}

@interface NSInvocation(private)
+(NSInvocation *)invocationWithMethodSignature:(NSMethodSignature *)signature arguments:(void *)arguments;
@end

@implementation NSProxy

+(void)load {
}


+(Class)class {
   return self;
}

+(BOOL)respondsToSelector:(SEL)selector {
   if (selector == NULL)
      return NO;
   return class_respondsToSelector(object_getClass(self), selector);
}

+(NSMethodSignature *)methodSignatureForSelector:(SEL)selector {
   if (selector == NULL)
      return nil;
   Method m = class_getClassMethod(self, selector);
   if (m == NULL)
      return nil;
   const char *types = method_getTypeEncoding(m);
   if (types == NULL)
      return nil;
   return [NSMethodSignature signatureWithObjCTypes:types];
}

+(void)doesNotRecognizeSelector:(SEL)selector {
   NSString *selName = selector ? NSStringFromSelector(selector) : @"(null selector)";
   NSString *msg = [NSString stringWithFormat:@"*** +[%@ %@]: unrecognized selector sent to class %p",
                    NSStringFromClass(self), selName, (void *)self];
   NSLog(@"%@", msg);
   [NSException raise:NSInvalidArgumentException format:@"%@", msg];
}

+allocWithZone:(NSZone *)zone {
   return NSAllocateObject(self,0,zone);
}

+alloc {
   return [self allocWithZone:NULL];
}

-(void)dealloc {
   NSDeallocateObject((id)self);
}

-(void)finalize {
   // do nothing?
}

-(NSMethodSignature *)methodSignatureForSelector:(SEL)selector {
   (void)selector;
   [NSException raise:NSInvalidArgumentException
               format:@"*** -[NSProxy methodSignatureForSelector:] called!"];
   return nil;
}

-(void)doesNotRecognizeSelector:(SEL)selector {
   NSString *selName = selector ? NSStringFromSelector(selector) : @"(null selector)";
   NSString *msg = [NSString stringWithFormat:@"*** -[NSProxy doesNotRecognizeSelector:%@] called!", selName];
   if (_NSProxyShouldLogCaughtUnrecognizedSelector())
      NSLog(@"%@", msg);
   [NSException raise:NSInvalidArgumentException format:@"%@", msg];
}


-(void)forwardInvocation:(NSInvocation *)invocation {
   (void)invocation;
   [NSException raise:NSInvalidArgumentException
               format:@"*** -[NSProxy forwardInvocation:] called!"];
}

-(id)forwardSelector:(SEL)selector arguments:(void *)arguments {
   NSMethodSignature *signature=[self methodSignatureForSelector:selector];

   if(signature==nil){
    [self doesNotRecognizeSelector:selector];
    return nil;
   }
   else {
    NSInvocation *invocation=[NSInvocation invocationWithMethodSignature:signature arguments:arguments];
   // char          result[[signature methodReturnLength]];
    id              result;

    [self forwardInvocation:invocation];
    [invocation getReturnValue:&result];

   // __builtin_return(result); Can we use __builtin_return like this? It still doesn't seem to work on float/doubles ?
    return result;
   }
}

-(NSUInteger)hash {
   return (NSUInteger)self>>4;
}

-(BOOL)isEqual:object {
   return (self==object);
}

-self {
   return self;
}


-(Class)class {
   return object_getClass(self);
}


-(Class)superclass {
   return class_getSuperclass(object_getClass(self));
}


-(NSZone *)zone {
   return NSZoneFromPointer(self);
}


- performSelector:(SEL)selector
{
#if defined(GCC_RUNTIME_3) || defined(APPLE_RUNTIME_4)
    IMP imp = class_getMethodImplementation(object_getClass(self), selector);
#else
    IMP imp = objc_msg_lookup(self, selector);
#endif
    return ((id (*)(id,SEL))imp)(self, selector);
}


- performSelector:(SEL)selector withObject:object1
{
#if defined(GCC_RUNTIME_3) || defined(APPLE_RUNTIME_4)
    IMP imp = class_getMethodImplementation(object_getClass(self), selector);
#else
    IMP imp = objc_msg_lookup(self, selector);
#endif
    return ((id (*)(id,SEL,id))imp)(self, selector, object1);
}


- performSelector:(SEL)selector withObject:object1 withObject:object2
{
#if defined(GCC_RUNTIME_3) || defined(APPLE_RUNTIME_4)
    IMP imp = class_getMethodImplementation(object_getClass(self), selector);
#else
    IMP imp = objc_msg_lookup(self, selector);
#endif
    return ((id (*)(id,SEL,id,id))imp)(self, selector, object1, object2);
}


-(BOOL)isProxy {
   return YES;
}


-(BOOL)isKindOfClass:(Class)class {
   NSMethodSignature *signature = [self methodSignatureForSelector:_cmd];
   if (signature == nil) {
      [self doesNotRecognizeSelector:_cmd];
      return NO;
   }
   NSInvocation *invocation = [NSInvocation invocationWithMethodSignature:signature];
   BOOL returnValue = NO;

   [invocation setTarget:self];
   [invocation setSelector:_cmd];
   [invocation setArgument:&class atIndex:2];
   [self forwardInvocation:invocation];
   [invocation getReturnValue:&returnValue];

   return returnValue;
}


-(BOOL)isMemberOfClass:(Class)class {
   NSMethodSignature *signature = [self methodSignatureForSelector:_cmd];
   if (signature == nil) {
      [self doesNotRecognizeSelector:_cmd];
      return NO;
   }
   NSInvocation *invocation = [NSInvocation invocationWithMethodSignature:signature];
   BOOL returnValue = NO;

   [invocation setTarget:self];
   [invocation setSelector:_cmd];
   [invocation setArgument:&class atIndex:2];
   [self forwardInvocation:invocation];
   [invocation getReturnValue:&returnValue];

   return returnValue;
}


-(BOOL)conformsToProtocol:(Protocol *)protocol {
   NSMethodSignature *signature = [self methodSignatureForSelector:_cmd];
   if (signature == nil) {
      [self doesNotRecognizeSelector:_cmd];
      return NO;
   }
   NSInvocation *invocation = [NSInvocation invocationWithMethodSignature:signature];
   BOOL returnValue = NO;

   [invocation setTarget:self];
   [invocation setSelector:_cmd];
   [invocation setArgument:&protocol atIndex:2];
   [self forwardInvocation:invocation];
   [invocation getReturnValue:&returnValue];

   return returnValue;
}

-(BOOL)respondsToSelector:(SEL)selector {
   NSMethodSignature *signature = [self methodSignatureForSelector:_cmd];
   if (signature == nil) {
      [self doesNotRecognizeSelector:_cmd];
      return NO;
   }
   NSInvocation *invocation = [NSInvocation invocationWithMethodSignature:signature];
   BOOL returnValue = NO;

   [invocation setTarget:self];
   [invocation setSelector:_cmd];
   [invocation setArgument:&selector atIndex:2];
   [self forwardInvocation:invocation];
   [invocation getReturnValue:&returnValue];

   return returnValue;
}

#ifdef APPLE_RUNTIME_4
extern id _objc_rootAutorelease(id obj);
extern id _objc_rootRetain(id obj);
extern void _objc_rootRelease(id obj);
extern uintptr_t _objc_rootRetainCount(id obj);
#endif

-autorelease {
#ifdef APPLE_RUNTIME_4
   return _objc_rootAutorelease(self);
#else
   return NSAutorelease(self);
#endif
}


-(oneway void)release {
#ifdef APPLE_RUNTIME_4
   _objc_rootRelease(self);
#else
   if(NSDecrementExtraRefCountWasZero(self))
    [self dealloc];
#endif
}


-retain {
#ifdef APPLE_RUNTIME_4
   return _objc_rootRetain(self);
#else
   NSIncrementExtraRefCount(self);
   return self;
#endif
}


-(NSUInteger)retainCount {
#ifdef APPLE_RUNTIME_4
   return _objc_rootRetainCount(self);
#else
   return NSExtraRefCount(self);
#endif
}


-(NSString *)description {
   return NSStringWithFormat(@"<%@: 0x%0x>",NSStringFromClass(object_getClass(self)),self);
}

-(NSString *)debugDescription {
    return [self description];
}

@end
