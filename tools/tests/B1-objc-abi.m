// B1: host-vs-guest Objective-C ABI probe.  Built with Apple clang against
// Apple's SDK; run unchanged on the host Mac and in the guest.  Prints the
// values that matter for Apple-clang-built Cocoa apps: NSObject's instance
// size, a subclass's slid ivar offset, a strong-property round trip and
// @synchronized.  Marker prefix B1ABI-; end marker uses $((6*7)) arithmetic.
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <stdio.h>

@interface B1Probe : NSObject
@property (nonatomic, strong) id value;
@end
@implementation B1Probe
@end

static void out(const char *k, long v) { printf("B1ABI-%s=%ld\n", k, v); fflush(stdout); }

int main(void) {
    @autoreleasepool {
        out("NSOBJECT-SIZE", (long)class_getInstanceSize([NSObject class]));
        out("PROBE-SIZE", (long)class_getInstanceSize([B1Probe class]));
        Ivar iv = class_getInstanceVariable([B1Probe class], "_value");
        out("IVAR-OFFSET", iv ? (long)ivar_getOffset(iv) : -1);

        B1Probe *p = [B1Probe new];
        NSObject *obj = [NSObject new];
        p.value = obj;
        out("ROUNDTRIP", p.value == obj ? 1 : 0);
        p.value = nil;
        out("CLEAR", p.value == nil ? 1 : 0);

        @synchronized (p) { out("SYNC", 1); }
        printf("B1ABI-DONE-%d\n", 6 * 7);
        fflush(stdout);
    }
    return 0;
}
