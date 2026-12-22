// SPDX-License-Identifier: MPL-2.0
// Host probe: CTFrame baseline spacing vs font size and font.
#include <CoreText/CoreText.h>
#include <stdio.h>

static void probe(CTFontRef f, const char *name, int sz) {
    CFMutableDictionaryRef at = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(at, kCTFontAttributeName, f);
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, CFSTR("The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog."), at);
    CTFramesetterRef fs = CTFramesetterCreateWithAttributedString(as);
    CGMutablePathRef p = CGPathCreateMutable();
    CGPathAddRect(p, NULL, CGRectMake(0, 0, 200, 400));
    CTFrameRef fr = CTFramesetterCreateFrame(fs, CFRangeMake(0, CFAttributedStringGetLength(as)), p, NULL);
    CFArrayRef lines = CTFrameGetLines(fr);
    CFIndex n = CFArrayGetCount(lines);
    CGPoint o[4];
    if (n > 4) n = 4;
    CTFrameGetLineOrigins(fr, CFRangeMake(0, n), o);
    printf("%s sz=%d asc=%.2f desc=%.2f lead=%.2f", name, sz, CTFontGetAscent(f), CTFontGetDescent(f), CTFontGetLeading(f));
    for (CFIndex i = 0; i < n; i++) printf(" y%ld=%.1f", (long)i, o[i].y);
    if (n >= 2) printf(" H=%.1f", o[0].y - o[1].y);
    printf("\n");
    CFRelease(fr); CGPathRelease(p); CFRelease(fs); CFRelease(as); CFRelease(at);
}

int main(void) {
    const char *fonts[] = {"Helvetica", "Times", "Courier", "HelveticaNeue", NULL};
    for (int fi = 0; fonts[fi]; fi++)
        for (int sz = 9; sz <= 30; sz++)
            probe(CTFontCreateWithName((CFStringRef)[NSString stringWithUTF8String:fonts[fi]], sz, NULL), fonts[fi], sz);
    return 0;
}
