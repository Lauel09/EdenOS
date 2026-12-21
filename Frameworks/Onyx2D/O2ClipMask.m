/* Copyright (c) 2007-2026 Onyx2D / EdenOS Contributors
 * Compact 8-bit RLE/span clip mask (Tier-1 arbitrary path & image mask clipping).
 */
#import <Onyx2D/O2ClipMask.h>
#include <stdlib.h>
#include <string.h>

@implementation O2ClipMask

- (instancetype)initWithBoundsX:(int)x y:(int)y width:(int)width height:(int)height {
    self = [super init];
    if (self == nil)
        return nil;

    if (width <= 0 || height <= 0) {
        _x = x;
        _y = y;
        _width = 0;
        _height = 0;
        _rows = NULL;
        return self;
    }

    _x = x;
    _y = y;
    _width = width;
    _height = height;
    _rows = (O2ClipRow *)calloc((size_t)height, sizeof(O2ClipRow));
    if (_rows == NULL) {
        _width = 0;
        _height = 0;
    }
    return self;
}

- (void)dealloc {
    if (_rows != NULL) {
        for (int r = 0; r < _height; r++) {
            if (_rows[r].spans != NULL)
                free(_rows[r].spans);
        }
        free(_rows);
        _rows = NULL;
    }
    [super dealloc];
}

static inline void O2ClipRowAppendSpan(O2ClipRow *row, int32_t x, int32_t len, uint8_t coverage) {
    if (len <= 0 || coverage == 0)
        return;

    /* Coalesce adjacent spans with identical coverage to keep RLE compact. */
    if (row->count > 0) {
        O2ClipSpan *last = &row->spans[row->count - 1];
        if (last->x + last->len == x && last->coverage == coverage) {
            last->len += len;
            return;
        }
    }

    if (row->count >= row->capacity) {
        uint32_t newCap = (row->capacity == 0) ? 4u : (row->capacity * 2u);
        O2ClipSpan *newSpans = (O2ClipSpan *)realloc(row->spans, (size_t)newCap * sizeof(O2ClipSpan));
        if (newSpans == NULL)
            return;
        row->spans = newSpans;
        row->capacity = newCap;
    }

    row->spans[row->count].x = x;
    row->spans[row->count].len = len;
    row->spans[row->count].coverage = coverage;
    row->count++;
}

void O2ClipMaskAppendSpan(O2ClipMask *self, int x, int y, int len, uint8_t coverage) {
    if (self == nil || self->_rows == NULL || len <= 0 || coverage == 0)
        return;
    int rowIdx = y - self->_y;
    if (rowIdx < 0 || rowIdx >= self->_height)
        return;

    int x0 = x;
    int x1 = x + len;
    if (x0 < self->_x)
        x0 = self->_x;
    if (x1 > self->_x + self->_width)
        x1 = self->_x + self->_width;
    if (x0 >= x1)
        return;

    O2ClipRowAppendSpan(&self->_rows[rowIdx], (int32_t)x0, (int32_t)(x1 - x0), coverage);
}

void O2ClipMaskFinalizeAndTighten(O2ClipMask *self) {
    if (self == nil || self->_rows == NULL || self->_height <= 0)
        return;

    int minY = self->_height;
    int maxY = -1;
    int minX = self->_x + self->_width;
    int maxX = self->_x;

    for (int r = 0; r < self->_height; r++) {
        O2ClipRow *row = &self->_rows[r];
        if (row->count > 0) {
            if (r < minY) minY = r;
            if (r > maxY) maxY = r;
            int32_t rx0 = row->spans[0].x;
            int32_t rx1 = row->spans[row->count - 1].x + row->spans[row->count - 1].len;
            if (rx0 < minX) minX = rx0;
            if (rx1 > maxX) maxX = rx1;
        }
    }

    if (maxY < minY || maxX <= minX) {
        for (int r = 0; r < self->_height; r++) {
            free(self->_rows[r].spans);
            self->_rows[r].spans = NULL;
            self->_rows[r].count = 0;
            self->_rows[r].capacity = 0;
        }
        free(self->_rows);
        self->_rows = NULL;
        self->_width = 0;
        self->_height = 0;
        return;
    }

    int newHeight = maxY - minY + 1;
    if (minY > 0 || newHeight < self->_height) {
        for (int r = 0; r < minY; r++)
            free(self->_rows[r].spans);
        for (int r = maxY + 1; r < self->_height; r++)
            free(self->_rows[r].spans);
        if (minY > 0)
            memmove(self->_rows, self->_rows + minY, (size_t)newHeight * sizeof(O2ClipRow));
        O2ClipRow *shrunk = (O2ClipRow *)realloc(self->_rows, (size_t)newHeight * sizeof(O2ClipRow));
        if (shrunk != NULL)
            self->_rows = shrunk;
        self->_y += minY;
        self->_height = newHeight;
    }

    self->_x = minX;
    self->_width = maxX - minX;
}

void O2ClipMaskIntersectWithMask(O2ClipMask *self, O2ClipMask *other) {
    if (self == nil || self->_rows == NULL)
        return;
    if (other == nil || other->_rows == NULL || other->_width <= 0 || other->_height <= 0) {
        /* Intersection with empty mask is empty. */
        for (int r = 0; r < self->_height; r++) {
            free(self->_rows[r].spans);
            self->_rows[r].spans = NULL;
            self->_rows[r].count = 0;
            self->_rows[r].capacity = 0;
        }
        free(self->_rows);
        self->_rows = NULL;
        self->_width = 0;
        self->_height = 0;
        return;
    }

    int oy0 = other->_y;
    int oy1 = other->_y + other->_height;

    for (int r = 0; r < self->_height; r++) {
        int y = self->_y + r;
        O2ClipRow *rowA = &self->_rows[r];
        if (rowA->count == 0)
            continue;

        if (y < oy0 || y >= oy1 || other->_rows[y - oy0].count == 0) {
            free(rowA->spans);
            rowA->spans = NULL;
            rowA->count = 0;
            rowA->capacity = 0;
            continue;
        }

        const O2ClipRow *rowB = &other->_rows[y - oy0];
        O2ClipRow outRow = { NULL, 0, 0 };

        uint32_t ia = 0, ib = 0;
        while (ia < rowA->count && ib < rowB->count) {
            const O2ClipSpan *a = &rowA->spans[ia];
            const O2ClipSpan *b = &rowB->spans[ib];
            int32_t a0 = a->x, a1 = a->x + a->len;
            int32_t b0 = b->x, b1 = b->x + b->len;

            int32_t lo = (a0 > b0) ? a0 : b0;
            int32_t hi = (a1 < b1) ? a1 : b1;
            if (lo < hi) {
                uint8_t cov = (uint8_t)(((unsigned)a->coverage * (unsigned)b->coverage + 127u) / 255u);
                if (cov > 0)
                    O2ClipRowAppendSpan(&outRow, lo, hi - lo, cov);
            }

            if (a1 < b1)
                ia++;
            else if (b1 < a1)
                ib++;
            else {
                ia++;
                ib++;
            }
        }

        free(rowA->spans);
        *rowA = outRow;
    }

    O2ClipMaskFinalizeAndTighten(self);
}

void O2ClipMaskReadSpan_a8u(O2ClipMask *self, int x, int y, uint8_t *dst, int length) {
    if (length <= 0)
        return;
    memset(dst, 0, (size_t)length);

    if (self == nil || self->_rows == NULL)
        return;
    int rowIdx = y - self->_y;
    if (rowIdx < 0 || rowIdx >= self->_height)
        return;

    const O2ClipRow *row = &self->_rows[rowIdx];
    if (row->count == 0)
        return;

    int reqEnd = x + length;
    /* Binary search for first span whose end > x */
    uint32_t lo = 0, hi = row->count;
    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) >> 1);
        if (row->spans[mid].x + row->spans[mid].len <= x)
            lo = mid + 1;
        else
            hi = mid;
    }

    for (uint32_t i = lo; i < row->count; i++) {
        const O2ClipSpan *s = &row->spans[i];
        if (s->x >= reqEnd)
            break;
        int s0 = (s->x > x) ? s->x : x;
        int s1 = (s->x + s->len < reqEnd) ? (s->x + s->len) : reqEnd;
        if (s0 < s1)
            memset(dst + (s0 - x), s->coverage, (size_t)(s1 - s0));
    }
}

void O2ClipMaskReadSpan_af(O2ClipMask *self, int x, int y, O2Float *dst, int length) {
    if (length <= 0)
        return;
    for (int i = 0; i < length; i++)
        dst[i] = 0.0f;

    if (self == nil || self->_rows == NULL)
        return;
    int rowIdx = y - self->_y;
    if (rowIdx < 0 || rowIdx >= self->_height)
        return;

    const O2ClipRow *row = &self->_rows[rowIdx];
    if (row->count == 0)
        return;

    int reqEnd = x + length;
    uint32_t lo = 0, hi = row->count;
    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) >> 1);
        if (row->spans[mid].x + row->spans[mid].len <= x)
            lo = mid + 1;
        else
            hi = mid;
    }

    for (uint32_t i = lo; i < row->count; i++) {
        const O2ClipSpan *s = &row->spans[i];
        if (s->x >= reqEnd)
            break;
        int s0 = (s->x > x) ? s->x : x;
        int s1 = (s->x + s->len < reqEnd) ? (s->x + s->len) : reqEnd;
        O2Float fcov = (O2Float)s->coverage * (1.0f / 255.0f);
        for (int p = s0; p < s1; p++)
            dst[p - x] = fcov;
    }
}

BOOL O2ClipMaskIsEmpty(O2ClipMask *self) {
    return (self == nil || self->_rows == NULL || self->_width <= 0 || self->_height <= 0);
}

@end
