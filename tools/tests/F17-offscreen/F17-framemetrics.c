// SPDX-License-Identifier: MPL-2.0
// Host probe: infer CTFrame line-origin spacing from font metrics.
#include <CoreText/CoreText.h>
#include <stdio.h>

int main(void) {
    for (int sz = 12; sz <= 48; sz *= 2) {
        CTFontRef f = CTFontCreateWithName(CFSTR("Helvetica"), sz, NULL);
        printf("size=%d asc=%.3f desc=%.3f lead=%.3f xh=%.3f cap=%.3f lineH=%.3f\n", sz,
            CTFontGetAscent(f), CTFontGetDescent(f), CTFontGetLeading(f),
            CTFontGetXHeight(f), CTFontGetCapHeight(f),
            CTFontGetAscent(f) + CTFontGetDescent(f) + CTFontGetLeading(f));
        CFRelease(f);
    }
    for (int sz = 12; sz <= 48; sz *= 2) {
        CTFontRef f = CTFontCreateWithName(CFSTR("Helvetica"), sz, NULL);
        CFMutableDictionaryRef at = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(at, kCTFontAttributeName, f);
        CFAttributedStringRef as = CFAttributedStringCreate(NULL, CFSTR("The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog."), at);
        CTFramesetterRef fs = CTFramesetterCreateWithAttributedString(as);
        CGMutablePathRef p = CGPathCreateMutable();
        CGPathAddRect(p, NULL, CGRectMake(0, 0, 120, 200));
        CTFrameRef fr = CTFramesetterCreateFrame(fs, CFRangeMake(0, CFAttributedStringGetLength(as)), p, NULL);
        CFArrayRef lines = CTFrameGetLines(fr);
        CFIndex n = CFArrayGetCount(lines);
        CGPoint o[16];
        if (n > 16) n = 16;
        CTFrameGetLineOrigins(fr, CFRangeMake(0, n), o);
        printf("frame size=%d n=%ld", sz, (long)n);
        for (CFIndex i = 0; i < n; i++) printf(" y%ld=%.3f", (long)i, o[i].y);
        printf("\n");
        for (CFIndex i = 0; i < n; i++) {
            CTLineRef l = CFArrayGetValueAtIndex(lines, i);
            CGFloat a, d, g;
            CTLineGetTypographicBounds(l, &a, &d, &g);
            printf("  line%ld asc=%.3f desc=%.3f lead=%.3f\n", (long)i, a, d, g);
        }
        CFRelease(fr); CGPathRelease(p); CFRelease(fs); CFRelease(as); CFRelease(at); CFRelease(f);
    }
    return 0;
}
