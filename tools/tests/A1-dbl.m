/* A1: guest probe for the public NSEvent.doubleClickInterval API. */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface NSEvent (A1Probe)
+ (NSTimeInterval)doubleClickInterval;
@end

int main(void) {
    @autoreleasepool {
        printf("A1DBL-NSEVENT=%.6f\n", (double)[NSEvent doubleClickInterval]);
        fflush(stdout);
    }
    return 0;
}
