/* SPDX-License-Identifier: MPL-2.0 */
/* F17 CoreText layout probe: font metrics, CTLine bounds/offsets/truncation,
   CTFramesetter suggest + frame lines/origins. Optional entry points are
   resolved with dlsym so the probe links and runs before they exist in the
   guest; each prints present=0/1 plus values when present. */
#import <CoreText/CoreText.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <dlfcn.h>

static void *sym(const char *name) { return dlsym(RTLD_DEFAULT, name); }

static CFAttributedStringRef make_attr(CTFontRef font, CFStringRef str)
{
    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (font) CFDictionarySetValue(attrs, kCTFontAttributeName, font);
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, str, attrs);
    CFRelease(attrs);
    return as;
}

int main(void)
{
    printf("CTP-BEGIN\n"); fflush(stdout);
    CTFontRef font = CTFontCreateWithName((CFStringRef)@"Helvetica", 24, NULL);
    printf("CTP font=%d size=%.3f glyphs=%lu asc=%.3f desc=%.3f lead=%.3f\n",
        font?1:0, font?CTFontGetSize(font):0.0,
        font?(unsigned long)CTFontGetGlyphCount(font):0UL,
        font?CTFontGetAscent(font):0.0, font?CTFontGetDescent(font):0.0,
        font?CTFontGetLeading(font):0.0);

    CFAttributedStringRef as = make_attr(font, (CFStringRef)@"Hello, World!");
    CTLineRef line = as ? CTLineCreateWithAttributedString(as) : NULL;
    CGFloat asc=0, desc=0, lead=0;
    CGFloat w = line ? CTLineGetTypographicBounds(line, &asc, &desc, &lead) : 0;
    CFRange sr = line ? CTLineGetStringRange(line) : CFRangeMake(0,0);
    printf("CTP line=%d width=%.3f asc=%.3f desc=%.3f lead=%.3f range=%ld,%ld\n",
        line?1:0, w, asc, desc, lead, (long)sr.location, (long)sr.length);

    CGFloat (*offsetFor)(CTLineRef, CFIndex, CGFloat *) = sym("CTLineGetOffsetForStringIndex");
    CFIndex (*indexFor)(CTLineRef, CGPoint) = sym("CTLineGetStringIndexForPosition");
    printf("CTP opt offset=%d indexFor=%d\n", offsetFor!=NULL, indexFor!=NULL);
    if (line && offsetFor) {
        CFIndex idx[3] = {0, 5, 12};
        for (int i = 0; i < 3; i++) {
            CGFloat sec = -1;
            CGFloat off = offsetFor(line, idx[i], &sec);
            printf("CTP offset i=%ld off=%.3f sec=%.3f\n", (long)idx[i], off, sec);
        }
    }
    if (line && indexFor) {
        CGPoint pts[2] = {{0,0},{20,0}};
        for (int i = 0; i < 2; i++)
            printf("CTP indexAt x=%.1f idx=%ld\n", pts[i].x, (long)indexFor(line, pts[i]));
    }

    CTLineRef (*truncated)(CTLineRef, double, int, CTLineRef) = sym("CTLineCreateTruncatedLine");
    printf("CTP opt truncated=%d\n", truncated!=NULL);
    if (line && truncated) {
        CTLineRef token = CTLineCreateWithAttributedString(make_attr(font, (CFStringRef)@"..."));
        double twidths[2] = {60.0, 100.0};
        for (int t = 0; t <= 2; t++) {
            for (int wi = 0; wi < 2; wi++) {
                CTLineRef tl = truncated(line, twidths[wi], t, token);
                if (tl) {
                    CGFloat tw = CTLineGetTypographicBounds(tl, NULL, NULL, NULL);
                    CFRange tr = CTLineGetStringRange(tl);
                    printf("CTP trunc t=%d w=%.0f width=%.3f range=%ld,%ld\n",
                        t, twidths[wi], tw, (long)tr.location, (long)tr.length);
                    CFRelease(tl);
                } else printf("CTP trunc t=%d w=%.0f null\n", t, twidths[wi]);
            }
        }
        if (token) CFRelease(token);
    }

    const void *(*fsCreate)(CFAttributedStringRef) = sym("CTFramesetterCreateWithAttributedString");
    CGSize (*fsSuggest)(const void *, CFRange, CFDictionaryRef, CGSize, CFRange *) = sym("CTFramesetterSuggestFrameSizeWithConstraints");
    const void *(*fsFrame)(const void *, CFRange, CGPathRef, CFDictionaryRef) = sym("CTFramesetterCreateFrame");
    CFArrayRef (*frameLines)(const void *) = sym("CTFrameGetLines");
    void (*frameOrigins)(const void *, CFRange, CGPoint *) = sym("CTFrameGetLineOrigins");
    CFRange (*frameVisible)(const void *) = sym("CTFrameGetVisibleStringRange");
    printf("CTP opt framesetter=%d suggest=%d frame=%d lines=%d origins=%d visible=%d\n",
        fsCreate!=NULL, fsSuggest!=NULL, fsFrame!=NULL, frameLines!=NULL,
        frameOrigins!=NULL, frameVisible!=NULL);

    CFAttributedStringRef longText = make_attr(font,
        (CFStringRef)@"The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog.");
    if (longText && fsCreate && fsSuggest && fsFrame && frameLines && frameOrigins && frameVisible) {
        const void *fs = fsCreate(longText);
        CFRange fit = CFRangeMake(0,0);
        CGSize sz = fsSuggest(fs, CFRangeMake(0, CFAttributedStringGetLength(longText)),
            NULL, CGSizeMake(120, 200), &fit);
        printf("CTP suggest w=%.3f h=%.3f fit=%ld,%ld\n", sz.width, sz.height, (long)fit.location, (long)fit.length);
        CGMutablePathRef path = CGPathCreateMutable();
        CGPathAddRect(path, NULL, CGRectMake(0,0,120,200));
        const void *frame = fsFrame(fs, CFRangeMake(0, CFAttributedStringGetLength(longText)), path, NULL);
        CFArrayRef lines = frame ? frameLines(frame) : NULL;
        CFIndex n = lines ? CFArrayGetCount(lines) : 0;
        CFRange vis = frame ? frameVisible(frame) : CFRangeMake(0,0);
        printf("CTP frame=%d lines=%ld visible=%ld,%ld\n", frame!=NULL, (long)n, (long)vis.location, (long)vis.length);
        CGPoint origins[32];
        if (n > 32) n = 32;
        if (frame && n) frameOrigins(frame, CFRangeMake(0, n), origins);
        for (CFIndex i = 0; i < n; i++) {
            CTLineRef l = (CTLineRef)CFArrayGetValueAtIndex(lines, i);
            CGFloat lw = CTLineGetTypographicBounds(l, NULL, NULL, NULL);
            CFRange lr = CTLineGetStringRange(l);
            printf("CTP fline %ld w=%.3f range=%ld,%ld origin=%.3f,%.3f\n",
                (long)i, lw, (long)lr.location, (long)lr.length, origins[i].x, origins[i].y);
        }
        CGPathRelease(path);
        if (frame) CFRelease(frame);
        CFRelease(fs);
    }
    if (longText) CFRelease(longText);
    if (line) CFRelease(line);
    if (as) CFRelease(as);
    if (font) CFRelease(font);
    printf("CTP-END\n"); fflush(stdout);
    return 0;
}
