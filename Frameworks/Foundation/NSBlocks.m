#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSZone.h>
#import <stdio.h>
#import <string.h>
#import <stdlib.h>
#include <Block_private.h>
#include <Block.h>
#include <objc/runtime.h>

/* Copyright (c) 2011 Tobias Platen
 
 Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 
 The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 
 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

/* libsystem_blocks exports one 32-pointer storage area per block kind as
 * the Class of the on-stack/malloc/... copies "until ObjC arrives on the
 * scene ... set up by Foundation to link in as real classes post facto"
 * (Libraries/Libsystem/libsystem_blocks/data.c).  32 pointers is exactly
 * OBJC_MAX_CLASS_SIZE (Libraries/objc4/runtime/objc-internal.h), the
 * in-place class construction size. */
#define BLOCK_CLASS_SIZE (32 * sizeof(void *))

extern Class objc_initializeClassPair(Class superclass, const char *name,
    Class cls, Class metacls);
extern void objc_registerClassPair(Class cls);

@interface NSBlock : NSObject
@end

@implementation NSBlock
- (void)invoke
{
    ((void (^)(void))self)();
}
- (id)copy
{
    return (id)_Block_copy(self);
}
- (id)copyWithZone:(NSZone *)zone
{
    (void)zone;
    return (id)_Block_copy(self);
}
- (id)retain
{
    Class c = object_getClass(self);
    if (c == (Class)_NSConcreteStackBlock || c == (Class)_NSConcreteGlobalBlock)
        return self;
    return (id)_Block_copy(self);
}
- (oneway void)release
{
    Class c = object_getClass(self);
    if (c == (Class)_NSConcreteStackBlock || c == (Class)_NSConcreteGlobalBlock)
        return;
    _Block_release(self);
}
- (id)autorelease
{
    return self;
}
- (NSUInteger)retainCount
{
    return 1;
}

+ (void)load
{
    static void *const storage[] = {
        _NSConcreteStackBlock, _NSConcreteMallocBlock, _NSConcreteAutoBlock,
        _NSConcreteFinalizingBlock, _NSConcreteGlobalBlock,
        _NSConcreteWeakBlockVariable,
    };
    static const char *const names[] = {
        "__NSStackBlock__", "__NSMallocBlock__", "__NSAutoBlock__",
        "__NSFinalizingBlock__", "__NSGlobalBlock__", "__NSWeakBlockVariable",
    };
    unsigned i;
    for (i = 0; i < sizeof(storage) / sizeof(storage[0]); i++) {
        Class meta;
        if (((void **)storage[i])[0] != NULL)
            continue;
        meta = calloc(1, BLOCK_CLASS_SIZE);
        if (meta == NULL)
            continue;
        if (objc_initializeClassPair(self, names[i], (Class)storage[i], meta) != nil)
            objc_registerClassPair((Class)storage[i]);
        else
            free(meta);
    }
}
@end
