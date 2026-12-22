// SPDX-License-Identifier: MPL-2.0
// Host-only GPOS check: Apple CGFont supplies the font and the glyph mapping,
// our KTShaping supplies the pair adjustments. The line sums at 17 pt must
// equal the host golden widths of the same strings (F128-gate.sh compares
// them), which pins the table parsing without a guest boot.
// Usage: F128-gpos-check <font.ttf>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>
#import "KTShaping.h"

static void check(CGFontRef font, CTFontRef ct, const char *word) {
    CFStringRef s = CFStringCreateWithCString(NULL, word, kCFStringEncodingUTF8);
    CFIndex n = CFStringGetLength(s);
    UniChar *chars = calloc((size_t)n, sizeof(UniChar));
    CFStringGetCharacters(s, CFRangeMake(0, n), chars);
    CGGlyph *glyphs = calloc((size_t)n, sizeof(CGGlyph));
    int *advances = calloc((size_t)n, sizeof(int));
    int *adjustments = calloc((size_t)n, sizeof(int));
    if (CTFontGetGlyphsForCharacters(ct, chars, glyphs, n)) {
        CGFontGetGlyphAdvances(font, glyphs, (unsigned)n, advances);
        KTGetGPOSKerning(font, glyphs, (unsigned)n, adjustments);
        long sum = 0;
        for (CFIndex i = 0; i < n; i++) sum += advances[i] + adjustments[i];
        printf("%s: pts@17=%.4f\n", word, sum * 17.0 / CGFontGetUnitsPerEm(font));
        printf("%s.glyphs:", word);
        for (CFIndex i = 0; i < n; i++) printf(" %u%+d", glyphs[i], adjustments[i]);
        printf("\n");
    }
    free(chars); free(glyphs); free(advances); free(adjustments);
    CFRelease(s);
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <font.ttf>\n", argv[0]); return 2; }
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSData *data = [NSData dataWithContentsOfFile:[NSString stringWithUTF8String:argv[1]]];
    CGDataProviderRef provider = CGDataProviderCreateWithCFData((CFDataRef)data);
    CGFontRef font = CGFontCreateWithDataProvider(provider);
    if (font == NULL) { fprintf(stderr, "cannot load font\n"); return 2; }
    CTFontRef ct = CTFontCreateWithGraphicsFont(font, 17, NULL, NULL);
    check(font, ct, "Wol");
    check(font, ct, "AVATAR To. Wol");
    check(font, ct, "office ffi fi");
    CFRelease(ct);
    CGFontRelease(font);
    CGDataProviderRelease(provider);
    [pool release];
    return 0;
}
