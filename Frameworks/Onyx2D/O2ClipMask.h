/* Copyright (c) 2007-2026 Onyx2D / EdenOS Contributors
 * Compact 8-bit RLE/span clip mask (Tier-1 arbitrary path & image mask clipping).
 * Eliminates full-surface 4-byte-per-pixel RGBA clip allocations.
 */
#import <Foundation/NSObject.h>
#import <Onyx2D/O2Geometry.h>
#import <stdint.h>
#import <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct O2ClipSpan {
    int32_t  x;
    int32_t  len;
    uint8_t  coverage; /* 1..255 */
} O2ClipSpan;

typedef struct O2ClipRow {
    O2ClipSpan *spans;
    uint32_t    count;
    uint32_t    capacity;
} O2ClipRow;

@interface O2ClipMask : NSObject {
@public
    int        _x;
    int        _y;
    int        _width;
    int        _height;
    O2ClipRow *_rows;
}

- (instancetype)initWithBoundsX:(int)x y:(int)y width:(int)width height:(int)height;

void O2ClipMaskAppendSpan(O2ClipMask *self, int x, int y, int len, uint8_t coverage);
void O2ClipMaskFinalizeAndTighten(O2ClipMask *self);
void O2ClipMaskIntersectWithMask(O2ClipMask *self, O2ClipMask *other);
void O2ClipMaskReadSpan_a8u(O2ClipMask *self, int x, int y, uint8_t *dst, int length);
void O2ClipMaskReadSpan_af(O2ClipMask *self, int x, int y, O2Float *dst, int length);
BOOL O2ClipMaskIsEmpty(O2ClipMask *self);

@end

#ifdef __cplusplus
}
#endif
