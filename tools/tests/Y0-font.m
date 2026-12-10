/* Y0 font probe: isolate which NSFont system-font API crashes the guest. */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>

#define M(s) do { printf("Y0FP-%s\n", (s)); fflush(stdout); } while (0)

int main(void) {
    @autoreleasepool {
        M("BEGIN");
        [NSApplication sharedApplication];
        M("APP-OK");

        NSFont *f1 = [NSFont fontWithName:@"Inter-Medium" size:15.0];
        printf("Y0FP-NAMED=%p\n", (__bridge void *)f1); fflush(stdout);
        M("NAMED-OK");

        NSFont *f2 = [NSFont systemFontOfSize:15.0];
        printf("Y0FP-SYSTEM=%p\n", (__bridge void *)f2); fflush(stdout);
        M("SYSTEM-OK");

        NSFont *f3 = [NSFont boldSystemFontOfSize:15.0];
        printf("Y0FP-BOLD=%p\n", (__bridge void *)f3); fflush(stdout);
        M("BOLD-OK");

        NSFont *f4 = [NSFont titleBarFontOfSize:15.0];
        printf("Y0FP-TITLE=%p\n", (__bridge void *)f4); fflush(stdout);
        M("TITLE-OK");
        M("DONE");
    }
    return 0;
}
