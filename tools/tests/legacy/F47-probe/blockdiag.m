// SPDX-License-Identifier: MPL-2.0
// F47 block class diagnostic: one summary line on stdout (the harness keeps
// only the first line of a probe's output), then a done marker.
#import <Foundation/Foundation.h>
#include <Block.h>
#include <Block_private.h>
#include <objc/runtime.h>
#include <stdio.h>

extern id objc_retain(id);
extern Class objc_initializeClassPair(Class superclass, const char *name, Class cls, Class metacls);
extern void objc_registerClassPair(Class cls);

static unsigned mask(Class c, const char *const *names, unsigned n) {
    unsigned out = 0, count = 0;
    Method *ml = class_copyMethodList(c, &count);
    for (unsigned i = 0; i < count; i++) {
        const char *mn = sel_getName(method_getName(ml[i]));
        for (unsigned j = 0; j < n; j++)
            if (mn && names[j] && strcmp(mn, names[j]) == 0) out |= (1u << j);
    }
    free(ml);
    return out;
}

static uint32_t flags(const void *block) { return ((const uint32_t *)block)[2]; }

int main(void) {
    @autoreleasepool {
        setvbuf(stdout, NULL, _IONBF, 0);
        static const char *const rr[] = {"retain","release","autorelease","retainCount","copy","copyWithZone:","invoke"};
        int captured = 7;
        void (^stack)(void) = ^{ printf("%d", captured); };
        void (^h1)(void) = Block_copy(stack);
        Class cls = object_getClass((id)h1);
        Class super = class_getSuperclass(cls);
        Class nsblock = super;
        IMP ic = class_getMethodImplementation(cls, @selector(retain));
        IMP inb = class_getMethodImplementation(nsblock, @selector(retain));
        IMP ino = class_getMethodImplementation([NSObject class], @selector(retain));
        Method m = class_getInstanceMethod(cls, @selector(retain));

        uint32_t f0 = flags(h1);
        objc_retain((id)h1);
        uint32_t f1 = flags(h1);
        void (^h2)(void) = Block_copy(stack);
        uint32_t g0 = flags(h2);
        [h2 retain];
        uint32_t g1 = flags(h2);
        void (^h3)(void) = Block_copy(stack);
        uint32_t c0 = flags(h3);
        _Block_copy(h3);
        uint32_t c1 = flags(h3);

        static void *storage[64];
        static void *meta[64];
        Class pair = objc_initializeClassPair(nsblock, "F47DiagBlock", (Class)storage, (Class)meta);
        Class pairSuper = pair ? class_getSuperclass(pair) : nil;
        IMP ip = pair ? class_getMethodImplementation(pair, @selector(retain)) : NULL;
        if (pair) objc_registerClassPair(pair);

        printf("BLOCKDIAG cls=%s super=%s superMeta=%d superIsNSBlock=%d ownRetain=%d "
               "impSame_nsblock=%d impSame_nsobject=%d nsblockRR=%x mallocRR=%x "
               "objcRetain=%08x->%08x msgRetain=%08x->%08x blockCopy=%08x->%08x "
               "pair=%d pairSuperIsNSBlock=%d pairSuperMeta=%d pairImp_nsblock=%d pairImp_nsobject=%d\n",
               class_getName(cls), super ? class_getName(super) : "nil",
               super ? class_isMetaClass(super) : -1, super == nsblock, m != NULL,
               ic == inb, ic == ino, mask(nsblock, rr, 7), mask(cls, rr, 7),
               f0, f1, g0, g1, c0, c1,
               pair != nil, pairSuper == nsblock, pairSuper ? class_isMetaClass(pairSuper) : -1,
               ip == inb, ip == ino);
        printf("F47-BLOCKDIAG DONE\n");
    }
    return 0;
}
