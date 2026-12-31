/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSTextTable.h>
#import <AppKit/NSTextTableBlock.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSLayoutManager.h>
#import <AppKit/NSParagraphStyle.h>
#import <AppKit/NSTextContainer.h>
#import <AppKit/NSTextStorage.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSException.h>
#import <Foundation/NSString.h>
#import <stdlib.h>
#import <stdint.h>
#import <string.h>

static CGFloat EdenTableResolveValue(CGFloat value, NSTextBlockValueType type,
                                     CGFloat referenceWidth) {
    if (type == NSTextBlockPercentageValueType)
        return value * referenceWidth / 100.0;
    return value;
}

static CGFloat EdenTableResolvedLayerWidth(NSTextBlock *block,
                                           NSTextBlockLayer layer,
                                           NSRectEdge edge,
                                           CGFloat referenceWidth) {
    CGFloat value = [block widthForLayer:layer edge:edge];
    if (value <= 0.0)
        return 0.0;
    return EdenTableResolveValue(
        value, [block widthValueTypeForLayer:layer edge:edge], referenceWidth);
}

static CGFloat EdenTableBlockTotalEdgeInset(NSTextBlock *block, NSRectEdge edge,
                                            CGFloat referenceWidth) {
    return EdenTableResolvedLayerWidth(block, NSTextBlockMargin, edge,
                                       referenceWidth) +
           EdenTableResolvedLayerWidth(block, NSTextBlockBorder, edge,
                                       referenceWidth) +
           EdenTableResolvedLayerWidth(block, NSTextBlockPadding, edge,
                                       referenceWidth);
}

static CGFloat EdenTableCellEdgeInset(NSTextTableBlock *block, NSRectEdge edge,
                                      CGFloat referenceWidth, BOOL collapsed) {
    CGFloat border = EdenTableResolvedLayerWidth(block, NSTextBlockBorder, edge,
                                                 referenceWidth);
    CGFloat padding = EdenTableResolvedLayerWidth(block, NSTextBlockPadding,
                                                  edge, referenceWidth);
    if (collapsed)
        return border * 0.5 + padding;
    CGFloat margin = EdenTableResolvedLayerWidth(block, NSTextBlockMargin, edge,
                                                 referenceWidth);
    return margin + border + padding;
}

static NSTextTableBlock *EdenTableBlockAtIndex(NSTextStorage *ts,
                                               NSUInteger idx,
                                               NSTextTable *table,
                                               NSRange *outEffectiveRange) {
    if (ts == nil || idx >= [ts length])
        return nil;
    NSRange eff = NSMakeRange(0, 0);
    NSParagraphStyle *ps = [ts attribute:NSParagraphStyleAttributeName
                                 atIndex:idx
                          effectiveRange:&eff];
    if (outEffectiveRange != NULL)
        *outEffectiveRange = eff;
    NSArray *blocks = [ps textBlocks];
    NSUInteger count = [blocks count];
    for (NSUInteger i = 0; i < count; i++) {
        id b = [blocks objectAtIndex:i];
        if ([b isKindOfClass:[NSTextTableBlock class]] &&
            [(NSTextTableBlock *)b table] == table)
            return (NSTextTableBlock *)b;
    }
    return nil;
}

typedef struct {
    uint64_t generation;
    void *tablePtr;
    void *storagePtr;
    NSUInteger storageLen;
    NSUInteger tableStart;
    NSUInteger tableEnd;
    void *firstBlockPtr;
    void *lastBlockPtr;
    CGFloat refWidth;
    CGFloat tableWidth;
    NSUInteger numCols;
    BOOL collapsed;
    NSTextTableLayoutAlgorithm algorithm;
    NSInteger *colKeys;
    CGFloat *colWidths;
    CGFloat *colOffsets;
} EdenTableColumnCacheEntry;

#define EDEN_TABLE_CACHE_SLOTS 4
static EdenTableColumnCacheEntry sEdenTableCache[EDEN_TABLE_CACHE_SLOTS];
static NSUInteger sEdenTableCacheNext = 0;
static uint64_t sEdenTableCacheGen = 1;

void EdenTextTableInvalidateColumnCache(void);
void EdenTextTableInvalidateColumnCache(void) {
    __atomic_add_fetch(&sEdenTableCacheGen, 1, __ATOMIC_RELAXED);
}

static void EdenTextTablePurgePointerFromCache(void *tablePtr) {
    for (NSUInteger i = 0; i < EDEN_TABLE_CACHE_SLOTS; i++) {
        if (sEdenTableCache[i].tablePtr == tablePtr) {
            sEdenTableCache[i].tablePtr = NULL;
            sEdenTableCache[i].generation = 0;
        }
    }
    EdenTextTableInvalidateColumnCache();
}

static int EdenCompareNSInteger(const void *a, const void *b) {
    NSInteger va = *(const NSInteger *)a;
    NSInteger vb = *(const NSInteger *)b;
    if (va < vb)
        return -1;
    if (va > vb)
        return 1;
    return 0;
}

static NSInteger EdenSafeSpanEnd(NSInteger start, NSInteger span) {
    if (span < 1)
        span = 1;
    NSInteger delta = span - 1;
    if (start > 0 && delta > NSIntegerMax - start)
        return NSIntegerMax;
    if (start < 0 && start < NSIntegerMin + 1 && delta == 0)
        return start;
    if (start < 0) {
        /* start + delta cannot overflow above NSIntegerMax since start < 0 */
        return start + delta;
    }
    return start + delta;
}

static NSUInteger EdenFindColKeyIndex(const NSInteger *keys, NSUInteger count,
                                      NSInteger key) {
    NSUInteger lo = 0, hi = count;
    while (lo < hi) {
        NSUInteger mid = lo + (hi - lo) / 2;
        if (keys[mid] < key)
            lo = mid + 1;
        else
            hi = mid;
    }
    if (lo < count && keys[lo] == key)
        return lo;
    return (count > 0) ? (count - 1) : 0;
}

static void EdenFindColSpanIndices(const EdenTableColumnCacheEntry *cols,
                                   NSInteger sc, NSInteger cs,
                                   NSUInteger *outStart, NSUInteger *outEnd) {
    if (cols == NULL || cols->numCols == 0) {
        *outStart = 0;
        *outEnd = 0;
        return;
    }
    NSUInteger startIdx = EdenFindColKeyIndex(cols->colKeys, cols->numCols, sc);
    NSInteger endKey = EdenSafeSpanEnd(sc, cs);
    /* Largest index whose key <= endKey (at least startIdx). */
    NSUInteger lo = startIdx, hi = cols->numCols;
    while (lo < hi) {
        NSUInteger mid = lo + (hi - lo) / 2;
        if (cols->colKeys[mid] <= endKey)
            lo = mid + 1;
        else
            hi = mid;
    }
    NSUInteger endIdx = (lo > startIdx) ? (lo - 1) : startIdx;
    *outStart = startIdx;
    *outEnd = endIdx;
}

static EdenTableColumnCacheEntry *
EdenTableComputeColumns(NSTextTable *table, NSTextStorage *ts,
                        NSUInteger charIdx, CGFloat refWidth,
                        CGFloat tableWidth) {
    NSUInteger tsLen = [ts length];
    BOOL collapsed = [table collapsesBorders];
    NSTextTableLayoutAlgorithm alg = [table layoutAlgorithm];
    uint64_t gen = __atomic_load_n(&sEdenTableCacheGen, __ATOMIC_RELAXED);

    /* Fast path: check cached column layout for this table & range. */
    for (NSUInteger i = 0; i < EDEN_TABLE_CACHE_SLOTS; i++) {
        EdenTableColumnCacheEntry *e = &sEdenTableCache[i];
        if (e->generation == gen && e->tablePtr == (void *)table &&
            e->storagePtr == (void *)ts && e->storageLen == tsLen &&
            e->refWidth == refWidth && e->tableWidth == tableWidth &&
            e->collapsed == collapsed && e->algorithm == alg &&
            e->numCols > 0 && charIdx >= e->tableStart &&
            charIdx < e->tableEnd) {
            NSTextTableBlock *fb =
                EdenTableBlockAtIndex(ts, e->tableStart, table, NULL);
            NSTextTableBlock *lb =
                EdenTableBlockAtIndex(ts, e->tableEnd - 1, table, NULL);
            if ((void *)fb == e->firstBlockPtr &&
                (void *)lb == e->lastBlockPtr)
                return e;
        }
    }

    /* Scan backward and forward to find the contiguous table character range. */
    NSRange eff = NSMakeRange(0, 0);
    (void)EdenTableBlockAtIndex(ts, charIdx, table, &eff);
    NSUInteger tableStart = eff.location;
    NSUInteger tableEnd = NSMaxRange(eff);

    while (tableStart > 0) {
        NSRange prevEff = NSMakeRange(0, 0);
        NSTextTableBlock *prev =
            EdenTableBlockAtIndex(ts, tableStart - 1, table, &prevEff);
        if (prev == nil)
            break;
        tableStart = prevEff.location;
    }
    while (tableEnd < tsLen) {
        NSRange nextEff = NSMakeRange(0, 0);
        NSTextTableBlock *next =
            EdenTableBlockAtIndex(ts, tableEnd, table, &nextEff);
        if (next == nil)
            break;
        tableEnd = NSMaxRange(nextEff);
    }

    /* First pass: collect startingColumn values from cells that actually exist.
     * Memory is bounded strictly by the number of cells present, never by
     * untrusted startingColumn / columnSpan / numberOfColumns values. */
    NSUInteger keyCap = 16;
    NSUInteger keyCount = 0;
    NSInteger *rawKeys = (NSInteger *)malloc(sizeof(NSInteger) * keyCap);
    if (rawKeys == NULL)
        return NULL;

    NSUInteger scan = tableStart;
    NSTextTableBlock *firstBlock = nil;
    NSTextTableBlock *lastBlock = nil;
    NSUInteger cellCount = 0;
    while (scan < tableEnd) {
        NSRange r = NSMakeRange(0, 0);
        NSTextTableBlock *c = EdenTableBlockAtIndex(ts, scan, table, &r);
        if (c != nil) {
            if (firstBlock == nil)
                firstBlock = c;
            lastBlock = c;
            cellCount++;
            if (keyCount >= keyCap) {
                if (keyCap > SIZE_MAX / (2 * sizeof(NSInteger))) {
                    free(rawKeys);
                    return NULL;
                }
                keyCap *= 2;
                NSInteger *grown =
                    (NSInteger *)realloc(rawKeys, sizeof(NSInteger) * keyCap);
                if (grown == NULL) {
                    free(rawKeys);
                    return NULL;
                }
                rawKeys = grown;
            }
            rawKeys[keyCount++] = [c startingColumn];
        }
        scan = (NSMaxRange(r) > scan) ? NSMaxRange(r) : (scan + 1);
    }

    /* Include declared columns [0 .. declaredCols-1] when bounded reasonably
     * relative to existing cells so partially-filled rows still divide by
     * numberOfColumns (e.g. a 3-column table with 2 cells in row 0). */
    NSUInteger declaredCols = [table numberOfColumns];
    NSUInteger maxDeclared = (cellCount <= 4096) ? (cellCount + 64) : cellCount;
    if (maxDeclared > 4096)
        maxDeclared = 4096;
    if (declaredCols > 0 && declaredCols <= maxDeclared) {
        if (keyCount + declaredCols > keyCap) {
            NSUInteger need = keyCount + declaredCols;
            if (need > SIZE_MAX / sizeof(NSInteger)) {
                free(rawKeys);
                return NULL;
            }
            NSInteger *grown =
                (NSInteger *)realloc(rawKeys, sizeof(NSInteger) * need);
            if (grown == NULL) {
                free(rawKeys);
                return NULL;
            }
            rawKeys = grown;
            keyCap = need;
        }
        for (NSUInteger i = 0; i < declaredCols; i++)
            rawKeys[keyCount++] = (NSInteger)i;
    }

    if (keyCount == 0) {
        rawKeys[keyCount++] = 0;
    }

    qsort(rawKeys, keyCount, sizeof(NSInteger), EdenCompareNSInteger);
    NSUInteger numCols = 0;
    for (NSUInteger i = 0; i < keyCount; i++) {
        if (numCols == 0 || rawKeys[i] != rawKeys[numCols - 1])
            rawKeys[numCols++] = rawKeys[i];
    }

    NSInteger *colKeys = (NSInteger *)malloc(sizeof(NSInteger) * numCols);
    CGFloat *colExplicit = (CGFloat *)calloc(numCols, sizeof(CGFloat));
    unsigned char *colHasExplicit =
        (unsigned char *)calloc(numCols, sizeof(unsigned char));
    CGFloat *colWidths = (CGFloat *)calloc(numCols, sizeof(CGFloat));
    CGFloat *colOffsets = (CGFloat *)calloc(numCols, sizeof(CGFloat));
    if (colKeys == NULL || colExplicit == NULL || colHasExplicit == NULL ||
        colWidths == NULL || colOffsets == NULL) {
        free(rawKeys);
        free(colKeys);
        free(colExplicit);
        free(colHasExplicit);
        free(colWidths);
        free(colOffsets);
        return NULL;
    }
    memcpy(colKeys, rawKeys, sizeof(NSInteger) * numCols);
    free(rawKeys);

    /* Second pass: gather explicit single-column cell widths. */
    scan = tableStart;
    while (scan < tableEnd) {
        NSRange r = NSMakeRange(0, 0);
        NSTextTableBlock *c = EdenTableBlockAtIndex(ts, scan, table, &r);
        if (c != nil && [c columnSpan] <= 1) {
            NSUInteger colIdx =
                EdenFindColKeyIndex(colKeys, numCols, [c startingColumn]);
            CGFloat cw = [c valueForDimension:NSTextBlockWidth];
            if (cw > 0.0) {
                CGFloat resolved = EdenTableResolveValue(
                    cw, [c valueTypeForDimension:NSTextBlockWidth],
                    tableWidth);
                CGFloat insets =
                    EdenTableCellEdgeInset(c, NSMinXEdge, refWidth,
                                           collapsed) +
                    EdenTableCellEdgeInset(c, NSMaxXEdge, refWidth,
                                           collapsed);
                CGFloat outerW = resolved + insets;
                if (!colHasExplicit[colIdx] || outerW > colExplicit[colIdx]) {
                    colExplicit[colIdx] = outerW;
                    colHasExplicit[colIdx] = 1;
                }
            }
        }
        scan = (NSMaxRange(r) > scan) ? NSMaxRange(r) : (scan + 1);
    }

    CGFloat explicitSum = 0.0;
    NSUInteger autoCount = 0;
    for (NSUInteger i = 0; i < numCols; i++) {
        if (colHasExplicit[i])
            explicitSum += colExplicit[i];
        else
            autoCount++;
    }

    if (autoCount == 0) {
        if (explicitSum > tableWidth && explicitSum > 0.0) {
            CGFloat scale = tableWidth / explicitSum;
            for (NSUInteger i = 0; i < numCols; i++)
                colWidths[i] = colExplicit[i] * scale;
        } else if (explicitSum > 0.0) {
            for (NSUInteger i = 0; i < numCols; i++)
                colWidths[i] = colExplicit[i];
        } else {
            CGFloat equalW = tableWidth / (CGFloat)numCols;
            for (NSUInteger i = 0; i < numCols; i++)
                colWidths[i] = equalW;
        }
    } else if (explicitSum >= tableWidth && explicitSum > 0.0) {
        CGFloat equalW = tableWidth / (CGFloat)numCols;
        CGFloat totalDesired = explicitSum + equalW * (CGFloat)autoCount;
        CGFloat scale = tableWidth / totalDesired;
        for (NSUInteger i = 0; i < numCols; i++) {
            colWidths[i] =
                (colHasExplicit[i] ? colExplicit[i] : equalW) * scale;
        }
    } else {
        CGFloat remaining = tableWidth - explicitSum;
        CGFloat autoW = remaining / (CGFloat)autoCount;
        for (NSUInteger i = 0; i < numCols; i++) {
            colWidths[i] = colHasExplicit[i] ? colExplicit[i] : autoW;
        }
    }

    CGFloat x = 0.0;
    for (NSUInteger i = 0; i < numCols; i++) {
        colOffsets[i] = x;
        x += colWidths[i];
    }

    free(colExplicit);
    free(colHasExplicit);

    EdenTableColumnCacheEntry *slot =
        &sEdenTableCache[sEdenTableCacheNext % EDEN_TABLE_CACHE_SLOTS];
    sEdenTableCacheNext++;
    free(slot->colKeys);
    free(slot->colWidths);
    free(slot->colOffsets);
    slot->generation = gen;
    slot->tablePtr = (void *)table;
    slot->storagePtr = (void *)ts;
    slot->storageLen = tsLen;
    slot->tableStart = tableStart;
    slot->tableEnd = tableEnd;
    slot->firstBlockPtr = (void *)firstBlock;
    slot->lastBlockPtr = (void *)lastBlock;
    slot->refWidth = refWidth;
    slot->tableWidth = tableWidth;
    slot->numCols = numCols;
    slot->collapsed = collapsed;
    slot->algorithm = alg;
    slot->colKeys = colKeys;
    slot->colWidths = colWidths;
    slot->colOffsets = colOffsets;
    return slot;
}

static BOOL EdenTableCellIsEmpty(NSTextStorage *ts, NSRange range) {
    if (ts == nil || range.length == 0)
        return YES;
    NSString *str = [ts string];
    NSUInteger len = [str length];
    NSUInteger end = NSMaxRange(range);
    if (end > len)
        end = len;
    for (NSUInteger i = range.location; i < end; i++) {
        unichar ch = [str characterAtIndex:i];
        if (ch != '\n' && ch != '\r' && ch != 0x2029)
            return NO;
    }
    return YES;
}

@implementation NSTextTable

- (void)dealloc {
    EdenTextTablePurgePointerFromCache((void *)self);
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    NSTextTable *copy = [[NSTextTable allocWithZone:zone] init];
    if (copy == nil)
        return nil;
    NSUInteger i, j;
    copy->_verticalAlignment = _verticalAlignment;
    copy->_contentWidth = _contentWidth;
    copy->_contentWidthValueType = _contentWidthValueType;
    for (i = 0; i <= (NSUInteger)NSTextBlockMaximumHeight; i++) {
        copy->_dimensionValues[i] = _dimensionValues[i];
        copy->_dimensionValueTypes[i] = _dimensionValueTypes[i];
    }
    for (i = 0; i < 3; i++) {
        for (j = 0; j <= (NSUInteger)NSMaxYEdge; j++) {
            copy->_layerWidths[i][j] = _layerWidths[i][j];
            copy->_layerValueTypes[i][j] = _layerValueTypes[i][j];
        }
    }
    copy->_backgroundColor = [_backgroundColor retain];
    for (j = 0; j <= (NSUInteger)NSMaxYEdge; j++)
        copy->_borderColors[j] = [_borderColors[j] retain];
    copy->_numberOfColumns = _numberOfColumns;
    copy->_collapsesBorders = _collapsesBorders;
    copy->_hidesEmptyCells = _hidesEmptyCells;
    copy->_layoutAlgorithm = _layoutAlgorithm;
    return copy;
}

- (NSUInteger)numberOfColumns {
    return _numberOfColumns;
}

- (BOOL)collapsesBorders {
    return _collapsesBorders;
}

- (BOOL)hidesEmptyCells {
    return _hidesEmptyCells;
}

- (NSTextTableLayoutAlgorithm)layoutAlgorithm {
    return _layoutAlgorithm;
}

- (void)setNumberOfColumns:(NSUInteger)numberOfColumns {
    _numberOfColumns = numberOfColumns;
    EdenTextTableInvalidateColumnCache();
}

- (void)setCollapsesBorders:(BOOL)yorn {
    _collapsesBorders = yorn;
    EdenTextTableInvalidateColumnCache();
}

- (void)setHidesEmptyCells:(BOOL)yorn {
    _hidesEmptyCells = yorn;
    EdenTextTableInvalidateColumnCache();
}

- (void)setLayoutAlgorithm:(NSTextTableLayoutAlgorithm)algorithm {
    _layoutAlgorithm = algorithm;
    EdenTextTableInvalidateColumnCache();
}

- (NSTextStorage *)_validatedTextStorageForBlock:(NSTextTableBlock *)block
                                   textContainer:(NSTextContainer *)textContainer
                                  characterRange:(NSRange)range {
    NSLayoutManager *lm = [textContainer layoutManager];
    NSTextStorage *ts = [lm textStorage];
    if (ts == nil || range.location >= [ts length]) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"*** table %p has no block at index %lu", self,
                           (unsigned long)range.location];
    }
    NSParagraphStyle *ps = [ts attribute:NSParagraphStyleAttributeName
                                 atIndex:range.location
                          effectiveRange:NULL];
    NSArray *blocks = [ps textBlocks];
    if (blocks == nil || [blocks indexOfObjectIdenticalTo:block] == NSNotFound) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"*** table %p has no block at index %lu", self,
                           (unsigned long)range.location];
    }
    return ts;
}

- (CGFloat)_resolvedTableWidthInRect:(NSRect)rect {
    CGFloat refW = rect.size.width;
    CGFloat tLeft = EdenTableBlockTotalEdgeInset(self, NSMinXEdge, refW);
    CGFloat tRight = EdenTableBlockTotalEdgeInset(self, NSMaxXEdge, refW);
    CGFloat avail = refW - tLeft - tRight;
    if (avail < 0.0)
        avail = 0.0;
    CGFloat explicitW = [self valueForDimension:NSTextBlockWidth];
    if (explicitW > 0.0) {
        CGFloat resolved = EdenTableResolveValue(
            explicitW, [self valueTypeForDimension:NSTextBlockWidth], refW);
        resolved -= (tLeft + tRight);
        if (resolved < 0.0)
            resolved = 0.0;
        if (resolved < avail)
            avail = resolved;
    }
    return avail;
}

- (NSRect)rectForBlock:(NSTextTableBlock *)block
         layoutAtPoint:(NSPoint)point
                inRect:(NSRect)rect
         textContainer:(NSTextContainer *)textContainer
        characterRange:(NSRange)range {
    NSTextStorage *ts = [self _validatedTextStorageForBlock:block
                                              textContainer:textContainer
                                             characterRange:range];
    CGFloat refW = rect.size.width;
    CGFloat tLeft = EdenTableBlockTotalEdgeInset(self, NSMinXEdge, refW);
    CGFloat tTop = EdenTableBlockTotalEdgeInset(self, NSMinYEdge, refW);
    CGFloat tableW = [self _resolvedTableWidthInRect:rect];

    EdenTableColumnCacheEntry *cols =
        EdenTableComputeColumns(self, ts, range.location, refW, tableW);

    CGFloat colX = 0.0;
    CGFloat cellW = tableW;
    if (cols != NULL && cols->numCols > 0) {
        NSUInteger startIdx = 0, endIdx = 0;
        EdenFindColSpanIndices(cols, [block startingColumn], [block columnSpan],
                               &startIdx, &endIdx);
        colX = cols->colOffsets[startIdx];
        cellW = 0.0;
        for (NSUInteger i = startIdx; i <= endIdx && i < cols->numCols; i++)
            cellW += cols->colWidths[i];
    }

    CGFloat shift = _collapsesBorders ? 0.5 : 0.0;
    CGFloat cLeft =
        EdenTableCellEdgeInset(block, NSMinXEdge, refW, _collapsesBorders);
    CGFloat cRight =
        EdenTableCellEdgeInset(block, NSMaxXEdge, refW, _collapsesBorders);
    CGFloat cTop =
        EdenTableCellEdgeInset(block, NSMinYEdge, refW, _collapsesBorders);

    CGFloat rowTopOffset = ([block startingRow] == 0) ? (tTop + shift) : 0.0;
    CGFloat x = rect.origin.x + tLeft + shift + colX + cLeft;
    CGFloat y = point.y + rowTopOffset + cTop;
    CGFloat w = cellW - cLeft - cRight;
    if (w < 0.0)
        w = 0.0;
    CGFloat h = NSMaxY(rect) -
                (point.y + ([block startingRow] == 0 ? tTop : 0.0) + cTop);
    if (h < 0.0)
        h = 0.0;

    return NSMakeRect(x, y, w, h);
}

- (NSRect)boundsRectForBlock:(NSTextTableBlock *)block
                 contentRect:(NSRect)contentRect
                      inRect:(NSRect)rect
               textContainer:(NSTextContainer *)textContainer
              characterRange:(NSRange)range {
    NSTextStorage *ts = [self _validatedTextStorageForBlock:block
                                              textContainer:textContainer
                                             characterRange:range];
    CGFloat refW = rect.size.width;
    CGFloat tLeft = EdenTableBlockTotalEdgeInset(self, NSMinXEdge, refW);
    CGFloat tableW = [self _resolvedTableWidthInRect:rect];

    EdenTableColumnCacheEntry *cols =
        EdenTableComputeColumns(self, ts, range.location, refW, tableW);

    CGFloat colX = 0.0;
    CGFloat cellW = tableW;
    if (cols != NULL && cols->numCols > 0) {
        NSUInteger startIdx = 0, endIdx = 0;
        EdenFindColSpanIndices(cols, [block startingColumn], [block columnSpan],
                               &startIdx, &endIdx);
        colX = cols->colOffsets[startIdx];
        cellW = 0.0;
        for (NSUInteger i = startIdx; i <= endIdx && i < cols->numCols; i++)
            cellW += cols->colWidths[i];
    }

    CGFloat shift = _collapsesBorders ? 0.5 : 0.0;
    CGFloat cTop =
        EdenTableCellEdgeInset(block, NSMinYEdge, refW, _collapsesBorders);
    CGFloat cBottom =
        EdenTableCellEdgeInset(block, NSMaxYEdge, refW, _collapsesBorders);

    CGFloat contentH = contentRect.size.height;
    CGFloat minH = EdenTableResolveValue(
        [block valueForDimension:NSTextBlockHeight],
        [block valueTypeForDimension:NSTextBlockHeight], refW);
    if (minH > contentH)
        contentH = minH;

    return NSMakeRect(rect.origin.x + tLeft + shift + colX,
                      contentRect.origin.y - cTop, cellW,
                      contentH + cTop + cBottom);
}

- (void)drawBackgroundForBlock:(NSTextTableBlock *)block
                     withFrame:(NSRect)frame
                        inView:(NSView *)view
                characterRange:(NSRange)range
                 layoutManager:(NSLayoutManager *)layoutManager {
    (void)view;
    if (layoutManager == nil || block == nil)
        return;

    if (_hidesEmptyCells &&
        EdenTableCellIsEmpty([layoutManager textStorage], range))
        return;

    NSGraphicsContext *ctx = [NSGraphicsContext currentContext];
    if (ctx == nil)
        return;

    [ctx saveGraphicsState];

    NSColor *bg = [block backgroundColor];
    CGFloat refW = frame.size.width;
    CGFloat bMinX = EdenTableResolvedLayerWidth(block, NSTextBlockBorder,
                                                NSMinXEdge, refW);
    CGFloat bMaxX = EdenTableResolvedLayerWidth(block, NSTextBlockBorder,
                                                NSMaxXEdge, refW);
    CGFloat bMinY = EdenTableResolvedLayerWidth(block, NSTextBlockBorder,
                                                NSMinYEdge, refW);
    CGFloat bMaxY = EdenTableResolvedLayerWidth(block, NSTextBlockBorder,
                                                NSMaxYEdge, refW);

    if (_collapsesBorders) {
        if (bg != nil) {
            [bg setFill];
            NSRectFillUsingOperation(frame, NSCompositeSourceOver);
        }
        NSColor *minYColor = [block borderColorForEdge:NSMinYEdge];
        if (bMinY > 0.0 && minYColor != nil) {
            [minYColor setFill];
            NSRectFillUsingOperation(
                NSMakeRect(frame.origin.x - bMinX * 0.5,
                           frame.origin.y - bMinY * 0.5,
                           frame.size.width + (bMinX + bMaxX) * 0.5, bMinY),
                NSCompositeSourceOver);
        }
        NSColor *maxYColor = [block borderColorForEdge:NSMaxYEdge];
        if (bMaxY > 0.0 && maxYColor != nil) {
            [maxYColor setFill];
            NSRectFillUsingOperation(
                NSMakeRect(frame.origin.x - bMinX * 0.5,
                           NSMaxY(frame) - bMaxY * 0.5,
                           frame.size.width + (bMinX + bMaxX) * 0.5, bMaxY),
                NSCompositeSourceOver);
        }
        NSColor *minXColor = [block borderColorForEdge:NSMinXEdge];
        if (bMinX > 0.0 && minXColor != nil) {
            [minXColor setFill];
            NSRectFillUsingOperation(
                NSMakeRect(frame.origin.x - bMinX * 0.5,
                           frame.origin.y - bMinY * 0.5, bMinX,
                           frame.size.height + (bMinY + bMaxY) * 0.5),
                NSCompositeSourceOver);
        }
        NSColor *maxXColor = [block borderColorForEdge:NSMaxXEdge];
        if (bMaxX > 0.0 && maxXColor != nil) {
            [maxXColor setFill];
            NSRectFillUsingOperation(
                NSMakeRect(NSMaxX(frame) - bMaxX * 0.5,
                           frame.origin.y - bMinY * 0.5, bMaxX,
                           frame.size.height + (bMinY + bMaxY) * 0.5),
                NSCompositeSourceOver);
        }
    } else {
        CGFloat mMinX = EdenTableResolvedLayerWidth(block, NSTextBlockMargin,
                                                    NSMinXEdge, refW);
        CGFloat mMaxX = EdenTableResolvedLayerWidth(block, NSTextBlockMargin,
                                                    NSMaxXEdge, refW);
        CGFloat mMinY = EdenTableResolvedLayerWidth(block, NSTextBlockMargin,
                                                    NSMinYEdge, refW);
        CGFloat mMaxY = EdenTableResolvedLayerWidth(block, NSTextBlockMargin,
                                                    NSMaxYEdge, refW);

        NSRect borderBox = NSMakeRect(frame.origin.x + mMinX,
                                      frame.origin.y + mMinY,
                                      frame.size.width - mMinX - mMaxX,
                                      frame.size.height - mMinY - mMaxY);
        if (borderBox.size.width > 0.0 && borderBox.size.height > 0.0) {
            if (bg != nil) {
                [bg setFill];
                NSRectFillUsingOperation(borderBox, NSCompositeSourceOver);
            }
            NSColor *minYColor = [block borderColorForEdge:NSMinYEdge];
            if (bMinY > 0.0 && minYColor != nil) {
                [minYColor setFill];
                NSRectFillUsingOperation(
                    NSMakeRect(borderBox.origin.x, borderBox.origin.y,
                               borderBox.size.width, bMinY),
                    NSCompositeSourceOver);
            }
            NSColor *maxYColor = [block borderColorForEdge:NSMaxYEdge];
            if (bMaxY > 0.0 && maxYColor != nil) {
                [maxYColor setFill];
                NSRectFillUsingOperation(
                    NSMakeRect(borderBox.origin.x, NSMaxY(borderBox) - bMaxY,
                               borderBox.size.width, bMaxY),
                    NSCompositeSourceOver);
            }
            NSColor *minXColor = [block borderColorForEdge:NSMinXEdge];
            if (bMinX > 0.0 && minXColor != nil) {
                [minXColor setFill];
                NSRectFillUsingOperation(
                    NSMakeRect(borderBox.origin.x, borderBox.origin.y, bMinX,
                               borderBox.size.height),
                    NSCompositeSourceOver);
            }
            NSColor *maxXColor = [block borderColorForEdge:NSMaxXEdge];
            if (bMaxX > 0.0 && maxXColor != nil) {
                [maxXColor setFill];
                NSRectFillUsingOperation(
                    NSMakeRect(NSMaxX(borderBox) - bMaxX, borderBox.origin.y,
                               bMaxX, borderBox.size.height),
                    NSCompositeSourceOver);
            }
        }
    }

    [ctx restoreGraphicsState];
}

@end
