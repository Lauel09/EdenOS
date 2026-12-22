/* SPDX-License-Identifier: MPL-2.0 */
/*
 * gst_edenvideo.c -- EdenOS GStreamer video sink plugin (edenvideosink).
 *
 * Writes decoded BGRA video frames into a global IOSurface ('BGRA') and
 * exposes last-surface-id (uint) and frame-count (uint64) GObject properties
 * for zero-copy WPEPlatform-Eden / CALayer consumption.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>
#include <gst/base/gstbasesink.h>
#include <gst/gst.h>
#include <gst/video/video.h>
#include <stdint.h>
#include <string.h>

#define EDEN_PIXEL_FORMAT_BGRA 0x42475241U /* 'BGRA' */

enum {
    PROP_0,
    PROP_LAST_SURFACE_ID,
    PROP_FRAME_COUNT,
};

typedef struct _GstEdenVideoSink {
    GstBaseSink parent;

    GMutex lock;
    GstVideoInfo video_info;
    gboolean has_info;

    IOSurfaceRef surface;
    int surf_width;
    int surf_height;

    guint last_surface_id;
    guint64 frame_count;
} GstEdenVideoSink;

typedef struct _GstEdenVideoSinkClass {
    GstBaseSinkClass parent_class;
} GstEdenVideoSinkClass;

#define GST_TYPE_EDEN_VIDEO_SINK (gst_eden_video_sink_get_type())
#define GST_EDEN_VIDEO_SINK(obj) \
    (G_TYPE_CHECK_INSTANCE_CAST((obj), GST_TYPE_EDEN_VIDEO_SINK, GstEdenVideoSink))

GType gst_eden_video_sink_get_type(void);

G_DEFINE_TYPE(GstEdenVideoSink, gst_eden_video_sink, GST_TYPE_BASE_SINK)

static GstStaticPadTemplate sink_pad_template = GST_STATIC_PAD_TEMPLATE(
    "sink",
    GST_PAD_SINK,
    GST_PAD_ALWAYS,
    GST_STATIC_CAPS("video/x-raw, "
                    "format = (string) BGRA, "
                    "width = (int) [ 1, 8192 ], "
                    "height = (int) [ 1, 8192 ], "
                    "framerate = (fraction) [ 0/1, 240/1 ]"));

static IOSurfaceRef gst_eden_video_create_iosurface(int width, int height)
{
    int32_t w = (int32_t)width;
    int32_t h = (int32_t)height;
    int32_t bpe = 4;
    int32_t bpr = ((w * bpe) + 63) & ~63;
    int32_t fmt = (int32_t)EDEN_PIXEL_FORMAT_BGRA;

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

    CFDictionaryRef props = CFDictionaryCreate(kCFAllocatorDefault,
                                               keys,
                                               vals,
                                               6,
                                               &kCFTypeDictionaryKeyCallBacks,
                                               &kCFTypeDictionaryValueCallBacks);

    CFRelease(cf_w);
    CFRelease(cf_h);
    CFRelease(cf_bpe);
    CFRelease(cf_bpr);
    CFRelease(cf_fmt);

    IOSurfaceRef surface = props ? IOSurfaceCreate(props) : NULL;
    if (props)
        CFRelease(props);
    return surface;
}

static gboolean gst_eden_video_sink_start(GstBaseSink *bsink)
{
    GstEdenVideoSink *self = GST_EDEN_VIDEO_SINK(bsink);
    g_mutex_lock(&self->lock);
    self->frame_count = 0;
    self->has_info = FALSE;
    g_mutex_unlock(&self->lock);
    return TRUE;
}

static gboolean gst_eden_video_sink_set_caps(GstBaseSink *bsink, GstCaps *caps)
{
    GstEdenVideoSink *self = GST_EDEN_VIDEO_SINK(bsink);
    GstVideoInfo info;

    if (!gst_video_info_from_caps(&info, caps)) {
        GST_ERROR_OBJECT(self, "Failed to parse video caps");
        return FALSE;
    }

    int width = GST_VIDEO_INFO_WIDTH(&info);
    int height = GST_VIDEO_INFO_HEIGHT(&info);
    if (width <= 0 || height <= 0) {
        GST_ERROR_OBJECT(self, "Invalid video dimensions %dx%d", width, height);
        return FALSE;
    }

    g_mutex_lock(&self->lock);
    if (!self->surface || self->surf_width != width || self->surf_height != height) {
        IOSurfaceRef new_surface = gst_eden_video_create_iosurface(width, height);
        if (!new_surface) {
            g_mutex_unlock(&self->lock);
            GST_ERROR_OBJECT(self, "IOSurfaceCreate(%dx%d) failed", width, height);
            return FALSE;
        }
        if (self->surface) {
            CFRelease(self->surface);
        }
        self->surface = new_surface;
        self->surf_width = width;
        self->surf_height = height;
        self->last_surface_id = (guint)IOSurfaceGetID(new_surface);
    }

    self->video_info = info;
    self->has_info = TRUE;
    g_mutex_unlock(&self->lock);
    return TRUE;
}

static GstFlowReturn gst_eden_video_sink_render(GstBaseSink *bsink, GstBuffer *buf)
{
    GstEdenVideoSink *self = GST_EDEN_VIDEO_SINK(bsink);
    GstVideoFrame vframe;

    g_mutex_lock(&self->lock);
    if (!self->has_info || !self->surface) {
        g_mutex_unlock(&self->lock);
        GST_ERROR_OBJECT(self, "Received video buffer before caps/IOSurface setup");
        return GST_FLOW_NOT_NEGOTIATED;
    }
    GstVideoInfo info = self->video_info;
    IOSurfaceRef surface = self->surface;
    g_mutex_unlock(&self->lock);

    if (!gst_video_frame_map(&vframe, &info, buf, GST_MAP_READ)) {
        GST_ERROR_OBJECT(self, "Failed to map video frame");
        return GST_FLOW_ERROR;
    }

    int width = GST_VIDEO_FRAME_WIDTH(&vframe);
    int height = GST_VIDEO_FRAME_HEIGHT(&vframe);
    const uint8_t *src = (const uint8_t *)GST_VIDEO_FRAME_PLANE_DATA(&vframe, 0);
    gint src_stride = GST_VIDEO_FRAME_PLANE_STRIDE(&vframe, 0);
    size_t row_bytes = (size_t)width * 4U;

    uint32_t seed = 0;
    if (IOSurfaceLock(surface, 0, &seed) != 0) {
        gst_video_frame_unmap(&vframe);
        GST_ERROR_OBJECT(self, "IOSurfaceLock failed");
        return GST_FLOW_ERROR;
    }

    uint8_t *dst = (uint8_t *)IOSurfaceGetBaseAddress(surface);
    size_t dst_stride = IOSurfaceGetBytesPerRow(surface);
    gboolean copied = FALSE;

    if (dst && src && src_stride >= (gint)row_bytes && dst_stride >= row_bytes) {
        for (int y = 0; y < height; y++) {
            memcpy(dst + (size_t)y * dst_stride, src + (size_t)y * (size_t)src_stride, row_bytes);
        }
        copied = TRUE;
    }

    IOSurfaceUnlock(surface, 0, &seed);
    gst_video_frame_unmap(&vframe);

    if (!copied) {
        GST_ERROR_OBJECT(self, "IOSurface copy failed (stride mismatch)");
        return GST_FLOW_ERROR;
    }

    g_mutex_lock(&self->lock);
    self->frame_count++;
    self->last_surface_id = (guint)IOSurfaceGetID(surface);
    g_mutex_unlock(&self->lock);

    return GST_FLOW_OK;
}

static void gst_eden_video_sink_get_property(GObject *object,
                                             guint prop_id,
                                             GValue *value,
                                             GParamSpec *pspec)
{
    GstEdenVideoSink *self = GST_EDEN_VIDEO_SINK(object);

    switch (prop_id) {
        case PROP_LAST_SURFACE_ID:
            g_mutex_lock(&self->lock);
            g_value_set_uint(value, self->last_surface_id);
            g_mutex_unlock(&self->lock);
            break;
        case PROP_FRAME_COUNT:
            g_mutex_lock(&self->lock);
            g_value_set_uint64(value, self->frame_count);
            g_mutex_unlock(&self->lock);
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

static void gst_eden_video_sink_finalize(GObject *object)
{
    GstEdenVideoSink *self = GST_EDEN_VIDEO_SINK(object);
    g_mutex_lock(&self->lock);
    if (self->surface) {
        CFRelease(self->surface);
        self->surface = NULL;
    }
    self->surf_width = 0;
    self->surf_height = 0;
    self->last_surface_id = 0;
    g_mutex_unlock(&self->lock);
    g_mutex_clear(&self->lock);
    G_OBJECT_CLASS(gst_eden_video_sink_parent_class)->finalize(object);
}

static void gst_eden_video_sink_class_init(GstEdenVideoSinkClass *klass)
{
    GObjectClass *gobject_class = G_OBJECT_CLASS(klass);
    GstElementClass *element_class = GST_ELEMENT_CLASS(klass);
    GstBaseSinkClass *basesink_class = GST_BASE_SINK_CLASS(klass);

    gobject_class->get_property = gst_eden_video_sink_get_property;
    gobject_class->finalize = gst_eden_video_sink_finalize;

    g_object_class_install_property(
        gobject_class,
        PROP_LAST_SURFACE_ID,
        g_param_spec_uint("last-surface-id",
                          "Last IOSurface ID",
                          "IOSurfaceID of the most recently rendered BGRA frame",
                          0,
                          G_MAXUINT,
                          0,
                          G_PARAM_READABLE | G_PARAM_STATIC_STRINGS));

    g_object_class_install_property(
        gobject_class,
        PROP_FRAME_COUNT,
        g_param_spec_uint64("frame-count",
                            "Frame Count",
                            "Total number of video frames written to IOSurface",
                            0,
                            G_MAXUINT64,
                            0,
                            G_PARAM_READABLE | G_PARAM_STATIC_STRINGS));

    gst_element_class_add_static_pad_template(element_class, &sink_pad_template);
    gst_element_class_set_static_metadata(element_class,
                                          "EdenOS Video Sink",
                                          "Sink/Video",
                                          "Writes BGRA video frames into an EdenOS IOSurface",
                                          "EdenOS Project");

    basesink_class->start = gst_eden_video_sink_start;
    basesink_class->set_caps = gst_eden_video_sink_set_caps;
    basesink_class->render = gst_eden_video_sink_render;
}

static void gst_eden_video_sink_init(GstEdenVideoSink *self)
{
    g_mutex_init(&self->lock);
    self->has_info = FALSE;
    self->surface = NULL;
    self->surf_width = 0;
    self->surf_height = 0;
    self->last_surface_id = 0;
    self->frame_count = 0;
}

static gboolean plugin_init(GstPlugin *plugin)
{
    return gst_element_register(plugin, "edenvideosink", GST_RANK_PRIMARY, GST_TYPE_EDEN_VIDEO_SINK);
}

#ifndef PACKAGE
#define PACKAGE "edenos-gst-plugins"
#endif

GST_PLUGIN_DEFINE(GST_VERSION_MAJOR,
                  GST_VERSION_MINOR,
                  edenvideo,
                  "EdenOS IOSurface BGRA GStreamer video sink",
                  plugin_init,
                  "1.0.0",
                  "MPL",
                  "EdenOS",
                  "https://edenos.org")
