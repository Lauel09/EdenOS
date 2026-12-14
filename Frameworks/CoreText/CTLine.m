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
#import <CoreText/CTFrame.h>
#import <CoreText/CTFramesetter.h>
#import "KTFont.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

/* Apple's values, read from the host framework: NSFont / CTForegroundColor. */
const CFStringRef kCTFontAttributeName = (CFStringRef)@"NSFont";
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
    CFIndex _offset;
    CFIndex _rangeLength;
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
    line->_rangeLength = -1;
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
    if (!line) return CFRangeMake(0, 0);
    return CFRangeMake(line->_offset, line->_rangeLength >= 0 ? line->_rangeLength : (CFIndex)[line->_string length]);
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

/* ---- single-line geometry ---- */

static void _EdenLineGlyphs(_EdenCTLine *line, unichar **charsOut, CGGlyph **glyphsOut, CGSize **advOut, NSUInteger *nOut) {
    NSUInteger n = [line->_string length];
    *charsOut = NULL; *glyphsOut = NULL; *advOut = NULL; *nOut = n;
    if (n == 0 || line->_font == NULL) return;
    unichar *chars = malloc(n * sizeof(unichar));
    CGGlyph *glyphs = malloc(n * sizeof(CGGlyph));
    CGSize *adv = calloc(n, sizeof(CGSize));
    if (chars && glyphs && adv) {
        [line->_string getCharacters:chars range:NSMakeRange(0, n)];
        [(KTFont *)line->_font getGlyphs:glyphs forCharacters:chars length:(unsigned)n];
        [(KTFont *)line->_font getAdvancements:adv forGlyphs:glyphs count:(unsigned)n];
        *charsOut = chars; *glyphsOut = glyphs; *advOut = adv;
        return;
    }
    free(chars); free(glyphs); free(adv);
}

CGFloat CTLineGetOffsetForStringIndex(CTLineRef lineRef, CFIndex charIndex, CGFloat *secondaryOffset) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line) return 0;
    unichar *chars; CGGlyph *glyphs; CGSize *adv; NSUInteger n;
    _EdenLineGlyphs(line, &chars, &glyphs, &adv, &n);
    if (charIndex < 0) charIndex = 0;
    if ((NSUInteger)charIndex > n) charIndex = (CFIndex)n;
    CGFloat off = 0;
    for (CFIndex i = 0; i < charIndex && adv; i++) off += adv[i].width;
    if (secondaryOffset) *secondaryOffset = off;
    free(chars); free(glyphs); free(adv);
    return off;
}

CFIndex CTLineGetStringIndexForPosition(CTLineRef lineRef, CGPoint position) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line) return 0;
    unichar *chars; CGGlyph *glyphs; CGSize *adv; NSUInteger n;
    _EdenLineGlyphs(line, &chars, &glyphs, &adv, &n);
    CGFloat x = 0;
    CFIndex result = (CFIndex)n;
    for (NSUInteger i = 0; i < n && adv; i++) {
        CGFloat w = adv[i].width;
        if (position.x < x + w / 2) { result = (CFIndex)i; break; }
        x += w;
    }
    free(chars); free(glyphs); free(adv);
    return line->_offset + result;
}

static CFAttributedStringRef _EdenAttrString(NSString *str, CTFontRef font, CGColorRef color) {
    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (font) CFDictionarySetValue(attrs, kCTFontAttributeName, font);
    if (color) CFDictionarySetValue(attrs, kCTForegroundColorAttributeName, color);
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, (CFStringRef)str, attrs);
    CFRelease(attrs);
    return as;
}

static CGFloat _EdenMeasureString(NSString *str, CTFontRef font, CGColorRef color) {
    CFAttributedStringRef as = _EdenAttrString(str, font, color);
    if (!as) return 0;
    CTLineRef l = CTLineCreateWithAttributedString(as);
    CFRelease(as);
    if (!l) return 0;
    CGFloat w = CTLineGetTypographicBounds(l, NULL, NULL, NULL);
    CFRelease(l);
    return w;
}

static NSString *_EdenTrimEnd(NSString *s) {
    NSUInteger n = [s length];
    while (n > 0) {
        unichar c = [s characterAtIndex:n - 1];
        if (c != ' ' && c != '\t') break;
        n--;
    }
    return [s substringToIndex:n];
}

static NSString *_EdenTrimStart(NSString *s) {
    NSUInteger n = [s length], i = 0;
    while (i < n) {
        unichar c = [s characterAtIndex:i];
        if (c != ' ' && c != '\t') break;
        i++;
    }
    return [s substringFromIndex:i];
}

CTLineRef CTLineCreateTruncatedLine(CTLineRef lineRef, double width, CTLineTruncationType truncationType, CTLineRef tokenLineRef) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    _EdenCTLine *token = (_EdenCTLine *)tokenLineRef;
    if (!line) return NULL;
    if (line->_width <= width) return (CTLineRef)[(id)line retain];
    NSUInteger n = [line->_string length];
    CGFloat tokenW = token ? token->_width : 0;
    CGFloat avail = (CGFloat)width - tokenW;
    if (avail < 0) return NULL;
    if (truncationType == kCTLineTruncationEnd) {
        CFIndex fit = 0;
        for (CFIndex k = 1; k <= (CFIndex)n; k++) {
            NSString *pre = [line->_string substringToIndex:(NSUInteger)k];
            if (_EdenMeasureString(pre, line->_font, line->_color) > avail) break;
            fit = k;
        }
        NSString *combined = _EdenTrimEnd([line->_string substringToIndex:(NSUInteger)fit]);
        if (token) combined = [combined stringByAppendingString:token->_string];
        CFAttributedStringRef as = _EdenAttrString(combined, line->_font, line->_color);
        CTLineRef result = as ? CTLineCreateWithAttributedString(as) : NULL;
        if (as) CFRelease(as);
        if (result) {
            ((_EdenCTLine *)result)->_offset = line->_offset;
            ((_EdenCTLine *)result)->_rangeLength = (CFIndex)[line->_string length];
        }
        return result;
    }
    CFIndex fit = 0;
    for (CFIndex k = 1; k <= (CFIndex)n; k++) {
        NSString *suf = [line->_string substringFromIndex:n - (NSUInteger)k];
        if (_EdenMeasureString(suf, line->_font, line->_color) > avail) break;
        fit = k;
    }
    NSString *combined;
    CFIndex pre = 0, suf = 0;
    if (truncationType == kCTLineTruncationStart)
        combined = [(token ? token->_string : @"") stringByAppendingString:_EdenTrimStart([line->_string substringFromIndex:n - (NSUInteger)fit])];
    else {
        CGFloat half = avail / 2;
        for (CFIndex k = 1; k <= (CFIndex)n; k++) {
            if (_EdenMeasureString([line->_string substringToIndex:(NSUInteger)k], line->_font, line->_color) > half) break;
            pre = k;
        }
        for (CFIndex k = 1; k <= (CFIndex)n - pre; k++) {
            if (_EdenMeasureString([line->_string substringFromIndex:n - (NSUInteger)k], line->_font, line->_color) > half) break;
            suf = k;
        }
        NSString *prestr = _EdenTrimEnd([line->_string substringToIndex:(NSUInteger)pre]);
        NSString *sufstr = _EdenTrimStart([line->_string substringFromIndex:n - (NSUInteger)suf]);
        if (token) combined = [[prestr stringByAppendingString:token->_string] stringByAppendingString:sufstr];
        else combined = [prestr stringByAppendingString:sufstr];
    }
    CFAttributedStringRef as = _EdenAttrString(combined, line->_font, line->_color);
    CTLineRef result = as ? CTLineCreateWithAttributedString(as) : NULL;
    if (as) CFRelease(as);
    if (result) {
        ((_EdenCTLine *)result)->_offset = line->_offset;
        ((_EdenCTLine *)result)->_rangeLength = (CFIndex)[line->_string length];
    }
    return result;
}

/* ---- framesetter / frame ---- */

static const CFArrayCallBacks _EdenNoRetainArrayCallBacks = {0, NULL, NULL, NULL, NULL};

@interface _EdenCTFrame : NSObject {
@public
    CFArrayRef _lines;
    CGPoint *_origins;
    CFIndex _count;
    CGPathRef _path;
    CFDictionaryRef _attrs;
    CFRange _stringRange;
    CFRange _visibleRange;
}
@end

@implementation _EdenCTFrame
-(void)dealloc {
    if (_lines) {
        CFIndex n = CFArrayGetCount(_lines);
        for (CFIndex i = 0; i < n; i++) [(id)CFArrayGetValueAtIndex(_lines, i) release];
        CFRelease(_lines);
    }
    if (_origins) free(_origins);
    if (_path) CGPathRelease(_path);
    if (_attrs) CFRelease(_attrs);
    [super dealloc];
}
@end

@interface _EdenCTFramesetter : NSObject {
@public
    CFAttributedStringRef _string;
}
@end

@implementation _EdenCTFramesetter
-(void)dealloc { if (_string) CFRelease(_string); [super dealloc]; }
@end

static CFIndex _EdenLayOutLines(CFAttributedStringRef str, CFRange range, CGFloat maxWidth,
    CGFloat maxHeight, CFMutableArrayRef lines, CGPoint *origins, CGFloat left, CGFloat top,
    CGFloat *maxWidthOut, CGFloat *lineHeightOut, CGFloat *firstAscOut, CGFloat *firstDescOut) {
    CFIndex pos = range.location, end = range.location + range.length;
    CFIndex count = 0;
    CGFloat maxW = 0, lineHeight = 0, firstAsc = 0, firstDesc = 0;
    while (pos < end) {
        CFIndex fit = pos;
        CFStringRef s = CFAttributedStringGetString(str);
        for (CFIndex k = pos + 1; k <= end; k++) {
            /* Trailing whitespace does not count against the line width when
               deciding where to break (matches the host's framesetter). */
            CFIndex measured = k;
            while (measured > pos) {
                UniChar c = CFStringGetCharacterAtIndex(s, measured - 1);
                if (c != ' ' && c != '\t') break;
                measured--;
            }
            if (measured == pos) { fit = k; continue; }
            CFAttributedStringRef sub = CFAttributedStringCreateWithSubstring(NULL, str, CFRangeMake(pos, measured - pos));
            if (!sub) break;
            CTLineRef l = CTLineCreateWithAttributedString(sub);
            CFRelease(sub);
            CGFloat w = l ? CTLineGetTypographicBounds(l, NULL, NULL, NULL) : 0;
            if (l) CFRelease(l);
            if (w > maxWidth) break;
            fit = k;
        }
        if (fit == pos) fit = pos + 1;
        CFIndex brk = pos;
        if (fit < end) {
            for (CFIndex i = fit; i > pos; i--) {
                UniChar c = CFStringGetCharacterAtIndex(s, i - 1);
                if (c == ' ' || c == '\t' || c == '\n') { brk = i; break; }
            }
        }
        if (brk == pos) brk = fit;
        CFAttributedStringRef sub = CFAttributedStringCreateWithSubstring(NULL, str, CFRangeMake(pos, brk - pos));
        CTLineRef l = sub ? CTLineCreateWithAttributedString(sub) : NULL;
        if (sub) CFRelease(sub);
        if (!l) break;
        CGFloat asc = 0, desc = 0, lead = 0;
        CGFloat w = CTLineGetTypographicBounds(l, &asc, &desc, &lead);
        /* Host framesetter (measured, tools/tests/F20-offscreen): line origins
           are integers, the step is round(asc)+round(desc)+round(lead) of the
           first line, and the first origin is top-round(asc). */
        if (count == 0) {
            /* Host rule (F20 probes, out/F20/ctfit.txt): fonts whose
               ascent+descent+leading equals the point size exactly
               (Helvetica/Courier/Times/SF at every size) get an effective
               ascent of ascent + 0.2*size in framesetter layout; all other
               fonts use the plain metrics. */
            CGFloat fontSize = CTFontGetSize(((_EdenCTLine *)l)->_font);
            CGFloat effAsc = asc;
            if (fontSize > 0 && fabs((asc + desc + lead) - fontSize) <= 1e-4 * fontSize)
                effAsc = asc + 0.2 * fontSize;
            firstAsc = round(effAsc); firstDesc = desc;
            lineHeight = firstAsc + round(desc) + round(lead);
            if (lineHeight <= 0) lineHeight = 1;
        }
        if (maxHeight > 0 && (count + 1) * lineHeight > maxHeight) { CFRelease(l); break; }
        ((_EdenCTLine *)l)->_offset = pos;
        CFArrayAppendValue(lines, l);
        if (origins) origins[count] = CGPointMake(left, top - firstAsc - count * lineHeight);
        /* The host's suggested width drops each line's trailing whitespace. */
        CFIndex trimmed = brk;
        while (trimmed > pos) {
            UniChar c = CFStringGetCharacterAtIndex(s, trimmed - 1);
            if (c != ' ' && c != '\t') break;
            trimmed--;
        }
        CGFloat lineW = w;
        if (trimmed < brk) {
            CFAttributedStringRef tsub = CFAttributedStringCreateWithSubstring(NULL, str, CFRangeMake(pos, trimmed - pos));
            CTLineRef tl = tsub ? CTLineCreateWithAttributedString(tsub) : NULL;
            if (tsub) CFRelease(tsub);
            if (tl) { lineW = CTLineGetTypographicBounds(tl, NULL, NULL, NULL); CFRelease(tl); }
        }
        if (lineW > maxW) maxW = lineW;
        pos = brk;
        count++;
    }
    if (maxWidthOut) *maxWidthOut = maxW;
    if (lineHeightOut) *lineHeightOut = lineHeight;
    if (firstAscOut) *firstAscOut = firstAsc;
    if (firstDescOut) *firstDescOut = firstDesc;
    return count;
}

CFTypeID CTFrameGetTypeID(void) { return (CFTypeID)12; }
CFTypeID CTFramesetterGetTypeID(void) { return (CFTypeID)13; }

CTFramesetterRef CTFramesetterCreateWithAttributedString(CFAttributedStringRef string) {
    if (!string) return NULL;
    _EdenCTFramesetter *fs = [[_EdenCTFramesetter alloc] init];
    fs->_string = (CFAttributedStringRef)CFRetain(string);
    return (CTFramesetterRef)fs;
}

CTFramesetterRef CTFramesetterRetain(CTFramesetterRef ref) { return ref ? (CTFramesetterRef)[(id)ref retain] : NULL; }
void CTFramesetterRelease(CTFramesetterRef ref) { if (ref) [(id)ref release]; }
CTFrameRef CTFrameRetain(CTFrameRef ref) { return ref ? (CTFrameRef)[(id)ref retain] : NULL; }
void CTFrameRelease(CTFrameRef ref) { if (ref) [(id)ref release]; }

CTTypesetterRef CTFramesetterGetTypesetter(CTFramesetterRef framesetter) {
    static int warned = 0;
    if (!warned) { warned = 1; fprintf(stderr, "[EDEN-UNIMPL] CTFramesetterGetTypesetter: no CTTypesetter implementation\n"); }
    return NULL;
}

CGSize CTFramesetterSuggestFrameSizeWithConstraints(CTFramesetterRef framesetterRef, CFRange stringRange,
    CFDictionaryRef frameAttributes, CGSize constraints, CFRange *fitRange) {
    _EdenCTFramesetter *fs = (_EdenCTFramesetter *)framesetterRef;
    if (!fs) { if (fitRange) *fitRange = CFRangeMake(0, 0); return CGSizeZero; }
    CFIndex total = CFAttributedStringGetLength(fs->_string);
    if (stringRange.length == 0) stringRange = CFRangeMake(0, total);
    if (stringRange.location < 0) stringRange.location = 0;
    if (stringRange.location + stringRange.length > total) stringRange.length = total - stringRange.location;
    CGFloat maxW = constraints.width > 0 ? constraints.width : 1e9;
    CGFloat maxH = constraints.height > 0 ? constraints.height : 0;
    CFMutableArrayRef lines = CFArrayCreateMutable(NULL, 0, &_EdenNoRetainArrayCallBacks);
    CGFloat contentW = 0, lineHeight = 0, firstAsc = 0, firstDesc = 0;
    CFIndex n = _EdenLayOutLines(fs->_string, stringRange, maxW, maxH, lines, NULL, 0, 0, &contentW, &lineHeight, &firstAsc, &firstDesc);
    /* Host suggested height: first-line ascent (rounded) + (n-1) steps +
       last-line descent, rounded up (measured, F20 host probes). */
    CGFloat height = n > 0 ? (n - 1) * lineHeight + firstAsc + ceil(firstDesc) : 0;
    CFIndex fit = 0;
    if (constraints.height > 0) {
        CFIndex maxLines = lineHeight > 0 ? (CFIndex)(constraints.height / lineHeight) : n;
        if (maxLines > n) maxLines = n;
        for (CFIndex i = 0; i < maxLines; i++) {
            CTLineRef l = (CTLineRef)CFArrayGetValueAtIndex(lines, i);
            CFRange r = CTLineGetStringRange(l);
            fit = r.location + r.length;
        }
        if (height > constraints.height) height = constraints.height;
    } else fit = stringRange.location + stringRange.length;
    if (fitRange) *fitRange = CFRangeMake(stringRange.location, fit - stringRange.location);
    CFIndex cnt = CFArrayGetCount(lines);
    for (CFIndex i = 0; i < cnt; i++) [(id)CFArrayGetValueAtIndex(lines, i) release];
    CFRelease(lines);
    if (contentW > maxW) contentW = maxW;
    return CGSizeMake(contentW, height);
}

CTFrameRef CTFramesetterCreateFrame(CTFramesetterRef framesetterRef, CFRange stringRange,
    CGPathRef path, CFDictionaryRef frameAttributes) {
    _EdenCTFramesetter *fs = (_EdenCTFramesetter *)framesetterRef;
    if (!fs) return NULL;
    CFIndex total = CFAttributedStringGetLength(fs->_string);
    if (stringRange.length == 0) stringRange = CFRangeMake(0, total);
    if (stringRange.location < 0) stringRange.location = 0;
    if (stringRange.location + stringRange.length > total) stringRange.length = total - stringRange.location;
    CGRect rect = path ? CGPathGetBoundingBox(path) : CGRectZero;
    CGFloat maxW = rect.size.width > 0 ? rect.size.width : 1e9;
    CGFloat maxH = rect.size.height > 0 ? rect.size.height : 0;
    CFMutableArrayRef lines = CFArrayCreateMutable(NULL, 0, &_EdenNoRetainArrayCallBacks);
    CGPoint *origins = stringRange.length > 0 ? calloc((size_t)stringRange.length, sizeof(CGPoint)) : NULL;
    CGFloat contentW = 0, lineHeight = 0;
    CFIndex n = _EdenLayOutLines(fs->_string, stringRange, maxW, maxH, lines, origins,
        rect.origin.x, rect.origin.y + rect.size.height, &contentW, &lineHeight, NULL, NULL);
    _EdenCTFrame *frame = [[_EdenCTFrame alloc] init];
    frame->_lines = lines;
    frame->_origins = origins;
    frame->_count = n;
    frame->_path = path ? CGPathCreateCopy(path) : NULL;
    frame->_attrs = frameAttributes ? (CFDictionaryRef)CFRetain(frameAttributes) : NULL;
    frame->_stringRange = stringRange;
    if (n > 0) {
        CFRange first = CTLineGetStringRange((CTLineRef)CFArrayGetValueAtIndex(lines, 0));
        CFRange last = CTLineGetStringRange((CTLineRef)CFArrayGetValueAtIndex(lines, n - 1));
        frame->_visibleRange = CFRangeMake(first.location, last.location + last.length - first.location);
    } else frame->_visibleRange = CFRangeMake(stringRange.location, 0);
    return (CTFrameRef)frame;
}

CFArrayRef CTFrameGetLines(CTFrameRef frameRef) { _EdenCTFrame *f = (_EdenCTFrame *)frameRef; return f ? f->_lines : NULL; }

void CTFrameGetLineOrigins(CTFrameRef frameRef, CFRange range, CGPoint origins[]) {
    _EdenCTFrame *f = (_EdenCTFrame *)frameRef;
    if (!f || !origins) return;
    if (range.location < 0) range.location = 0;
    if (range.length == 0) range.length = f->_count - range.location;
    if (range.location + range.length > f->_count) range.length = f->_count - range.location;
    for (CFIndex i = 0; i < range.length; i++) origins[i] = f->_origins[range.location + i];
}

CGPathRef CTFrameGetPath(CTFrameRef frameRef) { _EdenCTFrame *f = (_EdenCTFrame *)frameRef; return f ? f->_path : NULL; }
CFRange CTFrameGetStringRange(CTFrameRef frameRef) { _EdenCTFrame *f = (_EdenCTFrame *)frameRef; return f ? f->_stringRange : CFRangeMake(0, 0); }
CFRange CTFrameGetVisibleStringRange(CTFrameRef frameRef) { _EdenCTFrame *f = (_EdenCTFrame *)frameRef; return f ? f->_visibleRange : CFRangeMake(0, 0); }
CFDictionaryRef CTFrameGetFrameAttributes(CTFrameRef frameRef) { _EdenCTFrame *f = (_EdenCTFrame *)frameRef; return f ? f->_attrs : NULL; }
