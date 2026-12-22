/* SPDX-License-Identifier: MPL-2.0 */
/*
 * WPEViewEden implementation.
 */

#include "WPEViewEden.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define WPE_EDEN_PIXEL_FORMAT_BGRA 0x42475241U /* 'BGRA' */

struct _WPEViewEden {
    WPEView parent;
    WPEBuffer *pending_buffer;
    WPEBuffer *committed_buffer;
    WPEBufferIOSurface *iosurface_buffer;
    GSource *frame_source;
    GSource *focus_source;
    gint64 last_frame_time;
    uint64_t frame_seq;
    int ipc_send_fd;
    int ipc_peer_fd;
};

G_DEFINE_FINAL_TYPE(WPEViewEden, wpe_view_eden, WPE_TYPE_VIEW)

static gboolean frame_source_dispatch(GSource *source, GSourceFunc callback, gpointer user_data)
{
    if (g_source_get_ready_time(source) == -1)
        return G_SOURCE_CONTINUE;
    g_source_set_ready_time(source, -1);
    return callback(user_data);
}

static GSourceFuncs frame_source_funcs = {
    NULL,
    NULL,
    frame_source_dispatch,
    NULL,
    NULL,
    NULL,
};

static gboolean focus_idle_cb(gpointer user_data)
{
    WPEViewEden *self = WPE_VIEW_EDEN(user_data);
    g_clear_pointer(&self->focus_source, g_source_unref);
    if (wpe_view_get_mapped(WPE_VIEW(self)))
        wpe_view_focus_in(WPE_VIEW(self));
    return G_SOURCE_REMOVE;
}

static void on_notify_toplevel(WPEView *view, GParamSpec *pspec, gpointer user_data)
{
    (void)pspec;
    (void)user_data;
    WPEViewEden *self = WPE_VIEW_EDEN(view);
    WPEToplevel *toplevel = wpe_view_get_toplevel(view);

    if (!toplevel) {
        if (self->focus_source) {
            g_source_destroy(self->focus_source);
            g_clear_pointer(&self->focus_source, g_source_unref);
        }
        wpe_view_focus_out(view);
        wpe_view_unmap(view);
        return;
    }

    int width = 0;
    int height = 0;
    wpe_toplevel_get_size(toplevel, &width, &height);
    if (width > 0 && height > 0)
        wpe_view_resized(view, width, height);

    wpe_view_map(view);

    if (!self->focus_source) {
        self->focus_source = g_idle_source_new();
        g_source_set_name(self->focus_source, "WPE Eden view focus");
        g_source_set_callback(self->focus_source, focus_idle_cb, self, NULL);
        g_source_attach(self->focus_source, g_main_context_get_thread_default());
    }
}

static gboolean frame_timer_cb(gpointer user_data)
{
    WPEViewEden *self = WPE_VIEW_EDEN(user_data);
    WPEView *view = WPE_VIEW(self);

    if (self->committed_buffer) {
        wpe_view_buffer_released(view, self->committed_buffer);
        g_clear_object(&self->committed_buffer);
    }

    self->committed_buffer = self->pending_buffer;
    self->pending_buffer = NULL;

    if (self->committed_buffer)
        wpe_view_buffer_rendered(view, self->committed_buffer);

    if (g_source_is_destroyed(self->frame_source))
        return G_SOURCE_REMOVE;
    return G_SOURCE_CONTINUE;
}

static void wpe_view_eden_constructed(GObject *object)
{
    G_OBJECT_CLASS(wpe_view_eden_parent_class)->constructed(object);

    WPEViewEden *self = WPE_VIEW_EDEN(object);
    g_signal_connect(self, "notify::toplevel", G_CALLBACK(on_notify_toplevel), NULL);

    self->frame_source = g_source_new(&frame_source_funcs, sizeof(GSource));
    g_source_set_name(self->frame_source, "WPE Eden frame timer");
    g_source_set_callback(self->frame_source, frame_timer_cb, self, NULL);
    g_source_attach(self->frame_source, g_main_context_get_thread_default());
    g_source_set_ready_time(self->frame_source, -1);
}

static void wpe_view_eden_dispose(GObject *object)
{
    WPEViewEden *self = WPE_VIEW_EDEN(object);

    if (self->frame_source) {
        g_source_destroy(self->frame_source);
        g_clear_pointer(&self->frame_source, g_source_unref);
    }
    if (self->focus_source) {
        g_source_destroy(self->focus_source);
        g_clear_pointer(&self->focus_source, g_source_unref);
    }
    g_clear_object(&self->pending_buffer);
    g_clear_object(&self->committed_buffer);
    g_clear_object(&self->iosurface_buffer);

    if (self->ipc_send_fd >= 0) {
        close(self->ipc_send_fd);
        self->ipc_send_fd = -1;
    }
    if (self->ipc_peer_fd >= 0) {
        close(self->ipc_peer_fd);
        self->ipc_peer_fd = -1;
    }

    G_OBJECT_CLASS(wpe_view_eden_parent_class)->dispose(object);
}

static gboolean wpe_view_eden_export_iosurface(WPEViewEden *self,
                                               WPEBuffer *buffer,
                                               guint n_damage_rects,
                                               GError **error)
{
    int width = wpe_buffer_get_width(buffer);
    int height = wpe_buffer_get_height(buffer);
    if (width <= 0 || height <= 0) {
        g_set_error_literal(error, WPE_VIEW_ERROR, WPE_VIEW_ERROR_RENDER_FAILED,
                            "Invalid WPEBuffer dimensions");
        return FALSE;
    }

    if (WPE_IS_BUFFER_IOSURFACE(buffer)) {
        g_set_object(&self->iosurface_buffer, WPE_BUFFER_IOSURFACE(buffer));
    } else {
        GBytes *bytes = NULL;
        size_t src_stride = (size_t)width * 4U;
        gboolean own_bytes = FALSE;

        if (WPE_IS_BUFFER_SHM(buffer)) {
            WPEBufferSHM *shm = WPE_BUFFER_SHM(buffer);
            bytes = wpe_buffer_shm_get_data(shm);
            src_stride = wpe_buffer_shm_get_stride(shm);
        } else {
            bytes = wpe_buffer_import_to_pixels(buffer, error);
            own_bytes = TRUE;
        }

        if (!bytes)
            return FALSE;

        if (!self->iosurface_buffer ||
            wpe_buffer_get_width(WPE_BUFFER(self->iosurface_buffer)) != width ||
            wpe_buffer_get_height(WPE_BUFFER(self->iosurface_buffer)) != height) {
            g_clear_object(&self->iosurface_buffer);
            self->iosurface_buffer =
                wpe_buffer_iosurface_new(wpe_view_get_display(WPE_VIEW(self)), width, height, error);
            if (!self->iosurface_buffer) {
                if (own_bytes)
                    g_bytes_unref(bytes);
                return FALSE;
            }
        }

        gsize data_len = 0;
        const uint8_t *pixels = (const uint8_t *)g_bytes_get_data(bytes, &data_len);
        gboolean ok = FALSE;
        if (pixels && data_len >= src_stride * (size_t)height) {
            ok = wpe_buffer_iosurface_upload_pixels(self->iosurface_buffer, pixels, src_stride,
                                                    error);
        } else {
            g_set_error_literal(error, WPE_VIEW_ERROR, WPE_VIEW_ERROR_RENDER_FAILED,
                                "SHM buffer pixel payload truncated");
        }

        if (own_bytes)
            g_bytes_unref(bytes);
        if (!ok)
            return FALSE;
    }

    self->frame_seq++;

    if (self->ipc_send_fd >= 0 && self->iosurface_buffer) {
        double scale = wpe_view_get_scale(WPE_VIEW(self));
        WPEEdenFramePacket pkt;
        memset(&pkt, 0, sizeof(pkt));
        pkt.magic = WPE_EDEN_FRAME_MAGIC;
        pkt.version = WPE_EDEN_FRAME_VERSION;
        pkt.surface_id = (uint32_t)wpe_buffer_iosurface_get_iosurface_id(self->iosurface_buffer);
        pkt.width = (uint32_t)width;
        pkt.height = (uint32_t)height;
        pkt.bytes_per_row = (uint32_t)wpe_buffer_iosurface_get_bytes_per_row(self->iosurface_buffer);
        pkt.pixel_format = WPE_EDEN_PIXEL_FORMAT_BGRA;
        pkt.scale_x100 = (uint32_t)(scale * 100.0 + 0.5);
        pkt.frame_seq = self->frame_seq;
        pkt.n_damage_rects = (uint32_t)n_damage_rects;

        ssize_t written = send(self->ipc_send_fd, &pkt, sizeof(pkt), MSG_DONTWAIT);
        if (written < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
            g_warning("WPEViewEden: frame packet send failed: %s", g_strerror(errno));
        }
    }

    return TRUE;
}

static gboolean wpe_view_eden_render_buffer(WPEView *view,
                                            WPEBuffer *buffer,
                                            const WPERectangle *damage_rects,
                                            guint n_damage_rects,
                                            GError **error)
{
    (void)damage_rects;
    WPEViewEden *self = WPE_VIEW_EDEN(view);

    if (!wpe_view_eden_export_iosurface(self, buffer, n_damage_rects, error))
        return FALSE;

    g_set_object(&self->pending_buffer, buffer);

    gint64 now = g_get_monotonic_time();
    if (!self->last_frame_time)
        self->last_frame_time = now;
    gint64 next = self->last_frame_time + (G_USEC_PER_SEC / 60);
    self->last_frame_time = now;
    g_source_set_ready_time(self->frame_source, next <= now ? 0 : next);

    return TRUE;
}

static void wpe_view_eden_class_init(WPEViewEdenClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->constructed = wpe_view_eden_constructed;
    object_class->dispose = wpe_view_eden_dispose;

    WPEViewClass *view_class = WPE_VIEW_CLASS(klass);
    view_class->render_buffer = wpe_view_eden_render_buffer;
}

static void wpe_view_eden_init(WPEViewEden *self)
{
    self->ipc_send_fd = -1;
    self->ipc_peer_fd = -1;

    int sv[2] = {-1, -1};
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0) {
        fcntl(sv[0], F_SETFD, FD_CLOEXEC);
        fcntl(sv[1], F_SETFD, FD_CLOEXEC);
        self->ipc_send_fd = sv[0];
        self->ipc_peer_fd = sv[1];
    }
}

int wpe_view_eden_get_peer_fd(WPEViewEden *view)
{
    g_return_val_if_fail(WPE_IS_VIEW_EDEN(view), -1);
    return view->ipc_peer_fd;
}

WPEBufferIOSurface *wpe_view_eden_get_last_buffer(WPEViewEden *view)
{
    g_return_val_if_fail(WPE_IS_VIEW_EDEN(view), NULL);
    return view->iosurface_buffer;
}

uint64_t wpe_view_eden_get_frame_count(WPEViewEden *view)
{
    g_return_val_if_fail(WPE_IS_VIEW_EDEN(view), 0);
    return view->frame_seq;
}
