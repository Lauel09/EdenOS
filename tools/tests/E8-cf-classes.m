/* E8-cf-classes -- CoreFoundation ObjC class re-export probe.
 *
 * Host-built against Apple's SDK.  [NSDate ...] and
 * [NSUserDefaults standardUserDefaults] make the linker bind
 * _OBJC_CLASS_$_NSDate / _OBJC_CLASS_$_NSUserDefaults to CoreFoundation's
 * dylib ordinal, as it does for every unmodified host binary.  ravyn's
 * CoreFoundation re-exports them from Foundation (A8ObjCClassReexports), so
 * this binary must load and produce the host's values unchanged.
 */
#import <Foundation/Foundation.h>
#include <stdio.h>

int main(void) {
    @autoreleasepool {
        NSDate *d = [NSDate dateWithTimeIntervalSinceReferenceDate:0.0];
        printf("E8C:date:ref=%.0f later=%s\n", [d timeIntervalSinceReferenceDate],
               [[d earlierDate:[NSDate distantFuture]] isEqualToDate:d] ? "yes" : "no");
        NSUserDefaults *u = [NSUserDefaults standardUserDefaults];
        [u setObject:@"e8v" forKey:@"E8CFProbeKey"];
        printf("E8C:defs:val=%s sync=%s\n",
               [[u objectForKey:@"E8CFProbeKey"] UTF8String],
               [u synchronize] ? "yes" : "no");
        [u removeObjectForKey:@"E8CFProbeKey"];
    }
    printf("E8CDONE\n");
    return 0;
}
