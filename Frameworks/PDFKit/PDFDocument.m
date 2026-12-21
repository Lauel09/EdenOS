// SPDX-License-Identifier: MPL-2.0
//
// PDFDocument.m — PDFDocument backed by PDFium (load, unlock, metadata, outline, search, save)
// Copyright (C) 2026 EdenOS Contributors

#import "PDFKitInternal.h"
#import "PDFiumBridge.h"
#import <stdlib.h>
#import <string.h>

static NSDate *PDFKitParsePDFDate(NSString *raw) {
    if (!raw || raw.length < 4) return nil;
    NSString *s = [raw hasPrefix:@"D:"] ? [raw substringFromIndex:2] : raw;
    if (s.length < 4) return nil;

    NSDateComponents *dc = [[NSDateComponents alloc] init];
    dc.year = [[s substringWithRange:NSMakeRange(0, 4)] integerValue];
    dc.month = (s.length >= 6) ? [[s substringWithRange:NSMakeRange(4, 2)] integerValue] : 1;
    dc.day = (s.length >= 8) ? [[s substringWithRange:NSMakeRange(6, 2)] integerValue] : 1;
    dc.hour = (s.length >= 10) ? [[s substringWithRange:NSMakeRange(8, 2)] integerValue] : 0;
    dc.minute = (s.length >= 12) ? [[s substringWithRange:NSMakeRange(10, 2)] integerValue] : 0;
    dc.second = (s.length >= 14) ? [[s substringWithRange:NSMakeRange(12, 2)] integerValue] : 0;

    NSCalendar *cal = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
    cal.timeZone = [NSTimeZone timeZoneForSecondsFromGMT:0];
    return [cal dateFromComponents:dc];
}

@implementation PDFDocument {
    PDFiumDocHandle *_handle;
    NSURL *_documentURL;
    NSMutableArray<PDFPage *> *_pages;
    BOOL _pagesLoaded;
    NSDictionary *_customAttributes;
    PDFOutline *_outlineRoot;
    BOOL _outlineLoaded;
    BOOL _isFinding;
    BOOL _cancelFind;
    dispatch_queue_t _findQueue;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _handle = [[PDFiumDocHandle alloc] initEmptyDocument];
        _pages = [[NSMutableArray alloc] init];
        _pagesLoaded = YES;
        _findQueue = dispatch_queue_create("org.edenos.pdfkit.find", DISPATCH_QUEUE_SERIAL);
    }
    return self;
}

- (instancetype)initWithData:(NSData *)data {
    if (!data || data.length == 0) return nil;
    PDFiumDocHandle *h = [[PDFiumDocHandle alloc] initWithData:data];
    if (!h) return nil;
    self = [super init];
    if (self) {
        _handle = h;
        _pages = [[NSMutableArray alloc] init];
        _pagesLoaded = NO;
        _findQueue = dispatch_queue_create("org.edenos.pdfkit.find", DISPATCH_QUEUE_SERIAL);
    }
    return self;
}

- (instancetype)initWithURL:(NSURL *)url {
    if (!url) return nil;
    NSData *data = [NSData dataWithContentsOfURL:url];
    if (!data) return nil;
    self = [self initWithData:data];
    if (self) {
        _documentURL = [url copy];
    }
    return self;
}

- (PDFiumDocHandle *)pdfiumHandle {
    return _handle;
}

- (NSURL *)documentURL {
    return _documentURL;
}

- (CGPDFDocumentRef)documentRef {
    return [_handle cgPDFDocument];
}

- (NSInteger)majorVersion {
    __block int ver = 14;
    [_handle performLocked:^(FPDF_DOCUMENT doc) {
        if (doc) FPDF_GetFileVersion(doc, &ver);
    }];
    return ver / 10;
}

- (NSInteger)minorVersion {
    __block int ver = 14;
    [_handle performLocked:^(FPDF_DOCUMENT doc) {
        if (doc) FPDF_GetFileVersion(doc, &ver);
    }];
    return ver % 10;
}

- (BOOL)isEncrypted {
    return _handle.isEncrypted;
}

- (BOOL)isLocked {
    return _handle.isLocked;
}

- (BOOL)unlockWithPassword:(NSString *)password {
    BOOL wasLocked = _handle.isLocked;
    BOOL ok = [_handle unlockWithPassword:password];
    if (ok && wasLocked) {
        _pagesLoaded = NO;
        _outlineLoaded = NO;
        [_pages removeAllObjects];
        [[NSNotificationCenter defaultCenter] postNotificationName:PDFDocumentDidUnlockNotification
                                                            object:self];
        if ([_delegate respondsToSelector:@selector(documentDidUnlock:)]) {
            NSNotification *n = [NSNotification notificationWithName:PDFDocumentDidUnlockNotification object:self];
            [_delegate documentDidUnlock:n];
        }
    }
    return ok;
}

- (unsigned long)_rawPermissions {
    __block unsigned long perms = 0xFFFFFFFFUL;
    [_handle performLocked:^(FPDF_DOCUMENT doc) {
        if (doc) perms = FPDF_GetDocPermissions(doc);
    }];
    return perms;
}

/* EdenOS Freedom spirit: report permissions accurately without artificial lockdown. */
- (BOOL)allowsPrinting {
    if (self.isLocked) return NO;
    return ([self _rawPermissions] & (1UL << 2)) != 0;
}

- (BOOL)allowsCopying {
    if (self.isLocked) return NO;
    return ([self _rawPermissions] & (1UL << 4)) != 0;
}

- (BOOL)allowsDocumentChanges {
    if (self.isLocked) return NO;
    return ([self _rawPermissions] & (1UL << 3)) != 0;
}

- (BOOL)allowsDocumentAssembly {
    if (self.isLocked) return NO;
    return ([self _rawPermissions] & (1UL << 10)) != 0;
}

- (BOOL)allowsContentAccessibility {
    if (self.isLocked) return NO;
    return ([self _rawPermissions] & (1UL << 9)) != 0;
}

- (BOOL)allowsCommenting {
    if (self.isLocked) return NO;
    return ([self _rawPermissions] & (1UL << 5)) != 0;
}

- (BOOL)allowsFormFieldEntry {
    if (self.isLocked) return NO;
    return ([self _rawPermissions] & (1UL << 8)) != 0;
}

- (PDFDocumentPermissions)permissionsStatus {
    if (self.isLocked) return kPDFDocumentPermissionsNone;
    return self.isEncrypted ? kPDFDocumentPermissionsUser : kPDFDocumentPermissionsOwner;
}

- (NSDictionary *)documentAttributes {
    if (_customAttributes) return [_customAttributes copy];
    if (self.isLocked) return @{};

    NSMutableDictionary *attrs = [[NSMutableDictionary alloc] init];
    NSArray<NSString *> *keys = @[
        PDFDocumentTitleAttribute,
        PDFDocumentAuthorAttribute,
        PDFDocumentSubjectAttribute,
        PDFDocumentCreatorAttribute,
        PDFDocumentProducerAttribute,
        PDFDocumentCreationDateAttribute,
        PDFDocumentModificationDateAttribute,
        PDFDocumentKeywordsAttribute
    ];

    [_handle performLocked:^(FPDF_DOCUMENT doc) {
        if (!doc) return;
        for (NSString *key in keys) {
            const char *tag = [key UTF8String];
            unsigned long needed = FPDF_GetMetaText(doc, tag, NULL, 0);
            if (needed <= 2) continue;
            unsigned short *buf = (unsigned short *)calloc(1, needed + 2);
            if (!buf) continue;
            unsigned long got = FPDF_GetMetaText(doc, tag, buf, needed);
            NSString *val = PDFiumStringFromUTF16LE(buf, got);
            free(buf);
            if (!val || val.length == 0) continue;

            if ([key isEqualToString:PDFDocumentCreationDateAttribute] ||
                [key isEqualToString:PDFDocumentModificationDateAttribute]) {
                NSDate *dt = PDFKitParsePDFDate(val);
                attrs[key] = dt ?: val;
            } else if ([key isEqualToString:PDFDocumentKeywordsAttribute]) {
                NSArray<NSString *> *parts = [val componentsSeparatedByCharactersInSet:[NSCharacterSet characterSetWithCharactersInString:@",;"]];
                NSMutableArray<NSString *> *trimmed = [[NSMutableArray alloc] init];
                for (NSString *p in parts) {
                    NSString *t = [p stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
                    if (t.length > 0) [trimmed addObject:t];
                }
                attrs[key] = trimmed.count > 0 ? trimmed : @[val];
            } else {
                attrs[key] = val;
            }
        }
    }];
    return [attrs copy];
}

- (void)setDocumentAttributes:(NSDictionary *)documentAttributes {
    _customAttributes = [documentAttributes copy];
}

- (Class)pageClass {
    if ([_delegate respondsToSelector:@selector(classForPage)]) {
        Class c = [_delegate classForPage];
        if (c) return c;
    }
    return [PDFPage class];
}

- (void)_loadPagesIfNeeded {
    if (_pagesLoaded) return;
    _pagesLoaded = YES;
    [_pages removeAllObjects];
    if (self.isLocked) return;

    __block int count = 0;
    [_handle performLocked:^(FPDF_DOCUMENT doc) {
        if (doc) count = FPDF_GetPageCount(doc);
    }];

    Class pClass = self.pageClass;
    for (int i = 0; i < count; i++) {
        PDFPage *p = [[pClass alloc] _initWithDocument:self pageIndex:(NSUInteger)i];
        [_pages addObject:p];
    }
}

- (void)_reindexPages {
    for (NSUInteger i = 0; i < _pages.count; i++) {
        _pages[i]._pageIndex = i;
    }
}

- (void)_notifyPagesMutated {
    [self _reindexPages];
}

- (NSUInteger)pageCount {
    [self _loadPagesIfNeeded];
    return _pages.count;
}

- (PDFPage *)pageAtIndex:(NSUInteger)index {
    [self _loadPagesIfNeeded];
    if (index >= _pages.count) return nil;
    return _pages[index];
}

- (NSUInteger)indexForPage:(PDFPage *)page {
    if (!page) return NSNotFound;
    [self _loadPagesIfNeeded];
    return [_pages indexOfObjectIdenticalTo:page];
}

- (void)insertPage:(PDFPage *)page atIndex:(NSUInteger)index {
    if (!page) return;
    [self _loadPagesIfNeeded];
    if (index > _pages.count) index = _pages.count;

    PDFDocument *srcDoc = page.document;
    if (srcDoc && srcDoc != self && srcDoc.pdfiumHandle && _handle) {
        NSUInteger srcIdx = [srcDoc indexForPage:page];
        if (srcIdx != NSNotFound) {
            NSString *rangeStr = [NSString stringWithFormat:@"%lu", (unsigned long)(srcIdx + 1)];
            [_handle performLocked:^(FPDF_DOCUMENT dstFdoc) {
                [srcDoc.pdfiumHandle performLocked:^(FPDF_DOCUMENT srcFdoc) {
                    if (dstFdoc && srcFdoc) {
                        FPDF_ImportPages(dstFdoc, srcFdoc, rangeStr.UTF8String, (int)index);
                    }
                }];
            }];
        }
    } else if (!srcDoc && _handle) {
        CGRect b = NSRectToCGRect([page boundsForBox:kPDFDisplayBoxMediaBox]);
        double w = b.size.width > 0 ? b.size.width : 612.0;
        double h = b.size.height > 0 ? b.size.height : 792.0;
        [_handle performLocked:^(FPDF_DOCUMENT fdoc) {
            if (fdoc) {
                FPDF_PAGE p = FPDFPage_New(fdoc, (int)index, w, h);
                if (p) FPDF_ClosePage(p);
            }
        }];
    }

    page._documentRef = self;
    [_pages insertObject:page atIndex:index];
    [self _reindexPages];
}

- (void)removePageAtIndex:(NSUInteger)index {
    [self _loadPagesIfNeeded];
    if (index >= _pages.count) return;
    [_handle performLocked:^(FPDF_DOCUMENT fdoc) {
        if (fdoc) FPDFPage_Delete(fdoc, (int)index);
    }];
    PDFPage *removed = _pages[index];
    removed._documentRef = nil;
    [_pages removeObjectAtIndex:index];
    [self _reindexPages];
}

- (void)exchangePageAtIndex:(NSUInteger)indexA withPageAtIndex:(NSUInteger)indexB {
    [self _loadPagesIfNeeded];
    if (indexA >= _pages.count || indexB >= _pages.count || indexA == indexB) return;
    [_pages exchangeObjectAtIndex:indexA withObjectAtIndex:indexB];
    [self _reindexPages];
}

- (NSData *)dataRepresentation {
    return [self dataRepresentationWithOptions:@{}];
}

- (NSData *)dataRepresentationWithOptions:(NSDictionary *)options {
    (void)options;
    NSData *saved = [_handle saveToData];
    return saved ?: _handle.backingData;
}

- (BOOL)writeToFile:(NSString *)path {
    return [self writeToFile:path withOptions:nil];
}

- (BOOL)writeToFile:(NSString *)path withOptions:(NSDictionary<PDFDocumentWriteOption, id> *)options {
    if (!path) return NO;
    return [self writeToURL:[NSURL fileURLWithPath:path] withOptions:options];
}

- (BOOL)writeToURL:(NSURL *)url {
    return [self writeToURL:url withOptions:nil];
}

- (BOOL)writeToURL:(NSURL *)url withOptions:(NSDictionary<PDFDocumentWriteOption, id> *)options {
    if (!url) return NO;
    [[NSNotificationCenter defaultCenter] postNotificationName:PDFDocumentDidBeginWriteNotification object:self];
    NSData *data = [self dataRepresentationWithOptions:options ?: @{}];
    BOOL ok = (data != nil && [data writeToURL:url atomically:YES]);
    [[NSNotificationCenter defaultCenter] postNotificationName:PDFDocumentDidEndWriteNotification object:self];
    return ok;
}

- (PDFDestination *)_destinationFromFPDFDest:(void *)fpdfDest {
    FPDF_DEST dest = (FPDF_DEST)fpdfDest;
    if (!dest) return nil;
    FPDF_DOCUMENT fdoc = _handle.fpdfDocument;
    if (!fdoc) return nil;

    int pageIdx = FPDFDest_GetDestPageIndex(fdoc, dest);
    if (pageIdx < 0) return nil;
    PDFPage *page = [self pageAtIndex:(NSUInteger)pageIdx];
    if (!page) return nil;

    FPDF_BOOL hasX = 0, hasY = 0, hasZoom = 0;
    FS_FLOAT x = 0, y = 0, zoom = 0;
    FPDFDest_GetLocationInPage(dest, &hasX, &hasY, &hasZoom, &x, &y, &zoom);

    CGFloat px = hasX ? (CGFloat)x : kPDFDestinationUnspecifiedValue;
    CGFloat py = hasY ? (CGFloat)y : kPDFDestinationUnspecifiedValue;
    PDFDestination *out = [[PDFDestination alloc] initWithPage:page atPoint:NSMakePoint(px, py)];
    if (hasZoom && zoom > 0.0f) {
        out.zoom = (CGFloat)zoom;
    }
    return out;
}

- (PDFAction *)_actionFromFPDFAction:(void *)fpdfAction {
    FPDF_ACTION act = (FPDF_ACTION)fpdfAction;
    if (!act) return nil;
    FPDF_DOCUMENT fdoc = _handle.fpdfDocument;
    if (!fdoc) return nil;

    unsigned long type = FPDFAction_GetType(act);
    if (type == PDFACTION_GOTO) {
        FPDF_DEST dest = FPDFAction_GetDest(fdoc, act);
        PDFDestination *d = [self _destinationFromFPDFDest:dest];
        if (d) return [[PDFActionGoTo alloc] initWithDestination:d];
    } else if (type == PDFACTION_URI) {
        unsigned long needed = FPDFAction_GetURIPath(fdoc, act, NULL, 0);
        if (needed > 0) {
            char *buf = (char *)calloc(1, needed + 2);
            if (buf) {
                FPDFAction_GetURIPath(fdoc, act, buf, needed);
                NSString *uriStr = [NSString stringWithUTF8String:buf];
                free(buf);
                if (uriStr.length > 0) {
                    NSURL *url = [NSURL URLWithString:uriStr];
                    if (url) return [[PDFActionURL alloc] initWithURL:url];
                }
            }
        }
    }
    return nil;
}

- (void)_populateOutlineChildren:(PDFOutline *)parentNode
                    fpdfBookmark:(FPDF_BOOKMARK)parentBookmark
                            fdoc:(FPDF_DOCUMENT)fdoc {
    FPDF_BOOKMARK child = FPDFBookmark_GetFirstChild(fdoc, parentBookmark);
    while (child) {
        NSString *title = @"";
        unsigned long needed = FPDFBookmark_GetTitle(child, NULL, 0);
        if (needed >= 2) {
            unsigned short *buf = (unsigned short *)calloc(1, needed + 2);
            if (buf) {
                unsigned long got = FPDFBookmark_GetTitle(child, buf, needed);
                NSString *s = PDFiumStringFromUTF16LE(buf, got);
                if (s) title = s;
                free(buf);
            }
        }
        int childCount = FPDFBookmark_GetCount(child);
        BOOL isOpen = (childCount >= 0);

        PDFOutline *node = [[PDFOutline alloc] _initWithDocument:self
                                                          parent:parentNode
                                                           label:title
                                                          isOpen:isOpen];
        FPDF_DEST dest = FPDFBookmark_GetDest(fdoc, child);
        if (dest) {
            node.destination = [self _destinationFromFPDFDest:dest];
        }
        FPDF_ACTION act = FPDFBookmark_GetAction(child);
        if (act) {
            PDFAction *actionObj = [self _actionFromFPDFAction:act];
            if (actionObj) node.action = actionObj;
        }
        [parentNode insertChild:node atIndex:parentNode.numberOfChildren];

        [self _populateOutlineChildren:node fpdfBookmark:child fdoc:fdoc];
        child = FPDFBookmark_GetNextSibling(fdoc, child);
    }
}

- (PDFOutline *)outlineRoot {
    if (_outlineLoaded) return _outlineRoot;
    _outlineLoaded = YES;
    if (self.isLocked) return nil;

    [self _loadPagesIfNeeded];
    PDFOutline *root = [[PDFOutline alloc] _initWithDocument:self parent:nil label:nil isOpen:YES];
    [_handle performLocked:^(FPDF_DOCUMENT fdoc) {
        if (!fdoc) return;
        [self _populateOutlineChildren:root fpdfBookmark:NULL fdoc:fdoc];
    }];
    _outlineRoot = (root.numberOfChildren > 0) ? root : nil;
    return _outlineRoot;
}

- (void)setOutlineRoot:(PDFOutline *)outlineRoot {
    _outlineLoaded = YES;
    _outlineRoot = outlineRoot;
}

- (PDFOutline *)_findOutlineNode:(PDFOutline *)node forPageIndex:(NSUInteger)targetPageIdx best:(PDFOutline *)best {
    for (NSUInteger i = 0; i < node.numberOfChildren; i++) {
        PDFOutline *c = [node childAtIndex:i];
        PDFPage *dp = c.destination.page;
        if (dp) {
            NSUInteger idx = [self indexForPage:dp];
            if (idx != NSNotFound && idx <= targetPageIdx) {
                best = c;
            }
        }
        best = [self _findOutlineNode:c forPageIndex:targetPageIdx best:best];
    }
    return best;
}

- (PDFOutline *)outlineItemForSelection:(PDFSelection *)selection {
    if (!selection || selection.pages.count == 0) return nil;
    PDFOutline *root = self.outlineRoot;
    if (!root) return nil;
    NSUInteger targetIdx = [self indexForPage:selection.pages.firstObject];
    if (targetIdx == NSNotFound) return nil;
    return [self _findOutlineNode:root forPageIndex:targetIdx best:nil];
}

- (NSString *)string {
    [self _loadPagesIfNeeded];
    if (_pages.count == 0) return @"";
    NSMutableString *all = [[NSMutableString alloc] init];
    for (NSUInteger i = 0; i < _pages.count; i++) {
        NSString *ps = _pages[i].string;
        if (ps.length > 0) {
            if (all.length > 0) [all appendString:@"\n"];
            [all appendString:ps];
        }
    }
    return [all copy];
}

- (PDFSelection *)selectionForEntireDocument {
    [self _loadPagesIfNeeded];
    if (_pages.count == 0) return nil;
    PDFSelection *sel = [[PDFSelection alloc] initWithDocument:self];
    for (PDFPage *p in _pages) {
        NSUInteger len = p.numberOfCharacters;
        if (len > 0) {
            [sel _addRange:NSMakeRange(0, len) onPage:p];
        }
    }
    return sel;
}

- (NSArray<PDFSelection *> *)findString:(NSString *)string withOptions:(NSStringCompareOptions)options {
    if (!string || string.length == 0 || self.isLocked) return @[];
    [self _loadPagesIfNeeded];

    NSMutableArray<PDFSelection *> *matches = [[NSMutableArray alloc] init];
    NSData *needleData = PDFiumUTF16LEDataFromString(string);
    const unsigned short *needle = (const unsigned short *)needleData.bytes;
    unsigned long fpdfFlags = 0;
    if ((options & NSCaseInsensitiveSearch) == 0) {
        fpdfFlags |= FPDF_MATCHCASE;
    }

    for (NSUInteger i = 0; i < _pages.count; i++) {
        PDFPage *page = _pages[i];
        NSMutableArray<NSValue *> *pageRanges = [[NSMutableArray alloc] init];

        [_handle performLocked:^(FPDF_DOCUMENT fdoc) {
            if (!fdoc) return;
            FPDF_PAGE fpage = FPDF_LoadPage(fdoc, (int)i);
            if (!fpage) return;
            FPDF_TEXTPAGE tp = FPDFText_LoadPage(fpage);
            if (tp) {
                FPDF_SCHHANDLE sh = FPDFText_FindStart(tp, needle, fpdfFlags, 0);
                if (sh) {
                    while (FPDFText_FindNext(sh)) {
                        int idx = FPDFText_GetSchResultIndex(sh);
                        int cnt = FPDFText_GetSchCount(sh);
                        if (idx >= 0 && cnt > 0) {
                            [pageRanges addObject:[NSValue valueWithRange:NSMakeRange((NSUInteger)idx, (NSUInteger)cnt)]];
                        }
                    }
                    FPDFText_FindClose(sh);
                }
                FPDFText_ClosePage(tp);
            }
            FPDF_ClosePage(fpage);
        }];

        for (NSValue *rv in pageRanges) {
            PDFSelection *sel = [[PDFSelection alloc] initWithDocument:self];
            [sel _addRange:[rv rangeValue] onPage:page];
            [matches addObject:sel];
        }
    }

    if ((options & NSBackwardsSearch) != 0 && matches.count > 1) {
        return [[[matches reverseObjectEnumerator] allObjects] copy];
    }
    return [matches copy];
}

- (PDFSelection *)findString:(NSString *)string
               fromSelection:(PDFSelection *)selection
                 withOptions:(NSStringCompareOptions)options {
    NSArray<PDFSelection *> *all = [self findString:string withOptions:options];
    if (all.count == 0) return nil;
    if (!selection || selection.pages.count == 0) return all.firstObject;

    PDFPage *curPage = selection.pages.firstObject;
    NSUInteger curPageIdx = [self indexForPage:curPage];
    NSRange curRange = [selection rangeAtIndex:0 onPage:curPage];

    for (PDFSelection *cand in all) {
        PDFPage *cp = cand.pages.firstObject;
        NSUInteger cpIdx = [self indexForPage:cp];
        NSRange cr = [cand rangeAtIndex:0 onPage:cp];
        if ((options & NSBackwardsSearch) == 0) {
            if (cpIdx > curPageIdx || (cpIdx == curPageIdx && cr.location > curRange.location)) {
                return cand;
            }
        } else {
            if (cpIdx < curPageIdx || (cpIdx == curPageIdx && cr.location < curRange.location)) {
                return cand;
            }
        }
    }
    return nil;
}

- (BOOL)isFinding {
    return _isFinding;
}

- (void)cancelFindString {
    _cancelFind = YES;
}

- (void)beginFindString:(NSString *)string withOptions:(NSStringCompareOptions)options {
    if (!string) return;
    [self beginFindStrings:@[string] withOptions:options];
}

- (void)_deliverFindMatch:(PDFSelection *)sel {
    if (!sel || _cancelFind) return;
    NSDictionary *info = @{ PDFDocumentFoundSelectionKey: sel };
    NSNotification *mNote = [NSNotification notificationWithName:PDFDocumentDidFindMatchNotification
                                                          object:self
                                                        userInfo:info];
    [[NSNotificationCenter defaultCenter] postNotification:mNote];
    if ([_delegate respondsToSelector:@selector(documentDidFindMatch:)]) {
        [_delegate documentDidFindMatch:mNote];
    }
    if ([_delegate respondsToSelector:@selector(didMatchString:)]) {
        [_delegate didMatchString:sel];
    }
}

- (void)_deliverFindEnd {
    _isFinding = NO;
    NSNotification *endNote = [NSNotification notificationWithName:PDFDocumentDidEndFindNotification object:self];
    [[NSNotificationCenter defaultCenter] postNotification:endNote];
    if ([_delegate respondsToSelector:@selector(documentDidEndDocumentFind:)]) {
        [_delegate documentDidEndDocumentFind:endNote];
    }
}

- (void)beginFindStrings:(NSArray<NSString *> *)strings withOptions:(NSStringCompareOptions)options {
    /* Ensure main thread's NSRunLoop exists before background worker delivers results */
    (void)[NSRunLoop mainRunLoop];
    (void)[NSRunLoop currentRunLoop];

    _cancelFind = NO;
    _isFinding = YES;
    NSNotification *beginNote = [NSNotification notificationWithName:PDFDocumentDidBeginFindNotification object:self];
    [[NSNotificationCenter defaultCenter] postNotification:beginNote];
    if ([_delegate respondsToSelector:@selector(documentDidBeginDocumentFind:)]) {
        [_delegate documentDidBeginDocumentFind:beginNote];
    }

    NSArray<NSString *> *targets = [strings copy];
    dispatch_async(_findQueue, ^{
        @autoreleasepool {
            for (NSString *q in targets) {
                if (self->_cancelFind) break;
                NSArray<PDFSelection *> *found = [self findString:q withOptions:options];
                for (PDFSelection *sel in found) {
                    if (self->_cancelFind) break;
                    [self performSelectorOnMainThread:@selector(_deliverFindMatch:)
                                           withObject:sel
                                        waitUntilDone:NO];
                }
            }
            [self performSelectorOnMainThread:@selector(_deliverFindEnd)
                                   withObject:nil
                                waitUntilDone:NO];
        }
    });
}

- (PDFSelection *)selectionFromPage:(PDFPage *)startPage
                            atPoint:(PDFPoint)startPoint
                             toPage:(PDFPage *)endPage
                            atPoint:(PDFPoint)endPoint {
    if (!startPage || !endPage) return nil;
    if (startPage == endPage) {
        return [startPage selectionFromPoint:startPoint toPoint:endPoint];
    }
    NSInteger sIdx = [startPage characterIndexAtPoint:startPoint];
    NSInteger eIdx = [endPage characterIndexAtPoint:endPoint];
    if (sIdx == NSNotFound) sIdx = 0;
    if (eIdx == NSNotFound) eIdx = (NSInteger)endPage.numberOfCharacters;
    return [self selectionFromPage:startPage
                  atCharacterIndex:(NSUInteger)sIdx
                            toPage:endPage
                  atCharacterIndex:(NSUInteger)eIdx];
}

- (PDFSelection *)selectionFromPage:(PDFPage *)startPage
                   atCharacterIndex:(NSUInteger)startCharacter
                             toPage:(PDFPage *)endPage
                   atCharacterIndex:(NSUInteger)endCharacter {
    if (!startPage || !endPage) return nil;
    NSUInteger i0 = [self indexForPage:startPage];
    NSUInteger i1 = [self indexForPage:endPage];
    if (i0 == NSNotFound || i1 == NSNotFound) return nil;
    if (i0 > i1) {
        NSUInteger tmpI = i0; i0 = i1; i1 = tmpI;
        NSUInteger tmpC = startCharacter; startCharacter = endCharacter; endCharacter = tmpC;
    }

    PDFSelection *sel = [[PDFSelection alloc] initWithDocument:self];
    for (NSUInteger i = i0; i <= i1; i++) {
        PDFPage *p = [self pageAtIndex:i];
        NSUInteger len = p.numberOfCharacters;
        if (len == 0) continue;
        NSUInteger lo = (i == i0) ? MIN(startCharacter, len) : 0;
        NSUInteger hi = (i == i1) ? MIN(endCharacter + 1, len) : len;
        if (hi > lo) {
            [sel _addRange:NSMakeRange(lo, hi - lo) onPage:p];
        }
    }
    return sel;
}

- (id)copyWithZone:(NSZone *)zone {
    NSData *data = [self dataRepresentation];
    if (!data) return [[PDFDocument allocWithZone:zone] init];
    return [[PDFDocument allocWithZone:zone] initWithData:data];
}

@end
