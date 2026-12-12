#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#import "probeutil.h"
int main(void) {
    @autoreleasepool {
        NSString *s = @"héllo wörld";
        printf("class %s len %lu\n", object_getClassName(s), (unsigned long)[s length]);
        const char *u = [s UTF8String];
        printf("utf8 "); for (const unsigned char *p = (const unsigned char *)u; *p; p++) printf("%02x", *p); printf("\n");
        printf("char1 %u eqComputed %d\n", [s characterAtIndex:1], [s isEqualToString:[[NSString alloc] initWithUTF8String:u]]);
        printf("upper "); printUTF8Hex([[s uppercaseString] UTF8String]); printf(" lower "); printUTF8Hex([[s lowercaseString] UTF8String]); printf("\n");
        printf("substr "); printUTF8Hex([[s substringFromIndex:2] UTF8String]); printf(" range %lu,%lu\n", (unsigned long)[s rangeOfString:@"wörld"].location, (unsigned long)[s rangeOfString:@"wörld"].length);
        printf("empty class %s len %lu samePtr %d\n", object_getClassName(@""), (unsigned long)[@"" length], @"" == @"");
        printf("isNSCFConst %d\n", [s respondsToSelector:NSSelectorFromString(@"isNSCFConstantString__")]);
        printf("hashEqComputed %d\n", [s hash] == [[[NSString alloc] initWithUTF8String:u] hash]);
    }
    return 0;
}
