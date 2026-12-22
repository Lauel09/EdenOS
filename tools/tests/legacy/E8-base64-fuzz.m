/* E8-base64-fuzz -- NSData base64 parity probe.
 *
 * Host-built with Apple's SDK, staged unchanged into the guest.  ASCII-only
 * output (hex for bytes) because the guest serial console is 7-bit.  Class
 * objects are obtained by name so no host-SDK CoreFoundation class binding
 * can break the guest's symaudit gate.
 */
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>

static void hexdata(NSData *d) {
    const unsigned char *p = [d bytes];
    NSUInteger n = [d length], i;
    if (n == 0) fputs("-", stdout);
    for (i = 0; i < n; i++) printf("%02x", p[i]);
}

static void enc(const char *label, NSString *s, NSDataBase64EncodingOptions opt) {
    NSData *d = [s dataUsingEncoding:NSUTF8StringEncoding];
    NSString *out = [d base64EncodedStringWithOptions:opt];
    printf("E8B:%s:enc:%lu:", label, (unsigned long)[out length]);
    const char *p = [out UTF8String];
    for (; *p; p++) {
        if (*p == '\n') fputs("\\n", stdout);
        else if (*p == '\r') fputs("\\r", stdout);
        else putchar(*p);
    }
    putchar('\n');
}

static void encbytes(const char *label, const unsigned char *b, NSUInteger n,
                     NSDataBase64EncodingOptions opt) {
    Class DC = NSClassFromString(@"NSData");
    NSData *d = [[DC alloc] initWithBytes:b length:n];
    NSString *out = [d base64EncodedStringWithOptions:opt];
    printf("E8B:%s:enc:%lu:%s\n", label, (unsigned long)[out length], [out UTF8String]);
}

static void dec(const char *label, NSString *s, NSDataBase64DecodingOptions opt) {
    Class DC = NSClassFromString(@"NSData");
    NSData *d = [[DC alloc] initWithBase64EncodedString:s options:opt];
    printf("E8B:%s:dec:", label);
    if (d == nil) fputs("nil", stdout);
    else { printf("%lu:", (unsigned long)[d length]); hexdata(d); }
    putchar('\n');
}

int main(void) {
    @autoreleasepool {
        /* canonical RFC 4648 vectors and padding edge cases */
        enc("e_empty", @"", 0);
        enc("e_one", @"f", 0);
        enc("e_two", @"fo", 0);
        enc("e_three", @"foo", 0);
        enc("e_four", @"foob", 0);
        enc("e_d5", @"d5", 0);
        enc("e_spaces", @"a b", 0);
        static const unsigned char bin[3] = { 0x00, 0x01, 0xff };
        encbytes("e_binary", bin, 3, 0);

        /* line-length and line-ending options */
        NSMutableString *longs = [NSMutableString string];
        int i;
        for (i = 0; i < 80; i++) [longs appendString:@"a"];
        enc("e_long0", longs, 0);
        enc("e_long64", longs, NSDataBase64Encoding64CharacterLineLength);
        enc("e_long76", longs, NSDataBase64Encoding76CharacterLineLength);
        enc("e_long64cr", longs, NSDataBase64Encoding64CharacterLineLength |
            NSDataBase64EncodingEndLineWithCarriageReturn);
        enc("e_long64lf", longs, NSDataBase64Encoding64CharacterLineLength |
            NSDataBase64EncodingEndLineWithLineFeed);
        enc("e_long76crlf", longs, NSDataBase64Encoding76CharacterLineLength |
            NSDataBase64EncodingEndLineWithCarriageReturn |
            NSDataBase64EncodingEndLineWithLineFeed);
        /* line ending without a line length is ignored */
        enc("e_endonly", @"d5", NSDataBase64EncodingEndLineWithLineFeed);

        /* decoding: strict default, ignore-unknown, padding edge cases */
        dec("d_d5", @"ZDU=", 0);
        dec("d_empty", @"", 0);
        dec("d_three", @"ZDU", 0);
        dec("d_bad", @"!!!!", 0);
        dec("d_bad_ignore", @"!!!!", NSDataBase64DecodingIgnoreUnknownCharacters);
        dec("d_ws", @"Z m\nD U=", 0);
        dec("d_ws_ignore", @"Z m\nD U=", NSDataBase64DecodingIgnoreUnknownCharacters);
        dec("d_nl_ignore", @"ZDU=\n", NSDataBase64DecodingIgnoreUnknownCharacters);
        dec("d_utf8", @"é", 0);
        /* Apple's IgnoreUnknownCharacters placement rules */
        dec("d_ig_trailsp", @"ZDU= ", NSDataBase64DecodingIgnoreUnknownCharacters);
        dec("d_ig_trailx", @"ZDU=x", NSDataBase64DecodingIgnoreUnknownCharacters);
        dec("d_ig_midsp", @"ZD U=", NSDataBase64DecodingIgnoreUnknownCharacters);
        dec("d_ig_nlmid", @"ZD\nU=", NSDataBase64DecodingIgnoreUnknownCharacters);
        dec("d_ig_crlf", @"ZDU=\r\n", NSDataBase64DecodingIgnoreUnknownCharacters);
        dec("d_ig_tab", @"ZDU=\t", NSDataBase64DecodingIgnoreUnknownCharacters);
        dec("d_ig_bang", @"ZDU=!", NSDataBase64DecodingIgnoreUnknownCharacters);
        dec("d_nostrict", @"Zm9vYg==", 0);
    }
    printf("E8BDONE\n");
    return 0;
}
