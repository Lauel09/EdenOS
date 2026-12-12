#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
int main(void) {
    @autoreleasepool {
        NSRunLoop *rl = [NSRunLoop currentRunLoop];
        printf("nonNil %d same %d\n", rl != nil, rl == [NSRunLoop currentRunLoop]);
        printf("cfEq %d\n", (CFRunLoopRef)rl == CFRunLoopGetCurrent());
        printf("defaultMode %s\n", [NSDefaultRunLoopMode UTF8String]);
        printf("commonModes %s commonEqCF %d\n", [NSRunLoopCommonModes UTF8String], (CFStringRef)NSRunLoopCommonModes == kCFRunLoopCommonModes);
        printf("defaultEqCF %d\n", (CFStringRef)NSDefaultRunLoopMode == kCFRunLoopDefaultMode);
        NSDate *past = [NSDate dateWithTimeIntervalSinceNow:-10];
        BOOL ran = [rl runMode:NSDefaultRunLoopMode beforeDate:past];
        printf("runModePast %d\n", ran);
        CFRunLoopSourceRef src = NULL;
        (void)src;
        CFAbsoluteTime start = CFAbsoluteTimeGetCurrent();
        SInt32 rr = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        printf("runInModeTimeout %d elapsedPos %d\n", rr == kCFRunLoopRunTimedOut, CFAbsoluteTimeGetCurrent() >= start);
        __block int fired = 0;
        void (^blk)(void) = ^{ fired = 1; };
        printf("diag preCopy\n"); fflush(stdout);
        id copied = [blk copy];
        printf("diag postCopy %d\n", copied != nil); fflush(stdout);
        [rl performBlock:blk];
        printf("diag postPerform\n"); fflush(stdout);
        [rl runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.2]];
        printf("performBlockFired %d\n", fired);
        printf("diag preTimer\n"); fflush(stdout);
        CFRunLoopTimerRef t = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent(), 0, 0, 0, NULL, NULL);
        printf("timerNonNull %d\n", t != NULL);
        if (t) CFRelease(t);
    }
    return 0;
}
