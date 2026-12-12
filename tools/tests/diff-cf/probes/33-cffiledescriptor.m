#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include <fcntl.h>
#include <unistd.h>

static int fired = 0;
static CFOptionFlags firedTypes = 0;
static int expectedFd = -1;

static void callout(CFFileDescriptorRef f, CFOptionFlags types, void *info) {
    fired++;
    firedTypes = types;
    printf("callout types=0x%lx valid=%d fd match=%d info match=%d\n",
           (unsigned long)types, CFFileDescriptorIsValid(f) ? 1 : 0,
           CFFileDescriptorGetNativeDescriptor(f) == expectedFd ? 1 : 0,
           info == &expectedFd ? 1 : 0);
}

int main(void) {
    @autoreleasepool {
        printf("typeid nonzero=%d\n", CFFileDescriptorGetTypeID() != 0);
        int p[2];
        pipe(p);
        expectedFd = p[0];
        CFFileDescriptorContext ctx = {0, &expectedFd, NULL, NULL, NULL};
        CFFileDescriptorRef f = CFFileDescriptorCreate(NULL, p[0], false, callout, &ctx);
        printf("fd match=%d valid=%d\n",
               CFFileDescriptorGetNativeDescriptor(f) == p[0] ? 1 : 0,
               CFFileDescriptorIsValid(f) ? 1 : 0);
        CFFileDescriptorContext got;
        CFFileDescriptorGetContext(f, &got);
        printf("ctx info match=%d\n", got.info == &expectedFd ? 1 : 0);
        CFFileDescriptorEnableCallBacks(f, kCFFileDescriptorReadCallBack);
        CFRunLoopSourceRef src = CFFileDescriptorCreateRunLoopSource(NULL, f, 0);
        CFRunLoopAddSource(CFRunLoopGetCurrent(), src, kCFRunLoopDefaultMode);
        write(p[1], "x", 1);
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 1.0, false);
        printf("fired=%d types=0x%lx\n", fired, (unsigned long)firedTypes);
        CFFileDescriptorDisableCallBacks(f, kCFFileDescriptorReadCallBack);
        CFFileDescriptorInvalidate(f);
        printf("after invalidate valid=%d fd still open=%d\n",
               CFFileDescriptorIsValid(f) ? 1 : 0, fcntl(p[0], F_GETFD) != -1 ? 1 : 0);
        CFRelease(f);
        CFRelease(src);
        close(p[0]);
        close(p[1]);
        int q[2];
        pipe(q);
        CFFileDescriptorRef g = CFFileDescriptorCreate(NULL, q[0], true, callout, NULL);
        printf("g valid=%d\n", CFFileDescriptorIsValid(g) ? 1 : 0);
        CFFileDescriptorInvalidate(g);
        int closed = 0;
        for (int i = 0; i < 200 && !closed; i++) {
            if (fcntl(q[0], F_GETFD) == -1) closed = 1;
            else { usleep(10000); CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.01, false); }
        }
        printf("g after invalidate valid=%d fd closed=%d\n",
               CFFileDescriptorIsValid(g) ? 1 : 0, closed);
        CFRelease(g);
        close(q[1]);
    }
    return 0;
}
