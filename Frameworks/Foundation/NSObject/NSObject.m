/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
   Copyright (c) 2024-2026 Zoe Knox

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is furnished to do
so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.*/

#import <Foundation/NSObject.h>
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSException.h>
#import <Foundation/NSHashTable.h>
#import <Foundation/NSObjCRuntime.h>
#import <Foundation/NSInvocation.h>
#import <Foundation/NSString.h>
#import <Foundation/NSAutoreleasePool-private.h>
#import <Foundation/NSMethodSignature.h>
#import <Foundation/NSProxy.h>
#import <Foundation/NSRaise.h>
#import <objc/runtime.h>
#import <objc/message.h>
#import "forwarding.h"

#include <CoreFoundation/CFRuntime.h>
#include <stdio.h>
#include <stdlib.h>

/* zoe 2/10/26 - we now use NSObject from Apple's runtime. The remaining functions
 * here are additions or changes to the base class */

#if __LITTLE_ENDIAN__
#define CF_INFO_BITS 0
#define CF_RC_BITS 3
#else
#define CF_INFO_BITS 3
#define CF_RC_BITS 0
#endif

typedef void *malloc_zone_t;

// From Apple docs:
// Returns a Boolean value that indicates whether the receiver is an instance of given class
// or an instance of any class that inherits from that class.

BOOL NSObjectIsKindOfClass(id object,Class kindOf) {
   Class class=object_getClass(object);

	while (object_getClass(object_getClass(class)) != class) {

		if(kindOf == class) {
			return YES;
		}
		
		class = class_getSuperclass(class);
	}
	
   return NO;
}


@interface NSInvocation(private)
+(NSInvocation *)invocationWithMethodSignature:(NSMethodSignature *)signature arguments:(void *)arguments;
@end


@implementation NSObject (Foundation)
+(NSObject *)allocWithZone: (NSZone *)zone {
   return NSAllocateObject(self, 0, zone);
}

+(NSString *)description {
   return NSStringFromClass(self);
}

-(NSString *)description {
   return [NSString stringWithFormat:@"<%s: %p>", class_getName([self class]), self];
}

/* No +alloc here: the runtime's +alloc is [self allocWithZone:nil], which
 * class clusters (NSData, NSString, NSArray ...) override to return their
 * concrete subclass.  An +alloc that called NSAllocateObject(self) directly
 * handed out abstract instances ([NSMutableData new] -> abstract -length). */

static const char *_NSFindProtocolMethodTypes(Class cls, SEL sel, BOOL isInstanceMethod)
{
    for (Class cur = cls; cur != Nil; cur = class_getSuperclass(cur)) {
        unsigned int count = 0;
        Protocol **protocols = class_copyProtocolList(cur, &count);
        if (protocols == NULL) {
            continue;
        }
        const char *types = NULL;
        for (unsigned int i = 0; i < count; i++) {
            struct objc_method_description desc =
                protocol_getMethodDescription(protocols[i], sel, YES, isInstanceMethod);
            if (desc.types == NULL) {
                desc = protocol_getMethodDescription(protocols[i], sel, NO, isInstanceMethod);
            }
            if (desc.types != NULL) {
                types = desc.types;
                break;
            }
        }
        free(protocols);
        if (types != NULL) {
            return types;
        }
    }
    return NULL;
}

+ (NSMethodSignature *)instanceMethodSignatureForSelector:(SEL)sel
{
    if (sel == NULL) {
        return nil;
    }
    Method m = class_getInstanceMethod(self, sel);
    const char *types = m ? method_getTypeEncoding(m)
                          : _NSFindProtocolMethodTypes(self, sel, YES);
    if (types == NULL) {
        return nil;
    }
    return [NSMethodSignature signatureWithObjCTypes:types];
}

+ (NSMethodSignature *)methodSignatureForSelector:(SEL)sel
{
    if (sel == NULL) {
        return nil;
    }
    Method m = class_getClassMethod(self, sel);
    const char *types = m ? method_getTypeEncoding(m)
                          : _NSFindProtocolMethodTypes(self, sel, NO);
    if (types == NULL) {
        return nil;
    }
    return [NSMethodSignature signatureWithObjCTypes:types];
}

- (NSMethodSignature *)methodSignatureForSelector:(SEL)sel
{
    if (sel == NULL) {
        return nil;
    }
    Class cls = object_getClass(self);
    Method m = class_getInstanceMethod(cls, sel);
    const char *types = m ? method_getTypeEncoding(m)
                          : _NSFindProtocolMethodTypes(cls, sel, YES);
    if (types == NULL) {
        return nil;
    }
    return [NSMethodSignature signatureWithObjCTypes:types];
}

static BOOL _NSShouldLogCaughtUnrecognizedSelector(void)
{
    const char *v = getenv("EDEN_LOG_UNRECOGNIZED_SELECTOR");
    return (v != NULL && v[0] != '\0' && !(v[0] == '0' && v[1] == '\0'));
}

static void _NSLogUnrecognizedSelector(NSString *msg)
{
    if (!_NSShouldLogCaughtUnrecognizedSelector()) {
        return;
    }
    static _Thread_local int in_log = 0;
    if (in_log == 0) {
        in_log = 1;
        NSLog(@"%@", msg);
        fflush(stderr);
        in_log = 0;
    } else {
        const char *utf8 = [msg UTF8String];
        fprintf(stderr, "%s\n", utf8 ? utf8 : "(unrecognized selector)");
        fflush(stderr);
    }
}

+ (void)doesNotRecognizeSelector:(SEL)sel
{
    NSString *msg = [NSString stringWithFormat:@"+[%s %s]: unrecognized selector sent to class %p",
                                               self ? class_getName(self) : "(null class)",
                                               sel ? sel_getName(sel) : "(null selector)",
                                               self];
    _NSLogUnrecognizedSelector(msg);
    [NSException raise:NSInvalidArgumentException format:@"%@", msg];
}

- (void)doesNotRecognizeSelector:(SEL)sel
{
    Class cls = object_getClass(self);
    NSString *msg = [NSString stringWithFormat:@"-[%s %s]: unrecognized selector sent to instance %p",
                                               cls ? class_getName(cls) : "(null class)",
                                               sel ? sel_getName(sel) : "(null selector)",
                                               self];
    _NSLogUnrecognizedSelector(msg);
    [NSException raise:NSInvalidArgumentException format:@"%@", msg];
}

+(NSInteger)version {
   return class_getVersion(self);
}


+(void)setVersion:(NSInteger)version {
   class_setVersion(self,version);
}
extern id NSObjCForward(id self, SEL _cmd, ...);
extern id NSObjCForward_stret(id self, SEL _cmd, ...);

+(void)initialize {
    objc_setForwardHandler(NSObjCForward, NSObjCForward_stret);
}


+ (void)poseAsClass:(Class)aClass
{
    NSAutoreleasePool * pool = [NSAutoreleasePool new];
    NSUnimplementedMethod();
    [pool release];
}

-(uint32_t *)cfinfo {
   /* NSObject is Apple's isa-only layout; toll-free bridged classes keep
      CFRuntimeBase (and thus cfinfo) at offset 8 in their own storage. */
   return (uint32_t *)((char *)self + sizeof(uintptr_t));
}

-(Class)classForCoder {
   return object_getClass(self);
}

-(Class)classForArchiver {
   return [self classForCoder];
}

-(Class)classForKeyedArchiver {
	return [self classForCoder];
}

-replacementObjectForCoder:(NSCoder *)coder {
   return self;
}


-awakeAfterUsingCoder:(NSCoder *)coder {
   return self;
}

-(NSUInteger)_frameLengthForSelector:(SEL)selector {
   NSMethodSignature *signature=[self methodSignatureForSelector:selector];

   return [signature frameLength];
}

+(void)forwardInvocation:(NSInvocation *)invocation {
    [self doesNotRecognizeSelector:invocation ? [invocation selector] : NULL];
}

-(void)forwardInvocation:(NSInvocation *)invocation {
    /* NSObject's default, as on macOS: nobody handled the message.
     * (Re-invoking it here sent the same unknown message again.) */
    [self doesNotRecognizeSelector:invocation ? [invocation selector] : NULL];
}

-(id)forwardSelector:(SEL)selector arguments:(void *)arguments {
   NSMethodSignature *signature=[self methodSignatureForSelector:selector];

   if(signature==nil){
    [self doesNotRecognizeSelector:selector];
    return nil;
   }
   else {
    NSInvocation *invocation=[NSInvocation invocationWithMethodSignature:signature arguments:arguments];
    char          result[[signature methodReturnLength]];
    //id            result;

    [self forwardInvocation:invocation];
    [invocation getReturnValue:&result];

   /* __builtin_return(result); */ //Can we use __builtin_return like this? It still doesn't seem to work on float/doubles ?
    return result;
   }
}

+(NSString *)className {
   return NSStringFromClass(self);
}

-(NSString *)className {
   return NSStringFromClass(object_getClass(self));
}

@end


#import <Foundation/NSCFTypeID.h>

@implementation NSObject (CFTypeID)

- (unsigned) _cfTypeID
{
   return kNSCFTypeObject;
}

@end
