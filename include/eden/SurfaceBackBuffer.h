/* SPDX-License-Identifier: MPL-2.0 */
/*
 * SurfaceBackBuffer.h -- Flicker-free redraw of an on-screen IOSurface.
 *
 * SkyLightServer may composite a window's IOSurface at any moment, also while its owner redraws
 * it. Clearing and redrawing in place therefore shows blank or half-drawn content. Draw into a
 * private buffer instead and publish the finished picture with one copy.
 *
 * One buffer serves all surfaces of a process, so callers hold one lock from begin to end.
 */

#ifndef EDEN_SURFACE_BACK_BUFFER_H
#define EDEN_SURFACE_BACK_BUFFER_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t *pixels;
    size_t capacity;
} eden_back_buffer_t;

/* Returns a cleared (transparent) buffer of size bytes, or NULL if out of memory. */
static inline uint8_t *eden_back_buffer_begin(eden_back_buffer_t *b, size_t size) {
    if (size > b->capacity) {
        uint8_t *p = (uint8_t *)realloc(b->pixels, size);
        if (p == NULL)
            return NULL;
        b->pixels = p;
        b->capacity = size;
    }
    memset(b->pixels, 0, size);
    return b->pixels;
}

/* Publishes what was drawn since eden_back_buffer_begin() to the surface's memory. */
static inline void eden_back_buffer_end(const eden_back_buffer_t *b, void *surface, size_t size) {
    memcpy(surface, b->pixels, size);
}

#endif /* EDEN_SURFACE_BACK_BUFFER_H */
