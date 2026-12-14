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
#import <CoreText/CTTypesetter.h>
#import <CoreText/CTStringAttributes.h>
#import <CoreText/CTTextTab.h>
#import <CoreText/CTInternal.h>
#import "KTFont.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

static CFAttributedStringRef _EdenAttrString(NSString *str, CTFontRef font, CGColorRef color);
static CGFloat _EdenMeasureString(NSString *str, CTFontRef font, CGColorRef color);

@interface _EdenCTRun : NSObject {
@public
    CFRange _range;
    CTFontRef _font;
    CGColorRef _color;
    NSUInteger _glyphCount;
    CGGlyph *_glyphs;
    CGSize *_advances;
    CGPoint *_positions;
    CFIndex *_indices;
    CTRunStatus _status;
    CGFloat _width, _ascent, _descent, _leading;
}
@end

@implementation _EdenCTRun
-(void)dealloc {
    if (_font) [(id)_font release];
    if (_color) CGColorRelease(_color);
    free(_glyphs); free(_advances); free(_positions); free(_indices);
    [super dealloc];
}
@end

@interface _EdenCTLine : NSObject {
@public
    NSString *_string;
    CFAttributedStringRef _attributed;
    CTFontRef _font;
    CGColorRef _color;
    _EdenCTRun *_run;
    CFArrayRef _runs;
    CGFloat _width, _ascent, _descent, _leading;
    CGFloat _trailingWhitespace;
    CFIndex _offset;
    CFIndex _rangeLength;
}
@end

@interface _EdenCTLine (Measure)
-(void)measure;
@end

@implementation _EdenCTLine
-(void)dealloc {
    [_string release];
    if (_attributed) CFRelease(_attributed);
    if (_font) [(id)_font release];
    if (_color) CGColorRelease(_color);
    [_run release];
    if (_runs) CFRelease(_runs);
    [super dealloc];
}
@end

/* Default line tab interval when there is no paragraph style (Apple's
   documented kCTParagraphStyleSpecifierDefaultTabInterval default). */
#define EDEN_DEFAULT_TAB_INTERVAL 28.0

/* Advances of the line's characters in logical order, with tab stops
   resolved against the running position (host-measured: a tab advances to
   the next multiple of the tab interval). */
static void _EdenAdvancesForLine(_EdenCTLine *line, unichar **charsOut, CGGlyph **glyphsOut, CGSize **advOut, NSUInteger *nOut) {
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
        CGFloat pos = 0;
        for (NSUInteger i = 0; i < n; i++) {
            if (chars[i] == '\t') {
                CGFloat next = (floor(pos / EDEN_DEFAULT_TAB_INTERVAL) + 1) * EDEN_DEFAULT_TAB_INTERVAL;
                adv[i].width = next - pos;
            }
            pos += adv[i].width;
        }
        /* A run delegate replaces the advance of every character it covers
           (host probe: a 3-character delegate range adds its width 3 times). */
        if (line->_attributed) {
            CFIndex len = CFAttributedStringGetLength(line->_attributed);
            for (NSUInteger i = 0; i < n && (CFIndex)i < len; i++) {
                CFTypeRef v = CFAttributedStringGetAttribute(line->_attributed, (CFIndex)i, kCTRunDelegateAttributeName, NULL);
                if (!_EdenCTRunDelegateIsDelegate(v)) continue;
                const CTRunDelegateCallbacks *cb = _EdenCTRunDelegateCallbacks((CTRunDelegateRef)v);
                if (cb && cb->getWidth) adv[i].width = cb->getWidth(CTRunDelegateGetRefCon((CTRunDelegateRef)v));
            }
        }
        *charsOut = chars; *glyphsOut = glyphs; *advOut = adv;
        return;
    }
    free(chars); free(glyphs); free(adv);
}

/* Direction of the first strong character (a minimal bidi class subset:
   Hebrew/Arabic/Syriac/Thaana/NKo are right-to-left). */
static BOOL _EdenStringIsRightToLeft(NSString *string) {
    NSUInteger n = [string length];
    for (NSUInteger i = 0; i < n; i++) {
        unichar c = [string characterAtIndex:i];
        if ((c >= 0x0590 && c <= 0x08FF) || (c >= 0xFB1D && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFF))
            return YES;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) return NO;
    }
    return NO;
}

/* Font for a ruby annotation's text, +1: the annotation's own font when it
   carries one, else the base font scaled by the annotation's size factor. */
static CTFontRef _EdenRubyFontCreate(_EdenCTLine *line, CTRubyAnnotationRef ruby) {
    CFDictionaryRef attrs = _EdenCTRubyAnnotationGetAttributes(ruby);
    if (attrs) {
        CFTypeRef f = CFDictionaryGetValue(attrs, kCTFontAttributeName);
        if (_EdenCTFontIsFont(f)) return (CTFontRef)CFRetain(f);
    }
    if (line->_font == NULL) return NULL;
    return CTFontCreateCopyWithAttributes(line->_font,
        CTFontGetSize(line->_font) * CTRubyAnnotationGetSizeFactor(ruby), NULL, NULL);
}

/* Extra ascent/descent a ruby annotation adds to its line: the full line
   height of the annotation text (host probe: ascent grows by ascent+descent
   of the base font at sizeFactor, or of the annotation font when the
   annotation carries one). */
static CGFloat _EdenRubyLineHeight(_EdenCTLine *line, CTRubyAnnotationRef ruby) {
    CTFontRef rubyFont = _EdenRubyFontCreate(line, ruby);
    if (rubyFont == NULL) return 0;
    CGFloat h = CTFontGetAscent(rubyFont) + CTFontGetDescent(rubyFont);
    CFRelease(rubyFont);
    return h;
}

/* Splits the line into visual-order runs at run delegate and ruby annotation
   boundaries (host-measured: "aXb" with a delegate on X gives three runs with
   the delegate's own ascent/descent/width; a ruby range gives a run whose
   ascent includes the annotation). A line without such attributes keeps the
   single whole-line run, so existing single-run behavior is unchanged. */
static void _EdenBuildRuns(_EdenCTLine *line, CGGlyph *glyphs, CGSize *adv, NSUInteger n) {
    if (line->_runs) { CFRelease(line->_runs); line->_runs = NULL; }
    BOOL rtl = _EdenStringIsRightToLeft(line->_string);
    BOOL split = NO;
    CFTypeRef prevDel = NULL, prevRuby = NULL;
    for (NSUInteger i = 0; i < n && line->_attributed; i++) {
        CFTypeRef del = CFAttributedStringGetAttribute(line->_attributed, (CFIndex)i, kCTRunDelegateAttributeName, NULL);
        CFTypeRef ruby = CFAttributedStringGetAttribute(line->_attributed, (CFIndex)i, kCTRubyAnnotationAttributeName, NULL);
        if (!_EdenCTRunDelegateIsDelegate(del)) del = NULL;
        if (!_EdenCTRubyAnnotationIsRuby(ruby)) ruby = NULL;
        if (i > 0 && (del != prevDel || ruby != prevRuby)) split = YES;
        prevDel = del; prevRuby = ruby;
    }
    if (!split || rtl || n == 0) {
        const void *ptr = line->_run;
        line->_runs = CFArrayCreate(NULL, &ptr, 1, &kCFTypeArrayCallBacks);
        return;
    }
    CFMutableArrayRef runs = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    CGFloat x = 0;
    NSUInteger start = 0;
    while (start < n) {
        CFTypeRef del = CFAttributedStringGetAttribute(line->_attributed, (CFIndex)start, kCTRunDelegateAttributeName, NULL);
        CFTypeRef ruby = CFAttributedStringGetAttribute(line->_attributed, (CFIndex)start, kCTRubyAnnotationAttributeName, NULL);
        if (!_EdenCTRunDelegateIsDelegate(del)) del = NULL;
        if (!_EdenCTRubyAnnotationIsRuby(ruby)) ruby = NULL;
        NSUInteger end = start + 1;
        while (end < n) {
            CFTypeRef d = CFAttributedStringGetAttribute(line->_attributed, (CFIndex)end, kCTRunDelegateAttributeName, NULL);
            CFTypeRef r = CFAttributedStringGetAttribute(line->_attributed, (CFIndex)end, kCTRubyAnnotationAttributeName, NULL);
            if (!_EdenCTRunDelegateIsDelegate(d)) d = NULL;
            if (!_EdenCTRubyAnnotationIsRuby(r)) r = NULL;
            if (d != del || r != ruby) break;
            end++;
        }
        _EdenCTRun *run = [[_EdenCTRun alloc] init];
        NSUInteger cnt = end - start;
        run->_range = CFRangeMake((CFIndex)start, (CFIndex)cnt);
        run->_font = line->_font ? (CTFontRef)[(id)line->_font retain] : NULL;
        run->_color = line->_color ? (CGColorRef)CGColorRetain(line->_color) : NULL;
        run->_glyphCount = cnt;
        run->_glyphs = malloc(cnt * sizeof(CGGlyph));
        run->_advances = malloc(cnt * sizeof(CGSize));
        run->_positions = malloc(cnt * sizeof(CGPoint));
        run->_indices = malloc(cnt * sizeof(CFIndex));
        CGFloat pos = x;
        for (NSUInteger i = start; i < end; i++) {
            NSUInteger j = i - start;
            if (run->_glyphs) run->_glyphs[j] = glyphs[i];
            if (run->_advances) run->_advances[j] = adv[i];
            if (run->_indices) run->_indices[j] = (CFIndex)i;
            if (run->_positions) { run->_positions[j] = CGPointMake(pos, 0); pos += adv[i].width; }
        }
        run->_width = pos - x;
        CGFloat a = line->_font ? CTFontGetAscent(line->_font) : 0;
        CGFloat d = line->_font ? CTFontGetDescent(line->_font) : 0;
        CGFloat l = line->_font ? CTFontGetLeading(line->_font) : 0;
        if (del) {
            const CTRunDelegateCallbacks *cb = _EdenCTRunDelegateCallbacks((CTRunDelegateRef)del);
            void *refCon = CTRunDelegateGetRefCon((CTRunDelegateRef)del);
            if (cb && cb->getAscent) a = cb->getAscent(refCon);
            if (cb && cb->getDescent) d = cb->getDescent(refCon);
            l = 0;
        }
        if (ruby) {
            CGFloat h = _EdenRubyLineHeight(line, (CTRubyAnnotationRef)ruby);
            if (CTRubyAnnotationGetTextForPosition((CTRubyAnnotationRef)ruby, kCTRubyPositionBefore)) a += h;
            if (CTRubyAnnotationGetTextForPosition((CTRubyAnnotationRef)ruby, kCTRubyPositionAfter)) d += h;
        }
        run->_ascent = a; run->_descent = d; run->_leading = l;
        CFArrayAppendValue(runs, run);
        [run release];
        x = pos;
        start = end;
    }
    line->_runs = runs;
}

@implementation _EdenCTLine (Measure)
/* Fills the run with logical-order glyphs/advances, then reverses them into
   visual order for a right-to-left run (host-measured: the RTL run reports
   decreasing string indices and left-to-right positions). */
-(void)measure {
    _ascent = CTFontGetAscent(_font);
    _descent = CTFontGetDescent(_font);
    _leading = CTFontGetLeading(_font);
    _run->_ascent = _ascent; _run->_descent = _descent; _run->_leading = _leading;
    unichar *chars; CGGlyph *glyphs; CGSize *adv; NSUInteger n;
    _EdenAdvancesForLine(self, &chars, &glyphs, &adv, &n);
    _run->_glyphCount = n;
    _width = 0;
    _trailingWhitespace = 0;
    if (n > 0 && chars && glyphs && adv) {
        for (NSUInteger i = 0; i < n; i++) _width += adv[i].width;
        for (NSUInteger i = n; i > 0; i--) {
            unichar c = chars[i - 1];
            if (c != ' ' && c != '\t') break;
            _trailingWhitespace += adv[i - 1].width;
        }
        BOOL rtl = _EdenStringIsRightToLeft(_string);
        _run->_status = rtl ? kCTRunStatusRightToLeft : kCTRunStatusNoStatus;
        _run->_glyphs = malloc(n * sizeof(CGGlyph));
        _run->_advances = malloc(n * sizeof(CGSize));
        _run->_positions = malloc(n * sizeof(CGPoint));
        _run->_indices = malloc(n * sizeof(CFIndex));
        CGFloat pos = 0;
        for (NSUInteger i = 0; i < n; i++) {
            NSUInteger j = rtl ? n - 1 - i : i;
            if (_run->_glyphs) _run->_glyphs[i] = glyphs[j];
            if (_run->_advances) _run->_advances[i] = adv[j];
            if (_run->_indices) _run->_indices[i] = (CFIndex)j;
            if (_run->_positions) { _run->_positions[i] = CGPointMake(pos, 0); pos += adv[j].width; }
        }
        _run->_width = pos;
    }
    /* Run delegate and ruby annotations change the line metrics even though
       the line keeps a single run: the delegate's ascent/descent join the
       font's (never shrink them), and each ruby range adds the annotation
       line height once, above (before) or below (after) the baseline. */
    if (_attributed) {
        CFIndex len = CFAttributedStringGetLength(_attributed);
        for (CFIndex i = 0; i < len; ) {
            CFRange eff = CFRangeMake(i, 1);
            CFTypeRef v = CFAttributedStringGetAttribute(_attributed, i, kCTRunDelegateAttributeName, &eff);
            if (_EdenCTRunDelegateIsDelegate(v)) {
                const CTRunDelegateCallbacks *cb = _EdenCTRunDelegateCallbacks((CTRunDelegateRef)v);
                void *refCon = CTRunDelegateGetRefCon((CTRunDelegateRef)v);
                if (cb && cb->getAscent) { CGFloat a = cb->getAscent(refCon); if (a > _ascent) _ascent = a; }
                if (cb && cb->getDescent) { CGFloat d = cb->getDescent(refCon); if (d > _descent) _descent = d; }
            }
            CFIndex next = eff.location + eff.length;
            i = next > i ? next : i + 1;
        }
        for (CFIndex i = 0; i < len; ) {
            CFRange eff = CFRangeMake(i, 1);
            CFTypeRef v = CFAttributedStringGetAttribute(_attributed, i, kCTRubyAnnotationAttributeName, &eff);
            if (_EdenCTRubyAnnotationIsRuby(v)) {
                CTRubyAnnotationRef ruby = (CTRubyAnnotationRef)v;
                CGFloat h = _EdenRubyLineHeight(self, ruby);
                if (CTRubyAnnotationGetTextForPosition(ruby, kCTRubyPositionBefore)) _ascent += h;
                if (CTRubyAnnotationGetTextForPosition(ruby, kCTRubyPositionAfter)) _descent += h;
                /* Inter-character and inline annotations sit beside the base
                   text and widen the line instead (host probe: ascent
                   unchanged, width grows by the annotation advance). */
                CFStringRef side = CTRubyAnnotationGetTextForPosition(ruby, kCTRubyPositionInterCharacter);
                if (side == NULL) side = CTRubyAnnotationGetTextForPosition(ruby, kCTRubyPositionInline);
                if (side) {
                    CTFontRef rubyFont = _EdenRubyFontCreate(self, ruby);
                    if (rubyFont) {
                        _width += _EdenMeasureString((NSString *)side, rubyFont, NULL);
                        CFRelease(rubyFont);
                    }
                }
            }
            CFIndex next = eff.location + eff.length;
            i = next > i ? next : i + 1;
        }
        _run->_ascent = _ascent;
        _run->_descent = _descent;
        _run->_leading = _leading;
    }
    if (n > 0 && glyphs && adv) {
        _EdenBuildRuns(self, glyphs, adv, n);
    } else {
        const void *runPtr = _run;
        _runs = CFArrayCreate(NULL, &runPtr, 1, &kCFTypeArrayCallBacks);
    }
    free(chars); free(glyphs); free(adv);
}
@end

CFAttributedStringRef _EdenCFAttributedStringSubstring(CFAttributedStringRef string, CFRange range) {
    if (string == NULL) return NULL;
    CFIndex length = CFAttributedStringGetLength(string);
    if (range.location < 0) range.location = 0;
    if (range.location > length) range.location = length;
    if (range.length < 0 || range.location + range.length > length)
        range.length = length - range.location;
    CFStringRef full = CFAttributedStringGetString(string);
    NSMutableAttributedString *result = [[NSMutableAttributedString alloc] initWithString:@""];
    /* Eden CF headers lack CFAttributedStringGetAttributesAtIndex; probe
       the standard CT attribute keys instead (all documented names). */
    CFStringRef attrKeys[] = {
        kCTFontAttributeName, kCTForegroundColorAttributeName, kCTBackgroundColorAttributeName,
        kCTKernAttributeName, kCTLigatureAttributeName, kCTParagraphStyleAttributeName,
        kCTUnderlineStyleAttributeName, kCTUnderlineColorAttributeName, kCTStrokeWidthAttributeName,
        kCTStrokeColorAttributeName, kCTSuperscriptAttributeName, kCTGlyphInfoAttributeName,
        kCTRunDelegateAttributeName, kCTLanguageAttributeName, kCTBaselineOffsetAttributeName,
        kCTWritingDirectionAttributeName, kCTCharacterShapeAttributeName, kCTBaselineClassAttributeName,
        kCTTabColumnTerminatorsAttributeName,
    };
    NSUInteger keyCount = sizeof(attrKeys) / sizeof(attrKeys[0]);
    CFIndex loc = range.location;
    CFIndex end = range.location + range.length;
    while (loc < end) {
        NSMutableDictionary *attrs = [NSMutableDictionary dictionary];
        CFIndex runEnd = end;
        for (NSUInteger i = 0; i < keyCount; i++) {
            CFRange effective = CFRangeMake(loc, 0);
            CFTypeRef value = CFAttributedStringGetAttribute(string, loc, attrKeys[i], &effective);
            if (value != NULL) {
                [attrs setObject:(id)value forKey:(id)attrKeys[i]];
                if (effective.length > 0 && effective.location + effective.length < runEnd)
                    runEnd = effective.location + effective.length;
            }
        }
        if (runEnd <= loc) runEnd = loc + 1;
        CFStringRef piece = CFStringCreateWithSubstring(NULL, full, CFRangeMake(loc, runEnd - loc));
        if (piece == NULL) break;
        NSAttributedString *part = [[NSAttributedString alloc] initWithString:(NSString *)piece attributes:attrs];
        CFRelease(piece);
        [result appendAttributedString:part];
        [part release];
        loc = runEnd;
    }
    CFRetain(result);
    [result release];
    return (CFAttributedStringRef)result;
}

CFTypeRef _EdenCTLineCreateWithAttributedStringRange(CFAttributedStringRef string, CFRange range) {
    if (string == NULL) return NULL;
    CFIndex length = CFAttributedStringGetLength(string);
    if (range.location < 0) range.location = 0;
    if (range.length <= 0 || range.location + range.length > length)
        range.length = length - range.location;
    CFAttributedStringRef sub = _EdenCFAttributedStringSubstring(string, range);
    if (sub == NULL) return NULL;
    _EdenCTLine *line = (_EdenCTLine *)CTLineCreateWithAttributedString(sub);
    CFRelease(sub);
    if (line) {
        line->_offset = range.location;
        line->_rangeLength = range.length;
    }
    return line;
}

CTLineRef CTLineCreateWithAttributedString(CFAttributedStringRef attributed) {
    if (attributed == NULL) return NULL;
    _EdenCTLine *line = [[_EdenCTLine alloc] init];
    line->_rangeLength = -1;
    line->_attributed = (CFAttributedStringRef)CFRetain(attributed);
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
    _EdenCTRun *run = line->_run;
    NSUInteger n = run ? run->_glyphCount : 0;
    if (n == 0 || run->_glyphs == NULL || run->_advances == NULL) return;
    CGContextSaveGState(ctx);
    if (line->_color) CGContextSetFillColorWithColor(ctx, line->_color);
    CGFontRef cgFont = [(KTFont *)line->_font cgFont];
    if (cgFont) CGContextSetFont(ctx, cgFont);
    CGContextSetFontSize(ctx, CTFontGetSize(line->_font));
    CGContextShowGlyphsWithAdvances(ctx, run->_glyphs, run->_advances, (unsigned)n);
    /* Ruby annotations are drawn above (before) or below (after) the base
       line, centered over their base range. */
    if (line->_attributed) {
        CFIndex len = CFAttributedStringGetLength(line->_attributed);
        for (CFIndex i = 0; i < len; ) {
            CFRange eff = CFRangeMake(i, 1);
            CFTypeRef v = CFAttributedStringGetAttribute(line->_attributed, i, kCTRubyAnnotationAttributeName, &eff);
            if (_EdenCTRubyAnnotationIsRuby(v)) {
                CTRubyAnnotationRef ruby = (CTRubyAnnotationRef)v;
                CGFloat start = CTLineGetOffsetForStringIndex(lineRef, eff.location, NULL);
                CGFloat end = CTLineGetOffsetForStringIndex(lineRef, eff.location + eff.length, NULL);
                if (end < start) { CGFloat t = start; start = end; end = t; }
                for (unsigned pos = kCTRubyPositionBefore; pos <= kCTRubyPositionAfter; pos++) {
                    CFStringRef text = CTRubyAnnotationGetTextForPosition(ruby, (CTRubyPosition)pos);
                    if (text == NULL) continue;
                    CFDictionaryRef attrs = _EdenCTRubyAnnotationGetAttributes(ruby);
                    CTFontRef rubyFont = line->_font;
                    if (attrs) {
                        CFTypeRef f = CFDictionaryGetValue(attrs, kCTFontAttributeName);
                        if (_EdenCTFontIsFont(f)) rubyFont = (CTFontRef)f;
                    }
                    if (rubyFont == line->_font)
                        rubyFont = CTFontCreateCopyWithAttributes(line->_font,
                            CTFontGetSize(line->_font) * CTRubyAnnotationGetSizeFactor(ruby), NULL, NULL);
                    CGFloat rubyW = _EdenMeasureString((NSString *)text, rubyFont, line->_color);
                    CGFloat x = start + ((end - start) - rubyW) / 2;
                    CGFloat y = (pos == kCTRubyPositionBefore)
                        ? CTFontGetAscent(line->_font) + CTFontGetDescent(rubyFont)
                        : -CTFontGetDescent(line->_font) - CTFontGetAscent(rubyFont);
                    CGContextSaveGState(ctx);
                    CGContextTranslateCTM(ctx, x, y);
                    CFAttributedStringRef ras = _EdenAttrString((NSString *)text, rubyFont, line->_color);
                    if (ras) {
                        CTLineRef rline = CTLineCreateWithAttributedString(ras);
                        if (rline) { CTLineDraw(rline, ctx); CFRelease(rline); }
                        CFRelease(ras);
                    }
                    CGContextRestoreGState(ctx);
                    if (rubyFont != line->_font) CFRelease(rubyFont);
                }
            }
            CFIndex next = eff.location + eff.length;
            i = next > i ? next : i + 1;
        }
    }
    CGContextRestoreGState(ctx);
}

CFRange CTLineGetStringRange(CTLineRef lineRef) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line) return CFRangeMake(0, 0);
    return CFRangeMake(line->_offset, line->_rangeLength >= 0 ? line->_rangeLength : (CFIndex)[line->_string length]);
}

size_t CTLineGetRunCount(CTLineRef lineRef) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line || !line->_runs) return 0;
    return (size_t)CFArrayGetCount(line->_runs);
}

CFIndex CTLineGetGlyphCount(CTLineRef lineRef) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    return (line && line->_run) ? (CFIndex)line->_run->_glyphCount : 0;
}

CFArrayRef CTLineGetGlyphRuns(CTLineRef lineRef) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    return line ? line->_runs : NULL;
}

double CTLineGetTrailingWhitespaceWidth(CTLineRef lineRef) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    return line ? (double)line->_trailingWhitespace : 0;
}

CGRect CTLineGetImageBounds(CTLineRef lineRef, CGContextRef ctx) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line || !line->_run) return CGRectNull;
    return CTRunGetImageBounds((CTRunRef)line->_run, ctx, CFRangeMake(0, 0));
}

CGRect CTLineGetBoundsWithOptions(CTLineRef lineRef, CTLineBoundsOptions options) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line) return CGRectNull;
    if (options & (kCTLineBoundsUseGlyphPathBounds | kCTLineBoundsUseOpticalBounds)) {
        if (!line->_run) return CGRectNull;
        return CTRunGetImageBounds((CTRunRef)line->_run, NULL, CFRangeMake(0, 0));
    }
    CGFloat leading = (options & kCTLineBoundsExcludeTypographicLeading) ? 0 : line->_leading;
    CGRect rect = CGRectMake(0, -line->_descent, line->_width, line->_ascent + line->_descent + leading);
    if (options & kCTLineBoundsIncludeLanguageExtents) {
        /* Host-measured padding around the typographic bounds (constant per
           point of size for every font tested): left 0.186524, right 0.112001,
           below 0.282064, above 0.142578. Apple derives these from internal
           per-language sample letters, which are not public. */
        CGFloat size = line->_font ? CTFontGetSize(line->_font) : 0;
        CGFloat left = 0.186524 * size, right = 0.112001 * size;
        CGFloat below = 0.282064 * size, above = 0.142578 * size;
        CGFloat baseAsc = line->_font ? CTFontGetAscent(line->_font) : 0;
        CGFloat baseDesc = line->_font ? CTFontGetDescent(line->_font) : 0;
        CGFloat top = line->_ascent > baseAsc + above ? line->_ascent : baseAsc + above;
        rect = CGRectMake(-left, -(baseDesc + below), line->_width + left + right,
            top + baseDesc + below);
    }
    return rect;
}

CTRunRef CTLineGetRunWithGlyphIndex(CTLineRef lineRef, size_t glyphIndex) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line || !line->_runs) return NULL;
    size_t base = 0;
    CFIndex count = CFArrayGetCount(line->_runs);
    for (CFIndex i = 0; i < count; i++) {
        _EdenCTRun *run = (_EdenCTRun *)CFArrayGetValueAtIndex(line->_runs, i);
        if (glyphIndex < base + run->_glyphCount) return (CTRunRef)CFRetain(run);
        base += run->_glyphCount;
    }
    return NULL;
}

double CTLineGetPenOffsetForFlush(CTLineRef lineRef, CGFloat flushFactor, double flushWidth) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line) return 0;
    if (flushFactor < 0) flushFactor = 0;
    if (flushFactor > 1) flushFactor = 1;
    return flushFactor * (flushWidth - line->_width);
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

CFTypeID CTRunGetTypeID(void) { return (CFTypeID)14; }

CTRunStatus CTRunGetStatus(CTRunRef runRef) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    return run ? run->_status : kCTRunStatusNoStatus;
}

static void _EdenRunRange(CTRunRef runRef, CFRange range, CFRange *resolved) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    *resolved = range;
    if (resolved->location == 0 && resolved->length == 0 && run && run->_glyphCount > 0)
        resolved->length = (CFIndex)run->_glyphCount;
    if (resolved->location < 0 || resolved->length < 0) { resolved->location = 0; resolved->length = 0; }
}

void CTRunGetGlyphs(CTRunRef runRef, CFRange range, CGGlyph *buffer) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    if (!run || !buffer || !run->_glyphs) return;
    CFRange r;
    _EdenRunRange(runRef, range, &r);
    for (CFIndex i = 0; i < r.length && (NSUInteger)(r.location + i) < run->_glyphCount; i++)
        buffer[i] = run->_glyphs[r.location + i];
}

void CTRunGetPositions(CTRunRef runRef, CFRange range, CGPoint *buffer) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    if (!run || !buffer || !run->_positions) return;
    CFRange r;
    _EdenRunRange(runRef, range, &r);
    for (CFIndex i = 0; i < r.length && (NSUInteger)(r.location + i) < run->_glyphCount; i++)
        buffer[i] = run->_positions[r.location + i];
}

void CTRunGetAdvances(CTRunRef runRef, CFRange range, CGSize *buffer) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    if (!run || !buffer || !run->_advances) return;
    CFRange r;
    _EdenRunRange(runRef, range, &r);
    for (CFIndex i = 0; i < r.length && (NSUInteger)(r.location + i) < run->_glyphCount; i++)
        buffer[i] = run->_advances[r.location + i];
}

void CTRunGetStringIndices(CTRunRef runRef, CFRange range, CFIndex *buffer) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    if (!run || !buffer || !run->_indices) return;
    CFRange r;
    _EdenRunRange(runRef, range, &r);
    for (CFIndex i = 0; i < r.length && (NSUInteger)(r.location + i) < run->_glyphCount; i++)
        buffer[i] = run->_indices[r.location + i];
}

const CGGlyph *CTRunGetGlyphsPtr(CTRunRef runRef) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    return run ? run->_glyphs : NULL;
}

const CGPoint *CTRunGetPositionsPtr(CTRunRef runRef) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    return run ? run->_positions : NULL;
}

const CGSize *CTRunGetAdvancesPtr(CTRunRef runRef) {
    (void)runRef;
    return NULL;
}

const CFIndex *CTRunGetStringIndicesPtr(CTRunRef runRef) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    return run ? run->_indices : NULL;
}

double CTRunGetTypographicBounds(CTRunRef runRef, CFRange range, CGFloat *ascent, CGFloat *descent, CGFloat *leading) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    if (!run) return 0;
    CFRange r;
    _EdenRunRange(runRef, range, &r);
    if (ascent) *ascent = run->_ascent;
    if (descent) *descent = run->_descent;
    if (leading) *leading = run->_leading;
    double width = 0;
    if (run->_advances)
        for (CFIndex i = 0; i < r.length && (NSUInteger)(r.location + i) < run->_glyphCount; i++)
            width += run->_advances[r.location + i].width;
    return width;
}

CGRect CTRunGetImageBounds(CTRunRef runRef, CGContextRef ctx, CFRange range) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    (void)ctx;
    if (!run || !run->_glyphs || !run->_positions || !run->_font) return CGRectNull;
    CGFloat size = CTFontGetSize(run->_font);
    CGFloat upem = CTFontGetUnitsPerEm(run->_font);
    if (upem <= 0) return CGRectNull;
    if (range.location == 0 && range.length == 0) range.length = (CFIndex)run->_glyphCount;
    double minx = 0, miny = 0, maxx = 0, maxy = 0;
    BOOL any = NO;
    for (CFIndex i = 0; i < range.length && (NSUInteger)(range.location + i) < run->_glyphCount; i++) {
        CGRect g = [(KTFont *)run->_font inkBoundsForGlyph:run->_glyphs[range.location + i]];
        if (CGRectIsEmpty(g)) continue;
        double x0 = run->_positions[range.location + i].x + g.origin.x * size / upem;
        double y0 = run->_positions[range.location + i].y + g.origin.y * size / upem;
        double x1 = x0 + g.size.width * size / upem;
        double y1 = y0 + g.size.height * size / upem;
        if (!any) { minx = x0; miny = y0; maxx = x1; maxy = y1; any = YES; }
        else {
            if (x0 < minx) minx = x0;
            if (y0 < miny) miny = y0;
            if (x1 > maxx) maxx = x1;
            if (y1 > maxy) maxy = y1;
        }
    }
    if (!any) return CGRectNull;
    return CGRectMake(minx, miny, maxx - minx, maxy - miny);
}

CGAffineTransform CTRunGetTextMatrix(CTRunRef runRef) {
    (void)runRef;
    return CGAffineTransformIdentity;
}

/* ---- single-line geometry ---- */

static void _EdenLineGlyphs(_EdenCTLine *line, unichar **charsOut, CGGlyph **glyphsOut, CGSize **advOut, NSUInteger *nOut) {
    _EdenAdvancesForLine(line, charsOut, glyphsOut, advOut, nOut);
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
    /* An RTL line is laid out from the right edge: the caret offset of a
       string index is the line width minus the logical prefix. */
    if (_EdenStringIsRightToLeft(line->_string)) off = line->_width - off;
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
            CFAttributedStringRef sub = _EdenCFAttributedStringSubstring(str, CFRangeMake(pos, measured - pos));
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
        CFAttributedStringRef sub = _EdenCFAttributedStringSubstring(str, CFRangeMake(pos, brk - pos));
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
            CFAttributedStringRef tsub = _EdenCFAttributedStringSubstring(str, CFRangeMake(pos, trimmed - pos));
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

static unsigned _EdenFrameProgression(CFDictionaryRef frameAttributes) {
    if (frameAttributes == NULL) return 0;
    CFTypeRef v = CFDictionaryGetValue(frameAttributes, kCTFrameProgressionAttributeName);
    if (v == NULL || CFGetTypeID(v) != CFNumberGetTypeID()) return 0;
    int progression = 0;
    CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &progression);
    return (unsigned)progression;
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

CTTypesetterRef CTFramesetterGetTypesetter(CTFramesetterRef framesetterRef) {
    _EdenCTFramesetter *fs = (_EdenCTFramesetter *)framesetterRef;
    if (fs == NULL) return NULL;
    /* SDK: the caller must not release the returned typesetter. */
    return (CTTypesetterRef)[(id)CTTypesetterCreateWithAttributedString(fs->_string) autorelease];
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
    unsigned progression = _EdenFrameProgression(frameAttributes);
    CFMutableArrayRef lines = CFArrayCreateMutable(NULL, 0, &_EdenNoRetainArrayCallBacks);
    CGFloat contentW = 0, lineHeight = 0, firstAsc = 0, firstDesc = 0;
    CFIndex n;
    if (progression == 0) {
        n = _EdenLayOutLines(fs->_string, stringRange, maxW, maxH, lines, NULL, 0, 0, &contentW, &lineHeight, &firstAsc, &firstDesc);
    } else {
        /* Vertical progression: lines advance horizontally, so the line
           length is the height constraint and the line count the width. */
        n = _EdenLayOutLines(fs->_string, stringRange, maxH > 0 ? maxH : 1e9, maxW, lines, NULL, 0, 0, &contentW, &lineHeight, &firstAsc, &firstDesc);
    }
    /* Host suggested height: first-line ascent (rounded) + (n-1) steps +
       last-line descent, rounded up (measured, F20 host probes). */
    CGFloat height = n > 0 ? (n - 1) * lineHeight + firstAsc + ceil(firstDesc) : 0;
    CFIndex fit = 0;
    CGFloat limit = progression == 0 ? constraints.height : constraints.width;
    if (limit > 0) {
        CFIndex maxLines = lineHeight > 0 ? (CFIndex)(limit / lineHeight) : n;
        if (maxLines > n) maxLines = n;
        for (CFIndex i = 0; i < maxLines; i++) {
            CTLineRef l = (CTLineRef)CFArrayGetValueAtIndex(lines, i);
            CFRange r = CTLineGetStringRange(l);
            fit = r.location + r.length;
        }
        if (progression == 0 && height > constraints.height) height = constraints.height;
    } else fit = stringRange.location + stringRange.length;
    if (fitRange) *fitRange = CFRangeMake(stringRange.location, fit - stringRange.location);
    CFIndex cnt = CFArrayGetCount(lines);
    for (CFIndex i = 0; i < cnt; i++) [(id)CFArrayGetValueAtIndex(lines, i) release];
    CFRelease(lines);
    if (progression != 0) {
        /* Host: the result is (cross-stream extent, line length); for
           right-to-left the first line starts at the ascent edge. */
        CGFloat cross = n * lineHeight;
        if (progression == kCTFrameProgressionRightToLeft) cross += firstAsc - round(firstDesc);
        return CGSizeMake(cross, contentW);
    }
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
    unsigned progression = _EdenFrameProgression(frameAttributes);
    CFMutableArrayRef lines = CFArrayCreateMutable(NULL, 0, &_EdenNoRetainArrayCallBacks);
    CGPoint *origins = stringRange.length > 0 ? calloc((size_t)stringRange.length, sizeof(CGPoint)) : NULL;
    CGFloat contentW = 0, lineHeight = 0, firstAsc = 0, firstDesc = 0;
    CFIndex n;
    if (progression == 0) {
        n = _EdenLayOutLines(fs->_string, stringRange, maxW, maxH, lines, origins,
            rect.origin.x, rect.origin.y + rect.size.height, &contentW, &lineHeight, &firstAsc, &firstDesc);
    } else {
        n = _EdenLayOutLines(fs->_string, stringRange, maxH > 0 ? maxH : 1e9, maxW, lines, NULL,
            0, 0, &contentW, &lineHeight, &firstAsc, &firstDesc);
        /* Vertical progression: every line starts at the top edge and runs
           down; lines stack in x, right-to-left from the ascent edge or
           left-to-right from the descent edge (host-measured). */
        for (CFIndex i = 0; i < n && origins; i++) {
            CGFloat x = rect.origin.x + rect.size.width;
            if (progression == kCTFrameProgressionRightToLeft)
                x = rect.origin.x + rect.size.width - firstAsc - i * lineHeight;
            else
                x = rect.origin.x + round(firstDesc) + i * lineHeight;
            origins[i] = CGPointMake(x, rect.origin.y + rect.size.height);
        }
    }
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
