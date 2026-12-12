#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <objc/runtime.h>
int main(void) {
    @autoreleasepool {
        CFUUIDRef u = CFUUIDCreateFromString(NULL, CFSTR("E621E1F8-C36C-495A-93FC-0C247A3E6E5F"));
        CFStringRef s = CFUUIDCreateString(NULL, u);
        printf("str %s typeEq %d isNSUUID %d\n", [(NSString *)s UTF8String], CFGetTypeID(u) == CFUUIDGetTypeID(), [(id)u isKindOfClass:[NSUUID class]]);
        CFUUIDBytes b = CFUUIDGetUUIDBytes(u);
        printf("bytes %02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x\n",
            b.byte0, b.byte1, b.byte2, b.byte3, b.byte4, b.byte5, b.byte6, b.byte7,
            b.byte8, b.byte9, b.byte10, b.byte11, b.byte12, b.byte13, b.byte14, b.byte15);
        CFUUIDRef bad = CFUUIDCreateFromString(NULL, CFSTR("not-a-uuid"));
        printf("badNull %d\n", bad == NULL);
        CFUUIDRef u2 = CFUUIDCreateFromString(NULL, CFSTR("e621e1f8-c36c-495a-93fc-0c247a3e6e5f"));
        printf("lowerEq %d samePtr %d\n", CFEqual(u, u2), u == u2);
        CFUUIDRef r = CFUUIDCreate(NULL);
        printf("randNonNull %d strLen %ld\n", r != NULL, (long)CFStringGetLength(CFUUIDCreateString(NULL, r)));
        printf("eqObjHash %d\n", CFHash(u) == (CFHashCode)[(id)u hash]);
    }
    return 0;
}
