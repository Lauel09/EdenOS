/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>
#include <stdio.h>

static void show(const char *name, const unsigned char *b, unsigned len, NSStringEncoding enc) {
    NSString *s = [[NSString alloc] initWithBytes:b length:len encoding:enc];
    printf("%s: ", name);
    if (!s) { printf("nil\n"); return; }
    printf("len=%lu [", (unsigned long)[s length]);
    for (NSUInteger i = 0; i < [s length]; i++) printf("%s%04x", i ? " " : "", (unsigned)[s characterAtIndex:i]);
    printf("]\n");
}

int main(void) {
    static const unsigned char valid[] = "h\xc3\xa9\xf0\x9f\x98\x80";
    static const unsigned char overlong[] = {0xc0, 0xaf};
    static const unsigned char surrogate[] = {0xed, 0xa0, 0x80};
    static const unsigned char trunced[] = {0xe2, 0x82};
    static const unsigned char big[] = {0xf4, 0x90, 0x80, 0x80};
    static const unsigned char lone[] = {0x80};
    static const unsigned char bom[] = {0xef, 0xbb, 0xbf, 'a'};
    static const unsigned char nul[] = {'a', 0, 'b'};
    static const unsigned char latin[] = {0x41, 0xe9, 0xff};
    static const unsigned char u16le[] = {0x41, 0x00, 0xe9, 0x00};
    static const unsigned char u16be[] = {0x00, 0x41, 0x00, 0xe9};
    show("valid", valid, sizeof valid - 1, NSUTF8StringEncoding);
    show("overlong", overlong, sizeof overlong, NSUTF8StringEncoding);
    show("surrogate", surrogate, sizeof surrogate, NSUTF8StringEncoding);
    show("trunced", trunced, sizeof trunced, NSUTF8StringEncoding);
    show("big", big, sizeof big, NSUTF8StringEncoding);
    show("lone", lone, sizeof lone, NSUTF8StringEncoding);
    show("bom", bom, sizeof bom, NSUTF8StringEncoding);
    show("nul", nul, sizeof nul, NSUTF8StringEncoding);
    show("ascii-hi", latin, sizeof latin, NSASCIIStringEncoding);
    show("latin1", latin, sizeof latin, NSISOLatin1StringEncoding);
    show("u16le", u16le, sizeof u16le, NSUnicodeStringEncoding);
    show("u16be", u16be, sizeof u16be, NSUTF16BigEndianStringEncoding);
    show("u16le2", u16le, sizeof u16le, NSUTF16LittleEndianStringEncoding);
    show("u32", (const unsigned char *)"\x00\x00\x00\x41\x00\x00\x00\xe9", 8, NSUTF32BigEndianStringEncoding);
    show("empty", (const unsigned char *)"", 0, NSUTF8StringEncoding);
    return 0;
}
