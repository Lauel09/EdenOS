/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_OPENSWIFTUI_SPI_H
#define EDEN_OPENSWIFTUI_SPI_H

#include <stdbool.h>
#include <stdint.h>
#include <pthread.h>
#include <CoreGraphics/CGContext.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MovableLock_s {
    pthread_mutex_t mutex;
    pthread_cond_t lock_condition;
    pthread_cond_t main_callback_condition;
    pthread_cond_t broadcast_condition;
    pthread_t main_thread;
    pthread_t owner_thread;
    uint32_t lock_level;
    uint32_t waiter_count;
    void (* _Nullable main_callback)(const void * _Nullable main_callback_context);
    const void * _Nullable main_callback_context;
    bool main_callback_pending;
    bool main_thread_waiting;
} MovableLock_t;

typedef MovableLock_t * _Nonnull MovableLock __attribute__((swift_newtype(struct)));

MovableLock _MovableLockCreate(void) __attribute__((swift_name("MovableLock.init()")));
void _MovableLockDestroy(MovableLock lock) __attribute__((swift_name("MovableLock.destroy(self:)")));
void _MovableLockLock(MovableLock lock) __attribute__((swift_name("MovableLock.lock(self:)")));
void _MovableLockUnlock(MovableLock lock) __attribute__((swift_name("MovableLock.unlock(self:)")));

uint32_t _threadTransactionID(bool increase);

static inline void eden_cg_fill_path(CGContextRef _Nonnull ctx) {
    CGContextFillPath(ctx);
}

static inline void eden_cg_clip(CGContextRef _Nonnull ctx) {
    CGContextClip(ctx);
}

static inline void eden_cg_set_text_position(CGContextRef _Nonnull ctx, CGFloat x, CGFloat y) {
    CGContextSetTextPosition(ctx, x, y);
}

static inline void eden_cg_draw_glyphs(
    CGContextRef _Nonnull ctx,
    const void * _Nullable cgFontPtr,
    CGFloat fontSize,
    CGFloat r,
    CGFloat g,
    CGFloat b,
    CGFloat a,
    CGFloat x,
    CGFloat y,
    int flipped,
    const CGGlyph * _Nonnull glyphs,
    const CGSize * _Nonnull advances,
    size_t count
) {
    if (!ctx || !cgFontPtr || !glyphs || !advances || count == 0) {
        return;
    }
    CGContextSaveGState(ctx);
    CGContextSetFont(ctx, (CGFontRef)cgFontPtr);
    CGContextSetFontSize(ctx, fontSize);
    CGContextSetRGBFillColor(ctx, r, g, b, a);
    CGContextSetTextDrawingMode(ctx, kCGTextFill);
    CGAffineTransform tm = flipped
        ? CGAffineTransformMake(1.0, 0.0, 0.0, -1.0, 0.0, 0.0)
        : CGAffineTransformIdentity;
    CGContextSetTextMatrix(ctx, tm);
    CGContextSetTextPosition(ctx, x, y);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    CGContextShowGlyphsWithAdvances(ctx, glyphs, advances, count);
#pragma clang diagnostic pop
    CGContextRestoreGState(ctx);
}

#ifdef __cplusplus
}
#endif

#endif /* EDEN_OPENSWIFTUI_SPI_H */
