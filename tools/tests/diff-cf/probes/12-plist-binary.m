#import <Foundation/Foundation.h>
#import "probeutil.h"
#include <string.h>
int main(void) {
    @autoreleasepool {
        id plist = @[@"alpha", @(42), @YES, @{@"k": @"v"}, [NSData dataWithBytes:"AB" length:2], @(3.5)];
        NSError *err = nil;
        NSData *data = [NSPropertyListSerialization dataWithPropertyList:plist format:NSPropertyListBinaryFormat_v1_0 options:0 error:&err];
        printf("errNil %d lenPos %d magic %d\n", err == nil, [data length] > 0,
            [data length] >= 8 && memcmp([data bytes], "bplist00", 8) == 0);
        id back = [NSPropertyListSerialization propertyListWithData:data options:0 format:nil error:&err];
        printf("roundtripEq %d errNil %d count %lu\n", [back isEqual:plist], err == nil, (unsigned long)[back count]);
        printf("elemClasses %s %s %s %s %s %s\n",
            canonClass([back objectAtIndex:0]), canonClass([back objectAtIndex:1]),
            canonClass([back objectAtIndex:2]), canonClass([back objectAtIndex:3]),
            canonClass([back objectAtIndex:4]), canonClass([back objectAtIndex:5]));
        id bad = [NSPropertyListSerialization propertyListWithData:[@"not a plist" dataUsingEncoding:NSUTF8StringEncoding] options:0 format:nil error:&err];
        printf("badNil %d errCode %ld\n", bad == nil, (long)[err code]);
        CFPropertyListRef cf = NULL;
        CFStringRef e2 = NULL;
        NSData *cd = (NSData *)CFPropertyListCreateData(NULL, (CFPropertyListRef)plist, kCFPropertyListBinaryFormat_v1_0, 0, &e2);
        NSUInteger dlen = [data length], clen = [cd length];
        int memeq = dlen == clen && (dlen == 0 || memcmp([cd bytes], [data bytes], dlen) == 0);
        printf("cfDataEq %d cfErrNull %d lenEq %d memEq %d len %lu %lu\n",
            [cd isEqualToData:data], e2 == NULL, dlen == clen, memeq,
            (unsigned long)dlen, (unsigned long)clen);
        for (NSUInteger i = 0; i < 6; i++) {
            NSArray *one = @[[plist objectAtIndex:i]];
            NSError *e3 = nil;
            NSData *a = [NSPropertyListSerialization dataWithPropertyList:one format:NSPropertyListBinaryFormat_v1_0 options:0 error:&e3];
            NSData *b = (NSData *)CFPropertyListCreateData(NULL, (CFPropertyListRef)one, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
            printf("elem %lu serOk %d cfEq %d\n", (unsigned long)i, a != nil, [a isEqualToData:b]);
        }
    }
    return 0;
}
