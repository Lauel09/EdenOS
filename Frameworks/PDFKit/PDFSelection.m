// SPDX-License-Identifier: MPL-2.0
//
// PDFSelection.m — Multi-page text selection in a PDF document
// Copyright (C) 2026 EdenOS Contributors

#import "PDFKitInternal.h"
#import <math.h>

@interface _PDFPageRangeEntry : NSObject
@property (nonatomic, strong) PDFPage *page;
@property (nonatomic) NSRange range;
@end

@implementation _PDFPageRangeEntry
@end

@implementation PDFSelection {
    __weak PDFDocument *_document;
    NSMutableArray<_PDFPageRangeEntry *> *_entries;
    NSColor *_color;
}

- (instancetype)init {
    return [self initWithDocument:(PDFDocument * _Nonnull)nil];
}

- (instancetype)initWithDocument:(PDFDocument *)document {
    self = [super init];
    if (self) {
        _document = document;
        _entries = [[NSMutableArray alloc] init];
    }
    return self;
}

- (NSColor *)color {
    return _color;
}

- (void)setColor:(NSColor *)color {
    _color = [color copy];
}

- (void)_addRange:(NSRange)range onPage:(PDFPage *)page {
    if (!page || range.length == 0) return;
    if (!_document && page.document) {
        _document = page.document;
    }
    _PDFPageRangeEntry *entry = [[_PDFPageRangeEntry alloc] init];
    entry.page = page;
    entry.range = range;
    [_entries addObject:entry];
}

- (NSArray<NSValue *> *)_rangesForPage:(PDFPage *)page {
    NSMutableArray<NSValue *> *out = [[NSMutableArray alloc] init];
    for (_PDFPageRangeEntry *e in _entries) {
        if (e.page == page) {
            [out addObject:[NSValue valueWithRange:e.range]];
        }
    }
    return out;
}

- (NSArray<PDFPage *> *)pages {
    NSMutableArray<PDFPage *> *result = [[NSMutableArray alloc] init];
    for (_PDFPageRangeEntry *e in _entries) {
        if (e.page && ![result containsObject:e.page]) {
            [result addObject:e.page];
        }
    }
    return [result copy];
}

- (NSString *)string {
    if (_entries.count == 0) return nil;
    NSMutableString *acc = [[NSMutableString alloc] init];
    for (NSUInteger i = 0; i < _entries.count; i++) {
        _PDFPageRangeEntry *e = _entries[i];
        NSString *pageStr = e.page.string;
        if (!pageStr || pageStr.length == 0) continue;
        NSUInteger loc = e.range.location;
        if (loc >= pageStr.length) continue;
        NSUInteger len = MIN(e.range.length, pageStr.length - loc);
        if (len == 0) continue;
        if (acc.length > 0 && i > 0 && _entries[i - 1].page != e.page) {
            [acc appendString:@"\n"];
        }
        [acc appendString:[pageStr substringWithRange:NSMakeRange(loc, len)]];
    }
    return acc.length > 0 ? [acc copy] : @"";
}

- (NSAttributedString *)attributedString {
    NSString *s = self.string;
    if (!s) return nil;
    return [[NSAttributedString alloc] initWithString:s];
}

- (PDFRect)boundsForPage:(PDFPage *)page {
    if (!page) return NSZeroRect;
    CGRect u = CGRectNull;
    for (_PDFPageRangeEntry *e in _entries) {
        if (e.page != page) continue;
        NSArray<NSValue *> *rects = [page _lineRectsForRange:e.range];
        for (NSValue *v in rects) {
            CGRect r = NSRectToCGRect([v rectValue]);
            if (!CGRectIsEmpty(r)) {
                u = CGRectIsNull(u) ? r : CGRectUnion(u, r);
            }
        }
    }
    return CGRectIsNull(u) ? NSZeroRect : NSRectFromCGRect(u);
}

- (NSUInteger)numberOfTextRangesOnPage:(PDFPage *)page {
    NSUInteger count = 0;
    for (_PDFPageRangeEntry *e in _entries) {
        if (e.page == page) count++;
    }
    return count;
}

- (NSRange)rangeAtIndex:(NSUInteger)index onPage:(PDFPage *)page {
    NSUInteger cur = 0;
    for (_PDFPageRangeEntry *e in _entries) {
        if (e.page == page) {
            if (cur == index) return e.range;
            cur++;
        }
    }
    return NSMakeRange(NSNotFound, 0);
}

- (NSArray<PDFSelection *> *)selectionsByLine {
    NSMutableArray<PDFSelection *> *lines = [[NSMutableArray alloc] init];
    for (_PDFPageRangeEntry *e in _entries) {
        PDFPage *page = e.page;
        NSString *pageStr = page.string;
        if (!page || !pageStr || e.range.location >= pageStr.length) continue;
        NSUInteger end = MIN(NSMaxRange(e.range), pageStr.length);
        NSUInteger lineStart = e.range.location;
        CGFloat prevMidY = NAN;

        for (NSUInteger idx = e.range.location; idx < end; idx++) {
            unichar ch = [pageStr characterAtIndex:idx];
            if (ch == '\n' || ch == '\r') {
                if (idx > lineStart) {
                    PDFSelection *ls = [[PDFSelection alloc] initWithDocument:_document];
                    ls.color = _color;
                    [ls _addRange:NSMakeRange(lineStart, idx - lineStart) onPage:page];
                    [lines addObject:ls];
                }
                lineStart = idx + 1;
                prevMidY = NAN;
                continue;
            }
            CGRect cb = NSRectToCGRect([page characterBoundsAtIndex:(NSInteger)idx]);
            if (!CGRectIsEmpty(cb)) {
                CGFloat midY = CGRectGetMidY(cb);
                CGFloat h = MAX(cb.size.height, 6.0);
                if (!isnan(prevMidY) && fabs(midY - prevMidY) > h * 0.65) {
                    if (idx > lineStart) {
                        PDFSelection *ls = [[PDFSelection alloc] initWithDocument:_document];
                        ls.color = _color;
                        [ls _addRange:NSMakeRange(lineStart, idx - lineStart) onPage:page];
                        [lines addObject:ls];
                    }
                    lineStart = idx;
                }
                prevMidY = midY;
            }
        }
        if (end > lineStart) {
            PDFSelection *ls = [[PDFSelection alloc] initWithDocument:_document];
            ls.color = _color;
            [ls _addRange:NSMakeRange(lineStart, end - lineStart) onPage:page];
            [lines addObject:ls];
        }
    }
    return [lines copy];
}

- (void)addSelection:(PDFSelection *)selection {
    if (!selection || selection == self) return;
    for (_PDFPageRangeEntry *e in selection->_entries) {
        [self _addRange:e.range onPage:e.page];
    }
}

- (void)addSelections:(NSArray<PDFSelection *> *)selections {
    for (PDFSelection *s in selections) {
        [self addSelection:s];
    }
}

- (void)extendSelectionAtEnd:(NSInteger)succeed {
    if (_entries.count == 0 || succeed == 0) return;
    _PDFPageRangeEntry *last = _entries.lastObject;
    NSUInteger pageLen = last.page.numberOfCharacters;
    NSInteger newLen = (NSInteger)last.range.length + succeed;
    if (newLen < 0) newLen = 0;
    if (last.range.location + (NSUInteger)newLen > pageLen) {
        newLen = (NSInteger)(pageLen > last.range.location ? (pageLen - last.range.location) : 0);
    }
    last.range = NSMakeRange(last.range.location, (NSUInteger)newLen);
}

- (void)extendSelectionAtStart:(NSInteger)precede {
    if (_entries.count == 0 || precede == 0) return;
    _PDFPageRangeEntry *first = _entries.firstObject;
    NSUInteger end = NSMaxRange(first.range);
    NSInteger newLoc = (NSInteger)first.range.location - precede;
    if (newLoc < 0) newLoc = 0;
    if ((NSUInteger)newLoc > end) newLoc = (NSInteger)end;
    first.range = NSMakeRange((NSUInteger)newLoc, end - (NSUInteger)newLoc);
}

- (void)extendSelectionForLineBoundaries {
    for (_PDFPageRangeEntry *e in _entries) {
        NSString *s = e.page.string;
        if (!s || s.length == 0 || e.range.location >= s.length) continue;
        NSUInteger start = e.range.location;
        NSUInteger end = MIN(NSMaxRange(e.range), s.length);
        while (start > 0) {
            unichar c = [s characterAtIndex:start - 1];
            if (c == '\n' || c == '\r') break;
            start--;
        }
        while (end < s.length) {
            unichar c = [s characterAtIndex:end];
            if (c == '\n' || c == '\r') break;
            end++;
        }
        e.range = NSMakeRange(start, end - start);
    }
}

- (void)drawForPage:(PDFPage *)page active:(BOOL)active {
    [self drawForPage:page withBox:kPDFDisplayBoxCropBox active:active];
}

- (void)drawForPage:(PDFPage *)page withBox:(PDFDisplayBox)box active:(BOOL)active {
    (void)box;
    if (!page) return;
    NSGraphicsContext *nsCtx = [NSGraphicsContext currentContext];
    CGContextRef ctx = nsCtx ? [nsCtx CGContext] : NULL;
    if (!ctx) return;

    BOOL dark = PDFKitIsDarkAppearance(nil);
    NSColor *fill = _color;
    if (fill) {
        NSColor *rgb = [fill colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
        if (rgb) {
            CGFloat r, g, b, a;
            [rgb getRed:&r green:&g blue:&b alpha:&a];
            if (a > 0.65) {
                fill = [NSColor colorWithCalibratedRed:r green:g blue:b alpha:active ? 0.34 : 0.20];
            }
        }
    } else {
        fill = PDFKitHarmonySelectionFillColor(dark, active);
    }

    CGFloat r = 0.12, g = 0.48, b = 0.39, a = active ? 0.30 : 0.18;
    NSColor *rgb = [fill colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
    if (rgb) {
        [rgb getRed:&r green:&g blue:&b alpha:&a];
    }

    CGContextSaveGState(ctx);
    CGContextSetRGBFillColor(ctx, r, g, b, a);
    for (_PDFPageRangeEntry *e in _entries) {
        if (e.page != page) continue;
        NSArray<NSValue *> *rects = [page _lineRectsForRange:e.range];
        for (NSValue *v in rects) {
            CGRect rect = NSRectToCGRect([v rectValue]);
            if (CGRectIsEmpty(rect)) continue;
            CGRect padded = CGRectInset(rect, -1.5, -1.0);
            CGFloat radius = MIN(2.5, MIN(padded.size.width, padded.size.height) * 0.25);
            CGPathRef path = CGPathCreateWithRoundedRect(padded, radius, radius, NULL);
            if (path) {
                CGContextAddPath(ctx, path);
                CGContextFillPath(ctx);
                CGPathRelease(path);
            } else {
                CGContextFillRect(ctx, padded);
            }
        }
    }
    CGContextRestoreGState(ctx);
}

- (id)copyWithZone:(NSZone *)zone {
    PDFSelection *copy = [[PDFSelection allocWithZone:zone] initWithDocument:_document];
    copy.color = [_color copyWithZone:zone];
    for (_PDFPageRangeEntry *e in _entries) {
        [copy _addRange:e.range onPage:e.page];
    }
    return copy;
}

@end
