// SPDX-License-Identifier: MPL-2.0
// Host probe: how CTFrame places the first baseline (path origin/height, empty text).
#include <CoreText/CoreText.h>
#include <stdio.h>

static void run(CGRect r, const char *txt, int sz) {
    CTFontRef f = CTFontCreateWithName(CFSTR("Helvetica"), sz, NULL);
    CFMutableDictionaryRef at = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(at, kCTFontAttributeName, f);
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, (CFStringRef)[NSString stringWithUTF8String:txt], at);
    CTFramesetterRef fs = CTFramesetterCreateWithAttributedString(as);
    CGMutablePathRef p = CGPathCreateMutable();
    CGPathAddRect(p, NULL, r);
    CTFrameRef fr = CTFramesetterCreateFrame(fs, CFRangeMake(0, CFAttributedStringGetLength(as)), p, NULL);
    CFArrayRef lines = CTFrameGetLines(fr);
    CFIndex n = CFArrayGetCount(lines);
    CGPoint o[4];
    if (n > 4) n = 4;
    CTFrameGetLineOrigins(fr, CFRangeMake(0, n), o);
    printf("rect=(%.0f,%.0f,%.0f,%.0f) sz=%d n=%ld", r.origin.x, r.origin.y, r.size.width, r.size.height, sz, (long)n);
    for (CFIndex i = 0; i < n; i++) printf(" y%ld=%.4f", (long)i, o[i].y);
    printf("\n");
    CFRelease(fr); CGPathRelease(p); CFRelease(fs); CFRelease(as); CFRelease(at); CFRelease(f);
}

int main(void) {
    run(CGRectMake(0, 0, 200, 200), "Hello world", 24);
    run(CGRectMake(0, 50, 200, 200), "Hello world", 24);
    run(CGRectMake(0, 0, 200, 1000), "Hello world", 24);
    run(CGRectMake(0, 0, 200, 50), "Hello world", 24);
    run(CGRectMake(0, 0, 200, 200), "", 24);
    run(CGRectMake(0, 0, 200, 200), "H", 24);
    run(CGRectMake(10, 10, 200, 200), "Hello world", 24);
    run(CGRectMake(0, 0, 200, 200), "Hello world", 11);
    return 0;
}
