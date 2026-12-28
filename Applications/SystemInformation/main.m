/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Cocoa/Cocoa.h>
#include <string.h>
#import "SIAppDelegate.h"

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--self-test") == 0) {
                return [SIAppDelegate runHeadlessSelfTest];
            }
        }
        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        SIAppDelegate *delegate = [[SIAppDelegate alloc] init];
        [app setDelegate:delegate];
        [app run];
    }
    return 0;
}
