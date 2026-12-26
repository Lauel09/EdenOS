/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Host probe for the Metal device trace interposer. */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <stdio.h>

int main(void) {
    @autoreleasepool {
        setvbuf(stdout, NULL, _IONBF, 0);
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        if (device == nil) {
            fprintf(stderr, "FAIL: no traced device\n");
            return 1;
        }
        NSArray<id<MTLDevice>> *all = MTLCopyAllDevices();
        NSString *name = [device name];
        BOOL unified = [device hasUnifiedMemory];
        id<MTLCommandQueue> queue = [device newCommandQueue];
        printf("TRACE_TEST name=%s devices=%lu unified=%d queue=%s\n",
               name != nil ? [name UTF8String] : "(nil)", (unsigned long)all.count,
               unified ? 1 : 0, queue != nil ? "non-nil" : "nil");
    }
    return 0;
}
