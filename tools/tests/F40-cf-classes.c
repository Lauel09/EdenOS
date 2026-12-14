/* SPDX-License-Identifier: MPL-2.0 */
/* F40 differential probe: bridged ObjC class symbols that host CoreFoundation
 * exports and that ravyn Foundation defines; CF must reexport them. */
#include <dlfcn.h>
#include <stdio.h>

#define CF_PATH "/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation"

static const char *names[] = {
    "OBJC_CLASS_$_NSDictionary",
    "OBJC_CLASS_$_NSArray",
    "OBJC_CLASS_$_NSData",
    "OBJC_CLASS_$_NSDate",
    "OBJC_CLASS_$_NSURL",
    "OBJC_CLASS_$_NSUserDefaults",
    "OBJC_CLASS_$_NSRunLoop",
    "OBJC_CLASS_$_NSSet",
    "OBJC_CLASS_$_NSLocale",
    "OBJC_CLASS_$_NSTimer",
    "OBJC_CLASS_$_NSNull",
    "OBJC_CLASS_$_NSException",
    "OBJC_CLASS_$_NSPort",
    "OBJC_CLASS_$_NSMachPort",
    "OBJC_CLASS_$_NSStream",
    "OBJC_CLASS_$_NSInputStream",
    "OBJC_CLASS_$_NSOutputStream",
    "OBJC_CLASS_$_NSCalendar",
    "OBJC_CLASS_$_NSTimeZone",
    "OBJC_CLASS_$_NSCache",
    "OBJC_CLASS_$_NSDateComponents",
    "OBJC_CLASS_$_NSInvocation",
    "OBJC_CLASS_$_NSMethodSignature",
    "OBJC_CLASS_$_NSEnumerator",
};

int main(void) {
    unsigned long i;
    void *cf = dlopen(CF_PATH, RTLD_LAZY | RTLD_NOLOAD);
    if (!cf) cf = dlopen(CF_PATH, RTLD_LAZY);
    if (!cf) { printf("DLOPEN-FAIL %s\n", dlerror()); return 2; }
    for (i = 0; i < sizeof(names)/sizeof(names[0]); i++) {
        void *sym = dlsym(cf, names[i]);
        printf("%s = %s\n", names[i], sym ? "PRESENT" : "ABSENT");
    }
    return 0;
}
