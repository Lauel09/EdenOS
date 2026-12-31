/* SPDX-License-Identifier: MPL-2.0 */
/*
 * WPEBufferIOSurface — WPEBuffer backed by a 2x Retina BGRA8 IOSurface.
 */

#ifndef WPE_BUFFER_IOSURFACE_H
#define WPE_BUFFER_IOSURFACE_H

#include <IOSurface/IOSurfaceRef.h>
#include <glib-object.h>
#include <mach/mach.h>
#include <stddef.h>
#include <stdint.h>
#include <wpe/wpe-platform.h>

G_BEGIN_DECLS

#define WPE_TYPE_BUFFER_IOSURFACE (wpe_buffer_iosurface_get_type())
G_DECLARE_FINAL_TYPE(WPEBufferIOSurface, wpe_buffer_iosurface, WPE, BUFFER_IOSURFACE, WPEBuffer)

WPEBufferIOSurface *wpe_buffer_iosurface_new(WPEDisplay *display,
                                             int width,
                                             int height,
                                             GError **error);

WPEBufferIOSurface *wpe_buffer_iosurface_new_for_id(WPEDisplay *display,
                                                    IOSurfaceID surface_id,
                                                    GError **error);

WPEBufferIOSurface *wpe_buffer_iosurface_new_for_mach_port(WPEDisplay *display,
                                                           mach_port_t port,
                                                           GError **error);

IOSurfaceRef wpe_buffer_iosurface_get_iosurface(WPEBufferIOSurface *buffer);

IOSurfaceID wpe_buffer_iosurface_get_iosurface_id(WPEBufferIOSurface *buffer);

size_t wpe_buffer_iosurface_get_bytes_per_row(WPEBufferIOSurface *buffer);

gboolean wpe_buffer_iosurface_upload_pixels(WPEBufferIOSurface *buffer,
                                            const uint8_t *src,
                                            size_t src_stride,
                                            GError **error);

G_END_DECLS

#endif /* WPE_BUFFER_IOSURFACE_H */
