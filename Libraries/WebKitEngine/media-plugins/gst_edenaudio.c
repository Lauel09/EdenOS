/* SPDX-License-Identifier: MPL-2.0 */
/*
 * gst_edenaudio.c -- EdenOS GStreamer audio sink plugin (edenaudiosink).
 *
 * Routes S16LE / F32LE interleaved PCM to EdenOS AudioToolbox (AudioQueue) /
 * coreaudiod when available, and degrades cleanly to headless PCM accounting
 * when no audio output device is present.
 */

#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
#include <gst/audio/audio.h>
#include <gst/base/gstbasesink.h>
#include <gst/gst.h>
#include <stdint.h>
#include <string.h>

#define EDEN_AQ_NUM_BUFFERS 3
#define EDEN_AQ_BUF_SIZE 32768U

enum {
    PROP_0,
    PROP_FRAMES_RENDERED,
};

typedef struct _GstEdenAudioSink {
    GstBaseSink parent;

    GMutex lock;
    GstAudioInfo audio_info;
    gboolean has_info;

    AudioQueueRef aq;
    AudioQueueBufferRef aq_bufs[EDEN_AQ_NUM_BUFFERS];
    gboolean aq_buf_in_use[EDEN_AQ_NUM_BUFFERS];

    guint64 frames_rendered;
} GstEdenAudioSink;

typedef struct _GstEdenAudioSinkClass {
    GstBaseSinkClass parent_class;
} GstEdenAudioSinkClass;

#define GST_TYPE_EDEN_AUDIO_SINK (gst_eden_audio_sink_get_type())
#define GST_EDEN_AUDIO_SINK(obj) \
    (G_TYPE_CHECK_INSTANCE_CAST((obj), GST_TYPE_EDEN_AUDIO_SINK, GstEdenAudioSink))

GType gst_eden_audio_sink_get_type(void);

G_DEFINE_TYPE(GstEdenAudioSink, gst_eden_audio_sink, GST_TYPE_BASE_SINK)

static GstStaticPadTemplate sink_pad_template = GST_STATIC_PAD_TEMPLATE(
    "sink",
    GST_PAD_SINK,
    GST_PAD_ALWAYS,
    GST_STATIC_CAPS("audio/x-raw, "
                    "format = (string) { S16LE, F32LE }, "
                    "layout = (string) interleaved, "
                    "rate = (int) [ 8000, 192000 ], "
                    "channels = (int) [ 1, 8 ]"));

static void gst_eden_audio_aq_callback(void *in_user_data,
                                       AudioQueueRef in_aq,
                                       AudioQueueBufferRef in_buffer)
{
    GstEdenAudioSink *self = (GstEdenAudioSink *)in_user_data;
    (void)in_aq;
    if (!self || !in_buffer)
        return;

    g_mutex_lock(&self->lock);
    for (int i = 0; i < EDEN_AQ_NUM_BUFFERS; i++) {
        if (self->aq_bufs[i] == in_buffer) {
            self->aq_buf_in_use[i] = FALSE;
            break;
        }
    }
    g_mutex_unlock(&self->lock);
}

static void gst_eden_audio_teardown_aq_locked(GstEdenAudioSink *self)
{
    AudioQueueRef aq = self->aq;
    self->aq = NULL;
    for (int i = 0; i < EDEN_AQ_NUM_BUFFERS; i++) {
        self->aq_bufs[i] = NULL;
        self->aq_buf_in_use[i] = FALSE;
    }

    if (aq) {
        g_mutex_unlock(&self->lock);
        AudioQueueStop(aq, true);
        AudioQueueDispose(aq, true);
        g_mutex_lock(&self->lock);
    }
}

static void gst_eden_audio_setup_aq(GstEdenAudioSink *self, const GstAudioInfo *info)
{
    AudioStreamBasicDescription asbd;
    memset(&asbd, 0, sizeof(asbd));

    gboolean is_float = (GST_AUDIO_INFO_FORMAT(info) == GST_AUDIO_FORMAT_F32LE);
    asbd.mSampleRate = (Float64)GST_AUDIO_INFO_RATE(info);
    asbd.mFormatID = kAudioFormatLinearPCM;
    asbd.mFormatFlags = kAudioFormatFlagIsPacked |
                        (is_float ? kAudioFormatFlagIsFloat : kAudioFormatFlagIsSignedInteger);
    asbd.mBitsPerChannel = (UInt32)GST_AUDIO_INFO_WIDTH(info);
    asbd.mChannelsPerFrame = (UInt32)GST_AUDIO_INFO_CHANNELS(info);
    asbd.mBytesPerFrame = (UInt32)GST_AUDIO_INFO_BPF(info);
    asbd.mFramesPerPacket = 1;
    asbd.mBytesPerPacket = asbd.mBytesPerFrame;

    AudioQueueRef aq = NULL;
    OSStatus st = AudioQueueNewOutput(&asbd, gst_eden_audio_aq_callback, self, NULL, NULL, 0, &aq);
    if (st != 0 || !aq) {
        GST_WARNING_OBJECT(self,
                           "AudioQueueNewOutput returned %d; running in headless PCM mode",
                           (int)st);
        return;
    }

    AudioQueueBufferRef bufs[EDEN_AQ_NUM_BUFFERS];
    memset(bufs, 0, sizeof(bufs));
    for (int i = 0; i < EDEN_AQ_NUM_BUFFERS; i++) {
        st = AudioQueueAllocateBuffer(aq, EDEN_AQ_BUF_SIZE, &bufs[i]);
        if (st != 0 || !bufs[i]) {
            GST_WARNING_OBJECT(self,
                               "AudioQueueAllocateBuffer(%d) failed (%d); headless mode",
                               i,
                               (int)st);
            AudioQueueDispose(aq, true);
            return;
        }
    }

    st = AudioQueueStart(aq, NULL);
    if (st != 0) {
        GST_WARNING_OBJECT(self,
                           "AudioQueueStart returned %d; running in headless PCM mode",
                           (int)st);
        AudioQueueDispose(aq, true);
        return;
    }

    g_mutex_lock(&self->lock);
    self->aq = aq;
    for (int i = 0; i < EDEN_AQ_NUM_BUFFERS; i++) {
        self->aq_bufs[i] = bufs[i];
        self->aq_buf_in_use[i] = FALSE;
    }
    g_mutex_unlock(&self->lock);
}

static gboolean gst_eden_audio_sink_start(GstBaseSink *bsink)
{
    GstEdenAudioSink *self = GST_EDEN_AUDIO_SINK(bsink);
    g_mutex_lock(&self->lock);
    self->frames_rendered = 0;
    self->has_info = FALSE;
    g_mutex_unlock(&self->lock);
    return TRUE;
}

static gboolean gst_eden_audio_sink_stop(GstBaseSink *bsink)
{
    GstEdenAudioSink *self = GST_EDEN_AUDIO_SINK(bsink);
    g_mutex_lock(&self->lock);
    gst_eden_audio_teardown_aq_locked(self);
    self->has_info = FALSE;
    g_mutex_unlock(&self->lock);
    return TRUE;
}

static gboolean gst_eden_audio_sink_set_caps(GstBaseSink *bsink, GstCaps *caps)
{
    GstEdenAudioSink *self = GST_EDEN_AUDIO_SINK(bsink);
    GstAudioInfo info;

    if (!gst_audio_info_from_caps(&info, caps)) {
        GST_ERROR_OBJECT(self, "Failed to parse audio caps");
        return FALSE;
    }

    g_mutex_lock(&self->lock);
    gst_eden_audio_teardown_aq_locked(self);
    self->audio_info = info;
    self->has_info = TRUE;
    g_mutex_unlock(&self->lock);

    gst_eden_audio_setup_aq(self, &info);
    return TRUE;
}

static GstFlowReturn gst_eden_audio_sink_render(GstBaseSink *bsink, GstBuffer *buf)
{
    GstEdenAudioSink *self = GST_EDEN_AUDIO_SINK(bsink);
    GstMapInfo map;

    if (!gst_buffer_map(buf, &map, GST_MAP_READ)) {
        GST_ERROR_OBJECT(self, "Failed to map audio buffer");
        return GST_FLOW_ERROR;
    }

    g_mutex_lock(&self->lock);
    gsize bpf = self->has_info ? (gsize)GST_AUDIO_INFO_BPF(&self->audio_info) : 0;
    guint64 frames = (bpf > 0) ? (guint64)(map.size / bpf) : 0;

    if (self->aq && map.size > 0) {
        int slot = -1;
        for (int i = 0; i < EDEN_AQ_NUM_BUFFERS; i++) {
            if (!self->aq_buf_in_use[i] && self->aq_bufs[i]) {
                slot = i;
                self->aq_buf_in_use[i] = TRUE;
                break;
            }
        }
        if (slot >= 0) {
            AudioQueueRef aq = self->aq;
            AudioQueueBufferRef aq_buf = self->aq_bufs[slot];
            UInt32 to_copy = (UInt32)MIN(map.size, (gsize)aq_buf->mAudioDataBytesCapacity);
            memcpy(aq_buf->mAudioData, map.data, to_copy);
            aq_buf->mAudioDataByteSize = to_copy;
            g_mutex_unlock(&self->lock);

            OSStatus st = AudioQueueEnqueueBuffer(aq, aq_buf, 0, NULL);

            g_mutex_lock(&self->lock);
            if (st != 0 && self->aq == aq) {
                self->aq_buf_in_use[slot] = FALSE;
            }
        }
    }

    self->frames_rendered += frames;
    g_mutex_unlock(&self->lock);

    gst_buffer_unmap(buf, &map);
    return GST_FLOW_OK;
}

static void gst_eden_audio_sink_get_property(GObject *object,
                                             guint prop_id,
                                             GValue *value,
                                             GParamSpec *pspec)
{
    GstEdenAudioSink *self = GST_EDEN_AUDIO_SINK(object);

    switch (prop_id) {
        case PROP_FRAMES_RENDERED:
            g_mutex_lock(&self->lock);
            g_value_set_uint64(value, self->frames_rendered);
            g_mutex_unlock(&self->lock);
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

static void gst_eden_audio_sink_finalize(GObject *object)
{
    GstEdenAudioSink *self = GST_EDEN_AUDIO_SINK(object);
    g_mutex_lock(&self->lock);
    gst_eden_audio_teardown_aq_locked(self);
    g_mutex_unlock(&self->lock);
    g_mutex_clear(&self->lock);
    G_OBJECT_CLASS(gst_eden_audio_sink_parent_class)->finalize(object);
}

static void gst_eden_audio_sink_class_init(GstEdenAudioSinkClass *klass)
{
    GObjectClass *gobject_class = G_OBJECT_CLASS(klass);
    GstElementClass *element_class = GST_ELEMENT_CLASS(klass);
    GstBaseSinkClass *basesink_class = GST_BASE_SINK_CLASS(klass);

    gobject_class->get_property = gst_eden_audio_sink_get_property;
    gobject_class->finalize = gst_eden_audio_sink_finalize;

    g_object_class_install_property(
        gobject_class,
        PROP_FRAMES_RENDERED,
        g_param_spec_uint64("frames-rendered",
                            "Frames Rendered",
                            "Total number of PCM audio frames rendered",
                            0,
                            G_MAXUINT64,
                            0,
                            G_PARAM_READABLE | G_PARAM_STATIC_STRINGS));

    gst_element_class_add_static_pad_template(element_class, &sink_pad_template);
    gst_element_class_set_static_metadata(element_class,
                                          "EdenOS Audio Sink",
                                          "Sink/Audio",
                                          "Routes S16LE/F32LE PCM to EdenOS AudioToolbox/coreaudiod",
                                          "EdenOS Project");

    basesink_class->start = gst_eden_audio_sink_start;
    basesink_class->stop = gst_eden_audio_sink_stop;
    basesink_class->set_caps = gst_eden_audio_sink_set_caps;
    basesink_class->render = gst_eden_audio_sink_render;
}

static void gst_eden_audio_sink_init(GstEdenAudioSink *self)
{
    g_mutex_init(&self->lock);
    self->has_info = FALSE;
    self->aq = NULL;
    memset(self->aq_bufs, 0, sizeof(self->aq_bufs));
    memset(self->aq_buf_in_use, 0, sizeof(self->aq_buf_in_use));
    self->frames_rendered = 0;
}

static gboolean plugin_init(GstPlugin *plugin)
{
    return gst_element_register(plugin, "edenaudiosink", GST_RANK_PRIMARY, GST_TYPE_EDEN_AUDIO_SINK);
}

#ifndef PACKAGE
#define PACKAGE "edenos-gst-plugins"
#endif

GST_PLUGIN_DEFINE(GST_VERSION_MAJOR,
                  GST_VERSION_MINOR,
                  edenaudio,
                  "EdenOS AudioToolbox/coreaudiod GStreamer audio sink",
                  plugin_init,
                  "1.0.0",
                  "MPL",
                  "EdenOS",
                  "https://edenos.org")
