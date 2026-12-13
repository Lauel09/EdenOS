/* CTLine: single-style line laid out from an attributed string.
   Apple model (SDK CTLine.h): CTLineCreateWithAttributedString typesets the
   string using kCTFontAttributeName / kCTForegroundColorAttributeName;
   CTLineGetTypographicBounds returns the advance width and fills
   ascent/descent/leading; CTLineDraw draws the glyphs at the current text
   position (origin of user space after the caller's CTM).  This original
   implementation measures with the font's real glyph advances and draws via
   CGContextShowTextAtPoint (the ravyn text path), matching that model for
   the single-run case.  Unimplemented shaping features log once instead of
   silently succeeding. */
#import <CoreText/CTLine.h>
#import <CoreText/CTFont.h>
#import "KTFont.h"
#include <stdio.h>
#include <string.h>

const CFStringRef kCTFontAttributeName = (CFStringRef)@"CTFont";
const CFStringRef kCTForegroundColorAttributeName = (CFStringRef)@"CTForegroundColor";

@interface _EdenCTRun : NSObject {
@public
    CFRange _range;
    CTFontRef _font;
    CGColorRef _color;
    NSUInteger _glyphCount;
}
@end

@implementation _EdenCTRun
-(void)dealloc {
    if (_font) [(id)_font release];
    if (_color) CGColorRelease(_color);
    [super dealloc];
}
@end

@interface _EdenCTLine : NSObject {
@public
    NSString *_string;
    CTFontRef _font;
    CGColorRef _color;
    _EdenCTRun *_run;
    CGFloat _width, _ascent, _descent, _leading;
}
@end

@implementation _EdenCTLine
-(void)dealloc {
    [_string release];
    if (_font) [(id)_font release];
    if (_color) CGColorRelease(_color);
    [_run release];
    [super dealloc];
}
-(void)measure {
    _ascent = CTFontGetAscent(_font);
    _descent = CTFontGetDescent(_font);
    _leading = CTFontGetLeading(_font);
    NSUInteger n = [_string length];
    _run->_glyphCount = n;
    _width = 0;
    if (n) {
        unichar *chars = (unichar *)malloc(n * sizeof(unichar));
        CGGlyph *glyphs = (CGGlyph *)malloc(n * sizeof(CGGlyph));
        CGSize *adv = (CGSize *)calloc(n, sizeof(CGSize));
        if (chars && glyphs && adv) {
            [_string getCharacters:chars range:NSMakeRange(0, n)];
            [(KTFont *)_font getGlyphs:glyphs forCharacters:chars length:(unsigned)n];
            [(KTFont *)_font getAdvancements:adv forGlyphs:glyphs count:(unsigned)n];
            for (NSUInteger i = 0; i < n; i++) _width += adv[i].width;
        }
        free(chars); free(glyphs); free(adv);
    }
}
@end

CTLineRef CTLineCreateWithAttributedString(CFAttributedStringRef attributed) {
    if (attributed == NULL) return NULL;
    _EdenCTLine *line = [[_EdenCTLine alloc] init];
    CFStringRef raw = CFAttributedStringGetString(attributed);
    line->_string = raw ? [(NSString *)raw copy] : [@"" copy];
    id fontObj = nil, colorObj = nil;
    if (CFAttributedStringGetLength(attributed) > 0) {
        fontObj = (id)CFAttributedStringGetAttribute(attributed, 0, kCTFontAttributeName, NULL);
        colorObj = (id)CFAttributedStringGetAttribute(attributed, 0, kCTForegroundColorAttributeName, NULL);
    }
    if (fontObj) line->_font = (CTFontRef)[(id)fontObj retain];
    else {
        static int warned = 0;
        if (!warned) { warned = 1; fprintf(stderr, "[EDEN-UNIMPL] CTLineCreateWithAttributedString no CTFont attr, using Helvetica 12\n"); }
        line->_font = CTFontCreateWithName((CFStringRef)@"Helvetica", 12, NULL);
    }
    if (colorObj) line->_color = (CGColorRef)CFRetain(colorObj);
    line->_run = [[_EdenCTRun alloc] init];
    line->_run->_range = CFRangeMake(0, (CFIndex)[line->_string length]);
    line->_run->_font = line->_font ? (CTFontRef)[(id)line->_font retain] : NULL;
    line->_run->_color = line->_color ? (CGColorRef)CGColorRetain(line->_color) : NULL;
    [line measure];
    return (CTLineRef)line;
}

CGFloat CTLineGetTypographicBounds(CTLineRef lineRef, CGFloat *ascent, CGFloat *descent, CGFloat *leading) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line) return 0;
    if (ascent) *ascent = line->_ascent;
    if (descent) *descent = line->_descent;
    if (leading) *leading = line->_leading;
    return line->_width;
}

void CTLineDraw(CTLineRef lineRef, CGContextRef ctx) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line || !ctx || !line->_font) return;
    NSUInteger n = [line->_string length];
    if (n == 0) return;
    unichar *chars = (unichar *)malloc(n * sizeof(unichar));
    CGGlyph *glyphs = (CGGlyph *)malloc(n * sizeof(CGGlyph));
    CGSize *adv = (CGSize *)malloc(n * sizeof(CGSize));
    if (chars && glyphs && adv) {
        [line->_string getCharacters:chars range:NSMakeRange(0, n)];
        [(KTFont *)line->_font getGlyphs:glyphs forCharacters:chars length:(unsigned)n];
        [(KTFont *)line->_font getAdvancements:adv forGlyphs:glyphs count:(unsigned)n];
        CGContextSaveGState(ctx);
        if (line->_color) CGContextSetFillColorWithColor(ctx, line->_color);
        CGFontRef cgFont = [(KTFont *)line->_font cgFont];
        if (cgFont) CGContextSetFont(ctx, cgFont);
        CGContextSetFontSize(ctx, CTFontGetSize(line->_font));
        CGContextShowGlyphsWithAdvances(ctx, glyphs, adv, (unsigned)n);
        CGContextRestoreGState(ctx);
    }
    free(chars); free(glyphs); free(adv);
}

CFRange CTLineGetStringRange(CTLineRef lineRef) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    return line ? CFRangeMake(0, (CFIndex)[line->_string length]) : CFRangeMake(0, 0);
}

size_t CTLineGetRunCount(CTLineRef lineRef) {
    return lineRef ? 1 : 0;
}

CTRunRef CTLineGetRunWithGlyphIndex(CTLineRef lineRef, size_t glyphIndex) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line) return NULL;
    return (CTRunRef)CFRetain(line->_run);
}

CFTypeID CTLineGetTypeID(void) { return (CFTypeID)11; }
CTLineRef CTLineRetain(CTLineRef line) { return line ? (CTLineRef)CFRetain(line) : NULL; }
void CTLineRelease(CTLineRef line) { if (line) CFRelease(line); }

size_t CTRunGetGlyphCount(CTRunRef runRef) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    return run ? run->_glyphCount : 0;
}
CFRange CTRunGetStringRange(CTRunRef runRef) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    return run ? run->_range : CFRangeMake(0, 0);
}
CFDictionaryRef CTRunGetAttributes(CTRunRef runRef) {
    static int warned = 0;
    if (!warned) { warned = 1; fprintf(stderr, "[EDEN-UNIMPL] CTRunGetAttributes returns empty dict\n"); }
    return (CFDictionaryRef)[NSDictionary dictionary];
}
CTRunRef CTRunRetain(CTRunRef run) { return run ? (CTRunRef)CFRetain(run) : NULL; }
void CTRunRelease(CTRunRef run) { if (run) CFRelease(run); }
