/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * fault_objc_cases.m -- Synthetic Objective-C fault test programs for apptrace.
 */
#import <Foundation/Foundation.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdio.h>

#if defined(CASE_OBJC_EXCEPTION)
int main(void) {
    @autoreleasepool {
        fprintf(stderr, "throwing Objective-C exception\n");
        fflush(stderr);
        @throw [NSException exceptionWithName:@"ApptraceTestException"
                                       reason:@"intentional Objective-C test exception"
                                     userInfo:nil];
    }
    return 0;
}

#elif defined(CASE_UNRECOGNIZED_SELECTOR)
int main(void) {
    @autoreleasepool {
        fprintf(stderr, "invoking unrecognized selector\n");
        fflush(stderr);
        SEL sel = sel_registerName("apptraceNonexistentControlTint");
        ((void (*)(id, SEL))objc_msgSend)((id)[NSObject class], sel);
    }
    return 0;
}

#else
#error "Define CASE_OBJC_EXCEPTION or CASE_UNRECOGNIZED_SELECTOR"
#endif
