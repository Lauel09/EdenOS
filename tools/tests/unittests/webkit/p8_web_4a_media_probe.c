/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p8_web_4a_media_probe.c -- In-guest verification probe for P8-WEB-4a:
 *   1. gst_init & plugin registry discovery (coreelements, libav, edenaudio, edenvideo)
 *   2. gst-libav H.264 / AV1 / Opus decoder exposure (backed by libavcodec.61)
 *   3. Video pipeline (videotestsrc -> BGRA -> edenvideosink -> IOSurface pixel check)
 *   4. Audio pipeline (audiotestsrc -> S16LE 48kHz stereo -> edenaudiosink -> frames-rendered)
 */

#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>
#include <gst/gst.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static int g_fails = 0;

static void check_cond(const char *name, int ok, const char *detail) {
    if (ok) {
        printf("CHECK %s: PASS (%s)\n", name, detail ? detail : "ok");
    } else {
        printf("CHECK %s: FAIL (%s)\n", name, detail ? detail : "failed");
        g_fails++;
    }
    fflush(stdout);
}

static int run_pipeline_to_eos(GstElement *pipeline, GstClockTime timeout_ns) {
    GstStateChangeReturn ret = gst_element_set_state(pipeline, GST_STATE_PLAYING);
    if (ret == GST_STATE_CHANGE_FAILURE) {
        return 0;
    }

    GstBus *bus = gst_element_get_bus(pipeline);
    if (!bus) {
        gst_element_set_state(pipeline, GST_STATE_NULL);
        return 0;
    }

    GstMessage *msg = gst_bus_timed_pop_filtered(
        bus, timeout_ns, (GstMessageType)(GST_MESSAGE_EOS | GST_MESSAGE_ERROR));
    int reached_eos = 0;

    if (msg) {
        if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_EOS) {
            reached_eos = 1;
        } else if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR) {
            GError *err = NULL;
            gchar *dbg = NULL;
            gst_message_parse_error(msg, &err, &dbg);
            fprintf(stderr, "pipeline error: %s (%s)\n", err ? err->message : "unknown",
                    dbg ? dbg : "");
            g_clear_error(&err);
            g_free(dbg);
        }
        gst_message_unref(msg);
    } else {
        fprintf(stderr, "pipeline timed out waiting for EOS\n");
    }

    gst_object_unref(bus);
    return reached_eos;
}

static int check_iosurface_non_black(IOSurfaceID sid, size_t *out_nonzero, size_t *out_distinct) {
    IOSurfaceRef surface = IOSurfaceLookup(sid);
    if (!surface) {
        return 0;
    }

    size_t w = IOSurfaceGetWidth(surface);
    size_t h = IOSurfaceGetHeight(surface);
    uint32_t seed = 0;
    if (w == 0 || h == 0 || IOSurfaceLock(surface, kIOSurfaceLockReadOnly, &seed) != 0) {
        CFRelease(surface);
        return 0;
    }

    const uint8_t *base = (const uint8_t *)IOSurfaceGetBaseAddress(surface);
    size_t stride = IOSurfaceGetBytesPerRow(surface);
    size_t nonzero = 0;
    uint32_t seen[16];
    size_t distinct = 0;

    if (base && stride >= w * 4U) {
        for (size_t y = 0; y < h; y++) {
            const uint32_t *row = (const uint32_t *)(base + y * stride);
            for (size_t x = 0; x < w; x++) {
                uint32_t px = row[x];
                if ((px & 0x00FFFFFFU) != 0) {
                    nonzero++;
                }
                if (distinct < 16) {
                    int found = 0;
                    for (size_t k = 0; k < distinct; k++) {
                        if (seen[k] == px) {
                            found = 1;
                            break;
                        }
                    }
                    if (!found) {
                        seen[distinct++] = px;
                    }
                }
            }
        }
    }

    IOSurfaceUnlock(surface, kIOSurfaceLockReadOnly, &seed);
    CFRelease(surface);

    if (out_nonzero)
        *out_nonzero = nonzero;
    if (out_distinct)
        *out_distinct = distinct;
    return (nonzero > 0 && distinct >= 4) ? 1 : 0;
}

int main(int argc, char **argv) {
    GError *init_err = NULL;
    gboolean init_ok = gst_init_check(&argc, &argv, &init_err);
    check_cond("gst_init", init_ok ? 1 : 0, init_err ? init_err->message : gst_version_string());
    g_clear_error(&init_err);
    if (!init_ok) {
        return 1;
    }

    GstRegistry *reg = gst_registry_get();
    const char *req_plugins[] = {"coreelements", "libav", "edenaudio", "edenvideo"};
    for (size_t i = 0; i < sizeof(req_plugins) / sizeof(req_plugins[0]); i++) {
        GstPlugin *p = gst_registry_find_plugin(reg, req_plugins[i]);
        char cname[64];
        snprintf(cname, sizeof(cname), "plugin_%s", req_plugins[i]);
        check_cond(cname, p != NULL, p ? gst_plugin_get_filename(p) : "not found");
        if (p)
            gst_object_unref(p);
    }

    /* Check gst-libav decoders (H.264, AV1/dav1d, Opus) */
    GstElementFactory *f_h264 = gst_element_factory_find("avdec_h264");
    check_cond("decoder_h264", f_h264 != NULL, f_h264 ? "avdec_h264" : "missing");
    if (f_h264)
        gst_object_unref(f_h264);

    GstElementFactory *f_av1 = gst_element_factory_find("avdec_av1");
    const char *av1_name = "avdec_av1";
    if (!f_av1) {
        f_av1 = gst_element_factory_find("avdec_libdav1d");
        av1_name = "avdec_libdav1d";
    }
    check_cond("decoder_av1", f_av1 != NULL, f_av1 ? av1_name : "missing");
    if (f_av1)
        gst_object_unref(f_av1);

    GstElementFactory *f_opus = gst_element_factory_find("avdec_opus");
    const char *opus_name = "avdec_opus";
    if (!f_opus) {
        f_opus = gst_element_factory_find("avdec_libopus");
        opus_name = "avdec_libopus";
    }
    check_cond("decoder_opus", f_opus != NULL, f_opus ? opus_name : "missing");
    if (f_opus)
        gst_object_unref(f_opus);

    /* Video pipeline: videotestsrc -> BGRA 160x120 -> edenvideosink */
    GError *v_err = NULL;
    GstElement *vpipe = gst_parse_launch("videotestsrc num-buffers=6 ! "
                                         "video/x-raw,format=BGRA,width=160,height=120 ! "
                                         "edenvideosink name=vsink",
                                         &v_err);
    check_cond("video_pipeline_parse", vpipe != NULL, v_err ? v_err->message : "parsed");
    g_clear_error(&v_err);

    if (vpipe) {
        int v_eos = run_pipeline_to_eos(vpipe, 30 * GST_SECOND);
        check_cond("video_pipeline_eos", v_eos, v_eos ? "EOS" : "no EOS");

        GstElement *vsink = gst_bin_get_by_name(GST_BIN(vpipe), "vsink");
        guint64 frame_count = 0;
        guint surface_id = 0;
        if (vsink) {
            g_object_get(vsink, "frame-count", &frame_count, "last-surface-id", &surface_id, NULL);
        }

        char vdetail[128];
        snprintf(vdetail, sizeof(vdetail), "frame_count=%llu", (unsigned long long)frame_count);
        check_cond("video_frame_count", frame_count >= 6, vdetail);

        snprintf(vdetail, sizeof(vdetail), "surface_id=%u", (unsigned)surface_id);
        check_cond("video_surface_id", surface_id != 0, vdetail);

        size_t nonzero = 0;
        size_t distinct = 0;
        int px_ok = (surface_id != 0)
                        ? check_iosurface_non_black((IOSurfaceID)surface_id, &nonzero, &distinct)
                        : 0;
        snprintf(vdetail, sizeof(vdetail), "nonzero=%zu distinct=%zu", nonzero, distinct);
        check_cond("video_iosurface_pixels", px_ok, vdetail);

        if (vsink)
            gst_object_unref(vsink);
        gst_element_set_state(vpipe, GST_STATE_NULL);
        gst_object_unref(vpipe);
    }

    /* Audio pipeline: audiotestsrc -> S16LE 48kHz stereo -> edenaudiosink */
    GError *a_err = NULL;
    GstElement *apipe = gst_parse_launch("audiotestsrc num-buffers=8 ! "
                                         "audio/x-raw,format=S16LE,rate=48000,channels=2 ! "
                                         "edenaudiosink name=asink",
                                         &a_err);
    check_cond("audio_pipeline_parse", apipe != NULL, a_err ? a_err->message : "parsed");
    g_clear_error(&a_err);

    if (apipe) {
        int a_eos = run_pipeline_to_eos(apipe, 30 * GST_SECOND);
        check_cond("audio_pipeline_eos", a_eos, a_eos ? "EOS" : "no EOS");

        GstElement *asink = gst_bin_get_by_name(GST_BIN(apipe), "asink");
        guint64 frames_rendered = 0;
        if (asink) {
            g_object_get(asink, "frames-rendered", &frames_rendered, NULL);
        }

        char adetail[128];
        snprintf(adetail, sizeof(adetail), "frames_rendered=%llu",
                 (unsigned long long)frames_rendered);
        check_cond("audio_frames_rendered", frames_rendered > 0, adetail);

        if (asink)
            gst_object_unref(asink);
        gst_element_set_state(apipe, GST_STATE_NULL);
        gst_object_unref(apipe);
    }

    printf("CHECK probe_fails: %d\n", g_fails);
    fflush(stdout);
    return (g_fails == 0) ? 0 : 1;
}
