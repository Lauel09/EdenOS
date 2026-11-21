/* Y3-casem.m -- diagnose NSString case mapping / UTF8String in the guest. */
#import <Foundation/NSObject.h>
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSString.h>
#import <Foundation/NSData.h>
#include <stdio.h>

static void hexunits(NSString *s, const char *tag) {
    NSUInteger n = [s length], i;
    printf("Y3C_%s_len %lu\n", tag, (unsigned long)n);
    for (i = 0; i < n && i < 12; i++)
        printf("Y3C_%s_u%lu %04x\n", tag, (unsigned long)i,
               (unsigned)[s characterAtIndex:i]);
    const char *u = [s UTF8String];
    printf("Y3C_%s_utf8 ", tag);
    if (u) { for (i = 0; u[i]; i++) printf("%02x", (unsigned char)u[i]); }
    printf("\n");
    NSData *d = [s dataUsingEncoding:NSUTF8StringEncoding];
    const unsigned char *b = [d bytes];
    printf("Y3C_%s_data ", tag);
    for (i = 0; i < [d length] && i < 24; i++) printf("%02x", b[i]);
    printf("\n");
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSString *lit = @"H\u00e9llo";
    NSString *utf = [NSString stringWithUTF8String:"H\xc3\xa9llo"];
    hexunits(lit, "lit");
    hexunits([lit uppercaseString], "litup");
    hexunits([lit lowercaseString], "litlo");
    hexunits(utf, "utf");
    hexunits([utf uppercaseString], "utfup");
    printf("Y3C_DONE 1\n");
    fflush(stdout);
    [pool release];
    return 0;
}
