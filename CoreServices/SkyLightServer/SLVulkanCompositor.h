/* SPDX-License-Identifier: MPL-2.0
 * SLVulkanCompositor.h -- Lightweight direct Vulkan 1.3 GPU compositor backend
 * for SkyLightServer over /usr/lib/libvulkan.1.dylib (Venus / Lavapipe / SwiftShader)
 * and shared zero-copy IOSurface <-> Vulkan external-memory bridge.
 */
#ifndef _SL_VULKAN_COMPOSITOR_H_
#define _SL_VULKAN_COMPOSITOR_H_

#include <stdint.h>
#include <stddef.h>
#include <IOKit/IOKitLib.h>
#include "CARenderServerCore.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sl_vk_comp_stats {
    uint64_t vk_frames;
    uint64_t blur_passes;
    uint64_t scanout_blob_presents;
    uint64_t surface_imports;
    uint64_t surface_evictions;
    uint32_t cached_surfaces;
    size_t   blur_buffer_bytes;
    uint64_t dirty_pixels_copied;
    uint64_t readback_rects_count;
    uint64_t vk_wait_idle_count;
} sl_vk_comp_stats_t;

/* Probe EDEN_COMP_BACKEND / Vulkan ICD availability and initialize the Vulkan
 * compositor if selected. Returns 1 if Vulkan backend is active, 0 if falling
 * back to CPU dirty-rect compositor. */
int sl_vk_comp_init(uint32_t width, uint32_t height, io_connect_t gpu_conn);

/* Resize compositor render targets (and drop blur targets until next Blur-ON use). */
int sl_vk_comp_resize(uint32_t width, uint32_t height);

/* Upload pre-baked twilight wallpaper into resident VkImage (zero per-frame memcpy). */
int sl_vk_comp_upload_wallpaper(const uint32_t *bgra, uint32_t width, uint32_t height);

/* Callback invoked by SLVulkanCompositor to rasterize a window's titlebar into
 * a cached premultiplied BGRA8888 texture (width = win->w, height = CA_TITLEBAR_HEIGHT). */
typedef void (*sl_vk_titlebar_render_fn)(uint8_t *dst_bgra,
                                         uint32_t dst_stride,
                                         const ca_window_snapshot_t *win,
                                         int dark_mode,
                                         const ca_desktop_snapshot_t *desk,
                                         float backing_scale);

/* Register the titlebar rasterizer so titled windows are composited in exact
 * back-to-front Z-order inside the Vulkan frame pass. */
void sl_vk_comp_set_titlebar_renderer(sl_vk_titlebar_render_fn fn);

/* Evict a closed/dead IOSurfaceID immediately from the GPU texture cache. */
void sl_vk_comp_evict_surface(uint32_t iosurface_id);

/* Execute Passes 0..4 for the given dirty rects and window list, writing the
 * composited dirty rect(s) into dst_base (BGRA8888, dst_stride) and/or
 * presenting directly via SET_SCANOUT_BLOB when available.
 * Returns 1 on success, 0 to fall back to CPU for this frame. */
int sl_vk_comp_composite_frame(uint8_t *dst_base,
                               uint32_t dst_stride,
                               const ca_dirty_rect_t *clips,
                               int nclips,
                               const ca_window_snapshot_t *wins,
                               size_t nwins,
                               const ca_desktop_snapshot_t *desk,
                               float backing_scale,
                               int *out_presented_via_blob);

int         sl_vk_comp_is_active(void);
const char *sl_vk_comp_backend_name(void);
const char *sl_vk_comp_scanout_mode_name(void);
size_t      sl_vk_comp_blur_buffer_bytes(void);
void        sl_vk_comp_drop_blur_targets(void);
void        sl_vk_comp_get_stats(sl_vk_comp_stats_t *out);
void        sl_vk_comp_destroy(void);

#ifdef __cplusplus
}
#endif

#endif /* _SL_VULKAN_COMPOSITOR_H_ */
