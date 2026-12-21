// SPDX-License-Identifier: MPL-2.0
//
// PDFPage.m — PDFPage backed by PDFium with 2x Retina rendering, text & annotations
// Copyright (C) 2026 EdenOS Contributors

#import "PDFKitInternal.h"
#import "PDFiumBridge.h"
#import <math.h>
#import <stdlib.h>

static NSString *PDFKitSubtypeNameFromPDFium(FPDF_ANNOTATION_SUBTYPE sub) {
    switch (sub) {
        case FPDF_ANNOT_TEXT: return @"Text";
        case FPDF_ANNOT_LINK: return @"Link";
        case FPDF_ANNOT_FREETEXT: return @"FreeText";
        case FPDF_ANNOT_LINE: return @"Line";
        case FPDF_ANNOT_SQUARE: return @"Square";
        case FPDF_ANNOT_CIRCLE: return @"Circle";
        case FPDF_ANNOT_POLYGON: return @"Polygon";
        case FPDF_ANNOT_POLYLINE: return @"PolyLine";
        case FPDF_ANNOT_HIGHLIGHT: return @"Highlight";
        case FPDF_ANNOT_UNDERLINE: return @"Underline";
        case FPDF_ANNOT_SQUIGGLY: return @"Squiggly";
        case FPDF_ANNOT_STRIKEOUT: return @"StrikeOut";
        case FPDF_ANNOT_STAMP: return @"Stamp";
        case FPDF_ANNOT_INK: return @"Ink";
        case FPDF_ANNOT_POPUP: return @"Popup";
        case FPDF_ANNOT_WIDGET: return @"Widget";
        default: return @"Annotation";
    }
}

@implementation PDFPage {
    __weak PDFDocument *_document;
    NSUInteger _pageIndex;
    BOOL _displaysAnnotations;
    NSMutableArray<PDFAnnotation *> *_annotations;
    BOOL _annotationsLoaded;
    NSString *_cachedString;
    BOOL _stringLoaded;
    BOOL _hasCustomBox[5];
    CGRect _customBoxes[5];
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _pageIndex = 0;
        _displaysAnnotations = YES;
        _annotations = [[NSMutableArray alloc] init];
    }
    return self;
}

- (instancetype)_initWithDocument:(PDFDocument *)document pageIndex:(NSUInteger)pageIndex {
    self = [self init];
    if (self) {
        _document = document;
        _pageIndex = pageIndex;
    }
    return self;
}

- (NSUInteger)_pageIndex {
    return _pageIndex;
}

- (void)set_pageIndex:(NSUInteger)pageIndex {
    _pageIndex = pageIndex;
}

- (PDFDocument *)_documentRef {
    return _document;
}

- (void)set_documentRef:(PDFDocument *)documentRef {
    _document = documentRef;
}

- (PDFDocument *)document {
    return _document;
}

- (CGPDFPageRef)pageRef {
    PDFDocument *doc = _document;
    if (!doc) return NULL;
    CGPDFDocumentRef cgDoc = doc.documentRef;
    if (!cgDoc) return NULL;
    return CGPDFDocumentGetPage(cgDoc, _pageIndex + 1);
}

- (NSString *)label {
    PDFDocument *doc = _document;
    PDFiumDocHandle *handle = doc.pdfiumHandle;
    if (!handle) return [NSString stringWithFormat:@"%lu", (unsigned long)(_pageIndex + 1)];

    __block NSString *lbl = nil;
    [handle performLocked:^(FPDF_DOCUMENT fdoc) {
        if (!fdoc) return;
        unsigned long needed = FPDF_GetPageLabel(fdoc, (int)_pageIndex, NULL, 0);
        if (needed >= 2) {
            unsigned short *buf = (unsigned short *)calloc(1, needed + 2);
            if (buf) {
                unsigned long got = FPDF_GetPageLabel(fdoc, (int)_pageIndex, buf, needed);
                lbl = PDFiumStringFromUTF16LE(buf, got);
                free(buf);
            }
        }
    }];
    if (lbl && lbl.length > 0) return lbl;
    return [NSString stringWithFormat:@"%lu", (unsigned long)(_pageIndex + 1)];
}

- (PDFRect)boundsForBox:(PDFDisplayBox)box {
    if (box >= kPDFDisplayBoxMediaBox && box <= kPDFDisplayBoxArtBox && _hasCustomBox[box]) {
        return NSRectFromCGRect(_customBoxes[box]);
    }
    PDFDocument *doc = _document;
    PDFiumDocHandle *handle = doc.pdfiumHandle;
    if (!handle) return NSMakeRect(0, 0, 612, 792);

    __block CGRect rect = CGRectZero;
    [handle performLocked:^(FPDF_DOCUMENT fdoc) {
        if (!fdoc) return;
        FPDF_PAGE page = FPDF_LoadPage(fdoc, (int)_pageIndex);
        if (!page) return;
        float l = 0, b = 0, r = 0, t = 0;
        FPDF_BOOL ok = 0;
        switch (box) {
            case kPDFDisplayBoxMediaBox:
                ok = FPDFPage_GetMediaBox(page, &l, &b, &r, &t);
                break;
            case kPDFDisplayBoxCropBox:
                ok = FPDFPage_GetCropBox(page, &l, &b, &r, &t);
                if (!ok) ok = FPDFPage_GetMediaBox(page, &l, &b, &r, &t);
                break;
            case kPDFDisplayBoxBleedBox:
                ok = FPDFPage_GetBleedBox(page, &l, &b, &r, &t);
                if (!ok) ok = FPDFPage_GetCropBox(page, &l, &b, &r, &t);
                if (!ok) ok = FPDFPage_GetMediaBox(page, &l, &b, &r, &t);
                break;
            case kPDFDisplayBoxTrimBox:
                ok = FPDFPage_GetTrimBox(page, &l, &b, &r, &t);
                if (!ok) ok = FPDFPage_GetCropBox(page, &l, &b, &r, &t);
                if (!ok) ok = FPDFPage_GetMediaBox(page, &l, &b, &r, &t);
                break;
            case kPDFDisplayBoxArtBox:
                ok = FPDFPage_GetArtBox(page, &l, &b, &r, &t);
                if (!ok) ok = FPDFPage_GetCropBox(page, &l, &b, &r, &t);
                if (!ok) ok = FPDFPage_GetMediaBox(page, &l, &b, &r, &t);
                break;
        }
        if (ok && r > l && t > b) {
            rect = CGRectMake((CGFloat)l, (CGFloat)b, (CGFloat)(r - l), (CGFloat)(t - b));
        } else {
            float w = FPDF_GetPageWidthF(page);
            float h = FPDF_GetPageHeightF(page);
            rect = CGRectMake(0, 0, (CGFloat)w, (CGFloat)h);
        }
        FPDF_ClosePage(page);
    }];
    return NSRectFromCGRect(rect);
}

- (void)setBounds:(PDFRect)bounds forBox:(PDFDisplayBox)box {
    if (box < kPDFDisplayBoxMediaBox || box > kPDFDisplayBoxArtBox) return;
    _hasCustomBox[box] = YES;
    _customBoxes[box] = NSRectToCGRect(bounds);

    PDFiumDocHandle *handle = _document.pdfiumHandle;
    if (!handle) return;
    float l = (float)bounds.origin.x;
    float b = (float)bounds.origin.y;
    float r = (float)(bounds.origin.x + bounds.size.width);
    float t = (float)(bounds.origin.y + bounds.size.height);
    [handle performLocked:^(FPDF_DOCUMENT fdoc) {
        if (!fdoc) return;
        FPDF_PAGE page = FPDF_LoadPage(fdoc, (int)_pageIndex);
        if (!page) return;
        switch (box) {
            case kPDFDisplayBoxMediaBox: FPDFPage_SetMediaBox(page, l, b, r, t); break;
            case kPDFDisplayBoxCropBox:  FPDFPage_SetCropBox(page, l, b, r, t); break;
            case kPDFDisplayBoxBleedBox: FPDFPage_SetBleedBox(page, l, b, r, t); break;
            case kPDFDisplayBoxTrimBox:  FPDFPage_SetTrimBox(page, l, b, r, t); break;
            case kPDFDisplayBoxArtBox:   FPDFPage_SetArtBox(page, l, b, r, t); break;
        }
        FPDF_ClosePage(page);
    }];
}

- (NSInteger)rotation {
    PDFiumDocHandle *handle = _document.pdfiumHandle;
    if (!handle) return 0;
    __block NSInteger deg = 0;
    [handle performLocked:^(FPDF_DOCUMENT fdoc) {
        if (!fdoc) return;
        FPDF_PAGE page = FPDF_LoadPage(fdoc, (int)_pageIndex);
        if (!page) return;
        int rot = FPDFPage_GetRotation(page);
        deg = (rot & 3) * 90;
        FPDF_ClosePage(page);
    }];
    return deg;
}

- (void)setRotation:(NSInteger)rotation {
    NSInteger norm = ((rotation % 360) + 360) % 360;
    int quad = (int)((norm / 90) & 3);
    PDFiumDocHandle *handle = _document.pdfiumHandle;
    if (!handle) return;
    [handle performLocked:^(FPDF_DOCUMENT fdoc) {
        if (!fdoc) return;
        FPDF_PAGE page = FPDF_LoadPage(fdoc, (int)_pageIndex);
        if (!page) return;
        FPDFPage_SetRotation(page, quad);
        FPDF_ClosePage(page);
    }];
}

- (CGAffineTransform)transformForBox:(PDFDisplayBox)box {
    CGRect rect = NSRectToCGRect([self boundsForBox:box]);
    NSInteger rot = self.rotation;
    CGAffineTransform t = CGAffineTransformMakeTranslation(-rect.origin.x, -rect.origin.y);
    if (rot == 90) {
        t = CGAffineTransformConcat(t, CGAffineTransformMake(0, -1, 1, 0, 0, rect.size.width));
    } else if (rot == 180) {
        t = CGAffineTransformConcat(t, CGAffineTransformMake(-1, 0, 0, -1, rect.size.width, rect.size.height));
    } else if (rot == 270) {
        t = CGAffineTransformConcat(t, CGAffineTransformMake(0, 1, -1, 0, rect.size.height, 0));
    }
    return t;
}

- (CGImageRef)_createRenderedCGImageForBox:(PDFDisplayBox)box
                                     scale:(CGFloat)scale
                                  clipRect:(CGRect)pageSubRect
                           drawAnnotations:(BOOL)drawAnnotations {
    (void)box;
    PDFiumDocHandle *handle = _document.pdfiumHandle;
    if (!handle) return NULL;
    return [handle createRenderedImageForPageIndex:(int)_pageIndex
                                             scale:scale
                                    topLeftSubRect:pageSubRect
                                   drawAnnotations:drawAnnotations
                                       opaquePaper:YES];
}

- (void)drawWithBox:(PDFDisplayBox)box toContext:(CGContextRef)context {
    if (!context) return;
    CGRect pageBox = NSRectToCGRect([self boundsForBox:box]);
    if (pageBox.size.width <= 0.0 || pageBox.size.height <= 0.0) return;

    CGAffineTransform ctm = CGContextGetCTM(context);
    CGFloat sx = hypot(ctm.a, ctm.b);
    CGFloat sy = hypot(ctm.c, ctm.d);
    CGFloat scale = MAX(sx, sy);
    if (scale < 1.0) scale = 2.0; /* crisp 2x default when CTM is unscaled/degenerate */
    if (scale > 4.0) scale = 4.0;

    CGImageRef img = [self _createRenderedCGImageForBox:box
                                                  scale:scale
                                               clipRect:CGRectZero
                                        drawAnnotations:_displaysAnnotations];
    if (!img) return;

    CGContextSaveGState(context);
    CGContextSetInterpolationQuality(context, kCGInterpolationHigh);
    CGContextDrawImage(context, CGRectMake(0.0, 0.0, pageBox.size.width, pageBox.size.height), img);
    CGImageRelease(img);

    if (_displaysAnnotations && _annotationsLoaded) {
        for (PDFAnnotation *annot in _annotations) {
            if (!annot._isFromPDFium && annot.shouldDisplay) {
                [annot drawWithBox:box inContext:context];
            }
        }
    }
    CGContextRestoreGState(context);
}

- (PDFKitPlatformImage *)thumbnailOfSize:(PDFSize)size forBox:(PDFDisplayBox)box {
    CGRect pageBox = NSRectToCGRect([self boundsForBox:box]);
    if (pageBox.size.width <= 0 || pageBox.size.height <= 0 || size.width <= 0 || size.height <= 0) {
        return [[NSImage alloc] initWithSize:NSMakeSize(MAX(1.0, size.width), MAX(1.0, size.height))];
    }
    CGFloat ratio = MIN(size.width / pageBox.size.width, size.height / pageBox.size.height);
    CGFloat fitW = MAX(1.0, floor(pageBox.size.width * ratio));
    CGFloat fitH = MAX(1.0, floor(pageBox.size.height * ratio));
    /* Render at 2x Retina pixel density for crisp thumbnails */
    CGFloat renderScale = ratio * 2.0;
    CGImageRef cgImg = [self _createRenderedCGImageForBox:box
                                                    scale:renderScale
                                                 clipRect:CGRectZero
                                          drawAnnotations:_displaysAnnotations];
    if (!cgImg) {
        return [[NSImage alloc] initWithSize:NSMakeSize(fitW, fitH)];
    }
    NSImage *img = [[NSImage alloc] initWithCGImage:cgImg size:NSMakeSize(fitW, fitH)];
    CGImageRelease(cgImg);
    return img;
}

- (BOOL)displaysAnnotations {
    return _displaysAnnotations;
}

- (void)setDisplaysAnnotations:(BOOL)displaysAnnotations {
    _displaysAnnotations = displaysAnnotations;
}

- (void)_loadAnnotationsIfNeeded {
    if (_annotationsLoaded) return;
    _annotationsLoaded = YES;

    PDFDocument *doc = _document;
    PDFiumDocHandle *handle = doc.pdfiumHandle;
    if (!handle) return;

    NSMutableArray<PDFAnnotation *> *loaded = [[NSMutableArray alloc] init];
    NSMutableArray<NSValue *> *seenLinkRects = [[NSMutableArray alloc] init];

    [handle performLocked:^(FPDF_DOCUMENT fdoc) {
        if (!fdoc) return;
        FPDF_PAGE page = FPDF_LoadPage(fdoc, (int)_pageIndex);
        if (!page) return;

        /* 1. Enumerate page annotations via FPDFPage_GetAnnot* */
        int annotCount = FPDFPage_GetAnnotCount(page);
        for (int i = 0; i < annotCount; i++) {
            FPDF_ANNOTATION fa = FPDFPage_GetAnnot(page, i);
            if (!fa) continue;

            FS_RECTF fr;
            memset(&fr, 0, sizeof(fr));
            CGRect r = CGRectZero;
            if (FPDFAnnot_GetRect(fa, &fr)) {
                CGFloat x0 = MIN(fr.left, fr.right);
                CGFloat y0 = MIN(fr.bottom, fr.top);
                CGFloat x1 = MAX(fr.left, fr.right);
                CGFloat y1 = MAX(fr.bottom, fr.top);
                r = CGRectMake(x0, y0, x1 - x0, y1 - y0);
            }

            FPDF_ANNOTATION_SUBTYPE sub = FPDFAnnot_GetSubtype(fa);
            NSString *typeName = PDFKitSubtypeNameFromPDFium(sub);
            PDFAnnotation *annot = [[PDFAnnotation alloc] initWithBounds:NSRectFromCGRect(r)
                                                                 forType:typeName
                                                          withProperties:nil];
            annot.page = self;
            annot._isFromPDFium = YES;

            unsigned int cr = 0, cg = 0, cb = 0, ca = 0;
            if (FPDFAnnot_GetColor(fa, FPDFANNOT_COLORTYPE_Color, &cr, &cg, &cb, &ca)) {
                annot.color = [NSColor colorWithCalibratedRed:(cr / 255.0)
                                                        green:(cg / 255.0)
                                                         blue:(cb / 255.0)
                                                        alpha:(ca > 0 ? ca / 255.0 : 1.0)];
            }

            unsigned long contentsLen = FPDFAnnot_GetStringValue(fa, "Contents", NULL, 0);
            if (contentsLen >= 2) {
                unsigned short *buf = (unsigned short *)calloc(1, contentsLen + 2);
                if (buf) {
                    unsigned long got = FPDFAnnot_GetStringValue(fa, "Contents", buf, contentsLen);
                    NSString *s = PDFiumStringFromUTF16LE(buf, got);
                    if (s.length > 0) annot.contents = s;
                    free(buf);
                }
            }

            if (sub == FPDF_ANNOT_LINK) {
                FPDF_LINK flink = FPDFAnnot_GetLink(fa);
                if (flink) {
                    FPDF_DEST fdest = FPDFLink_GetDest(fdoc, flink);
                    if (fdest) {
                        PDFDestination *dest = [doc _destinationFromFPDFDest:fdest];
                        if (dest) annot.destination = dest;
                    }
                    FPDF_ACTION fact = FPDFLink_GetAction(flink);
                    if (fact) {
                        PDFAction *act = [doc _actionFromFPDFAction:fact];
                        if (act) annot.action = act;
                    }
                }
                [seenLinkRects addObject:[NSValue valueWithRect:NSRectFromCGRect(r)]];
            }

            FPDFPage_CloseAnnot(fa);
            [loaded addObject:annot];
        }

        /* 2. Enumerate FPDFLink_Enumerate for any links not returned above */
        int startPos = 0;
        FPDF_LINK flink = NULL;
        while (FPDFLink_Enumerate(page, &startPos, &flink)) {
            if (!flink) continue;
            FS_RECTF fr;
            memset(&fr, 0, sizeof(fr));
            CGRect r = CGRectZero;
            if (FPDFLink_GetAnnotRect(flink, &fr)) {
                CGFloat x0 = MIN(fr.left, fr.right);
                CGFloat y0 = MIN(fr.bottom, fr.top);
                CGFloat x1 = MAX(fr.left, fr.right);
                CGFloat y1 = MAX(fr.bottom, fr.top);
                r = CGRectMake(x0, y0, x1 - x0, y1 - y0);
            }
            BOOL duplicate = NO;
            for (NSValue *v in seenLinkRects) {
                CGRect sr = NSRectToCGRect([v rectValue]);
                if (fabs(sr.origin.x - r.origin.x) < 1.0 &&
                    fabs(sr.origin.y - r.origin.y) < 1.0 &&
                    fabs(sr.size.width - r.size.width) < 1.0 &&
                    fabs(sr.size.height - r.size.height) < 1.0) {
                    duplicate = YES;
                    break;
                }
            }
            if (duplicate) continue;

            PDFAnnotation *annot = [[PDFAnnotation alloc] initWithBounds:NSRectFromCGRect(r)
                                                                 forType:PDFAnnotationSubtypeLink
                                                          withProperties:nil];
            annot.page = self;
            annot._isFromPDFium = YES;
            FPDF_DEST fdest = FPDFLink_GetDest(fdoc, flink);
            if (fdest) {
                PDFDestination *dest = [doc _destinationFromFPDFDest:fdest];
                if (dest) annot.destination = dest;
            }
            FPDF_ACTION fact = FPDFLink_GetAction(flink);
            if (fact) {
                PDFAction *act = [doc _actionFromFPDFAction:fact];
                if (act) annot.action = act;
            }
            [loaded addObject:annot];
        }

        FPDF_ClosePage(page);
    }];

    [_annotations addObjectsFromArray:loaded];
}

- (NSArray<PDFAnnotation *> *)annotations {
    [self _loadAnnotationsIfNeeded];
    return [_annotations copy];
}

- (void)addAnnotation:(PDFAnnotation *)annotation {
    if (!annotation) return;
    [self _loadAnnotationsIfNeeded];
    annotation.page = self;
    annotation._isFromPDFium = NO;
    [_annotations addObject:annotation];
}

- (void)removeAnnotation:(PDFAnnotation *)annotation {
    if (!annotation) return;
    [self _loadAnnotationsIfNeeded];
    [_annotations removeObject:annotation];
    annotation.page = nil;
}

- (PDFAnnotation *)annotationAtPoint:(PDFPoint)point {
    [self _loadAnnotationsIfNeeded];
    CGPoint pt = NSPointToCGPoint(point);
    /* Reverse order so topmost annotation wins */
    for (NSInteger i = (NSInteger)_annotations.count - 1; i >= 0; i--) {
        PDFAnnotation *a = _annotations[(NSUInteger)i];
        if (!a.shouldDisplay) continue;
        if (CGRectContainsPoint(NSRectToCGRect(a.bounds), pt)) {
            return a;
        }
    }
    return nil;
}

- (NSUInteger)numberOfCharacters {
    NSString *s = self.string;
    return s ? s.length : 0;
}

- (NSString *)string {
    if (_stringLoaded) return _cachedString;
    _stringLoaded = YES;

    PDFiumDocHandle *handle = _document.pdfiumHandle;
    if (!handle) {
        _cachedString = @"";
        return _cachedString;
    }

    __block NSString *extracted = @"";
    [handle performLocked:^(FPDF_DOCUMENT fdoc) {
        if (!fdoc) return;
        FPDF_PAGE page = FPDF_LoadPage(fdoc, (int)_pageIndex);
        if (!page) return;
        FPDF_TEXTPAGE tp = FPDFText_LoadPage(page);
        if (tp) {
            int count = FPDFText_CountChars(tp);
            if (count > 0) {
                unsigned short *buf = (unsigned short *)calloc((size_t)count + 2, sizeof(unsigned short));
                if (buf) {
                    int written = FPDFText_GetText(tp, 0, count, buf);
                    if (written > 0) {
                        NSString *s = PDFiumStringFromUTF16LE(buf, (unsigned long)written * 2);
                        if (s) extracted = s;
                    }
                    free(buf);
                }
            }
            FPDFText_ClosePage(tp);
        }
        FPDF_ClosePage(page);
    }];
    _cachedString = extracted;
    return _cachedString;
}

- (NSAttributedString *)attributedString {
    NSString *s = self.string;
    if (!s) return nil;
    return [[NSAttributedString alloc] initWithString:s];
}

- (NSData *)dataRepresentation {
    return nil;
}

- (PDFRect)characterBoundsAtIndex:(NSInteger)index {
    if (index < 0) return NSZeroRect;
    PDFiumDocHandle *handle = _document.pdfiumHandle;
    if (!handle) return NSZeroRect;

    __block CGRect rect = CGRectZero;
    [handle performLocked:^(FPDF_DOCUMENT fdoc) {
        if (!fdoc) return;
        FPDF_PAGE page = FPDF_LoadPage(fdoc, (int)_pageIndex);
        if (!page) return;
        FPDF_TEXTPAGE tp = FPDFText_LoadPage(page);
        if (tp) {
            double left = 0, right = 0, bottom = 0, top = 0;
            if (FPDFText_GetCharBox(tp, (int)index, &left, &right, &bottom, &top)) {
                rect = CGRectMake((CGFloat)left, (CGFloat)bottom,
                                  (CGFloat)MAX(0.0, right - left),
                                  (CGFloat)MAX(0.0, top - bottom));
            }
            FPDFText_ClosePage(tp);
        }
        FPDF_ClosePage(page);
    }];
    return NSRectFromCGRect(rect);
}

- (NSInteger)characterIndexAtPoint:(PDFPoint)point {
    PDFiumDocHandle *handle = _document.pdfiumHandle;
    if (!handle) return NSNotFound;

    __block NSInteger found = NSNotFound;
    [handle performLocked:^(FPDF_DOCUMENT fdoc) {
        if (!fdoc) return;
        FPDF_PAGE page = FPDF_LoadPage(fdoc, (int)_pageIndex);
        if (!page) return;
        FPDF_TEXTPAGE tp = FPDFText_LoadPage(page);
        if (tp) {
            int idx = FPDFText_GetCharIndexAtPos(tp, (double)point.x, (double)point.y, 6.0, 6.0);
            if (idx >= 0) found = (NSInteger)idx;
            FPDFText_ClosePage(tp);
        }
        FPDF_ClosePage(page);
    }];
    return found;
}

- (NSArray<NSValue *> *)_lineRectsForRange:(NSRange)range {
    NSMutableArray<NSValue *> *rects = [[NSMutableArray alloc] init];
    if (range.length == 0) return rects;
    PDFiumDocHandle *handle = _document.pdfiumHandle;
    if (!handle) return rects;

    [handle performLocked:^(FPDF_DOCUMENT fdoc) {
        if (!fdoc) return;
        FPDF_PAGE page = FPDF_LoadPage(fdoc, (int)_pageIndex);
        if (!page) return;
        FPDF_TEXTPAGE tp = FPDFText_LoadPage(page);
        if (tp) {
            int rectCount = FPDFText_CountRects(tp, (int)range.location, (int)range.length);
            for (int i = 0; i < rectCount; i++) {
                double l = 0, t = 0, r = 0, b = 0;
                if (FPDFText_GetRect(tp, i, &l, &t, &r, &b)) {
                    CGRect cr = CGRectMake((CGFloat)l, (CGFloat)b,
                                           (CGFloat)MAX(0.0, r - l),
                                           (CGFloat)MAX(0.0, t - b));
                    if (!CGRectIsEmpty(cr)) {
                        [rects addObject:[NSValue valueWithRect:NSRectFromCGRect(cr)]];
                    }
                }
            }
            FPDFText_ClosePage(tp);
        }
        FPDF_ClosePage(page);
    }];
    return rects;
}

- (PDFSelection *)selectionForRange:(NSRange)range {
    NSUInteger len = self.numberOfCharacters;
    if (range.location >= len || range.length == 0) return nil;
    NSRange clamped = NSMakeRange(range.location, MIN(range.length, len - range.location));
    PDFSelection *sel = [[PDFSelection alloc] initWithDocument:_document];
    [sel _addRange:clamped onPage:self];
    return sel;
}

- (PDFSelection *)selectionForRect:(PDFRect)rect {
    CGRect target = NSRectToCGRect(rect);
    if (CGRectIsEmpty(target)) return nil;
    NSUInteger len = self.numberOfCharacters;
    if (len == 0) return nil;

    PDFiumDocHandle *handle = _document.pdfiumHandle;
    if (!handle) return nil;

    __block NSUInteger minIdx = NSNotFound;
    __block NSUInteger maxIdx = 0;
    [handle performLocked:^(FPDF_DOCUMENT fdoc) {
        if (!fdoc) return;
        FPDF_PAGE page = FPDF_LoadPage(fdoc, (int)_pageIndex);
        if (!page) return;
        FPDF_TEXTPAGE tp = FPDFText_LoadPage(page);
        if (tp) {
            int count = FPDFText_CountChars(tp);
            for (int i = 0; i < count; i++) {
                double l = 0, r = 0, b = 0, t = 0;
                if (FPDFText_GetCharBox(tp, i, &l, &r, &b, &t)) {
                    CGRect cb = CGRectMake((CGFloat)l, (CGFloat)b,
                                           (CGFloat)MAX(0.5, r - l),
                                           (CGFloat)MAX(0.5, t - b));
                    if (CGRectIntersectsRect(target, cb)) {
                        if (minIdx == NSNotFound) minIdx = (NSUInteger)i;
                        maxIdx = (NSUInteger)i;
                    }
                }
            }
            FPDFText_ClosePage(tp);
        }
        FPDF_ClosePage(page);
    }];

    if (minIdx == NSNotFound) return nil;
    return [self selectionForRange:NSMakeRange(minIdx, maxIdx - minIdx + 1)];
}

- (PDFSelection *)selectionForWordAtPoint:(PDFPoint)point {
    NSInteger idx = [self characterIndexAtPoint:point];
    if (idx == NSNotFound) return nil;
    NSString *s = self.string;
    if (!s || (NSUInteger)idx >= s.length) return nil;

    NSCharacterSet *ws = [NSCharacterSet whitespaceAndNewlineCharacterSet];
    NSUInteger start = (NSUInteger)idx;
    NSUInteger end = (NSUInteger)idx + 1;
    while (start > 0 && ![ws characterIsMember:[s characterAtIndex:start - 1]]) start--;
    while (end < s.length && ![ws characterIsMember:[s characterAtIndex:end]]) end++;
    return [self selectionForRange:NSMakeRange(start, end - start)];
}

- (PDFSelection *)selectionForLineAtPoint:(PDFPoint)point {
    NSInteger idx = [self characterIndexAtPoint:point];
    if (idx == NSNotFound) return nil;
    PDFSelection *sel = [self selectionForRange:NSMakeRange((NSUInteger)idx, 1)];
    [sel extendSelectionForLineBoundaries];
    return sel;
}

- (PDFSelection *)selectionFromPoint:(PDFPoint)startPoint toPoint:(PDFPoint)endPoint {
    NSInteger a = [self characterIndexAtPoint:startPoint];
    NSInteger b = [self characterIndexAtPoint:endPoint];
    if (a == NSNotFound || b == NSNotFound) {
        CGRect r = CGRectMake(MIN(startPoint.x, endPoint.x),
                              MIN(startPoint.y, endPoint.y),
                              fabs(endPoint.x - startPoint.x),
                              fabs(endPoint.y - startPoint.y));
        return [self selectionForRect:NSRectFromCGRect(r)];
    }
    NSUInteger lo = (NSUInteger)MIN(a, b);
    NSUInteger hi = (NSUInteger)MAX(a, b);
    return [self selectionForRange:NSMakeRange(lo, hi - lo + 1)];
}

- (id)copyWithZone:(NSZone *)zone {
    PDFPage *copy = [[PDFPage allocWithZone:zone] _initWithDocument:_document pageIndex:_pageIndex];
    copy.displaysAnnotations = _displaysAnnotations;
    return copy;
}

@end
