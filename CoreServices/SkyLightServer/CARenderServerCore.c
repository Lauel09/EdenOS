/* SPDX-License-Identifier: MPL-2.0
 * CARenderServerCore.c -- Minimal CARenderServer layer-tree compositor,
 * IOSurface backing store (W8), and SkyLight /dev/fb display presentation
 * (GOP / virtio-gpu) for CANON Phase 4D.
 *
 * All display geometry and pixel format parameters are discovered at runtime
 * from /dev/fb (FBIOGTYPE / FBIO_GETLINEWIDTH). Zero hardcoded QEMU sizes.
 */
#include "CARenderServerCore.h"
#include "CARenderProto.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <math.h>
#include <pthread.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/fbio.h>

#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurfaceRef.h>

#define CA_MAX_CONTEXTS 64

struct ca_context {
    int used;
    uint32_t context_id;
    uint32_t client_pid;
    uint32_t display_id;
    float level;
    ca_layer_node_t *nodes;
    uint32_t node_count;
    uint32_t commit_seq;
};

struct ca_display_state {
    int probed;
    int available;
    int fbfd;
    uint32_t width;
    uint32_t height;
    uint32_t depth;      /* bits per pixel */
    uint32_t stride;     /* bytes per row */
    size_t fb_bytes;
    size_t map_bytes;
    uint8_t *fb_map;
    IOSurfaceRef comp_surface;
    uint32_t comp_surface_id;
    uint32_t present_seq;
    uint32_t last_frame_crc;
};

static pthread_mutex_t g_ca_lock = PTHREAD_MUTEX_INITIALIZER;
static struct ca_context g_contexts[CA_MAX_CONTEXTS];
static uint32_t g_next_ctx_id = 1;
static struct ca_display_state g_disp = { .fbfd = -1 };
static int g_unavail_logged = 0;

/* FNV-1a 32-bit hash over sampled/full presented framebuffer for verification */
static uint32_t fb_checksum(const uint8_t *buf, uint32_t w, uint32_t h,
                            uint32_t bpp, uint32_t stride)
{
    uint32_t hash = 2166136261u;
    uint32_t row_bytes = w * (bpp / 8);
    /* Hash first 64x64 region (or full frame if smaller) for fast deterministic
     * verification regardless of display resolution. */
    uint32_t sh = h < 64 ? h : 64;
    uint32_t sb = row_bytes < 256 ? row_bytes : 256;
    for (uint32_t y = 0; y < sh; y++) {
        const uint8_t *row = buf + (size_t)y * stride;
        for (uint32_t x = 0; x < sb; x++) {
            hash ^= row[x];
            hash *= 16777619u;
        }
    }
    return hash;
}

static IOSurfaceRef create_compositor_surface(uint32_t w, uint32_t h,
                                              uint32_t depth, uint32_t stride)
{
    uint32_t bpe = depth / 8;
    if (bpe == 0)
        bpe = 4;
    /* 'BGRA' = 0x42475241 for 32bpp; 'RGB5' = 0x52474235 for 16bpp */
    int32_t pfmt = (depth == 16) ? 0x52474235 : 0x42475241;
    int32_t iw = (int32_t)w;
    int32_t ih = (int32_t)h;
    int32_t ibpe = (int32_t)bpe;
    int32_t ibpr = (int32_t)stride;

    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 6,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (dict == NULL)
        return NULL;

    CFNumberRef nw = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &iw);
    CFNumberRef nh = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ih);
    CFNumberRef nbpe = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ibpe);
    CFNumberRef nbpr = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ibpr);
    CFNumberRef npfmt = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pfmt);

    CFDictionarySetValue(dict, kIOSurfaceWidth, nw);
    CFDictionarySetValue(dict, kIOSurfaceHeight, nh);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerElement, nbpe);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerRow, nbpr);
    CFDictionarySetValue(dict, kIOSurfacePixelFormat, npfmt);
    CFDictionarySetValue(dict, kIOSurfaceIsGlobal, kCFBooleanTrue);

    IOSurfaceRef surf = IOSurfaceCreate(dict);

    CFRelease(nw);
    CFRelease(nh);
    CFRelease(nbpe);
    CFRelease(nbpr);
    CFRelease(npfmt);
    CFRelease(dict);
    return surf;
}

static void ca_display_probe_locked(void)
{
    if (g_disp.probed)
        return;
    g_disp.probed = 1;
    g_disp.available = 0;
    g_disp.fbfd = -1;

    int fd = open("/dev/fb", O_RDWR);
    if (fd < 0) {
        if (!g_unavail_logged) {
            fprintf(stderr, "NEON-CA /dev/fb unavailable (errno=%d); "
                    "compositor running offscreen only\n", errno);
            fflush(stderr);
            g_unavail_logged = 1;
        }
        return;
    }

    struct fbtype fb;
    int stride = 0;
    memset(&fb, 0, sizeof(fb));
    if (ioctl(fd, FBIOGTYPE, &fb) < 0 ||
        ioctl(fd, FBIO_GETLINEWIDTH, &stride) < 0) {
        fprintf(stderr, "NEON-CA /dev/fb ioctl failed (errno=%d)\n", errno);
        fflush(stderr);
        close(fd);
        return;
    }

    if (fb.fb_width <= 0 || fb.fb_height <= 0 ||
        (fb.fb_depth != 32 && fb.fb_depth != 16) ||
        stride < fb.fb_width * (fb.fb_depth / 8)) {
        fprintf(stderr, "NEON-CA /dev/fb unsupported geometry %dx%d@%d stride=%d\n",
                fb.fb_width, fb.fb_height, fb.fb_depth, stride);
        fflush(stderr);
        close(fd);
        return;
    }

    size_t fb_bytes = (size_t)stride * (size_t)fb.fb_height;
    size_t pagesz = (size_t)getpagesize();
    size_t map_bytes = (fb_bytes + pagesz - 1) & ~(pagesz - 1);
    void *map = mmap(NULL, map_bytes, PROT_READ | PROT_WRITE,
                     MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) {
        fprintf(stderr, "NEON-CA /dev/fb mmap failed (errno=%d, size=%zu)\n",
                errno, map_bytes);
        fflush(stderr);
        close(fd);
        return;
    }

    g_disp.fbfd = fd;
    g_disp.width = (uint32_t)fb.fb_width;
    g_disp.height = (uint32_t)fb.fb_height;
    g_disp.depth = (uint32_t)fb.fb_depth;
    g_disp.stride = (uint32_t)stride;
    g_disp.fb_bytes = fb_bytes;
    g_disp.map_bytes = map_bytes;
    g_disp.fb_map = (uint8_t *)map;
    g_disp.available = 1;

    g_disp.comp_surface = create_compositor_surface(
        g_disp.width, g_disp.height, g_disp.depth, g_disp.stride);
    if (g_disp.comp_surface != NULL) {
        g_disp.comp_surface_id = IOSurfaceGetID(g_disp.comp_surface);
    } else {
        fprintf(stderr, "NEON-CA compositor IOSurfaceCreate failed (%ux%u)\n",
                g_disp.width, g_disp.height);
    }

    fprintf(stderr, "NEON-CA display ready fb=%ux%u@%ubpp stride=%u comp_surf=%u\n",
            g_disp.width, g_disp.height, g_disp.depth, g_disp.stride,
            g_disp.comp_surface_id);
    fflush(stderr);
}

void ca_render_server_init(void)
{
    pthread_mutex_lock(&g_ca_lock);
    ca_display_probe_locked();
    pthread_mutex_unlock(&g_ca_lock);
}

/* ---- Software BGRA SrcOver compositor ---- */

struct ca_clip {
    int x0, y0, x1, y1;
};

static inline uint8_t clamp_u8(float v)
{
    if (v <= 0.0f) return 0;
    if (v >= 1.0f) return 255;
    return (uint8_t)(v * 255.0f + 0.5f);
}

static inline uint32_t blend_src_over_bgra(uint32_t dst,
                                           uint8_t sr, uint8_t sg,
                                           uint8_t sb, uint8_t sa)
{
    if (sa == 255) {
        return (255u << 24) | ((uint32_t)sr << 16) | ((uint32_t)sg << 8) | (uint32_t)sb;
    }
    if (sa == 0)
        return dst;
    uint32_t inv = 255u - (uint32_t)sa;
    uint32_t db = dst & 0xffu;
    uint32_t dg = (dst >> 8) & 0xffu;
    uint32_t dr = (dst >> 16) & 0xffu;
    uint32_t da = (dst >> 24) & 0xffu;

    uint32_t ob = (uint32_t)sb + (db * inv + 127u) / 255u;
    uint32_t og = (uint32_t)sg + (dg * inv + 127u) / 255u;
    uint32_t or_ = (uint32_t)sr + (dr * inv + 127u) / 255u;
    uint32_t oa = (uint32_t)sa + (da * inv + 127u) / 255u;
    if (ob > 255u) ob = 255u;
    if (og > 255u) og = 255u;
    if (or_ > 255u) or_ = 255u;
    if (oa > 255u) oa = 255u;
    return (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

static void fill_rect_bgra(uint8_t *dst_base, uint32_t dst_stride,
                           struct ca_clip clip,
                           float r, float g, float b, float a)
{
    if (clip.x0 >= clip.x1 || clip.y0 >= clip.y1 || a <= 0.0f)
        return;
    /* Premultiply straight RGBA color */
    uint8_t sa = clamp_u8(a);
    uint8_t sr = clamp_u8(r * a);
    uint8_t sg = clamp_u8(g * a);
    uint8_t sb = clamp_u8(b * a);

    if (sa == 255) {
        uint32_t solid = (255u << 24) | ((uint32_t)sr << 16) |
                         ((uint32_t)sg << 8) | (uint32_t)sb;
        for (int y = clip.y0; y < clip.y1; y++) {
            uint32_t *row = (uint32_t *)(dst_base + (size_t)y * dst_stride);
            for (int x = clip.x0; x < clip.x1; x++)
                row[x] = solid;
        }
    } else {
        for (int y = clip.y0; y < clip.y1; y++) {
            uint32_t *row = (uint32_t *)(dst_base + (size_t)y * dst_stride);
            for (int x = clip.x0; x < clip.x1; x++)
                row[x] = blend_src_over_bgra(row[x], sr, sg, sb, sa);
        }
    }
}

static void blit_iosurface_ref_bgra(uint8_t *dst_base, uint32_t dst_stride,
                                    struct ca_clip clip,
                                    int rx0, int ry0, int rw, int rh,
                                    IOSurfaceRef src, float opacity)
{
    if (src == NULL || clip.x0 >= clip.x1 || clip.y0 >= clip.y1 ||
        rw <= 0 || rh <= 0 || opacity <= 0.0f)
        return;
    if (IOSurfaceLock(src, kIOSurfaceLockReadOnly, NULL) != KERN_SUCCESS)
        return;
    const uint8_t *src_base = (const uint8_t *)IOSurfaceGetBaseAddress(src);
    size_t sw = IOSurfaceGetWidth(src);
    size_t sh = IOSurfaceGetHeight(src);
    size_t sbpr = IOSurfaceGetBytesPerRow(src);
    uint32_t op_u8 = clamp_u8(opacity);

    if (src_base != NULL && sw > 0 && sh > 0 && sbpr >= sw * 4) {
        for (int y = clip.y0; y < clip.y1; y++) {
            size_t sy = (size_t)(((int64_t)(y - ry0) * (int64_t)sh) / rh);
            if (sy >= sh) sy = sh - 1;
            const uint32_t *srow = (const uint32_t *)(src_base + sy * sbpr);
            uint32_t *drow = (uint32_t *)(dst_base + (size_t)y * dst_stride);
            for (int x = clip.x0; x < clip.x1; x++) {
                size_t sx = (size_t)(((int64_t)(x - rx0) * (int64_t)sw) / rw);
                if (sx >= sw) sx = sw - 1;
                uint32_t sp = srow[sx];
                uint8_t sb = (uint8_t)(sp & 0xffu);
                uint8_t sg = (uint8_t)((sp >> 8) & 0xffu);
                uint8_t sr = (uint8_t)((sp >> 16) & 0xffu);
                uint8_t sa = (uint8_t)((sp >> 24) & 0xffu);
                if (op_u8 < 255) {
                    sb = (uint8_t)((sb * op_u8 + 127u) / 255u);
                    sg = (uint8_t)((sg * op_u8 + 127u) / 255u);
                    sr = (uint8_t)((sr * op_u8 + 127u) / 255u);
                    sa = (uint8_t)((sa * op_u8 + 127u) / 255u);
                }
                drow[x] = blend_src_over_bgra(drow[x], sr, sg, sb, sa);
            }
        }
    }
    IOSurfaceUnlock(src, kIOSurfaceLockReadOnly, NULL);
}

static void blit_iosurface_bgra(uint8_t *dst_base, uint32_t dst_stride,
                                struct ca_clip clip,
                                int rx0, int ry0, int rw, int rh,
                                uint32_t iosurface_id, float opacity)
{
    if (clip.x0 >= clip.x1 || clip.y0 >= clip.y1 || rw <= 0 || rh <= 0)
        return;
    IOSurfaceRef src = IOSurfaceLookup((IOSurfaceID)iosurface_id);
    if (src == NULL) {
        fprintf(stderr, "NEON-CA IOSurfaceLookup(%u) returned NULL\n",
                iosurface_id);
        return;
    }
    blit_iosurface_ref_bgra(dst_base, dst_stride, clip,
                            rx0, ry0, rw, rh, src, opacity);
    CFRelease(src);
}

static struct ca_clip clip_intersect(struct ca_clip a, struct ca_clip b)
{
    struct ca_clip r;
    r.x0 = a.x0 > b.x0 ? a.x0 : b.x0;
    r.y0 = a.y0 > b.y0 ? a.y0 : b.y0;
    r.x1 = a.x1 < b.x1 ? a.x1 : b.x1;
    r.y1 = a.y1 < b.y1 ? a.y1 : b.y1;
    return r;
}

static uint32_t composite_node_rec(const ca_layer_node_t *nodes, uint32_t count,
                                   uint32_t idx, float origin_x, float origin_y,
                                   float parent_opacity, struct ca_clip clip,
                                   uint8_t *dst_base, uint32_t dst_stride)
{
    if (idx >= count)
        return 0;
    const ca_layer_node_t *n = &nodes[idx];
    if (n->flags & CA_NODE_HIDDEN)
        return 0;
    float eff_op = parent_opacity * n->opacity;
    if (eff_op <= 0.0f)
        return 0;

    float abs_x = origin_x + n->x;
    float abs_y = origin_y + n->y;
    int rx0 = (int)floorf(abs_x + 0.5f);
    int ry0 = (int)floorf(abs_y + 0.5f);
    int rx1 = (int)floorf(abs_x + n->w + 0.5f);
    int ry1 = (int)floorf(abs_y + n->h + 0.5f);

    struct ca_clip layer_rect = { rx0, ry0, rx1, ry1 };
    struct ca_clip draw_clip = clip_intersect(clip, layer_rect);

    if (n->flags & CA_NODE_HAS_BGCOLOR) {
        fill_rect_bgra(dst_base, dst_stride, draw_clip,
                       n->bg_r, n->bg_g, n->bg_b, n->bg_a * eff_op);
    }
    if ((n->flags & CA_NODE_HAS_IOSURFACE) && n->iosurface_id != 0) {
        blit_iosurface_bgra(dst_base, dst_stride, draw_clip,
                            rx0, ry0, rx1 - rx0, ry1 - ry0,
                            n->iosurface_id, eff_op);
    }

    struct ca_clip child_clip = (n->flags & CA_NODE_MASKS_TO_BOUNDS)
                                ? draw_clip : clip;

    /* Collect direct children and stable-sort by z_position */
    uint32_t children[CA_MAX_TREE_NODES];
    uint32_t nchild = 0;
    for (uint32_t i = 0; i < count && nchild < CA_MAX_TREE_NODES; i++) {
        if (nodes[i].parent_index == (int32_t)idx)
            children[nchild++] = i;
    }
    for (uint32_t i = 1; i < nchild; i++) {
        uint32_t key = children[i];
        float kz = nodes[key].z_position;
        int32_t j = (int32_t)i - 1;
        while (j >= 0 && nodes[children[j]].z_position > kz) {
            children[j + 1] = children[j];
            j--;
        }
        children[j + 1] = key;
    }

    uint32_t rendered = 1;
    for (uint32_t i = 0; i < nchild; i++) {
        rendered += composite_node_rec(nodes, count, children[i],
                                       abs_x, abs_y, eff_op, child_clip,
                                       dst_base, dst_stride);
    }
    return rendered;
}

static uint32_t composite_context_into_buffer(const struct ca_context *ctx,
                                              uint8_t *dst_base, uint32_t dst_w,
                                              uint32_t dst_h, uint32_t dst_stride,
                                              int32_t off_x, int32_t off_y)
{
    if (ctx == NULL || ctx->nodes == NULL || ctx->node_count == 0)
        return 0;
    struct ca_clip full = { 0, 0, (int)dst_w, (int)dst_h };
    uint32_t total = 0;
    for (uint32_t i = 0; i < ctx->node_count; i++) {
        if (ctx->nodes[i].parent_index < 0) {
            total += composite_node_rec(ctx->nodes, ctx->node_count, i,
                                        (float)off_x, (float)off_y, 1.0f,
                                        full, dst_base, dst_stride);
        }
    }
    return total;
}

static int present_iosurface_to_fb_locked(IOSurfaceRef surf, uint32_t *out_crc)
{
    ca_display_probe_locked();
    if (!g_disp.available || g_disp.fb_map == NULL || surf == NULL)
        return 0;

    if (IOSurfaceLock(surf, kIOSurfaceLockReadOnly, NULL) != KERN_SUCCESS)
        return 0;

    const uint8_t *src = (const uint8_t *)IOSurfaceGetBaseAddress(surf);
    size_t sw = IOSurfaceGetWidth(surf);
    size_t sh = IOSurfaceGetHeight(surf);
    size_t sbpr = IOSurfaceGetBytesPerRow(surf);
    size_t sbpe = IOSurfaceGetBytesPerElement(surf);

    if (src == NULL || sw == 0 || sh == 0) {
        IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
        return 0;
    }

    uint32_t copy_w = (uint32_t)(sw < g_disp.width ? sw : g_disp.width);
    uint32_t copy_h = (uint32_t)(sh < g_disp.height ? sh : g_disp.height);

    if (g_disp.depth == 32 && sbpe == 4) {
        if (copy_w == g_disp.width && sbpr == g_disp.stride) {
            memcpy(g_disp.fb_map, src, (size_t)copy_h * g_disp.stride);
        } else {
            size_t row_bytes = (size_t)copy_w * 4;
            for (uint32_t y = 0; y < copy_h; y++) {
                memcpy(g_disp.fb_map + (size_t)y * g_disp.stride,
                       src + (size_t)y * sbpr, row_bytes);
            }
        }
    } else if (g_disp.depth == 16 && sbpe == 4) {
        /* Convert 32-bit BGRA to 16-bit RGB565 for 16bpp GOP/virtio-gpu */
        for (uint32_t y = 0; y < copy_h; y++) {
            const uint32_t *srow = (const uint32_t *)(src + (size_t)y * sbpr);
            uint16_t *drow = (uint16_t *)(g_disp.fb_map + (size_t)y * g_disp.stride);
            for (uint32_t x = 0; x < copy_w; x++) {
                uint32_t p = srow[x];
                uint16_t b = (uint16_t)((p & 0xffu) >> 3);
                uint16_t g = (uint16_t)(((p >> 8) & 0xffu) >> 2);
                uint16_t r = (uint16_t)(((p >> 16) & 0xffu) >> 3);
                drow[x] = (uint16_t)((r << 11) | (g << 5) | b);
            }
        }
    } else {
        fprintf(stderr, "NEON-CA [EDEN-UNIMPL] present format bpp=%u sbpe=%zu\n",
                g_disp.depth, sbpe);
        IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
        return 0;
    }

    uint32_t crc = fb_checksum(g_disp.fb_map, g_disp.width, g_disp.height,
                               g_disp.depth, g_disp.stride);
    g_disp.present_seq++;
    g_disp.last_frame_crc = crc;
    if (out_crc != NULL)
        *out_crc = crc;

    IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
    fprintf(stderr, "NEON-CA present seq=%u surface=%u fb=%ux%u@%ubpp stride=%u crc=%08x\n",
            g_disp.present_seq, (uint32_t)IOSurfaceGetID(surf),
            g_disp.width, g_disp.height, g_disp.depth, g_disp.stride, crc);
    fflush(stderr);
    return 1;
}

static struct ca_context *find_ctx_locked(uint32_t ctx_id)
{
    for (int i = 0; i < CA_MAX_CONTEXTS; i++)
        if (g_contexts[i].used && g_contexts[i].context_id == ctx_id)
            return &g_contexts[i];
    return NULL;
}

static void send_reply(mach_msg_header_t *rep, mach_port_t reply_port,
                       int32_t req_id, mach_msg_size_t size)
{
    rep->msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
    rep->msgh_size = size;
    rep->msgh_remote_port = reply_port;
    rep->msgh_local_port = MACH_PORT_NULL;
    rep->msgh_reserved = 0;
    rep->msgh_id = req_id + 100;
    kern_return_t kr = mach_msg(rep, MACH_SEND_MSG, size, 0,
                                MACH_PORT_NULL, MACH_PORT_NULL, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS)
        fprintf(stderr, "NEON-CA reply id=%d kr=%d\n", rep->msgh_id, (int)kr);
}

static void handle_create_context(mach_msg_header_t *h)
{
    ca_msg_create_req_t *req = (ca_msg_create_req_t *)h;
    ca_msg_create_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    pthread_mutex_lock(&g_ca_lock);
    ca_display_probe_locked();
    struct ca_context *slot = NULL;
    for (int i = 0; i < CA_MAX_CONTEXTS; i++) {
        if (!g_contexts[i].used) {
            slot = &g_contexts[i];
            break;
        }
    }
    if (slot != NULL) {
        memset(slot, 0, sizeof(*slot));
        slot->used = 1;
        slot->context_id = g_next_ctx_id++;
        slot->client_pid = req->client_pid;
        slot->display_id = req->display_id;
        slot->level = req->level;
        rep.status = 0;
        rep.context_id = slot->context_id;
    } else {
        rep.status = -1;
    }
    pthread_mutex_unlock(&g_ca_lock);

    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_CREATE_CONTEXT,
               sizeof(rep));
}

static void handle_destroy_context(mach_msg_header_t *h)
{
    ca_msg_destroy_req_t *req = (ca_msg_destroy_req_t *)h;
    ca_msg_destroy_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    pthread_mutex_lock(&g_ca_lock);
    struct ca_context *ctx = find_ctx_locked(req->context_id);
    if (ctx != NULL) {
        free(ctx->nodes);
        ctx->nodes = NULL;
        ctx->node_count = 0;
        ctx->used = 0;
        rep.status = 0;
    } else {
        rep.status = -1;
    }
    pthread_mutex_unlock(&g_ca_lock);

    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_DESTROY_CONTEXT,
               sizeof(rep));
}

static void handle_commit_tree(mach_msg_header_t *h)
{
    ca_msg_commit_req_t *req = (ca_msg_commit_req_t *)h;
    ca_msg_commit_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    if (!(h->msgh_bits & MACH_MSGH_BITS_COMPLEX) ||
        req->body.msgh_descriptor_count < 1 ||
        req->node_count > CA_MAX_TREE_NODES) {
        rep.status = -2;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_COMMIT_TREE,
                   sizeof(rep));
        return;
    }

    size_t expected_bytes = (size_t)req->node_count * sizeof(ca_layer_node_t);
    if (req->node_count > 0 &&
        (req->nodes_ool.address == NULL || req->nodes_ool.size < expected_bytes)) {
        rep.status = -3;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_COMMIT_TREE,
                   sizeof(rep));
        return;
    }

    pthread_mutex_lock(&g_ca_lock);
    ca_display_probe_locked();
    struct ca_context *ctx = find_ctx_locked(req->context_id);
    if (ctx == NULL) {
        pthread_mutex_unlock(&g_ca_lock);
        rep.status = -1;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_COMMIT_TREE,
                   sizeof(rep));
        return;
    }

    free(ctx->nodes);
    ctx->nodes = NULL;
    ctx->node_count = 0;
    if (req->node_count > 0) {
        ctx->nodes = malloc(expected_bytes);
        if (ctx->nodes != NULL) {
            memcpy(ctx->nodes, req->nodes_ool.address, expected_bytes);
            ctx->node_count = req->node_count;
        }
    }
    ctx->commit_seq++;

    /* Composite all visible SkyLight windows + active CA contexts and present */
    pthread_mutex_unlock(&g_ca_lock);
    uint32_t presented = 0;
    uint32_t seq_out = 0, crc_out = 0, dw_out = 0, dh_out = 0;
    if (req->present_now) {
        presented = (uint32_t)ca_render_server_composite_and_present(
            &seq_out, &crc_out, &dw_out, &dh_out);
    }
    pthread_mutex_lock(&g_ca_lock);

    rep.status = 0;
    rep.commit_seq = ctx->commit_seq;
    rep.compositor_surface_id = g_disp.comp_surface_id;
    rep.presented = presented;
    rep.disp_width = g_disp.width;
    rep.disp_height = g_disp.height;
    rep.disp_bpp = g_disp.depth;
    rep.disp_stride = g_disp.stride;
    pthread_mutex_unlock(&g_ca_lock);

    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_COMMIT_TREE,
               sizeof(rep));
}

static void handle_render_to_surf(mach_msg_header_t *h)
{
    ca_msg_render_req_t *req = (ca_msg_render_req_t *)h;
    ca_msg_render_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    IOSurfaceRef target = IOSurfaceLookup((IOSurfaceID)req->target_surface_id);
    if (target == NULL) {
        rep.status = -1;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_RENDER_TO_SURF,
                   sizeof(rep));
        return;
    }

    uint32_t seed = 0;
    if (IOSurfaceLock(target, 0, &seed) != KERN_SUCCESS) {
        CFRelease(target);
        rep.status = -2;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_RENDER_TO_SURF,
                   sizeof(rep));
        return;
    }

    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(target);
    uint32_t w = (uint32_t)IOSurfaceGetWidth(target);
    uint32_t h_px = (uint32_t)IOSurfaceGetHeight(target);
    uint32_t bpr = (uint32_t)IOSurfaceGetBytesPerRow(target);

    uint32_t rendered = 0;
    pthread_mutex_lock(&g_ca_lock);
    if (base != NULL && w > 0 && h_px > 0) {
        memset(base, 0, (size_t)bpr * h_px);
        if (req->context_id != 0) {
            struct ca_context *ctx = find_ctx_locked(req->context_id);
            if (ctx != NULL) {
                rendered = composite_context_into_buffer(
                    ctx, base, w, h_px, bpr, req->offset_x, req->offset_y);
                rep.status = 0;
            } else {
                rep.status = -3;
            }
        } else {
            for (int i = 0; i < CA_MAX_CONTEXTS; i++) {
                if (g_contexts[i].used && g_contexts[i].node_count > 0) {
                    rendered += composite_context_into_buffer(
                        &g_contexts[i], base, w, h_px, bpr,
                        req->offset_x, req->offset_y);
                }
            }
            rep.status = 0;
        }
    } else {
        rep.status = -4;
    }
    pthread_mutex_unlock(&g_ca_lock);

    IOSurfaceUnlock(target, 0, &seed);
    rep.rendered_nodes = rendered;
    rep.surface_seed = seed;
    CFRelease(target);

    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_RENDER_TO_SURF,
               sizeof(rep));
}

static void handle_present_surf(mach_msg_header_t *h)
{
    ca_msg_present_req_t *req = (ca_msg_present_req_t *)h;
    ca_msg_present_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    IOSurfaceRef surf = IOSurfaceLookup((IOSurfaceID)req->surface_id);
    if (surf == NULL) {
        rep.status = -1;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_PRESENT_SURF,
                   sizeof(rep));
        return;
    }

    pthread_mutex_lock(&g_ca_lock);
    uint32_t crc = 0;
    int ok = present_iosurface_to_fb_locked(surf, &crc);
    rep.status = ok ? 0 : -2;
    rep.present_seq = g_disp.present_seq;
    rep.disp_width = g_disp.width;
    rep.disp_height = g_disp.height;
    rep.disp_bpp = g_disp.depth;
    rep.disp_stride = g_disp.stride;
    rep.frame_crc = crc;
    pthread_mutex_unlock(&g_ca_lock);

    CFRelease(surf);
    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_PRESENT_SURF,
               sizeof(rep));
}

int ca_render_server_composite_and_present(uint32_t *out_present_seq,
                                           uint32_t *out_crc,
                                           uint32_t *out_disp_w,
                                           uint32_t *out_disp_h)
{
    ca_window_snapshot_t wins[64];
    size_t nwins = sls_collect_visible_windows(wins, 64);
    int presented = 0;
    uint32_t crc = 0;

    pthread_mutex_lock(&g_ca_lock);
    ca_display_probe_locked();
    if (g_disp.available && g_disp.comp_surface != NULL) {
        if (IOSurfaceLock(g_disp.comp_surface, 0, NULL) == KERN_SUCCESS) {
            uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(g_disp.comp_surface);
            size_t bpr = IOSurfaceGetBytesPerRow(g_disp.comp_surface);
            if (base != NULL) {
                if (g_disp.depth == 32) {
                    for (uint32_t y = 0; y < g_disp.height; y++) {
                        uint32_t *row = (uint32_t *)(base + (size_t)y * bpr);
                        for (uint32_t x = 0; x < g_disp.width; x++)
                            row[x] = 0xFF000000u;
                    }
                } else {
                    memset(base, 0, bpr * g_disp.height);
                }
                struct ca_clip full = { 0, 0, (int)g_disp.width, (int)g_disp.height };
                for (size_t i = 0; i < nwins; i++) {
                    struct ca_clip wr = {
                        wins[i].x, wins[i].y,
                        wins[i].x + wins[i].w, wins[i].y + wins[i].h
                    };
                    struct ca_clip clip = clip_intersect(full, wr);
                    blit_iosurface_ref_bgra(base, (uint32_t)bpr, clip,
                                            wins[i].x, wins[i].y,
                                            wins[i].w, wins[i].h,
                                            wins[i].surface, wins[i].alpha);
                }
                for (int i = 0; i < CA_MAX_CONTEXTS; i++) {
                    if (g_contexts[i].used && g_contexts[i].node_count > 0) {
                        composite_context_into_buffer(
                            &g_contexts[i], base, g_disp.width, g_disp.height,
                            (uint32_t)bpr, 0, 0);
                    }
                }
            }
            IOSurfaceUnlock(g_disp.comp_surface, 0, NULL);
            presented = present_iosurface_to_fb_locked(g_disp.comp_surface, &crc);
        }
    }
    if (out_present_seq != NULL)
        *out_present_seq = g_disp.present_seq;
    if (out_crc != NULL)
        *out_crc = g_disp.last_frame_crc;
    if (out_disp_w != NULL)
        *out_disp_w = g_disp.width;
    if (out_disp_h != NULL)
        *out_disp_h = g_disp.height;
    pthread_mutex_unlock(&g_ca_lock);

    for (size_t i = 0; i < nwins; i++) {
        if (wins[i].surface != NULL)
            CFRelease(wins[i].surface);
    }
    return presented;
}

static void handle_present_surf_port(mach_msg_header_t *h)
{
    ca_msg_present_port_req_t *req = (ca_msg_present_port_req_t *)h;
    ca_msg_present_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    if (!(h->msgh_bits & MACH_MSGH_BITS_COMPLEX) ||
        req->body.msgh_descriptor_count < 1 ||
        req->surface_port.name == MACH_PORT_NULL) {
        rep.status = -1;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_PRESENT_SURF_PORT,
                   sizeof(rep));
        return;
    }

    IOSurfaceRef surf = IOSurfaceLookupFromMachPort(req->surface_port.name);
    if (surf == NULL) {
        rep.status = -1;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_PRESENT_SURF_PORT,
                   sizeof(rep));
        return;
    }

    pthread_mutex_lock(&g_ca_lock);
    uint32_t crc = 0;
    int ok = present_iosurface_to_fb_locked(surf, &crc);
    rep.status = ok ? 0 : -2;
    rep.present_seq = g_disp.present_seq;
    rep.disp_width = g_disp.width;
    rep.disp_height = g_disp.height;
    rep.disp_bpp = g_disp.depth;
    rep.disp_stride = g_disp.stride;
    rep.frame_crc = crc;
    pthread_mutex_unlock(&g_ca_lock);

    CFRelease(surf);
    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_PRESENT_SURF_PORT,
               sizeof(rep));
}

static void handle_get_display_info(mach_msg_header_t *h)
{
    ca_msg_dispinfo_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    pthread_mutex_lock(&g_ca_lock);
    ca_display_probe_locked();
    rep.status = 0;
    rep.fb_available = (uint32_t)g_disp.available;
    rep.disp_width = g_disp.width;
    rep.disp_height = g_disp.height;
    rep.disp_bpp = g_disp.depth;
    rep.disp_stride = g_disp.stride;
    rep.compositor_surface_id = g_disp.comp_surface_id;
    rep.present_seq = g_disp.present_seq;
    rep.last_frame_crc = g_disp.last_frame_crc;
    pthread_mutex_unlock(&g_ca_lock);

    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_GET_DISPLAY_INFO,
               sizeof(rep));
}

int ca_render_server_dispatch(mach_msg_header_t *h)
{
    switch (h->msgh_id) {
    case CA_MSG_CREATE_CONTEXT:
        handle_create_context(h);
        return 1;
    case CA_MSG_DESTROY_CONTEXT:
        handle_destroy_context(h);
        return 1;
    case CA_MSG_COMMIT_TREE:
        handle_commit_tree(h);
        return 1;
    case CA_MSG_RENDER_TO_SURF:
        handle_render_to_surf(h);
        return 1;
    case CA_MSG_PRESENT_SURF:
        handle_present_surf(h);
        return 1;
    case CA_MSG_PRESENT_SURF_PORT:
        handle_present_surf_port(h);
        return 1;
    case CA_MSG_GET_DISPLAY_INFO:
        handle_get_display_info(h);
        return 1;
    default:
        return 0;
    }
}
