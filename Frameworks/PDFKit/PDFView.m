// SPDX-License-Identifier: MPL-2.0
//
// PDFView.m — High-DPI tiled PDFView with bounded 32 MiB LRU cache & EdenOS Harmony craft
// Copyright (C) 2026 EdenOS Contributors

#import "PDFKitInternal.h"
#import "PDFiumBridge.h"
#import <math.h>
#import <os/lock.h>

static const CGFloat kPDFTileSizePx = 512.0;
static const NSUInteger kPDFTileCacheMaxBytes = 32U * 1024U * 1024U; /* <= 32 MiB */

@interface _PDFTileEntry : NSObject
@property (nonatomic, copy) NSString *key;
@property (nonatomic) CGImageRef image;
@property (nonatomic) NSUInteger byteCost;
@property (nonatomic) uint64_t stamp;
@end

@implementation _PDFTileEntry
- (void)dealloc {
    if (_image) {
        CGImageRelease(_image);
        _image = NULL;
    }
}
@end

@interface _PDFTileCache : NSObject
@property (nonatomic, readonly) NSUInteger totalBytes;
@property (nonatomic, readonly) NSUInteger byteLimit;
- (nullable CGImageRef)copyImageForKey:(NSString *)key CF_RETURNS_RETAINED;
- (void)setImage:(CGImageRef)image forKey:(NSString *)key byteCost:(NSUInteger)byteCost;
- (void)removeAll;
@end

@implementation _PDFTileCache {
    os_unfair_lock _lock;
    NSMutableDictionary<NSString *, _PDFTileEntry *> *_map;
    NSUInteger _totalBytes;
    uint64_t _clock;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _lock = OS_UNFAIR_LOCK_INIT;
        _map = [[NSMutableDictionary alloc] init];
        _totalBytes = 0;
        _clock = 0;
    }
    return self;
}

- (NSUInteger)totalBytes {
    os_unfair_lock_lock(&_lock);
    NSUInteger b = _totalBytes;
    os_unfair_lock_unlock(&_lock);
    return b;
}

- (NSUInteger)byteLimit {
    return kPDFTileCacheMaxBytes;
}

- (CGImageRef)copyImageForKey:(NSString *)key {
    if (!key) return NULL;
    os_unfair_lock_lock(&_lock);
    _PDFTileEntry *entry = _map[key];
    CGImageRef out = NULL;
    if (entry && entry.image) {
        entry.stamp = ++_clock;
        out = CGImageRetain(entry.image);
    }
    os_unfair_lock_unlock(&_lock);
    return out;
}

- (void)setImage:(CGImageRef)image forKey:(NSString *)key byteCost:(NSUInteger)byteCost {
    if (!image || !key) return;
    os_unfair_lock_lock(&_lock);
    _PDFTileEntry *existing = _map[key];
    if (existing) {
        _totalBytes -= existing.byteCost;
        [_map removeObjectForKey:key];
    }

    while (_totalBytes + byteCost > kPDFTileCacheMaxBytes && _map.count > 0) {
        NSString *oldestKey = nil;
        uint64_t oldestStamp = UINT64_MAX;
        for (NSString *k in _map) {
            _PDFTileEntry *e = _map[k];
            if (e.stamp < oldestStamp) {
                oldestStamp = e.stamp;
                oldestKey = k;
            }
        }
        if (!oldestKey) break;
        _totalBytes -= _map[oldestKey].byteCost;
        [_map removeObjectForKey:oldestKey];
    }

    if (byteCost <= kPDFTileCacheMaxBytes) {
        _PDFTileEntry *entry = [[_PDFTileEntry alloc] init];
        entry.key = key;
        entry.image = CGImageRetain(image);
        entry.byteCost = byteCost;
        entry.stamp = ++_clock;
        _map[key] = entry;
        _totalBytes += byteCost;
    }
    os_unfair_lock_unlock(&_lock);
}

- (void)removeAll {
    os_unfair_lock_lock(&_lock);
    [_map removeAllObjects];
    _totalBytes = 0;
    os_unfair_lock_unlock(&_lock);
}

@end

@implementation PDFView {
    PDFDocument *_document;
    NSUInteger _currentPageIndex;
    PDFDisplayMode _displayMode;
    PDFDisplayDirection _displayDirection;
    BOOL _displaysPageBreaks;
    NSEdgeInsets _pageBreakMargins;
    PDFDisplayBox _displayBox;
    BOOL _displaysAsBook;
    BOOL _displaysRTL;
    NSColor *_customBackgroundColor;
    PDFInterpolationQuality _interpolationQuality;
    BOOL _pageShadowsEnabled;
    CGFloat _scaleFactor;
    CGFloat _minScaleFactor;
    CGFloat _maxScaleFactor;
    BOOL _autoScales;
    PDFSelection *_currentSelection;
    NSArray<PDFSelection *> *_highlightedSelections;

    NSMutableArray<NSValue *> *_pageFrames; /* CGRect in view coords (flipped) */
    CGFloat _contentHeight;
    CGFloat _scrollOffsetY;
    NSMutableArray<PDFDestination *> *_history;
    NSInteger _historyIndex;

    _PDFTileCache *_tileCache;
    NSMutableSet<NSString *> *_pendingTileKeys;
    os_unfair_lock _pendingLock;
}

- (void)_commonInit {
    _displayMode = kPDFDisplaySinglePageContinuous;
    _displayDirection = kPDFDisplayDirectionVertical;
    _displaysPageBreaks = YES;
    _pageBreakMargins = NSEdgeInsetsMake(22.0, 32.0, 22.0, 32.0);
    _displayBox = kPDFDisplayBoxCropBox;
    _interpolationQuality = kPDFInterpolationQualityHigh;
    _pageShadowsEnabled = YES;
    _scaleFactor = 1.0;
    _minScaleFactor = 0.25;
    _maxScaleFactor = 6.0;
    _autoScales = YES;
    _pageFrames = [[NSMutableArray alloc] init];
    _history = [[NSMutableArray alloc] init];
    _historyIndex = -1;
    _tileCache = [[_PDFTileCache alloc] init];
    _pendingTileKeys = [[NSMutableSet alloc] init];
    _pendingLock = OS_UNFAIR_LOCK_INIT;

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

- (BOOL)acceptsFirstResponder {
    return YES;
}

- (void)_themeDidChange:(NSNotification *)note {
    (void)note;
    dispatch_async(dispatch_get_main_queue(), ^{
        [self setNeedsDisplay:YES];
    });
}

- (NSUInteger)_tileCacheMemoryUsage {
    return _tileCache.totalBytes;
}

- (NSUInteger)_tileCacheByteLimit {
    return _tileCache.byteLimit;
}

- (PDFDocument *)document {
    return _document;
}

- (void)setDocument:(PDFDocument *)document {
    if (_document == document) return;
    _document = document;
    _currentPageIndex = 0;
    _scrollOffsetY = 0.0;
    _currentSelection = nil;
    _highlightedSelections = nil;
    [_history removeAllObjects];
    _historyIndex = -1;
    [_tileCache removeAll];
    [self layoutDocumentView];
    [[NSNotificationCenter defaultCenter] postNotificationName:PDFViewDocumentChangedNotification object:self];
    [[NSNotificationCenter defaultCenter] postNotificationName:PDFViewPageChangedNotification object:self];
    [self setNeedsDisplay:YES];
}

- (PDFPage *)currentPage {
    if (!_document || _document.pageCount == 0) return nil;
    NSUInteger idx = MIN(_currentPageIndex, _document.pageCount - 1);
    return [_document pageAtIndex:idx];
}

- (PDFDestination *)currentDestination {
    PDFPage *p = self.currentPage;
    if (!p) return nil;
    CGRect box = NSRectToCGRect([p boundsForBox:_displayBox]);
    PDFDestination *dest = [[PDFDestination alloc] initWithPage:p atPoint:NSMakePoint(box.origin.x, CGRectGetMaxY(box))];
    dest.zoom = _scaleFactor;
    return dest;
}

- (NSArray<PDFPage *> *)visiblePages {
    if (!_document || _document.pageCount == 0) return @[];
    if (_pageFrames.count != _document.pageCount) [self layoutDocumentView];
    CGRect vis = CGRectMake(0.0, _scrollOffsetY, self.bounds.size.width, self.bounds.size.height);
    NSMutableArray<PDFPage *> *out = [[NSMutableArray alloc] init];
    for (NSUInteger i = 0; i < _pageFrames.count; i++) {
        CGRect r = NSRectToCGRect([_pageFrames[i] rectValue]);
        if (CGRectIntersectsRect(vis, r)) {
            PDFPage *p = [_document pageAtIndex:i];
            if (p) [out addObject:p];
        }
    }
    if (out.count == 0 && self.currentPage) {
        [out addObject:self.currentPage];
    }
    return [out copy];
}

- (PDFDisplayMode)displayMode {
    return _displayMode;
}

- (void)setDisplayMode:(PDFDisplayMode)displayMode {
    if (_displayMode == displayMode) return;
    _displayMode = displayMode;
    [self layoutDocumentView];
    [[NSNotificationCenter defaultCenter] postNotificationName:PDFViewDisplayModeChangedNotification object:self];
    [self setNeedsDisplay:YES];
}

- (PDFDisplayDirection)displayDirection {
    return _displayDirection;
}

- (void)setDisplayDirection:(PDFDisplayDirection)displayDirection {
    _displayDirection = displayDirection;
    [self layoutDocumentView];
    [self setNeedsDisplay:YES];
}

- (BOOL)displaysPageBreaks {
    return _displaysPageBreaks;
}

- (void)setDisplaysPageBreaks:(BOOL)displaysPageBreaks {
    _displaysPageBreaks = displaysPageBreaks;
    [self layoutDocumentView];
    [self setNeedsDisplay:YES];
}

- (NSEdgeInsets)pageBreakMargins {
    return _pageBreakMargins;
}

- (void)setPageBreakMargins:(NSEdgeInsets)pageBreakMargins {
    _pageBreakMargins = pageBreakMargins;
    [self layoutDocumentView];
    [self setNeedsDisplay:YES];
}

- (PDFDisplayBox)displayBox {
    return _displayBox;
}

- (void)setDisplayBox:(PDFDisplayBox)displayBox {
    if (_displayBox == displayBox) return;
    _displayBox = displayBox;
    [_tileCache removeAll];
    [self layoutDocumentView];
    [[NSNotificationCenter defaultCenter] postNotificationName:PDFViewDisplayBoxChangedNotification object:self];
    [self setNeedsDisplay:YES];
}

- (BOOL)displaysAsBook {
    return _displaysAsBook;
}

- (void)setDisplaysAsBook:(BOOL)displaysAsBook {
    _displaysAsBook = displaysAsBook;
    [self layoutDocumentView];
    [self setNeedsDisplay:YES];
}

- (BOOL)displaysRTL {
    return _displaysRTL;
}

- (void)setDisplaysRTL:(BOOL)displaysRTL {
    _displaysRTL = displaysRTL;
    [self layoutDocumentView];
    [self setNeedsDisplay:YES];
}

- (NSColor *)backgroundColor {
    if (_customBackgroundColor) return _customBackgroundColor;
    return PDFKitHarmonyCanvasColor(PDFKitIsDarkAppearance(self));
}

- (void)setBackgroundColor:(NSColor *)backgroundColor {
    _customBackgroundColor = backgroundColor;
    [self setNeedsDisplay:YES];
}

- (PDFInterpolationQuality)interpolationQuality {
    return _interpolationQuality;
}

- (void)setInterpolationQuality:(PDFInterpolationQuality)interpolationQuality {
    _interpolationQuality = interpolationQuality;
    [self setNeedsDisplay:YES];
}

- (BOOL)pageShadowsEnabled {
    return _pageShadowsEnabled;
}

- (void)setPageShadowsEnabled:(BOOL)pageShadowsEnabled {
    _pageShadowsEnabled = pageShadowsEnabled;
    [self setNeedsDisplay:YES];
}

- (CGFloat)scaleFactorForSizeToFit {
    PDFPage *p = self.currentPage ?: [_document pageAtIndex:0];
    if (!p) return 1.0;
    CGRect box = NSRectToCGRect([p boundsForBox:_displayBox]);
    if (box.size.width <= 0.0 || box.size.height <= 0.0) return 1.0;

    CGFloat padX = _displaysPageBreaks ? (_pageBreakMargins.left + _pageBreakMargins.right) : 0.0;
    CGFloat padY = _displaysPageBreaks ? (_pageBreakMargins.top + _pageBreakMargins.bottom) : 0.0;
    CGFloat availW = MAX(40.0, self.bounds.size.width - padX);
    CGFloat availH = MAX(40.0, self.bounds.size.height - padY);

    BOOL twoUp = (_displayMode == kPDFDisplayTwoUp || _displayMode == kPDFDisplayTwoUpContinuous);
    CGFloat targetW = twoUp ? (box.size.width * 2.0 + 16.0) : box.size.width;
    CGFloat fitW = availW / targetW;
    CGFloat fitH = availH / box.size.height;

    CGFloat fit = (_displayMode == kPDFDisplaySinglePage || _displayMode == kPDFDisplayTwoUp)
                  ? MIN(fitW, fitH)
                  : fitW;
    return MAX(_minScaleFactor, MIN(_maxScaleFactor, fit));
}

- (CGFloat)scaleFactor {
    if (_autoScales && _document && self.bounds.size.width > 1.0) {
        return [self scaleFactorForSizeToFit];
    }
    return _scaleFactor;
}

- (void)setScaleFactor:(CGFloat)scaleFactor {
    CGFloat clamped = MAX(_minScaleFactor, MIN(_maxScaleFactor, scaleFactor));
    _autoScales = NO;
    if (fabs(_scaleFactor - clamped) < 0.0001) return;
    _scaleFactor = clamped;
    [self layoutDocumentView];
    [[NSNotificationCenter defaultCenter] postNotificationName:PDFViewScaleChangedNotification object:self];
    [self setNeedsDisplay:YES];
}

- (CGFloat)minScaleFactor {
    return _minScaleFactor;
}

- (void)setMinScaleFactor:(CGFloat)minScaleFactor {
    _minScaleFactor = MAX(0.05, minScaleFactor);
    if (_scaleFactor < _minScaleFactor) _scaleFactor = _minScaleFactor;
}

- (CGFloat)maxScaleFactor {
    return _maxScaleFactor;
}

- (void)setMaxScaleFactor:(CGFloat)maxScaleFactor {
    _maxScaleFactor = MAX(_minScaleFactor, maxScaleFactor);
    if (_scaleFactor > _maxScaleFactor) _scaleFactor = _maxScaleFactor;
}

- (BOOL)autoScales {
    return _autoScales;
}

- (void)setAutoScales:(BOOL)autoScales {
    _autoScales = autoScales;
    if (_autoScales) {
        _scaleFactor = [self scaleFactorForSizeToFit];
    }
    [self layoutDocumentView];
    [[NSNotificationCenter defaultCenter] postNotificationName:PDFViewScaleChangedNotification object:self];
    [self setNeedsDisplay:YES];
}

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    if (_autoScales && _document) {
        _scaleFactor = [self scaleFactorForSizeToFit];
    }
    [self layoutDocumentView];
}

- (void)layoutDocumentView {
    [_pageFrames removeAllObjects];
    _contentHeight = 0.0;
    if (!_document || _document.pageCount == 0) return;

    CGFloat scale = self.scaleFactor;
    _scaleFactor = scale;
    CGFloat viewW = MAX(self.bounds.size.width, 100.0);
    CGFloat gapY = _displaysPageBreaks ? MAX(16.0, _pageBreakMargins.bottom) : 0.0;
    CGFloat topPad = _displaysPageBreaks ? MAX(16.0, _pageBreakMargins.top) : 0.0;
    CGFloat gapX = _displaysPageBreaks ? 16.0 : 0.0;

    NSUInteger count = _document.pageCount;
    BOOL twoUp = (_displayMode == kPDFDisplayTwoUp || _displayMode == kPDFDisplayTwoUpContinuous);
    CGFloat y = topPad;

    if (!twoUp) {
        for (NSUInteger i = 0; i < count; i++) {
            PDFPage *p = [_document pageAtIndex:i];
            CGRect box = NSRectToCGRect([p boundsForBox:_displayBox]);
            CGFloat pw = box.size.width * scale;
            CGFloat ph = box.size.height * scale;
            CGFloat px = floor((viewW - pw) * 0.5);
            if (px < _pageBreakMargins.left && pw + _pageBreakMargins.left + _pageBreakMargins.right <= viewW) {
                px = _pageBreakMargins.left;
            }
            [_pageFrames addObject:[NSValue valueWithRect:NSMakeRect(px, y, pw, ph)]];
            y += ph + gapY;
        }
    } else {
        for (NSUInteger i = 0; i < count; i += 2) {
            PDFPage *p0 = [_document pageAtIndex:i];
            CGRect b0 = NSRectToCGRect([p0 boundsForBox:_displayBox]);
            CGFloat w0 = b0.size.width * scale;
            CGFloat h0 = b0.size.height * scale;

            if (i + 1 < count) {
                PDFPage *p1 = [_document pageAtIndex:i + 1];
                CGRect b1 = NSRectToCGRect([p1 boundsForBox:_displayBox]);
                CGFloat w1 = b1.size.width * scale;
                CGFloat h1 = b1.size.height * scale;
                CGFloat totalW = w0 + gapX + w1;
                CGFloat x0 = floor((viewW - totalW) * 0.5);
                [_pageFrames addObject:[NSValue valueWithRect:NSMakeRect(x0, y, w0, h0)]];
                [_pageFrames addObject:[NSValue valueWithRect:NSMakeRect(x0 + w0 + gapX, y, w1, h1)]];
                y += MAX(h0, h1) + gapY;
            } else {
                CGFloat x0 = floor((viewW - w0) * 0.5);
                [_pageFrames addObject:[NSValue valueWithRect:NSMakeRect(x0, y, w0, h0)]];
                y += h0 + gapY;
            }
        }
    }
    _contentHeight = y;
}

- (void)_pushHistoryDestination:(PDFDestination *)dest {
    if (!dest) return;
    if (_historyIndex >= 0 && (NSUInteger)_historyIndex + 1 < _history.count) {
        [_history removeObjectsInRange:NSMakeRange((NSUInteger)_historyIndex + 1, _history.count - (NSUInteger)_historyIndex - 1)];
    }
    [_history addObject:dest];
    _historyIndex = (NSInteger)_history.count - 1;
    [[NSNotificationCenter defaultCenter] postNotificationName:PDFViewChangedHistoryNotification object:self];
}

- (BOOL)canGoToFirstPage { return _document != nil && _document.pageCount > 0 && _currentPageIndex > 0; }
- (BOOL)canGoToLastPage { return _document != nil && _document.pageCount > 0 && _currentPageIndex + 1 < _document.pageCount; }
- (BOOL)canGoToNextPage { return [self canGoToLastPage]; }
- (BOOL)canGoToPreviousPage { return [self canGoToFirstPage]; }
- (BOOL)canGoBack { return _historyIndex > 0; }
- (BOOL)canGoForward { return _historyIndex >= 0 && (NSUInteger)_historyIndex + 1 < _history.count; }
- (BOOL)canZoomIn { return self.scaleFactor < _maxScaleFactor - 0.01; }
- (BOOL)canZoomOut { return self.scaleFactor > _minScaleFactor + 0.01; }

- (void)goToPage:(PDFPage *)page {
    if (!page || !_document) return;
    NSUInteger idx = [_document indexForPage:page];
    if (idx == NSNotFound) return;
    if (_pageFrames.count != _document.pageCount) [self layoutDocumentView];

    BOOL changed = (_currentPageIndex != idx);
    _currentPageIndex = idx;
    if (idx < _pageFrames.count) {
        CGRect pr = NSRectToCGRect([_pageFrames[idx] rectValue]);
        _scrollOffsetY = MAX(0.0, pr.origin.y - (_displaysPageBreaks ? 16.0 : 0.0));
    }
    if (changed) {
        PDFDestination *dest = self.currentDestination;
        if (dest) [self _pushHistoryDestination:dest];
        [[NSNotificationCenter defaultCenter] postNotificationName:PDFViewPageChangedNotification object:self];
        [[NSNotificationCenter defaultCenter] postNotificationName:PDFViewVisiblePagesChangedNotification object:self];
    }
    [self setNeedsDisplay:YES];
}

- (void)goToFirstPage:(id)sender {
    (void)sender;
    if (_document.pageCount > 0) [self goToPage:[_document pageAtIndex:0]];
}

- (void)goToLastPage:(id)sender {
    (void)sender;
    if (_document.pageCount > 0) [self goToPage:[_document pageAtIndex:_document.pageCount - 1]];
}

- (void)goToNextPage:(id)sender {
    (void)sender;
    if (_document && _currentPageIndex + 1 < _document.pageCount) {
        [self goToPage:[_document pageAtIndex:_currentPageIndex + 1]];
    }
}

- (void)goToPreviousPage:(id)sender {
    (void)sender;
    if (_document && _currentPageIndex > 0) {
        [self goToPage:[_document pageAtIndex:_currentPageIndex - 1]];
    }
}

- (void)goBack:(id)sender {
    (void)sender;
    if (!self.canGoBack) return;
    _historyIndex--;
    PDFDestination *d = _history[(NSUInteger)_historyIndex];
    if (d.page) [self goToPage:d.page];
}

- (void)goForward:(id)sender {
    (void)sender;
    if (!self.canGoForward) return;
    _historyIndex++;
    PDFDestination *d = _history[(NSUInteger)_historyIndex];
    if (d.page) [self goToPage:d.page];
}

- (void)goToDestination:(PDFDestination *)destination {
    if (!destination || !destination.page) return;
    if (destination.zoom != kPDFDestinationUnspecifiedValue && destination.zoom > 0.0) {
        self.scaleFactor = destination.zoom;
    }
    [self goToPage:destination.page];
}

- (void)goToSelection:(PDFSelection *)selection {
    if (!selection || selection.pages.count == 0) return;
    PDFPage *p = selection.pages.firstObject;
    [self goToPage:p];
    [self setCurrentSelection:selection animate:NO];
}

- (void)goToRect:(PDFRect)rect onPage:(PDFPage *)page {
    (void)rect;
    [self goToPage:page];
}

- (void)zoomIn:(id)sender {
    (void)sender;
    self.scaleFactor = self.scaleFactor * 1.25;
}

- (void)zoomOut:(id)sender {
    (void)sender;
    self.scaleFactor = self.scaleFactor / 1.25;
}

- (void)performAction:(PDFAction *)action {
    if (!action) return;
    if ([action isKindOfClass:[PDFActionGoTo class]]) {
        [self goToDestination:((PDFActionGoTo *)action).destination];
    } else if ([action isKindOfClass:[PDFActionURL class]]) {
        NSURL *u = ((PDFActionURL *)action).URL;
        if (u && [_delegate respondsToSelector:@selector(PDFViewWillClickOnLink:withURL:)]) {
            [_delegate PDFViewWillClickOnLink:self withURL:u];
        }
    } else if ([action isKindOfClass:[PDFActionNamed class]]) {
        switch (((PDFActionNamed *)action).name) {
            case kPDFActionNamedNextPage: [self goToNextPage:self]; break;
            case kPDFActionNamedPreviousPage: [self goToPreviousPage:self]; break;
            case kPDFActionNamedFirstPage: [self goToFirstPage:self]; break;
            case kPDFActionNamedLastPage: [self goToLastPage:self]; break;
            case kPDFActionNamedGoBack: [self goBack:self]; break;
            case kPDFActionNamedGoForward: [self goForward:self]; break;
            case kPDFActionNamedZoomIn: [self zoomIn:self]; break;
            case kPDFActionNamedZoomOut: [self zoomOut:self]; break;
            default: break;
        }
    }
}

- (PDFSelection *)currentSelection {
    return _currentSelection;
}

- (void)setCurrentSelection:(PDFSelection *)currentSelection {
    [self setCurrentSelection:currentSelection animate:NO];
}

- (void)setCurrentSelection:(PDFSelection *)selection animate:(BOOL)animate {
    (void)animate;
    _currentSelection = selection;
    [[NSNotificationCenter defaultCenter] postNotificationName:PDFViewSelectionChangedNotification object:self];
    [self setNeedsDisplay:YES];
}

- (NSArray<PDFSelection *> *)highlightedSelections {
    return _highlightedSelections;
}

- (void)setHighlightedSelections:(NSArray<PDFSelection *> *)highlightedSelections {
    _highlightedSelections = [highlightedSelections copy];
    [self setNeedsDisplay:YES];
}

- (void)clearSelection {
    [self setCurrentSelection:nil animate:NO];
}

- (void)selectAll:(id)sender {
    (void)sender;
    if (!_document) return;
    [self setCurrentSelection:_document.selectionForEntireDocument animate:NO];
}

- (void)copy:(id)sender {
    (void)sender;
    NSString *text = _currentSelection.string;
    if (!text || text.length == 0) return;
    NSPasteboard *pb = [NSPasteboard generalPasteboard];
    [pb clearContents];
    [pb setString:text forType:NSPasteboardTypeString];
}

- (void)scrollSelectionToVisible:(id)sender {
    (void)sender;
    if (_currentSelection && _currentSelection.pages.count > 0) {
        [self goToPage:_currentSelection.pages.firstObject];
    }
}

- (CGRect)_viewRectForPageIndex:(NSUInteger)index {
    if (index >= _pageFrames.count) return CGRectZero;
    CGRect r = NSRectToCGRect([_pageFrames[index] rectValue]);
    r.origin.y -= _scrollOffsetY;
    return r;
}

- (PDFPage *)pageForPoint:(PDFPoint)point nearest:(BOOL)nearest {
    if (!_document || _document.pageCount == 0) return nil;
    if (_pageFrames.count != _document.pageCount) [self layoutDocumentView];
    CGPoint pt = NSPointToCGPoint(point);

    PDFPage *bestPage = nil;
    CGFloat bestDist = CGFLOAT_MAX;

    for (NSUInteger i = 0; i < _pageFrames.count; i++) {
        CGRect r = [self _viewRectForPageIndex:i];
        if (CGRectContainsPoint(r, pt)) {
            return [_document pageAtIndex:i];
        }
        if (nearest) {
            CGFloat dx = MAX(0.0, MAX(CGRectGetMinX(r) - pt.x, pt.x - CGRectGetMaxX(r)));
            CGFloat dy = MAX(0.0, MAX(CGRectGetMinY(r) - pt.y, pt.y - CGRectGetMaxY(r)));
            CGFloat d = hypot(dx, dy);
            if (d < bestDist) {
                bestDist = d;
                bestPage = [_document pageAtIndex:i];
            }
        }
    }
    return bestPage;
}

- (PDFPoint)convertPoint:(PDFPoint)point toPage:(PDFPage *)page {
    if (!page || !_document) return NSZeroPoint;
    NSUInteger idx = [_document indexForPage:page];
    if (idx == NSNotFound) return NSZeroPoint;
    if (_pageFrames.count != _document.pageCount) [self layoutDocumentView];
    CGRect vr = [self _viewRectForPageIndex:idx];
    CGRect box = NSRectToCGRect([page boundsForBox:_displayBox]);
    CGFloat scale = MAX(self.scaleFactor, 0.001);
    CGFloat px = box.origin.x + (point.x - vr.origin.x) / scale;
    CGFloat py = box.origin.y + (CGRectGetMaxY(vr) - point.y) / scale;
    return NSMakePoint(px, py);
}

- (PDFPoint)convertPoint:(PDFPoint)point fromPage:(PDFPage *)page {
    if (!page || !_document) return NSZeroPoint;
    NSUInteger idx = [_document indexForPage:page];
    if (idx == NSNotFound) return NSZeroPoint;
    if (_pageFrames.count != _document.pageCount) [self layoutDocumentView];
    CGRect vr = [self _viewRectForPageIndex:idx];
    CGRect box = NSRectToCGRect([page boundsForBox:_displayBox]);
    CGFloat scale = self.scaleFactor;
    CGFloat vx = vr.origin.x + (point.x - box.origin.x) * scale;
    CGFloat vy = CGRectGetMaxY(vr) - (point.y - box.origin.y) * scale;
    return NSMakePoint(vx, vy);
}

- (PDFRect)convertRect:(PDFRect)rect toPage:(PDFPage *)page {
    PDFPoint p1 = [self convertPoint:NSMakePoint(NSMinX(rect), NSMinY(rect)) toPage:page];
    PDFPoint p2 = [self convertPoint:NSMakePoint(NSMaxX(rect), NSMaxY(rect)) toPage:page];
    return NSMakeRect(MIN(p1.x, p2.x), MIN(p1.y, p2.y), fabs(p2.x - p1.x), fabs(p2.y - p1.y));
}

- (PDFRect)convertRect:(PDFRect)rect fromPage:(PDFPage *)page {
    PDFPoint p1 = [self convertPoint:NSMakePoint(NSMinX(rect), NSMinY(rect)) fromPage:page];
    PDFPoint p2 = [self convertPoint:NSMakePoint(NSMaxX(rect), NSMaxY(rect)) fromPage:page];
    return NSMakeRect(MIN(p1.x, p2.x), MIN(p1.y, p2.y), fabs(p2.x - p1.x), fabs(p2.y - p1.y));
}

- (PDFAreaOfInterest)areaOfInterestForPoint:(PDFPoint)cursorLocation {
    PDFPage *p = [self pageForPoint:cursorLocation nearest:NO];
    if (!p) return kPDFNoArea;
    PDFAreaOfInterest area = kPDFPageArea;
    PDFPoint pp = [self convertPoint:cursorLocation toPage:p];
    PDFAnnotation *annot = [p annotationAtPoint:pp];
    if (annot) {
        area |= kPDFAnnotationArea;
        if ([annot.type isEqualToString:@"Link"]) area |= kPDFLinkArea;
    }
    if ([p characterIndexAtPoint:pp] != NSNotFound) {
        area |= kPDFTextArea;
    }
    return area;
}

- (void)scrollWheel:(NSEvent *)event {
    CGFloat dy = [event scrollingDeltaY];
    if (fabs(dy) < 0.01) dy = [event deltaY] * 24.0;
    CGFloat maxScroll = MAX(0.0, _contentHeight - self.bounds.size.height);
    _scrollOffsetY = MAX(0.0, MIN(maxScroll, _scrollOffsetY - dy));

    PDFPage *midPage = [self pageForPoint:NSMakePoint(self.bounds.size.width * 0.5, self.bounds.size.height * 0.4) nearest:YES];
    if (midPage) {
        NSUInteger idx = [_document indexForPage:midPage];
        if (idx != NSNotFound && idx != _currentPageIndex) {
            _currentPageIndex = idx;
            [[NSNotificationCenter defaultCenter] postNotificationName:PDFViewPageChangedNotification object:self];
        }
    }
    [self setNeedsDisplay:YES];
}

- (void)mouseDown:(NSEvent *)event {
    NSPoint loc = [self convertPoint:[event locationInWindow] fromView:nil];
    PDFPage *page = [self pageForPoint:loc nearest:NO];
    if (!page) return;
    PDFPoint pagePt = [self convertPoint:loc toPage:page];
    PDFAnnotation *annot = [page annotationAtPoint:pagePt];
    if (annot && [annot.type isEqualToString:@"Link"]) {
        [[NSNotificationCenter defaultCenter] postNotificationName:PDFViewAnnotationHitNotification
                                                            object:self
                                                          userInfo:@{ @"PDFAnnotationHit": annot }];
        if (annot.action) {
            [self performAction:annot.action];
            return;
        }
        if (annot.destination) {
            [self goToDestination:annot.destination];
            return;
        }
        if (annot.URL && [_delegate respondsToSelector:@selector(PDFViewWillClickOnLink:withURL:)]) {
            [_delegate PDFViewWillClickOnLink:self withURL:annot.URL];
            return;
        }
    }
    /* Word selection on click */
    PDFSelection *word = [page selectionForWordAtPoint:pagePt];
    if (word) {
        [self setCurrentSelection:word animate:NO];
    }
}

- (CGFloat)_effectiveBackingScale {
    CGFloat s = 2.0;
    if (self.window && [self.window respondsToSelector:@selector(backingScaleFactor)]) {
        CGFloat ws = [self.window backingScaleFactor];
        if (ws >= 1.0 && ws <= 4.0) s = ws;
    }
    return s;
}

- (void)_drawTiledPage:(PDFPage *)page
             pageIndex:(NSUInteger)pageIdx
            inViewRect:(CGRect)vr
               context:(CGContextRef)ctx
          backingScale:(CGFloat)backingScale {
    CGRect box = NSRectToCGRect([page boundsForBox:_displayBox]);
    if (box.size.width <= 0.0 || box.size.height <= 0.0) return;

    CGFloat scale = self.scaleFactor;
    CGFloat renderScale = scale * backingScale;
    int scaleKey = (int)llround(renderScale * 100.0);

    /* Tile size in PDF page points corresponding to 512 backing pixels */
    CGFloat tilePts = kPDFTileSizePx / MAX(renderScale, 0.1);
    int cols = MAX(1, (int)ceil(box.size.width / tilePts));
    int rows = MAX(1, (int)ceil(box.size.height / tilePts));

    CGRect visBounds = NSRectToCGRect(self.bounds);

    for (int r = 0; r < rows; r++) {
        CGFloat tyPts = (CGFloat)r * tilePts;
        CGFloat thPts = MIN(tilePts, box.size.height - tyPts);
        if (thPts <= 0.0) continue;

        for (int c = 0; c < cols; c++) {
            CGFloat txPts = (CGFloat)c * tilePts;
            CGFloat twPts = MIN(tilePts, box.size.width - txPts);
            if (twPts <= 0.0) continue;

            CGRect tileViewRect = CGRectMake(vr.origin.x + txPts * scale,
                                             vr.origin.y + tyPts * scale,
                                             twPts * scale,
                                             thPts * scale);
            if (!CGRectIntersectsRect(tileViewRect, visBounds)) continue;

            NSString *key = [NSString stringWithFormat:@"%lu:%d:%d:%d",
                             (unsigned long)pageIdx, scaleKey, c, r];
            CGImageRef tileImg = [_tileCache copyImageForKey:key];
            if (!tileImg) {
                CGRect subRect = CGRectMake(txPts, tyPts, twPts, thPts);
                tileImg = [page _createRenderedCGImageForBox:_displayBox
                                                       scale:renderScale
                                                    clipRect:subRect
                                             drawAnnotations:page.displaysAnnotations];
                if (tileImg) {
                    NSUInteger bytes = CGImageGetBytesPerRow(tileImg) * CGImageGetHeight(tileImg);
                    [_tileCache setImage:tileImg forKey:key byteCost:bytes];
                }
            }
            if (tileImg) {
                /* Flip locally because PDFView isFlipped=YES while CGContextDrawImage expects bottom-up */
                CGContextSaveGState(ctx);
                CGContextTranslateCTM(ctx, tileViewRect.origin.x, CGRectGetMaxY(tileViewRect));
                CGContextScaleCTM(ctx, 1.0, -1.0);
                CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
                CGContextDrawImage(ctx, CGRectMake(0.0, 0.0, tileViewRect.size.width, tileViewRect.size.height), tileImg);
                CGContextRestoreGState(ctx);
                CGImageRelease(tileImg);
            }
        }
    }
}

- (void)_drawSelection:(PDFSelection *)sel
                onPage:(PDFPage *)page
            inViewRect:(CGRect)vr
               context:(CGContextRef)ctx
                isSearchHighlight:(BOOL)isSearchHighlight
                  dark:(BOOL)dark {
    if (!sel || !page) return;
    NSArray<NSValue *> *ranges = [sel _rangesForPage:page];
    if (ranges.count == 0) return;

    CGFloat r, g, b, a;
    if (isSearchHighlight) {
        /* Warm golden-amber search highlight */
        r = 0.96; g = 0.77; b = 0.24; a = dark ? 0.44 : 0.42;
    } else if (sel.color) {
        NSColor *rgb = [sel.color colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
        r = 0.12; g = 0.48; b = 0.39; a = 0.32;
        if (rgb) [rgb getRed:&r green:&g blue:&b alpha:&a];
        if (a > 0.65) a = 0.34;
    } else {
        NSColor *hc = PDFKitHarmonySelectionFillColor(dark, YES);
        [hc getRed:&r green:&g blue:&b alpha:&a];
    }

    CGRect box = NSRectToCGRect([page boundsForBox:_displayBox]);
    CGFloat scale = self.scaleFactor;

    CGContextSaveGState(ctx);
    CGContextSetRGBFillColor(ctx, r, g, b, a);
    for (NSValue *rv in ranges) {
        NSArray<NSValue *> *lineRects = [page _lineRectsForRange:[rv rangeValue]];
        for (NSValue *lv in lineRects) {
            CGRect pr = NSRectToCGRect([lv rectValue]);
            if (CGRectIsEmpty(pr)) continue;
            CGFloat vx = vr.origin.x + (pr.origin.x - box.origin.x) * scale;
            CGFloat vy = CGRectGetMaxY(vr) - (CGRectGetMaxY(pr) - box.origin.y) * scale;
            CGRect hRect = CGRectInset(CGRectMake(vx, vy, pr.size.width * scale, pr.size.height * scale), -2.0, -1.5);
            CGFloat rad = MIN(3.0, MIN(hRect.size.width, hRect.size.height) * 0.25);
            CGPathRef path = CGPathCreateWithRoundedRect(hRect, rad, rad, NULL);
            if (path) {
                CGContextAddPath(ctx, path);
                CGContextFillPath(ctx);
                if (isSearchHighlight) {
                    CGContextSetRGBStrokeColor(ctx, 0.84, 0.58, 0.08, 0.65);
                    CGContextSetLineWidth(ctx, 1.0);
                    CGContextAddPath(ctx, path);
                    CGContextStrokePath(ctx);
                } else {
                    CGContextSetRGBStrokeColor(ctx, r, g, b, dark ? 0.68 : 0.55);
                    CGContextSetLineWidth(ctx, 1.0);
                    CGContextAddPath(ctx, path);
                    CGContextStrokePath(ctx);
                }
                CGPathRelease(path);
            } else {
                CGContextFillRect(ctx, hRect);
            }
        }
    }
    CGContextRestoreGState(ctx);
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSGraphicsContext *nsCtx = [NSGraphicsContext currentContext];
    CGContextRef ctx = nsCtx ? [nsCtx CGContext] : NULL;
    if (!ctx) return;

    BOOL dark = PDFKitIsDarkAppearance(self);
    CGRect bounds = NSRectToCGRect(self.bounds);

    /* 1. Fast Harmony canvas background (no heavy backdrop blur) */
    NSColor *bg = self.backgroundColor;
    CGFloat br = 0.965, bgc = 0.961, bb = 0.945, ba = 1.0;
    NSColor *bgRGB = [bg colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
    if (bgRGB) [bgRGB getRed:&br green:&bgc blue:&bb alpha:&ba];
    CGContextSetRGBFillColor(ctx, br, bgc, bb, ba);
    CGContextFillRect(ctx, bounds);

    if (!_document || _document.pageCount == 0) return;
    if (_pageFrames.count != _document.pageCount) [self layoutDocumentView];

    CGFloat backingScale = [self _effectiveBackingScale];
    BOOL singleOnly = (_displayMode == kPDFDisplaySinglePage);
    NSUInteger startIdx = singleOnly ? _currentPageIndex : 0;
    NSUInteger endIdx = singleOnly ? MIN(_currentPageIndex + 1, _document.pageCount) : _document.pageCount;

    for (NSUInteger i = startIdx; i < endIdx; i++) {
        CGRect vr = [self _viewRectForPageIndex:i];
        if (singleOnly) {
            vr.origin.y = floor(MAX(16.0, (bounds.size.height - vr.size.height) * 0.5));
        }
        if (!CGRectIntersectsRect(vr, bounds)) continue;

        /* 2. Soft 3-layer ambient + contact rounded page drop shadow */
        if (_pageShadowsEnabled) {
            CGContextSaveGState(ctx);
            struct { CGFloat inset; CGFloat dy; CGFloat rad; CGFloat lightA; CGFloat darkA; } layers[3] = {
                { -5.0, 7.0, 6.0, 0.025, 0.16 },
                { -2.5, 4.0, 4.0, 0.045, 0.24 },
                { -0.5, 1.5, 2.0, 0.070, 0.36 }
            };
            for (int li = 0; li < 3; li++) {
                CGRect sr = CGRectOffset(CGRectInset(vr, layers[li].inset, layers[li].inset), 0.0, layers[li].dy);
                CGPathRef sp = CGPathCreateWithRoundedRect(sr, layers[li].rad, layers[li].rad, NULL);
                CGContextSetRGBFillColor(ctx, 0.0, 0.0, 0.0, dark ? layers[li].darkA : layers[li].lightA);
                if (sp) {
                    CGContextAddPath(ctx, sp);
                    CGContextFillPath(ctx);
                    CGPathRelease(sp);
                } else {
                    CGContextFillRect(ctx, sr);
                }
            }
            CGContextRestoreGState(ctx);
        }

        /* 3. Crisp white page sheet */
        CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, 1.0);
        CGContextFillRect(ctx, vr);

        /* 4. Tiled 512x512 2x Retina PDFium content */
        PDFPage *page = [_document pageAtIndex:i];
        [self _drawTiledPage:page pageIndex:i inViewRect:vr context:ctx backingScale:backingScale];

        /* 5. Search highlights & active selection overlay */
        for (PDFSelection *hs in _highlightedSelections) {
            [self _drawSelection:hs onPage:page inViewRect:vr context:ctx isSearchHighlight:YES dark:dark];
        }
        if (_currentSelection) {
            [self _drawSelection:_currentSelection onPage:page inViewRect:vr context:ctx isSearchHighlight:NO dark:dark];
        }

        /* 6. Crisp 1px hairline page border */
        NSColor *border = PDFKitHarmonyHairlineColor(dark);
        CGFloat hr = 0, hg = 0, hb = 0, ha = 0.12;
        NSColor *hRGB = [border colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
        if (hRGB) [hRGB getRed:&hr green:&hg blue:&hb alpha:&ha];
        CGContextSetRGBStrokeColor(ctx, hr, hg, hb, ha);
        CGContextSetLineWidth(ctx, 1.0);
        CGContextStrokeRect(ctx, CGRectInset(vr, 0.5, 0.5));
    }
}

@end
