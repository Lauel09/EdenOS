// SPDX-License-Identifier: MPL-2.0
//
// PDFThumbnailView.m — Harmony page thumbnail sidebar with async 2x Retina thumbnails
// Copyright (C) 2026 EdenOS Contributors

#import "PDFKitInternal.h"
#import <math.h>
#import <os/lock.h>

@implementation PDFThumbnailView {
    __weak PDFView *_pdfView;
    NSColor *_customBackgroundColor;
    NSSize _thumbnailSize;
    NSUInteger _maximumNumberOfColumns;
    BOOL _allowsDragging;
    BOOL _allowsMultipleSelection;
    PDFThumbnailLayoutMode _layoutMode;

    NSMutableDictionary<NSNumber *, NSImage *> *_thumbCache;
    os_unfair_lock _cacheLock;
    dispatch_queue_t _thumbQueue;
    CGFloat _scrollOffsetY;
}

- (void)_commonInit {
    _thumbnailSize = NSMakeSize(116.0, 150.0);
    _maximumNumberOfColumns = 1;
    _allowsDragging = NO;
    _allowsMultipleSelection = NO;
    _layoutMode = PDFThumbnailLayoutModeVertical;
    _thumbCache = [[NSMutableDictionary alloc] init];
    _cacheLock = OS_UNFAIR_LOCK_INIT;
    _thumbQueue = dispatch_queue_create("org.edenos.pdfkit.thumbnails", DISPATCH_QUEUE_SERIAL);
    _scrollOffsetY = 0.0;

    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(_themeDidChange:)
                                                 name:@"AppleInterfaceThemeChangedNotification"
                                               object:nil];
    [[NSDistributedNotificationCenter defaultCenter] addObserver:self
                                                        selector:@selector(_themeDidChange:)
                                                            name:@"AppleInterfaceThemeChangedNotification"
                                                          object:nil];
    [[NSDistributedNotificationCenter defaultCenter] addObserver:self
                                                        selector:@selector(_themeDidChange:)
                                                            name:@"org.edenos.harmony.themeChanged"
                                                          object:nil];
}

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        [self _commonInit];
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self) {
        [self _commonInit];
    }
    return self;
}

- (void)dealloc {
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    [[NSDistributedNotificationCenter defaultCenter] removeObserver:self];
}

- (BOOL)isFlipped {
    return YES;
}

- (void)_themeDidChange:(NSNotification *)note {
    (void)note;
    dispatch_async(dispatch_get_main_queue(), ^{
        [self setNeedsDisplay:YES];
    });
}

- (PDFView *)PDFView {
    return _pdfView;
}

- (void)setPDFView:(PDFView *)pdfView {
    if (_pdfView) {
        [[NSNotificationCenter defaultCenter] removeObserver:self name:PDFViewDocumentChangedNotification object:_pdfView];
        [[NSNotificationCenter defaultCenter] removeObserver:self name:PDFViewPageChangedNotification object:_pdfView];
    }
    _pdfView = pdfView;
    os_unfair_lock_lock(&_cacheLock);
    [_thumbCache removeAllObjects];
    os_unfair_lock_unlock(&_cacheLock);

    if (_pdfView) {
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(_pdfViewDocumentChanged:)
                                                     name:PDFViewDocumentChangedNotification
                                                   object:_pdfView];
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(_pdfViewPageChanged:)
                                                     name:PDFViewPageChangedNotification
                                                   object:_pdfView];
        [self _prefetchThumbnailsAsync];
    }
    [self setNeedsDisplay:YES];
}

- (void)_pdfViewDocumentChanged:(NSNotification *)note {
    (void)note;
    os_unfair_lock_lock(&_cacheLock);
    [_thumbCache removeAllObjects];
    os_unfair_lock_unlock(&_cacheLock);
    _scrollOffsetY = 0.0;
    [self _prefetchThumbnailsAsync];
    [self setNeedsDisplay:YES];
}

- (void)_pdfViewPageChanged:(NSNotification *)note {
    (void)note;
    [self setNeedsDisplay:YES];
}

- (NSColor *)backgroundColor {
    if (_customBackgroundColor) return _customBackgroundColor;
    return PDFKitHarmonySidebarColor(PDFKitIsDarkAppearance(self));
}

- (void)setBackgroundColor:(NSColor *)backgroundColor {
    _customBackgroundColor = [backgroundColor copy];
    [self setNeedsDisplay:YES];
}

- (PDFSize)thumbnailSize {
    return _thumbnailSize;
}

- (void)setThumbnailSize:(PDFSize)thumbnailSize {
    _thumbnailSize = thumbnailSize;
    os_unfair_lock_lock(&_cacheLock);
    [_thumbCache removeAllObjects];
    os_unfair_lock_unlock(&_cacheLock);
    [self _prefetchThumbnailsAsync];
    [self setNeedsDisplay:YES];
}

- (NSUInteger)maximumNumberOfColumns {
    return _maximumNumberOfColumns;
}

- (void)setMaximumNumberOfColumns:(NSUInteger)maximumNumberOfColumns {
    _maximumNumberOfColumns = maximumNumberOfColumns;
    [self setNeedsDisplay:YES];
}

- (BOOL)allowsDragging {
    return _allowsDragging;
}

- (void)setAllowsDragging:(BOOL)allowsDragging {
    _allowsDragging = allowsDragging;
}

- (BOOL)allowsMultipleSelection {
    return _allowsMultipleSelection;
}

- (void)setAllowsMultipleSelection:(BOOL)allowsMultipleSelection {
    _allowsMultipleSelection = allowsMultipleSelection;
}

- (PDFThumbnailLayoutMode)layoutMode {
    return _layoutMode;
}

- (void)setLayoutMode:(PDFThumbnailLayoutMode)layoutMode {
    _layoutMode = layoutMode;
    [self setNeedsDisplay:YES];
}

- (NSArray<PDFPage *> *)selectedPages {
    PDFPage *cur = _pdfView.currentPage;
    return cur ? @[cur] : @[];
}

- (void)_prefetchThumbnailsAsync {
    PDFDocument *doc = _pdfView.document;
    if (!doc || doc.pageCount == 0) return;
    NSSize targetSize = _thumbnailSize;
    NSUInteger maxPrefetch = MIN(doc.pageCount, (NSUInteger)16);

    __weak PDFThumbnailView *weakSelf = self;
    dispatch_async(_thumbQueue, ^{
        for (NSUInteger i = 0; i < maxPrefetch; i++) {
            PDFThumbnailView *strongSelf = weakSelf;
            if (!strongSelf) return;
            NSNumber *key = @(i);
            os_unfair_lock_lock(&strongSelf->_cacheLock);
            BOOL exists = (strongSelf->_thumbCache[key] != nil);
            os_unfair_lock_unlock(&strongSelf->_cacheLock);
            if (exists) continue;

            PDFPage *page = [doc pageAtIndex:i];
            if (!page) continue;
            NSImage *img = [page thumbnailOfSize:targetSize forBox:kPDFDisplayBoxCropBox];
            if (img) {
                os_unfair_lock_lock(&strongSelf->_cacheLock);
                strongSelf->_thumbCache[key] = img;
                os_unfair_lock_unlock(&strongSelf->_cacheLock);
                dispatch_async(dispatch_get_main_queue(), ^{
                    [strongSelf setNeedsDisplay:YES];
                });
            }
        }
    });
}

- (CGRect)_cellRectForIndex:(NSUInteger)index {
    CGFloat padTop = 18.0;
    CGFloat cellGap = 18.0;
    CGFloat labelHeight = 24.0;
    CGFloat maxThumbW = MIN(_thumbnailSize.width, MAX(48.0, self.bounds.size.width - 36.0));
    CGFloat maxThumbH = _thumbnailSize.height;
    CGFloat cellH = maxThumbH + labelHeight;
    CGFloat x = floor((self.bounds.size.width - maxThumbW) * 0.5);
    CGFloat y = padTop + (CGFloat)index * (cellH + cellGap) - _scrollOffsetY;
    return CGRectMake(x, y, maxThumbW, cellH);
}

- (void)scrollWheel:(NSEvent *)event {
    PDFDocument *doc = _pdfView.document;
    if (!doc || doc.pageCount == 0) return;
    CGFloat dy = [event scrollingDeltaY];
    if (fabs(dy) < 0.01) dy = [event deltaY] * 20.0;
    CGRect last = [self _cellRectForIndex:doc.pageCount - 1];
    CGFloat contentH = CGRectGetMaxY(last) + _scrollOffsetY + 18.0;
    CGFloat maxScroll = MAX(0.0, contentH - self.bounds.size.height);
    _scrollOffsetY = MAX(0.0, MIN(maxScroll, _scrollOffsetY - dy));
    [self setNeedsDisplay:YES];
}

- (void)mouseDown:(NSEvent *)event {
    PDFDocument *doc = _pdfView.document;
    if (!doc || doc.pageCount == 0) return;
    NSPoint loc = [self convertPoint:[event locationInWindow] fromView:nil];
    CGPoint pt = NSPointToCGPoint(loc);

    for (NSUInteger i = 0; i < doc.pageCount; i++) {
        CGRect cell = [self _cellRectForIndex:i];
        if (CGRectContainsPoint(CGRectInset(cell, -8.0, -4.0), pt)) {
            PDFPage *page = [doc pageAtIndex:i];
            if (page) {
                [_pdfView goToPage:page];
                [self setNeedsDisplay:YES];
            }
            return;
        }
    }
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSGraphicsContext *nsCtx = [NSGraphicsContext currentContext];
    CGContextRef ctx = nsCtx ? [nsCtx CGContext] : NULL;
    if (!ctx) return;

    BOOL dark = PDFKitIsDarkAppearance(self);
    CGRect bounds = NSRectToCGRect(self.bounds);

    /* 1. Fast Harmony tinted sidebar surface (no heavy blur) */
    NSColor *bg = self.backgroundColor;
    CGFloat br = 0.93, bgc = 0.92, bb = 0.90, ba = 1.0;
    NSColor *bgRGB = [bg colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
    if (bgRGB) [bgRGB getRed:&br green:&bgc blue:&bb alpha:&ba];
    CGContextSetRGBFillColor(ctx, br, bgc, bb, ba);
    CGContextFillRect(ctx, bounds);

    /* Right hairline separator */
    NSColor *hairline = PDFKitHarmonyHairlineColor(dark);
    CGFloat hr = 0, hg = 0, hb = 0, ha = 0.12;
    NSColor *hRGB = [hairline colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
    if (hRGB) [hRGB getRed:&hr green:&hg blue:&hb alpha:&ha];
    CGContextSetRGBFillColor(ctx, hr, hg, hb, ha);
    CGContextFillRect(ctx, CGRectMake(bounds.size.width - 1.0, 0.0, 1.0, bounds.size.height));

    PDFDocument *doc = _pdfView.document;
    if (!doc || doc.pageCount == 0) return;

    PDFPage *activePage = _pdfView.currentPage;
    NSUInteger activeIdx = activePage ? [doc indexForPage:activePage] : 0;

    NSColor *accent = PDFKitHarmonyAccentColor(dark);
    CGFloat ar = 0.12, ag = 0.48, ab = 0.39, aa = 1.0;
    NSColor *aRGB = [accent colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
    if (aRGB) [aRGB getRed:&ar green:&ag blue:&ab alpha:&aa];

    for (NSUInteger i = 0; i < doc.pageCount; i++) {
        CGRect cell = [self _cellRectForIndex:i];
        if (!CGRectIntersectsRect(cell, bounds)) continue;

        PDFPage *page = [doc pageAtIndex:i];
        if (!page) continue;

        NSNumber *key = @(i);
        os_unfair_lock_lock(&_cacheLock);
        NSImage *thumb = _thumbCache[key];
        os_unfair_lock_unlock(&_cacheLock);

        if (!thumb) {
            thumb = [page thumbnailOfSize:_thumbnailSize forBox:kPDFDisplayBoxCropBox];
            if (thumb) {
                os_unfair_lock_lock(&_cacheLock);
                _thumbCache[key] = thumb;
                os_unfair_lock_unlock(&_cacheLock);
            }
        }

        CGFloat availW = cell.size.width;
        CGFloat availH = cell.size.height - 24.0;
        NSSize tSz = thumb ? thumb.size : NSMakeSize(availW, availH);
        CGFloat ratio = MIN(availW / MAX(1.0, tSz.width), availH / MAX(1.0, tSz.height));
        CGFloat drawW = floor(tSz.width * ratio);
        CGFloat drawH = floor(tSz.height * ratio);
        CGRect imgRect = CGRectMake(floor(cell.origin.x + (availW - drawW) * 0.5),
                                    floor(cell.origin.y + (availH - drawH) * 0.5),
                                    drawW, drawH);

        BOOL isSelected = (i == activeIdx);

        /* Soft 2-layer rounded thumbnail drop shadow */
        CGContextSaveGState(ctx);
        CGRect shOuter = CGRectOffset(CGRectInset(imgRect, -2.0, -2.0), 0.0, 3.0);
        CGPathRef pOuter = CGPathCreateWithRoundedRect(shOuter, 4.0, 4.0, NULL);
        CGContextSetRGBFillColor(ctx, 0.0, 0.0, 0.0, dark ? 0.22 : 0.04);
        if (pOuter) { CGContextAddPath(ctx, pOuter); CGContextFillPath(ctx); CGPathRelease(pOuter); }
        CGRect shInner = CGRectOffset(CGRectInset(imgRect, -0.5, -0.5), 0.0, 1.5);
        CGPathRef pInner = CGPathCreateWithRoundedRect(shInner, 2.5, 2.5, NULL);
        CGContextSetRGBFillColor(ctx, 0.0, 0.0, 0.0, dark ? 0.36 : 0.075);
        if (pInner) { CGContextAddPath(ctx, pInner); CGContextFillPath(ctx); CGPathRelease(pInner); }
        CGContextRestoreGState(ctx);

        /* White paper backing + crisp thumbnail image */
        CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, 1.0);
        CGContextFillRect(ctx, imgRect);
        if (thumb) {
            CGImageRef thumbCG = NULL;
            for (NSImageRep *rep in [thumb representations]) {
                if ([rep isKindOfClass:[NSBitmapImageRep class]]) {
                    thumbCG = [(NSBitmapImageRep *)rep CGImage];
                    if (thumbCG) break;
                }
            }
            if (thumbCG) {
                CGContextSaveGState(ctx);
                CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
                CGContextTranslateCTM(ctx, 0.0, imgRect.origin.y + CGRectGetMaxY(imgRect));
                CGContextScaleCTM(ctx, 1.0, -1.0);
                CGContextDrawImage(ctx, imgRect, thumbCG);
                CGContextRestoreGState(ctx);
            } else {
                [thumb drawInRect:NSRectFromCGRect(imgRect)
                         fromRect:NSZeroRect
                        operation:NSCompositingOperationSourceOver
                         fraction:1.0];
            }
        }

        /* Active Eden Emerald/Jade selection ring or subtle hairline border */
        if (isSelected) {
            CGRect ringRect = CGRectInset(imgRect, -3.5, -3.5);
            CGPathRef ringPath = CGPathCreateWithRoundedRect(ringRect, 5.0, 5.0, NULL);
            if (ringPath) {
                CGContextSetRGBStrokeColor(ctx, ar, ag, ab, 1.0);
                CGContextSetLineWidth(ctx, 2.5);
                CGContextAddPath(ctx, ringPath);
                CGContextStrokePath(ctx);
                CGPathRelease(ringPath);
            }
        } else {
            CGContextSetRGBStrokeColor(ctx, hr, hg, hb, ha);
            CGContextSetLineWidth(ctx, 1.0);
            CGContextStrokeRect(ctx, CGRectInset(imgRect, 0.5, 0.5));
        }

        /* Page number pill label underneath */
        NSString *lbl = page.label ?: [NSString stringWithFormat:@"%lu", (unsigned long)(i + 1)];
        NSFont *font = [NSFont systemFontOfSize:11.0];
        NSColor *textColor = isSelected ? [NSColor whiteColor] : PDFKitHarmonySecondaryLabelColor(dark);
        NSDictionary *attrs = @{
            NSFontAttributeName: font,
            NSForegroundColorAttributeName: textColor
        };
        NSSize txtSz = [lbl sizeWithAttributes:attrs];
        CGFloat pillW = MAX(22.0, ceil(txtSz.width) + 12.0);
        CGFloat pillH = 18.0;
        CGRect pillRect = CGRectMake(floor(CGRectGetMidX(imgRect) - pillW * 0.5),
                                     CGRectGetMaxY(imgRect) + 9.0,
                                     pillW, pillH);
        if (isSelected) {
            CGPathRef pillPath = CGPathCreateWithRoundedRect(pillRect, 9.0, 9.0, NULL);
            if (pillPath) {
                CGContextSetRGBFillColor(ctx, ar, ag, ab, 1.0);
                CGContextAddPath(ctx, pillPath);
                CGContextFillPath(ctx);
                CGPathRelease(pillPath);
            }
        }
        NSPoint txtPt = NSMakePoint(floor(CGRectGetMidX(pillRect) - txtSz.width * 0.5),
                                    floor(CGRectGetMidY(pillRect) - txtSz.height * 0.5));
        [lbl drawAtPoint:txtPt withAttributes:attrs];
    }
}

@end
