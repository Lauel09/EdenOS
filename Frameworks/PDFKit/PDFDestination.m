// SPDX-License-Identifier: MPL-2.0
//
// PDFDestination.m — Target page & coordinate destination in a PDFDocument
// Copyright (C) 2026 EdenOS Contributors

#import "PDFKitInternal.h"

@implementation PDFDestination {
    __weak PDFPage *_page;
    PDFPoint _point;
    CGFloat _zoom;
}

- (instancetype)init {
    return [self initWithPage:(PDFPage * _Nonnull)nil
                      atPoint:NSMakePoint(kPDFDestinationUnspecifiedValue, kPDFDestinationUnspecifiedValue)];
}

- (instancetype)initWithPage:(PDFPage *)page atPoint:(PDFPoint)point {
    self = [super init];
    if (self) {
        _page = page;
        _point = point;
        _zoom = kPDFDestinationUnspecifiedValue;
    }
    return self;
}

- (PDFPage *)page {
    return _page;
}

- (PDFPoint)point {
    return _point;
}

- (CGFloat)zoom {
    return _zoom;
}

- (void)setZoom:(CGFloat)zoom {
    _zoom = zoom;
}

- (NSComparisonResult)compare:(PDFDestination *)destination {
    if (!destination) return NSOrderedSame;
    PDFPage *p1 = _page;
    PDFPage *p2 = destination.page;
    if (p1 && p2 && p1.document && p1.document == p2.document) {
        NSUInteger i1 = [p1.document indexForPage:p1];
        NSUInteger i2 = [p2.document indexForPage:p2];
        if (i1 < i2) return NSOrderedAscending;
        if (i1 > i2) return NSOrderedDescending;
    }
    /* On the same page, PDF coordinates have higher Y closer to the top of the page. */
    CGFloat y1 = (_point.y == kPDFDestinationUnspecifiedValue) ? CGFLOAT_MAX : _point.y;
    CGFloat y2 = (destination.point.y == kPDFDestinationUnspecifiedValue) ? CGFLOAT_MAX : destination.point.y;
    if (y1 > y2) return NSOrderedAscending;
    if (y1 < y2) return NSOrderedDescending;
    return NSOrderedSame;
}

- (id)copyWithZone:(NSZone *)zone {
    PDFDestination *copy = [[PDFDestination allocWithZone:zone] initWithPage:_page atPoint:_point];
    copy.zoom = _zoom;
    return copy;
}

@end
