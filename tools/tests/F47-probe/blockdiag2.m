// SPDX-License-Identifier: MPL-2.0
// F47 block retain diagnostic round 2: is objc_retain's block no-op caused by
// the isa validity guard or by a stale hasCustomRR bit? class_addMethod on the
// concrete block class forces hasCustomRR true, so a still-silent objc_retain
// means the isa guard rejected the class. One summary line, then a marker.
#import <Foundation/Foundation.h>
#include <Block.h>
#include <objc/runtime.h>
#include <stdio.h>

extern id objc_retain(id);
extern void objc_release(id);
extern id objc_msgSend(id, SEL, ...);
extern Class objc_initializeClassPair(Class superclass, const char *name, Class cls, Class metacls);
extern void objc_registerClassPair(Class cls);

static int gCount;
static id counted_retain(id self, SEL _cmd) { gCount++; return self; }

static int retainCounts(id obj, int *msgsendCount) {
    int c;
    gCount = 0;
    objc_retain(obj);
    c = gCount;
    gCount = 0;
    ((id (*)(id, SEL))objc_msgSend)(obj, @selector(retain));
    *msgsendCount = gCount;
    return c;
}

int main(void) {
    @autoreleasepool {
        setvbuf(stdout, NULL, _IONBF, 0);
        int captured = 7;
        void (^stack)(void) = ^{ printf("%d", captured); };
        void (^heap)(void) = Block_copy(stack);
        Class cls = object_getClass((id)heap);
        Class super = class_getSuperclass(cls);
        IMP before = class_getMethodImplementation(cls, @selector(retain));
        BOOL added = class_addMethod(cls, @selector(retain), (IMP)counted_retain, "@16@0:8");
        IMP after = class_getMethodImplementation(cls, @selector(retain));
        int msgc;
        int retc = retainCounts((id)heap, &msgc);

        static void *storage[64];
        static void *meta[64];
        Class pair = objc_initializeClassPair(super, "F47Diag2Block", (Class)storage, (Class)meta);
        if (pair) objc_registerClassPair(pair);
        class_addMethod(pair, @selector(retain), (IMP)counted_retain, "@16@0:8");
        id inst = class_createInstance(pair, 0);
        int pmsgc;
        int pretc = retainCounts(inst, &pmsgc);

        printf("BLOCKDIAG2 cls=%p super=%p added=%d impChanged=%d impIsNSBlockBefore=%d "
               "retain_calls=%d msg_calls=%d pair=%p pair_retain_calls=%d pair_msg_calls=%d\n",
               (void *)cls, (void *)super, added, after != before, before != 0,
               retc, msgc, (void *)pair, pretc, pmsgc);
        printf("F47-BLOCKDIAG2 DONE\n");
    }
    return 0;
}
