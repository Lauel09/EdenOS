/* SPDX-License-Identifier: MPL-2.0 */
/*
 * WPEBufferIOSurface implementation.
 */

#include "WPEBufferIOSurface.h"

#include <CoreFoundation/CoreFoundation.h>
#include <string.h>

#define WPE_EDEN_PIXEL_FORMAT_BGRA 0x42475241U /* 'BGRA' */

struct _WPEBufferIOSurface {
    WPEBuffer parent;
    IOSurfaceRef surface;
    IOSurfaceID surface_id;
    size_t bytes_per_row;
};

G_DEFINE_FINAL_TYPE(WPEBufferIOSurface, wpe_buffer_iosurface, WPE_TYPE_BUFFER)

static void wpe_buffer_iosurface_dispose(GObject *object)
{
    WPEBufferIOSurface *self = WPE_BUFFER_IOSURFACE(object);
    if (self->surface) {
        CFRelease(self->surface);
        self->surface = NULL;
    }
    self->surface_id = 0;
    self->bytes_per_row = 0;
    G_OBJECT_CLASS(wpe_buffer_iosurface_parent_class)->dispose(object);
}

static GBytes *wpe_buffer_iosurface_import_to_pixels(WPEBuffer *buffer, GError **error)
{
    WPEBufferIOSurface *self = WPE_BUFFER_IOSURFACE(buffer);
    if (!self->surface) {
        g_set_error_literal(error, WPE_BUFFER_ERROR, WPE_BUFFER_ERROR_NOT_SUPPORTED,
                            "WPEBufferIOSurface has no backing IOSurface");
        return NULL;
    }

    int width = wpe_buffer_get_width(buffer);
    int height = wpe_buffer_get_height(buffer);
    if (width <= 0 || height <= 0) {
        g_set_error_literal(error, WPE_BUFFER_ERROR, WPE_BUFFER_ERROR_NOT_SUPPORTED,
                            "WPEBufferIOSurface has invalid dimensions");
        return NULL;
    }

    uint32_t seed = 0;
    if (IOSurfaceLock(self->surface, kIOSurfaceLockReadOnly, &seed) != 0) {
        g_set_error_literal(error, WPE_BUFFER_ERROR, WPE_BUFFER_ERROR_NOT_SUPPORTED,
                            "IOSurfaceLock failed");
        return NULL;
    }

    const uint8_t *base = (const uint8_t *)IOSurfaceGetBaseAddress(self->surface);
    size_t src_stride = IOSurfaceGetBytesPerRow(self->surface);
    size_t dst_stride = (size_t)width * 4U;
    size_t total_size = dst_stride * (size_t)height;
    uint8_t *copy = NULL;

    if (base && src_stride >= dst_stride) {
        copy = (uint8_t *)g_malloc(total_size);
        for (int y = 0; y < height; y++) {
            memcpy(copy + (size_t)y * dst_stride, base + (size_t)y * src_stride, dst_stride);
        }
    }

    IOSurfaceUnlock(self->surface, kIOSurfaceLockReadOnly, &seed);

    if (!copy) {
        g_set_error_literal(error, WPE_BUFFER_ERROR, WPE_BUFFER_ERROR_NOT_SUPPORTED,
                            "IOSurface base address unavailable");
        return NULL;
    }

    return g_bytes_new_take(copy, total_size);
}

static void wpe_buffer_iosurface_class_init(WPEBufferIOSurfaceClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->dispose = wpe_buffer_iosurface_dispose;

    WPEBufferClass *buffer_class = WPE_BUFFER_CLASS(klass);
    buffer_class->import_to_pixels = wpe_buffer_iosurface_import_to_pixels;
}

static void wpe_buffer_iosurface_init(WPEBufferIOSurface *self)
{
    self->surface = NULL;
    self->surface_id = 0;
    self->bytes_per_row = 0;
}

WPEBufferIOSurface *wpe_buffer_iosurface_new(WPEDisplay *display,
                                             int width,
                                             int height,
                                             GError **error)
{
    g_return_val_if_fail(WPE_IS_DISPLAY(display), NULL);
    if (width <= 0 || height <= 0) {
        g_set_error(error, WPE_BUFFER_ERROR, WPE_BUFFER_ERROR_NOT_SUPPORTED,
                    "Invalid IOSurface dimensions %dx%d", width, height);
        return NULL;
    }

    int32_t w = (int32_t)width;
    int32_t h = (int32_t)height;
    int32_t bpe = 4;
    int32_t bpr = ((w * bpe) + 63) & ~63;
    int32_t fmt = (int32_t)WPE_EDEN_PIXEL_FORMAT_BGRA;

    CFNumberRef cf_w = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &w);
    CFNumberRef cf_h = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &h);
    CFNumberRef cf_bpe = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpe);
    CFNumberRef cf_bpr = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpr);
    CFNumberRef cf_fmt = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &fmt);

    const void *keys[6] = {
        kIOSurfaceWidth,
        kIOSurfaceHeight,
        kIOSurfaceBytesPerElement,
        kIOSurfaceBytesPerRow,
        kIOSurfacePixelFormat,
        kIOSurfaceIsGlobal,
    };
    const void *vals[6] = {
        cf_w,
        cf_h,
        cf_bpe,
        cf_bpr,
        cf_fmt,
        kCFBooleanTrue,
    };

    CFDictionaryRef props = CFDictionaryCreate(
        kCFAllocatorDefault, keys, vals, 6, &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks);

    CFRelease(cf_w);
    CFRelease(cf_h);
    CFRelease(cf_bpe);
    CFRelease(cf_bpr);
    CFRelease(cf_fmt);

    IOSurfaceRef surface = props ? IOSurfaceCreate(props) : NULL;
    if (props)
        CFRelease(props);

    if (!surface) {
        g_set_error(error, WPE_BUFFER_ERROR, WPE_BUFFER_ERROR_NOT_SUPPORTED,
                    "IOSurfaceCreate(%dx%d) failed", width, height);
        return NULL;
    }

    WPEBufferIOSurface *self = WPE_BUFFER_IOSURFACE(g_object_new(
        WPE_TYPE_BUFFER_IOSURFACE, "display", display, "width", width, "height", height, NULL));
    self->surface = surface;
    self->surface_id = IOSurfaceGetID(surface);
    self->bytes_per_row = IOSurfaceGetBytesPerRow(surface);
    return self;
}

WPEBufferIOSurface *wpe_buffer_iosurface_new_for_id(WPEDisplay *display,
                                                    IOSurfaceID surface_id,
                                                    GError **error)
{
    (void)display;
    g_set_error(error, WPE_BUFFER_ERROR, WPE_BUFFER_ERROR_NOT_SUPPORTED,
                "Legacy IOSurfaceLookup(%u) disabled; use wpe_buffer_iosurface_new_for_mach_port",
                (unsigned)surface_id);
    return NULL;
}

WPEBufferIOSurface *wpe_buffer_iosurface_new_for_mach_port(WPEDisplay *display,
                                                           mach_port_t port,
                                                           GError **error)
{
    g_return_val_if_fail(WPE_IS_DISPLAY(display), NULL);
    IOSurfaceRef surface = (port != MACH_PORT_NULL) ? IOSurfaceLookupFromMachPort(port) : NULL;
    if (!surface) {
        g_set_error(error, WPE_BUFFER_ERROR, WPE_BUFFER_ERROR_NOT_SUPPORTED,
                    "IOSurfaceLookupFromMachPort(0x%x) failed", (unsigned)port);
        return NULL;
    }

    int width = (int)IOSurfaceGetWidth(surface);
    int height = (int)IOSurfaceGetHeight(surface);
    WPEBufferIOSurface *self = WPE_BUFFER_IOSURFACE(g_object_new(
        WPE_TYPE_BUFFER_IOSURFACE, "display", display, "width", width, "height", height, NULL));
    self->surface = surface;
    self->surface_id = IOSurfaceGetID(surface);
    self->bytes_per_row = IOSurfaceGetBytesPerRow(surface);
    return self;
}

IOSurfaceRef wpe_buffer_iosurface_get_iosurface(WPEBufferIOSurface *buffer)
{
    g_return_val_if_fail(WPE_IS_BUFFER_IOSURFACE(buffer), NULL);
    return buffer->surface;
}

IOSurfaceID wpe_buffer_iosurface_get_iosurface_id(WPEBufferIOSurface *buffer)
{
    g_return_val_if_fail(WPE_IS_BUFFER_IOSURFACE(buffer), 0);
    return buffer->surface_id;
}

size_t wpe_buffer_iosurface_get_bytes_per_row(WPEBufferIOSurface *buffer)
{
    g_return_val_if_fail(WPE_IS_BUFFER_IOSURFACE(buffer), 0);
    return buffer->bytes_per_row;
}

gboolean wpe_buffer_iosurface_upload_pixels(WPEBufferIOSurface *buffer,
                                            const uint8_t *src,
                                            size_t src_stride,
                                            GError **error)
{
    g_return_val_if_fail(WPE_IS_BUFFER_IOSURFACE(buffer), FALSE);
    g_return_val_if_fail(src != NULL, FALSE);

    if (!buffer->surface) {
        g_set_error_literal(error, WPE_BUFFER_ERROR, WPE_BUFFER_ERROR_NOT_SUPPORTED,
                            "WPEBufferIOSurface has no backing IOSurface");
        return FALSE;
    }

    int width = wpe_buffer_get_width(WPE_BUFFER(buffer));
    int height = wpe_buffer_get_height(WPE_BUFFER(buffer));
    size_t row_bytes = (size_t)width * 4U;

    uint32_t seed = 0;
    if (IOSurfaceLock(buffer->surface, 0, &seed) != 0) {
        g_set_error_literal(error, WPE_BUFFER_ERROR, WPE_BUFFER_ERROR_NOT_SUPPORTED,
                            "IOSurfaceLock(write) failed");
        return FALSE;
    }

    uint8_t *dst = (uint8_t *)IOSurfaceGetBaseAddress(buffer->surface);
    size_t dst_stride = IOSurfaceGetBytesPerRow(buffer->surface);
    gboolean ok = FALSE;
    if (dst && dst_stride >= row_bytes && src_stride >= row_bytes) {
        for (int y = 0; y < height; y++) {
            memcpy(dst + (size_t)y * dst_stride, src + (size_t)y * src_stride, row_bytes);
        }
        ok = TRUE;
    }

    IOSurfaceUnlock(buffer->surface, 0, &seed);

    if (!ok) {
        g_set_error_literal(error, WPE_BUFFER_ERROR, WPE_BUFFER_ERROR_NOT_SUPPORTED,
                            "IOSurface upload stride or base address mismatch");
        return FALSE;
    }

    return TRUE;
}
