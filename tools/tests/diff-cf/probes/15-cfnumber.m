#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include <string.h>
#import <math.h>
int main(void) {
    @autoreleasepool {
        double d = 3.14159;
        CFNumberRef dn = CFNumberCreate(NULL, kCFNumberDoubleType, &d);
        double out = 0; CFNumberGetValue(dn, kCFNumberDoubleType, &out);
        printf("double %.5f typeEq %d\n", out, CFGetTypeID(dn) == CFNumberGetTypeID());
        long long ll = -1234567890123LL;
        CFNumberRef ln = CFNumberCreate(NULL, kCFNumberLongLongType, &ll);
        long long lout = 0; CFNumberGetValue(ln, kCFNumberLongLongType, &lout);
        printf("ll %lld eq %d\n", lout, lout == ll);
        UInt64 ull = (UInt64)-1;
        CFNumberRef un = CFNumberCreate(NULL, kCFNumberLongLongType, &ull);
        SInt64 back = 0; CFNumberGetValue(un, kCFNumberLongLongType, &back);
        printf("ullBack %lld\n", back);
        CFStringRef s = CFStringCreateWithFormat(NULL, NULL, CFSTR("%.3f|%lld|%@"), 2.5, (long long)42, CFSTR("x"));
        printf("fmt %s\n", [(NSString *)s UTF8String]);
        const char *dd = [(NSString *)CFCopyDescription(dn) UTF8String];
        const char *dl = [(NSString *)CFCopyDescription(ln) UTF8String];
        const char *bd = strchr(dd, '{'), *bl = strchr(dl, '{');
        printf("descDouble %s descLL %s\n", bd ? bd : dd, bl ? bl : dl);
        printf("nanType %d nanIsNaN %d infIsInf %d\n", CFNumberGetType(dn) == kCFNumberDoubleType,
            isnan([(id)kCFNumberNaN doubleValue]) != 0, isinf([(id)kCFNumberPositiveInfinity doubleValue]) != 0);
        printf("compare %ld %ld\n", (long)CFNumberCompare(ln, dn, NULL), (long)CFNumberCompare(dn, dn, NULL));
        printf("nsbridge %d desc %s\n", [(id)dn isKindOfClass:[NSNumber class]], [[(id)dn description] UTF8String]);
    }
    return 0;
}
