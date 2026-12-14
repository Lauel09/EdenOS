// SPDX-License-Identifier: MPL-2.0
// F47 block retain/release diagnostic: does objc_retain on a heap block go
// through NSBlock -retain (which copies) or the runtime fast path?
#import <Foundation/Foundation.h>
#include <Block.h>
#include <objc/runtime.h>
#include <stdio.h>

extern id objc_retain(id);
extern void objc_release(id);

int main(void) {
    @autoreleasepool {
        setvbuf(stdout, NULL, _IONBF, 0);
        int captured = 7;
        void (^stack)(void) = ^{ printf("%d", captured); };
        void (^heap)(void) = Block_copy(stack);
        Class cls = object_getClass((id)heap);
        Class super = class_getSuperclass(cls);
        printf("RR isa=%s super=%s\n", class_getName(cls), super ? class_getName(super) : "nil");
        uint32_t f0 = ((uint32_t *)heap)[2];
        id r = objc_retain((id)heap);
        uint32_t f1 = ((uint32_t *)heap)[2];
        int custom = (f1 == f0 + 2);
        printf("RR retain f0=%08x f1=%08x same=%d %s\n", f0, f1, r == (id)heap,
               custom ? "CUSTOM" : "FASTPATH");
        uint32_t m0 = f1;
        [heap retain];
        uint32_t m1 = ((uint32_t *)heap)[2];
        [heap release];
        printf("RR msg f0=%08x f1=%08x %s\n", m0, m1, (m1 == m0 + 2) ? "METHOD" : "NOMETHOD");
        if (custom) {
            objc_release(r);
            uint32_t f2 = ((uint32_t *)heap)[2];
            NSMutableArray *a = [[NSMutableArray alloc] init];
            [a addObject:(id)heap];
            uint32_t g1 = ((uint32_t *)heap)[2];
            [a removeAllObjects];
            uint32_t g2 = ((uint32_t *)heap)[2];
            printf("RR array release=%08x add=%08x remove=%08x\n", f2, g1, g2);
            [a release];
            Block_release(heap);
        } else {
            printf("RR array skipped\n");
        }
        printf("RR done\n");
    }
    return 0;
}
