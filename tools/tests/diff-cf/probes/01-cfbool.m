#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <objc/runtime.h>
int main(void) {
    @autoreleasepool {
        id t = @YES, f = @NO;
        printf("eqCF %d %d\n", t == (id)kCFBooleanTrue, f == (id)kCFBooleanFalse);
        printf("cfgetval %d %d\n", CFBooleanGetValue(kCFBooleanTrue), CFBooleanGetValue(kCFBooleanFalse));
        printf("typeid %d\n", CFGetTypeID(kCFBooleanTrue) == CFBooleanGetTypeID());
        printf("isNSNumber %d %d\n", [t isKindOfClass:[NSNumber class]], [f isKindOfClass:[NSNumber class]]);
        printf("objcType %s %s\n", [t objCType], [f objCType]);
        printf("desc %s %s\n", [[t description] UTF8String], [[f description] UTF8String]);
        printf("values %d %d %lld %s %s %g\n", [t boolValue], [f boolValue], [t longLongValue], [[t stringValue] UTF8String], [[f stringValue] UTF8String], [t doubleValue]);
        printf("eqNum %d %d neq %d\n", [t isEqual:@(1)], [f isEqual:@(0)], [t isEqual:f]);
        printf("hashEqCFHash %d hashT1 %d\n", [t hash] == (NSUInteger)CFHash(kCFBooleanTrue), [t hash] == [@(1) hash]);
        printf("classSuper %s\n", class_getName(class_getSuperclass(object_getClass(t))));
        printf("retain %d rcIsMax %d\n", [t retain] == t, [t retainCount] == UINT_MAX);
        CFNumberRef n = CFNumberCreate(NULL, kCFNumberCharType, &(char){1});
        printf("cfnumBoolEq %d\n", n == kCFBooleanTrue);
    }
    return 0;
}
