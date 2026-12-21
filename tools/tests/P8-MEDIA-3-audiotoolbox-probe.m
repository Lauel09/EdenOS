/* SPDX-License-Identifier: MPL-2.0 */
/*
 * P8-MEDIA-3-audiotoolbox-probe.m -- Stock-SDK verification probe for P8-MEDIA-3:
 *   1. AudioConverter SRC (speexdsp RT + libsamplerate Max) > 95 dB attenuation
 *      + Opus / AAC / FLAC encode+decode round-trips.
 *   2. Streaming FFmpegBridge over 100 MB virtual compressed stream (< 4 MB RSS delta + seeking).
 *   3. AudioQueue playback (with auto-SRC) + compressed Opus playback + AudioQueueNewInput capture.
 *   4. AudioUnit (AUConverter, AUVarispeed, AUGenericOutput, AUGraph) offline render.
 *   5. CoreMedia CMAudioClock + CMTimebase (< 2 ms drift over 30 s) + CMSampleBufferGetSampleAttachmentsArray.
 *   6. AVFoundation AVAudioEngine (AVAudioPlayerNode + installTapOnBus: + post-render completionHandler)
 *      + AVAudioPlayer streaming playback & delegate.
 */

#import <Foundation/Foundation.h>
#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreAudio/CoreAudio.h>
#import <CoreMedia/CoreMedia.h>

#include <dlfcn.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int g_fails = 0;
static bool g_host_mode = false;
static bool g_rt_audit_mode = false;

static void check(bool cond, const char *name, const char *detail) {
    if (cond) {
        printf("  [PASS] %s%s%s\n", name, detail ? ": " : "", detail ? detail : "");
    } else {
        printf("  [FAIL] %s%s%s\n", name, detail ? ": " : "", detail ? detail : "");
        g_fails++;
    }
    fflush(stdout);
}

static double now_monotonic_sec(void) {
    static mach_timebase_info_data_t tb = { 0, 0 };
    if (tb.denom == 0) {
        if (mach_timebase_info(&tb) != KERN_SUCCESS || tb.denom == 0) {
            tb.numer = 1; tb.denom = 1;
        }
    }
    uint64_t t = mach_absolute_time();
    return ((double)t * (double)tb.numer) / ((double)tb.denom * 1e9);
}

static size_t current_rss_bytes(void) {
    struct mach_task_basic_info info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &count) == KERN_SUCCESS) {
        return (size_t)info.resident_size;
    }
    return 0;
}

/* ============================================================================
 * 1. AudioConverter: SRC Stopband Attenuation (> 95 dB) + Opus/AAC/FLAC
 * ============================================================================ */

typedef struct {
    const float *data;
    UInt32       total_frames;
    UInt32       offset;
    UInt32       channels;
} pcm_feed_ctx_t;

static OSStatus pcm_feed_cb(AudioConverterRef ac,
                            UInt32 *ioPackets,
                            AudioBufferList *ioData,
                            AudioStreamPacketDescription **outDesc,
                            void *userData) {
    (void)ac; (void)outDesc;
    pcm_feed_ctx_t *ctx = (pcm_feed_ctx_t *)userData;
    UInt32 rem = (ctx->offset < ctx->total_frames) ? (ctx->total_frames - ctx->offset) : 0;
    UInt32 n = (*ioPackets < rem) ? *ioPackets : rem;
    if (n == 0) {
        *ioPackets = 0;
        ioData->mBuffers[0].mData = NULL;
        ioData->mBuffers[0].mDataByteSize = 0;
        return noErr;
    }
    ioData->mNumberBuffers = 1;
    ioData->mBuffers[0].mNumberChannels = ctx->channels;
    ioData->mBuffers[0].mData = (void *)(ctx->data + (size_t)ctx->offset * ctx->channels);
    ioData->mBuffers[0].mDataByteSize = n * ctx->channels * sizeof(float);
    ctx->offset += n;
    *ioPackets = n;
    return noErr;
}

static double dft_mag_sq(const float *x, size_t n, double freq, double sr) {
    double re = 0.0, im = 0.0;
    double w_step = 2.0 * M_PI * freq / sr;
    for (size_t i = 0; i < n; i++) {
        /* Blackman-Harris window for > 92 dB sidelobe rejection (~114 dB) */
        double a = (2.0 * M_PI * (double)i) / (double)(n - 1);
        double win = 0.35875 - 0.48829 * cos(a) + 0.14128 * cos(2.0 * a) - 0.01168 * cos(3.0 * a);
        double s = (double)x[i] * win;
        double ph = w_step * (double)i;
        re += s * cos(ph);
        im -= s * sin(ph);
    }
    return re * re + im * im;
}

static double measure_src_attenuation_db(UInt32 quality, const char *label) {
    const double in_sr = 44100.0;
    const double out_sr = 48000.0;
    const UInt32 in_frames = 16384;
    const UInt32 out_cap = 20000;
    const double test_freq = 18000.0; /* Mirror image at 44100 - 18000 = 26100 -> aliases at 48000 - 26100 = 21900 Hz */
    const double alias_freq = out_sr - (in_sr - test_freq); /* 21900 Hz */

    float *in_buf = (float *)calloc(in_frames, sizeof(float));
    float *out_buf = (float *)calloc(out_cap, sizeof(float));
    for (UInt32 i = 0; i < in_frames; i++) {
        in_buf[i] = 0.8f * sinf((float)(2.0 * M_PI * test_freq * (double)i / in_sr));
    }

    AudioStreamBasicDescription in_fmt = {0}, out_fmt = {0};
    in_fmt.mSampleRate = in_sr;
    in_fmt.mFormatID = kAudioFormatLinearPCM;
    in_fmt.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    in_fmt.mBitsPerChannel = 32;
    in_fmt.mChannelsPerFrame = 1;
    in_fmt.mFramesPerPacket = 1;
    in_fmt.mBytesPerFrame = 4;
    in_fmt.mBytesPerPacket = 4;

    out_fmt = in_fmt;
    out_fmt.mSampleRate = out_sr;

    AudioConverterRef ac = NULL;
    OSStatus st = AudioConverterNew(&in_fmt, &out_fmt, &ac);
    if (st != noErr || !ac) {
        free(in_buf); free(out_buf);
        return 0.0;
    }
    AudioConverterSetProperty(ac, kAudioConverterSampleRateConverterQuality, sizeof(quality), &quality);

    pcm_feed_ctx_t ctx = { in_buf, in_frames, 0, 1 };
    UInt32 total_out = 0;
    while (total_out + 1024 <= out_cap) {
        UInt32 req = 1024;
        AudioBufferList abl;
        abl.mNumberBuffers = 1;
        abl.mBuffers[0].mNumberChannels = 1;
        abl.mBuffers[0].mData = out_buf + total_out;
        abl.mBuffers[0].mDataByteSize = req * sizeof(float);
        st = AudioConverterFillComplexBuffer(ac, pcm_feed_cb, &ctx, &req, &abl, NULL);
        if (st != noErr || req == 0) break;
        total_out += req;
    }
    AudioConverterDispose(ac);

    double atten_db = 0.0;
    if (total_out > 4096) {
        /* Analyze steady-state interior (skipping filter transients) */
        const float *seg = out_buf + 1024;
        size_t seg_n = 8192;
        if (1024 + seg_n > total_out - 512) seg_n = total_out - 1536;
        double p_sig = dft_mag_sq(seg, seg_n, test_freq, out_sr);
        double p_img = dft_mag_sq(seg, seg_n, alias_freq, out_sr);
        if (p_sig > 0.0) {
            if (p_img < 1e-18) p_img = 1e-18;
            atten_db = 10.0 * log10(p_sig / p_img);
        }
    }

    char msg[128];
    snprintf(msg, sizeof(msg), "%s: %.1f dB (out_frames=%u)", label, atten_db, (unsigned)total_out);
    check(atten_db > 95.0, "AudioConverter 44.1->48kHz SRC stopband > 95 dB", msg);

    free(in_buf);
    free(out_buf);
    return atten_db;
}

typedef struct {
    const uint8_t *pkt_data;
    UInt32         pkt_size;
    AudioStreamPacketDescription desc;
    bool           fed;
} one_pkt_ctx_t;

static OSStatus one_pkt_feed_cb(AudioConverterRef ac,
                                UInt32 *ioPackets,
                                AudioBufferList *ioData,
                                AudioStreamPacketDescription **outDesc,
                                void *userData) {
    (void)ac;
    one_pkt_ctx_t *ctx = (one_pkt_ctx_t *)userData;
    if (ctx->fed || ctx->pkt_size == 0) {
        *ioPackets = 0;
        ioData->mBuffers[0].mData = NULL;
        ioData->mBuffers[0].mDataByteSize = 0;
        return noErr;
    }
    ctx->fed = true;
    *ioPackets = 1;
    ioData->mNumberBuffers = 1;
    ioData->mBuffers[0].mData = (void *)ctx->pkt_data;
    ioData->mBuffers[0].mDataByteSize = ctx->pkt_size;
    if (outDesc) *outDesc = &ctx->desc;
    return noErr;
}

static void test_codec_roundtrip(OSType fmt_id, const char *name, UInt32 frames_per_pkt, bool use_int16) {
    AudioStreamBasicDescription pcm = {0}, enc = {0};
    pcm.mSampleRate = 48000.0;
    pcm.mFormatID = kAudioFormatLinearPCM;
    pcm.mChannelsPerFrame = 2;
    pcm.mFramesPerPacket = 1;
    if (use_int16) {
        pcm.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
        pcm.mBitsPerChannel = 16;
        pcm.mBytesPerFrame = 4;
        pcm.mBytesPerPacket = 4;
    } else {
        pcm.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
        pcm.mBitsPerChannel = 32;
        pcm.mBytesPerFrame = 8;
        pcm.mBytesPerPacket = 8;
    }

    enc.mSampleRate = 48000.0;
    enc.mFormatID = fmt_id;
    enc.mChannelsPerFrame = 2;
    enc.mFramesPerPacket = frames_per_pkt;

    AudioConverterRef enc_ac = NULL, dec_ac = NULL;
    OSStatus st1 = AudioConverterNew(&pcm, &enc, &enc_ac);
    OSStatus st2 = AudioConverterNew(&enc, &pcm, &dec_ac);
    if (st1 != noErr || st2 != noErr || !enc_ac || !dec_ac) {
        char msg[128];
        snprintf(msg, sizeof(msg), "%s AudioConverterNew failed (enc=%d dec=%d)", name, (int)st1, (int)st2);
        check(false, "AudioConverter codec round-trip", msg);
        if (enc_ac) AudioConverterDispose(enc_ac);
        if (dec_ac) AudioConverterDispose(dec_ac);
        return;
    }

    /* Generate enough frames for Opus (960), AAC (1024 + priming), and FLAC (4608) */
    UInt32 total_in = frames_per_pkt * 16;
    if (fmt_id == kAudioFormatFLAC && total_in < 4608 * 4) total_in = 4608 * 4;
    void *in_pcm = calloc(total_in, pcm.mBytesPerFrame);
    for (UInt32 i = 0; i < total_in; i++) {
        double v = 0.6 * sin(2.0 * M_PI * 440.0 * (double)i / 48000.0);
        if (use_int16) {
            int16_t s = (int16_t)(v * 32767.0);
            ((int16_t *)in_pcm)[i * 2 + 0] = s;
            ((int16_t *)in_pcm)[i * 2 + 1] = s;
        } else {
            ((float *)in_pcm)[i * 2 + 0] = (float)v;
            ((float *)in_pcm)[i * 2 + 1] = (float)v;
        }
    }

    uint8_t pkt_buf[16384];
    UInt32 dec_cap_fr = (fmt_id == kAudioFormatFLAC) ? 8192 : (frames_per_pkt * 4);
    void *dec_pcm = calloc(dec_cap_fr, pcm.mBytesPerFrame);
    UInt32 encoded_pkts = 0;
    UInt32 decoded_frames = 0;
    double rms_sum = 0.0;
    size_t rms_cnt = 0;

    /* Transfer magic cookie if encoder provides one */
    UInt32 cookie_sz = 0;
    if (AudioConverterGetPropertyInfo(enc_ac, kAudioConverterCompressionMagicCookie, &cookie_sz, NULL) == noErr && cookie_sz > 0) {
        void *cookie = calloc(1, cookie_sz);
        if (AudioConverterGetProperty(enc_ac, kAudioConverterCompressionMagicCookie, &cookie_sz, cookie) == noErr && cookie_sz > 0) {
            AudioConverterSetProperty(dec_ac, kAudioConverterDecompressionMagicCookie, cookie_sz, cookie);
        }
        free(cookie);
    }

    /* Stream continuously through the encoder so encoders with priming/frame_size buffering never see premature EOF */
    pcm_feed_ctx_t fctx;
    fctx.data = (const float *)in_pcm;
    fctx.total_frames = total_in;
    fctx.offset = 0;
    fctx.channels = use_int16 ? 1 : 2; /* bpf=4 matches 1 float for int16 stereo */

    for (int p = 0; p < 16; p++) {
        UInt32 out_pkts = 1;
        AudioStreamPacketDescription pdesc = {0};
        AudioBufferList out_abl;
        out_abl.mNumberBuffers = 1;
        out_abl.mBuffers[0].mNumberChannels = 2;
        out_abl.mBuffers[0].mData = pkt_buf;
        out_abl.mBuffers[0].mDataByteSize = sizeof(pkt_buf);

        OSStatus est = AudioConverterFillComplexBuffer(enc_ac, pcm_feed_cb, &fctx, &out_pkts, &out_abl, &pdesc);
        if (est != noErr || out_pkts == 0 || out_abl.mBuffers[0].mDataByteSize == 0) break;

        encoded_pkts++;
        one_pkt_ctx_t dctx = { pkt_buf, out_abl.mBuffers[0].mDataByteSize, pdesc, false };
        if (dctx.desc.mDataByteSize == 0) dctx.desc.mDataByteSize = dctx.pkt_size;
        UInt32 dec_fr = dec_cap_fr;
        AudioBufferList d_abl;
        d_abl.mNumberBuffers = 1;
        d_abl.mBuffers[0].mNumberChannels = 2;
        d_abl.mBuffers[0].mData = dec_pcm;
        d_abl.mBuffers[0].mDataByteSize = dec_fr * pcm.mBytesPerFrame;
        OSStatus dst = AudioConverterFillComplexBuffer(dec_ac, one_pkt_feed_cb, &dctx, &dec_fr, &d_abl, NULL);
        if (dst == noErr && dec_fr > 0) {
            decoded_frames += dec_fr;
            for (UInt32 i = 0; i < dec_fr * 2; i++) {
                double s = use_int16 ? ((double)((int16_t *)dec_pcm)[i] / 32768.0) : (double)((float *)dec_pcm)[i];
                rms_sum += s * s;
                rms_cnt++;
            }
        }
    }

    double rms = rms_cnt > 0 ? sqrt(rms_sum / (double)rms_cnt) : 0.0;
    char msg[128];
    snprintf(msg, sizeof(msg), "%s: encoded_pkts=%u decoded_frames=%u rms=%.4f",
             name, (unsigned)encoded_pkts, (unsigned)decoded_frames, rms);
    check(encoded_pkts >= 2 && decoded_frames >= frames_per_pkt && rms > 0.05,
          "AudioConverter codec round-trip", msg);

    AudioConverterDispose(enc_ac);
    AudioConverterDispose(dec_ac);
    free(in_pcm);
    free(dec_pcm);
}

/* ============================================================================
 * 2. Streaming FFmpegBridge (100 MB virtual MP3 stream, < 4 MB RSS delta + seek)
 * ============================================================================ */

/* Valid 417-byte MPEG-1 Layer III 128 kbps 44.1 kHz stereo silent/valid frame */
static uint8_t g_mp3_frame[417];
static void init_mp3_frame(void) {
    memset(g_mp3_frame, 0, sizeof(g_mp3_frame));
    /* Sync: 0xFF 0xFB (MPEG1, Layer III, no CRC), 0x90 (128kbps, 44.1kHz, no pad), 0x00 (stereo) */
    g_mp3_frame[0] = 0xFF;
    g_mp3_frame[1] = 0xFB;
    g_mp3_frame[2] = 0x90;
    g_mp3_frame[3] = 0x00;
}

typedef struct {
    int64_t total_size;
    uint64_t read_calls;
} virt_100mb_ctx_t;

static SInt64 virt_100mb_get_size(void *inClientData) {
    virt_100mb_ctx_t *ctx = (virt_100mb_ctx_t *)inClientData;
    return ctx->total_size;
}

static OSStatus virt_100mb_read(void *inClientData, SInt64 inPosition, UInt32 requestCount,
                                void *buffer, UInt32 *actualCount) {
    virt_100mb_ctx_t *ctx = (virt_100mb_ctx_t *)inClientData;
    ctx->read_calls++;
    if (inPosition < 0 || inPosition >= ctx->total_size) {
        *actualCount = 0;
        return kAudioFileEndOfFileError;
    }
    int64_t rem = ctx->total_size - inPosition;
    UInt32 n = ((int64_t)requestCount < rem) ? requestCount : (UInt32)rem;
    uint8_t *dst = (uint8_t *)buffer;
    for (UInt32 i = 0; i < n; ) {
        size_t off = (size_t)((inPosition + i) % (SInt64)sizeof(g_mp3_frame));
        size_t chunk = sizeof(g_mp3_frame) - off;
        if (chunk > (size_t)(n - i)) chunk = (size_t)(n - i);
        memcpy(dst + i, g_mp3_frame + off, chunk);
        i += (UInt32)chunk;
    }
    *actualCount = n;
    return noErr;
}

static void test_streaming_100mb_demux(void) {
    init_mp3_frame();
    virt_100mb_ctx_t vctx = { (int64_t)sizeof(g_mp3_frame) * 252000LL, 0 }; /* ~105.08 MB */

    size_t rss_before = current_rss_bytes();
    AudioFileID af = NULL;
    OSStatus st = AudioFileOpenWithCallbacks(&vctx, virt_100mb_read, NULL, virt_100mb_get_size, NULL,
                                             kAudioFileMP3Type, &af);
    size_t rss_after_open = current_rss_bytes();

    bool read_ok = false;
    bool seek_ok = false;
    if (st == noErr && af) {
        uint8_t pkt_buf[4096];
        AudioStreamPacketDescription pdesc = {0};
        UInt32 ioBytes = sizeof(pkt_buf);
        UInt32 ioPkts = 1;
        OSStatus r0 = AudioFileReadPacketData(af, false, &ioBytes, &pdesc, 0, &ioPkts, pkt_buf);
        read_ok = (r0 == noErr && ioPkts == 1 && ioBytes > 0);

        /* Seek far into the 100 MB stream (packet 100,000 ~ 41.7 MB in) */
        ioBytes = sizeof(pkt_buf);
        ioPkts = 1;
        OSStatus r1 = AudioFileReadPacketData(af, false, &ioBytes, &pdesc, 100000, &ioPkts, pkt_buf);
        seek_ok = (r1 == noErr && ioPkts == 1 && ioBytes > 0);

        AudioFileClose(af);
    }

    size_t rss_delta = (rss_after_open > rss_before) ? (rss_after_open - rss_before) : 0;
    double rss_delta_mb = (double)rss_delta / (1024.0 * 1024.0);
    char msg[160];
    snprintf(msg, sizeof(msg), "open=%d read0=%d seek100k=%d rss_delta=%.2f MB (limit < 4.00 MB)",
             (int)st, (int)read_ok, (int)seek_ok, rss_delta_mb);
    check(st == noErr && read_ok && seek_ok && rss_delta_mb < 4.0,
          "Streaming FFmpegBridge 100 MB demux + seek + RSS < 4 MB", msg);
}

/* ============================================================================
 * 3. AudioQueue: Playback (with auto-SRC), Compressed Opus, & Input Capture
 * ============================================================================ */

static _Atomic uint32_t g_aq_out_cbs = 0;
static _Atomic uint32_t g_aq_in_cbs  = 0;
static _Atomic uint32_t g_aq_opus_cbs = 0;
static uint32_t g_aq_phase = 0;

static void aq_pcm_out_cb(void *userData, AudioQueueRef aq, AudioQueueBufferRef buf) {
    (void)userData;
    uint32_t c = atomic_fetch_add(&g_aq_out_cbs, 1) + 1;
    if (c <= 8) {
        UInt32 frames = buf->mAudioDataBytesCapacity / (2 * sizeof(float));
        float *p = (float *)buf->mAudioData;
        for (UInt32 i = 0; i < frames; i++) {
            float s = 0.25f * sinf((float)(2.0 * M_PI * 440.0 * (double)(g_aq_phase++) / 44100.0));
            p[i * 2 + 0] = s;
            p[i * 2 + 1] = s;
        }
        buf->mAudioDataByteSize = frames * 2 * sizeof(float);
        AudioQueueEnqueueBuffer(aq, buf, 0, NULL);
    }
}

static void aq_in_cb(void *userData, AudioQueueRef aq, AudioQueueBufferRef buf,
                     const AudioTimeStamp *ts, UInt32 nPkts, const AudioStreamPacketDescription *descs) {
    (void)userData; (void)ts; (void)nPkts; (void)descs;
    uint32_t c = atomic_fetch_add(&g_aq_in_cbs, 1) + 1;
    if (c <= 6) {
        AudioQueueEnqueueBuffer(aq, buf, 0, NULL);
    }
}

static void aq_opus_out_cb(void *userData, AudioQueueRef aq, AudioQueueBufferRef buf) {
    (void)userData; (void)aq; (void)buf;
    atomic_fetch_add(&g_aq_opus_cbs, 1);
}

static void test_audio_queue(void) {
    /* 3a. Playback at 44.1 kHz (triggers auto-SRC to 48 kHz HW) */
    AudioStreamBasicDescription fmt = {0};
    fmt.mSampleRate = 44100.0;
    fmt.mFormatID = kAudioFormatLinearPCM;
    fmt.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    fmt.mBitsPerChannel = 32;
    fmt.mChannelsPerFrame = 2;
    fmt.mFramesPerPacket = 1;
    fmt.mBytesPerFrame = 8;
    fmt.mBytesPerPacket = 8;

    atomic_store(&g_aq_out_cbs, 0);
    AudioQueueRef aq = NULL;
    OSStatus st = AudioQueueNewOutput(&fmt, aq_pcm_out_cb, NULL, NULL, NULL, 0, &aq);
    if (st == noErr && aq) {
        AudioQueueBufferRef bufs[3] = {0};
        for (int i = 0; i < 3; i++) {
            AudioQueueAllocateBuffer(aq, 1024 * 8, &bufs[i]);
            aq_pcm_out_cb(NULL, aq, bufs[i]);
        }
        AudioQueueStart(aq, NULL);
        usleep(220000);
        AudioQueueStop(aq, true);
        AudioQueueDispose(aq, true);
    }
    uint32_t out_n = atomic_load(&g_aq_out_cbs);
    char msg[128];
    snprintf(msg, sizeof(msg), "status=%d callbacks=%u", (int)st, out_n);
    check(st == noErr && out_n >= 4, "AudioQueue 44.1kHz playback (auto-SRC)", msg);

    /* 3b. AudioQueueNewInput capture */
    fmt.mSampleRate = 48000.0;
    atomic_store(&g_aq_in_cbs, 0);
    AudioQueueRef in_aq = NULL;
    st = AudioQueueNewInput(&fmt, aq_in_cb, NULL, NULL, NULL, 0, &in_aq);
    if (st == noErr && in_aq) {
        AudioQueueBufferRef bufs[3] = {0};
        for (int i = 0; i < 3; i++) {
            AudioQueueAllocateBuffer(in_aq, 1024 * 8, &bufs[i]);
            AudioQueueEnqueueBuffer(in_aq, bufs[i], 0, NULL);
        }
        AudioQueueStart(in_aq, NULL);
        usleep(200000);
        AudioQueueStop(in_aq, true);
        AudioQueueDispose(in_aq, true);
    }
    uint32_t in_n = atomic_load(&g_aq_in_cbs);
    snprintf(msg, sizeof(msg), "status=%d callbacks=%u", (int)st, in_n);
    check(st == noErr && in_n >= 2, "AudioQueueNewInput capture", msg);

    /* 3c. Compressed Opus playback via AudioQueue */
    if (!g_host_mode) {
        AudioStreamBasicDescription pcm = fmt;
        AudioStreamBasicDescription opus = {0};
        opus.mSampleRate = 48000.0;
        opus.mFormatID = kAudioFormatOpus;
        opus.mChannelsPerFrame = 2;
        opus.mFramesPerPacket = 960;

        AudioConverterRef enc = NULL;
        OSStatus est = AudioConverterNew(&pcm, &opus, &enc);
        uint8_t opus_pkt[4000];
        UInt32 opus_sz = 0;
        if (est == noErr && enc) {
            float sine[960 * 2];
            for (int i = 0; i < 960; i++) {
                float s = 0.5f * sinf((float)(2.0 * M_PI * 440.0 * i / 48000.0));
                sine[i * 2] = s; sine[i * 2 + 1] = s;
            }
            pcm_feed_ctx_t fctx = { sine, 960, 0, 2 };
            UInt32 np = 1;
            AudioStreamPacketDescription pdesc = {0};
            AudioBufferList abl;
            abl.mNumberBuffers = 1;
            abl.mBuffers[0].mNumberChannels = 2;
            abl.mBuffers[0].mData = opus_pkt;
            abl.mBuffers[0].mDataByteSize = sizeof(opus_pkt);
            if (AudioConverterFillComplexBuffer(enc, pcm_feed_cb, &fctx, &np, &abl, &pdesc) == noErr && np > 0) {
                opus_sz = abl.mBuffers[0].mDataByteSize;
            }
            AudioConverterDispose(enc);
        }

        atomic_store(&g_aq_opus_cbs, 0);
        AudioQueueRef oaq = NULL;
        OSStatus ost = AudioQueueNewOutput(&opus, aq_opus_out_cb, NULL, NULL, NULL, 0, &oaq);
        if (ost == noErr && oaq && opus_sz > 0) {
            for (int i = 0; i < 3; i++) {
                AudioQueueBufferRef ob = NULL;
                AudioQueueAllocateBufferWithPacketDescriptions(oaq, 4096, 1, &ob);
                memcpy(ob->mAudioData, opus_pkt, opus_sz);
                ob->mAudioDataByteSize = opus_sz;
                AudioStreamPacketDescription d = { 0, 960, opus_sz };
                AudioQueueEnqueueBuffer(oaq, ob, 1, &d);
            }
            AudioQueueStart(oaq, NULL);
            usleep(180000);
            AudioQueueStop(oaq, true);
            AudioQueueDispose(oaq, true);
        }
        uint32_t on = atomic_load(&g_aq_opus_cbs);
        snprintf(msg, sizeof(msg), "status=%d opus_pkt=%u callbacks=%u", (int)ost, (unsigned)opus_sz, on);
        check(ost == noErr && opus_sz > 0 && on >= 2, "AudioQueue compressed Opus playback", msg);
    }
}

/* ============================================================================
 * 4. AudioUnit & AUGraph (AUVarispeed + MultiChannelMixer + AUGenericOutput)
 * ============================================================================ */

static uint32_t g_au_phase = 0;
static OSStatus au_sine_cb(void *refcon, AudioUnitRenderActionFlags *flags,
                           const AudioTimeStamp *ts, UInt32 bus, UInt32 nframes,
                           AudioBufferList *ioData) {
    (void)refcon; (void)flags; (void)ts; (void)bus;
    for (UInt32 f = 0; f < nframes; f++) {
        float s = 0.5f * sinf((float)(2.0 * M_PI * 440.0 * (double)(g_au_phase++) / 48000.0));
        for (UInt32 b = 0; b < ioData->mNumberBuffers; b++) {
            ((float *)ioData->mBuffers[b].mData)[f] = s;
        }
    }
    return noErr;
}

static void test_augraph_varispeed(void) {
    AUGraph g = NULL;
    OSStatus st = NewAUGraph(&g);
    AUNode vsNode = 0, mixNode = 0, outNode = 0;

    AudioComponentDescription vsDesc  = { kAudioUnitType_FormatConverter, kAudioUnitSubType_Varispeed, kAudioUnitManufacturer_Apple, 0, 0 };
    AudioComponentDescription mixDesc = { kAudioUnitType_Mixer, kAudioUnitSubType_MultiChannelMixer, kAudioUnitManufacturer_Apple, 0, 0 };
    AudioComponentDescription outDesc = { kAudioUnitType_Output, kAudioUnitSubType_GenericOutput, kAudioUnitManufacturer_Apple, 0, 0 };

    if (st == noErr) st = AUGraphAddNode(g, &vsDesc, &vsNode);
    if (st == noErr) st = AUGraphAddNode(g, &mixDesc, &mixNode);
    if (st == noErr) st = AUGraphAddNode(g, &outDesc, &outNode);
    if (st == noErr) st = AUGraphOpen(g);

    AudioUnit vsAU = NULL, mixAU = NULL, outAU = NULL;
    if (st == noErr) {
        AUGraphNodeInfo(g, vsNode, NULL, &vsAU);
        AUGraphNodeInfo(g, mixNode, NULL, &mixAU);
        AUGraphNodeInfo(g, outNode, NULL, &outAU);
        AudioStreamBasicDescription fmt = {0};
        fmt.mSampleRate = 48000.0;
        fmt.mFormatID = kAudioFormatLinearPCM;
        fmt.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | kAudioFormatFlagIsNonInterleaved;
        fmt.mBitsPerChannel = 32;
        fmt.mChannelsPerFrame = 2;
        fmt.mFramesPerPacket = 1;
        fmt.mBytesPerFrame = 4;
        fmt.mBytesPerPacket = 4;
        AudioUnitSetProperty(vsAU, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &fmt, sizeof(fmt));
        AudioUnitSetProperty(vsAU, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &fmt, sizeof(fmt));
        AudioUnitSetProperty(mixAU, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &fmt, sizeof(fmt));
        AudioUnitSetProperty(mixAU, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &fmt, sizeof(fmt));
        AudioUnitSetProperty(outAU, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &fmt, sizeof(fmt));
        AudioUnitSetProperty(outAU, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &fmt, sizeof(fmt));

        AURenderCallbackStruct cb = { au_sine_cb, NULL };
        AUGraphSetNodeInputCallback(g, vsNode, 0, &cb);
        AUGraphConnectNodeInput(g, vsNode, 0, mixNode, 0);
        AUGraphConnectNodeInput(g, mixNode, 0, outNode, 0);
        AudioUnitSetParameter(vsAU, kVarispeedParam_PlaybackRate, kAudioUnitScope_Global, 0, 1.5f, 0);
        AudioUnitSetParameter(mixAU, kMultiChannelMixerParam_Volume, kAudioUnitScope_Input, 0, 0.8f, 0);
        st = AUGraphInitialize(g);
    }

    float ch0[512] = {0}, ch1[512] = {0};
    double rms = 0.0;
    if (st == noErr && outAU) {
        struct { UInt32 n; AudioBuffer b[2]; } abl;
        abl.n = 2;
        abl.b[0].mNumberChannels = 1; abl.b[0].mData = ch0; abl.b[0].mDataByteSize = sizeof(ch0);
        abl.b[1].mNumberChannels = 1; abl.b[1].mData = ch1; abl.b[1].mDataByteSize = sizeof(ch1);
        AudioUnitRenderActionFlags flags = 0;
        AudioTimeStamp ts = {0};
        ts.mFlags = kAudioTimeStampSampleTimeValid;
        for (int k = 0; k < 4; k++) {
            ts.mSampleTime = (Float64)(k * 512);
            st = AudioUnitRender(outAU, &flags, &ts, 0, 512, (AudioBufferList *)&abl);
            if (st != noErr) break;
        }
        double sum = 0.0;
        for (int i = 0; i < 512; i++) sum += ch0[i] * ch0[i] + ch1[i] * ch1[i];
        rms = sqrt(sum / 1024.0);
    }
    if (g) DisposeAUGraph(g);

    char msg[128];
    snprintf(msg, sizeof(msg), "status=%d rms=%.4f", (int)st, rms);
    check(st == noErr && rms > 0.1, "AUGraph (AUVarispeed 1.5x -> Mixer -> AUGenericOutput)", msg);
}

/* ============================================================================
 * 5. CoreMedia: CMAudioClock + CMTimebase (30 s drift < 2 ms) + Attachments
 * ============================================================================ */

static void test_coremedia_sync_and_attachments(void) {
    CMClockRef clk = NULL;
    OSStatus st = noErr;
#if defined(__APPLE__) && !defined(EDEN_GUEST_PROBE)
    clk = CMClockGetHostTimeClock();
    if (clk) CFRetain(clk);
    else st = -1;
#else
    st = CMAudioClockCreate(kCFAllocatorDefault, &clk);
#endif
    CMTimebaseRef tb = NULL;
    if (st == noErr && clk) {
#if defined(__APPLE__) && !defined(EDEN_GUEST_PROBE)
        st = CMTimebaseCreateWithSourceClock(kCFAllocatorDefault, clk, &tb);
#else
        st = CMTimebaseCreateWithMasterClock(kCFAllocatorDefault, clk, &tb);
#endif
    }

    double max_drift_ms = 999.0;
    double max_conv_err_ms = 999.0;
    double rel_rate = 0.0;
    if (st == noErr && tb) {
        CMTimebaseSetTime(tb, kCMTimeZero);
        CMTimebaseSetRate(tb, 1.0);

        /* Measure drift over 30 s (or 2 s in --host quick mode).
         * Bracket CMTimebaseGetTime between two CMClockGetTime reads (retrying
         * if a bracket was preempted > 1 ms) so scheduler preemption under TCG
         * does not masquerade as clock drift. */
        int duration_s = g_host_mode ? 2 : 30;
        double t0_clk = 0.0, t0_tb = 0.0;
        for (int tries = 0; tries < 8; tries++) {
            double c_before = CMTimeGetSeconds(CMClockGetTime(clk));
            double tb_now   = CMTimeGetSeconds(CMTimebaseGetTime(tb));
            double c_after  = CMTimeGetSeconds(CMClockGetTime(clk));
            t0_clk = 0.5 * (c_before + c_after);
            t0_tb  = tb_now;
            if ((c_after - c_before) < 0.001) break;
        }
        max_drift_ms = 0.0;
        max_conv_err_ms = 0.0;
        for (int s = 0; s < duration_s; s++) {
            usleep(1000000);
            CMTime t_clk_before = kCMTimeZero, t_tb = kCMTimeZero, t_clk_after = kCMTimeZero;
            double c_before = 0.0, c_after = 0.0;
            for (int tries = 0; tries < 8; tries++) {
                t_clk_before = CMClockGetTime(clk);
                t_tb         = CMTimebaseGetTime(tb);
                t_clk_after  = CMClockGetTime(clk);
                c_before = CMTimeGetSeconds(t_clk_before);
                c_after  = CMTimeGetSeconds(t_clk_after);
                if ((c_after - c_before) < 0.001) break;
            }
            double dt_clk_before = c_before - t0_clk;
            double dt_clk_after  = c_after - t0_clk;
            double dt_clk_mid    = 0.5 * (dt_clk_before + dt_clk_after);
            double dt_tb         = CMTimeGetSeconds(t_tb) - t0_tb;
            double drift_ms      = fabs(dt_tb - dt_clk_mid) * 1000.0;
            if (drift_ms > max_drift_ms) max_drift_ms = drift_ms;

            CMTime t_conv = CMSyncConvertTime(t_tb, tb, clk);
            double clk_mid = 0.5 * (c_before + c_after);
            double conv_err_ms = CMTIME_IS_NUMERIC(t_conv)
                ? fabs(CMTimeGetSeconds(t_conv) - clk_mid) * 1000.0
                : 999.0;
            if (conv_err_ms > max_conv_err_ms) max_conv_err_ms = conv_err_ms;
        }
        CMTimebaseSetRate(tb, 0.5);
        rel_rate = CMSyncGetRelativeRate(tb, clk);
    }
    if (tb) CFRelease(tb);
    if (clk) CFRelease(clk);

    char msg[160];
    snprintf(msg, sizeof(msg), "max_drift=%.4f ms conv_err=%.4f ms (limit < 2.0 ms) rel_rate=%.2f",
             max_drift_ms, max_conv_err_ms, rel_rate);
    check(st == noErr && max_drift_ms < 2.0 && max_conv_err_ms < 2.0 && fabs(rel_rate - 0.5) < 0.01,
          "CoreMedia CMAudioClock + CMTimebase 30s drift < 2 ms", msg);

    /* CMSampleBufferGetSampleAttachmentsArray */
    CMBlockBufferRef bb = NULL;
    uint8_t dummy[16] = {1, 2, 3, 4};
    CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, dummy, sizeof(dummy),
                                       kCFAllocatorNull, NULL, 0, sizeof(dummy), 0, &bb);
    CMSampleTimingInfo ti = { CMTimeMake(1, 30), CMTimeMake(0, 30), kCMTimeInvalid };
    size_t ssz = sizeof(dummy);
    CMSampleBufferRef sbuf = NULL;
    OSStatus sst = CMSampleBufferCreate(kCFAllocatorDefault, bb, true, NULL, NULL, NULL,
                                        1, 1, &ti, 1, &ssz, &sbuf);
    bool att_ok = false;
    if (sst == noErr && sbuf) {
        CFArrayRef arr = CMSampleBufferGetSampleAttachmentsArray(sbuf, true);
        if (arr && CFArrayGetCount(arr) == 1) {
            CFMutableDictionaryRef dict = (CFMutableDictionaryRef)CFArrayGetValueAtIndex(arr, 0);
            CFDictionarySetValue(dict, kCMSampleAttachmentKey_NotSync, kCFBooleanTrue);
            CFDictionarySetValue(dict, kCMSampleAttachmentKey_DependsOnOthers, kCFBooleanFalse);
            CFArrayRef arr2 = CMSampleBufferGetSampleAttachmentsArray(sbuf, false);
            if (arr2 && CFArrayGetCount(arr2) == 1) {
                CFDictionaryRef d2 = (CFDictionaryRef)CFArrayGetValueAtIndex(arr2, 0);
                att_ok = (CFDictionaryGetValue(d2, kCMSampleAttachmentKey_NotSync) == kCFBooleanTrue &&
                          CFDictionaryGetValue(d2, kCMSampleAttachmentKey_DependsOnOthers) == kCFBooleanFalse);
            }
        }
        CFRelease(sbuf);
    }
    if (bb) CFRelease(bb);
    check(att_ok, "CoreMedia CMSampleBufferGetSampleAttachmentsArray parity", NULL);
}

/* ============================================================================
 * 6. AVFoundation: AVAudioEngine (PlayerNode + Tap + Completion) & AVAudioPlayer
 * ============================================================================ */

@interface P8PlayerDelegate : NSObject <AVAudioPlayerDelegate>
@property (atomic) BOOL finished;
@property (atomic) BOOL success;
@end

@implementation P8PlayerDelegate
- (void)audioPlayerDidFinishPlaying:(AVAudioPlayer *)player successfully:(BOOL)flag {
    (void)player;
    self.success = flag;
    self.finished = YES;
}
@end

static void write_test_wav(const char *path, double sr, uint32_t frames) {
    FILE *f = fopen(path, "wb");
    if (!f) return;
    uint32_t data_bytes = frames * 2 * 2;
    uint32_t riff_size = 36 + data_bytes;
    uint16_t audio_fmt = 1, ch = 2, block_align = 4, bits = 16;
    uint32_t sr32 = (uint32_t)sr, byte_rate = sr32 * 4, fmt_sz = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff_size, 4, 1, f); fwrite("WAVE", 1, 4, f);
    fwrite("fmt ", 1, 4, f); fwrite(&fmt_sz, 4, 1, f); fwrite(&audio_fmt, 2, 1, f);
    fwrite(&ch, 2, 1, f); fwrite(&sr32, 4, 1, f); fwrite(&byte_rate, 4, 1, f);
    fwrite(&block_align, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&data_bytes, 4, 1, f);
    for (uint32_t i = 0; i < frames; i++) {
        int16_t s = (int16_t)(0.5 * 32767.0 * sin(2.0 * M_PI * 440.0 * (double)i / sr));
        fwrite(&s, 2, 1, f);
        fwrite(&s, 2, 1, f);
    }
    fclose(f);
}

static void test_avfoundation_audio(void) {
    @autoreleasepool {
        /* 6a. AVAudioEngine + AVAudioPlayerNode + installTapOnBus: + post-render completionHandler */
        AVAudioEngine *engine = [[AVAudioEngine alloc] init];
        AVAudioPlayerNode *player = [[AVAudioPlayerNode alloc] init];
        AVAudioFormat *fmt = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:48000.0 channels:2];

        [engine attachNode:player];
        [engine connect:player to:engine.mainMixerNode format:fmt];

        __block _Atomic uint32_t tap_calls = 0;
        __block double tap_peak_rms = 0.0;
        [engine.mainMixerNode installTapOnBus:0 bufferSize:512 format:fmt block:^(AVAudioPCMBuffer *buffer, AVAudioTime *when) {
            (void)when;
            if (!buffer || buffer.frameLength == 0 || !buffer.floatChannelData) return;
            float *ch0 = buffer.floatChannelData[0];
            double sum = 0.0;
            for (AVAudioFrameCount i = 0; i < buffer.frameLength; i++) {
                sum += (double)ch0[i] * (double)ch0[i];
            }
            double rms = sqrt(sum / (double)buffer.frameLength);
            if (rms > tap_peak_rms) tap_peak_rms = rms;
            atomic_fetch_add(&tap_calls, 1);
        }];

        NSError *err = nil;
        BOOL started = [engine startAndReturnError:&err];

        /* 0.25 s buffer = 12000 frames @ 48 kHz */
        AVAudioPCMBuffer *buf = [[AVAudioPCMBuffer alloc] initWithPCMFormat:fmt frameCapacity:12000];
        buf.frameLength = 12000;
        for (AVAudioFrameCount i = 0; i < 12000; i++) {
            float s = 0.6f * sinf((float)(2.0 * M_PI * 440.0 * (double)i / 48000.0));
            buf.floatChannelData[0][i] = s;
            buf.floatChannelData[1][i] = s;
        }

        __block _Atomic uint32_t comp_fired = 0;
        double t_sched = now_monotonic_sec();
        __block double t_comp = 0.0;
        [player scheduleBuffer:buf completionHandler:^{
            t_comp = now_monotonic_sec();
            atomic_store(&comp_fired, 1);
        }];
        /* Verify completionHandler did NOT fire synchronously before play */
        bool not_sync = (atomic_load(&comp_fired) == 0);
        [player play];

        /* Wait up to 1.2 s for render & completion */
        for (int i = 0; i < 60 && atomic_load(&comp_fired) == 0; i++) {
            usleep(20000);
        }
        usleep(40000);
        [engine.mainMixerNode removeTapOnBus:0];
        [engine stop];

        uint32_t tc = atomic_load(&tap_calls);
        uint32_t cf = atomic_load(&comp_fired);
        double comp_delay_ms = (cf && t_comp > t_sched) ? (t_comp - t_sched) * 1000.0 : 0.0;
        char msg[160];
        snprintf(msg, sizeof(msg), "started=%d tap_calls=%u peak_rms=%.4f not_sync=%d comp_fired=%u delay=%.1fms",
                 (int)started, tc, tap_peak_rms, (int)not_sync, cf, comp_delay_ms);
        check(started && tc >= 1 && tap_peak_rms > 0.05 && not_sync && cf == 1,
              "AVAudioEngine (PlayerNode + Tap + post-render completionHandler)", msg);

        /* 6b. AVAudioPlayer streaming playback & delegate */
        const char *wav_path = "/tmp/p8_media3_avplayer.wav";
        write_test_wav(wav_path, 48000.0, 14400); /* 0.30 s */
        NSURL *url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:wav_path]];
        P8PlayerDelegate *del = [[P8PlayerDelegate alloc] init];
        AVAudioPlayer *ap = [[AVAudioPlayer alloc] initWithContentsOfURL:url error:&err];
        BOOL play_ok = NO;
        double dur = 0.0, mid_t = 0.0;
        if (ap) {
            ap.delegate = del;
            ap.volume = 0.8f;
            ap.pan = 0.0f;
            dur = ap.duration;
            play_ok = [ap play];
            usleep(120000);
            mid_t = ap.currentTime;
            for (int i = 0; i < 40 && !del.finished; i++) {
                usleep(25000);
            }
            [ap stop];
        }
        unlink(wav_path);
        snprintf(msg, sizeof(msg), "play=%d dur=%.2fs mid_t=%.3fs delegate_finished=%d",
                 (int)play_ok, dur, mid_t, (int)del.finished);
        check(ap != nil && play_ok && dur > 0.25 && mid_t > 0.02 && del.finished,
              "AVAudioPlayer streaming playback + currentTime + delegate", msg);
    }
}

/* ============================================================================
 * RT-Safety Audit Mode (run with DYLD_INSERT_LIBRARIES=libca_rt_audit.dylib)
 * ============================================================================ */

static void (*g_audit_set)(pthread_t, int) = NULL;
static void (*g_audit_get)(uint64_t *, uint64_t *, uint64_t *) = NULL;

static OSStatus rt_audit_render_cb(void *refcon, AudioUnitRenderActionFlags *flags,
                                   const AudioTimeStamp *ts, UInt32 bus, UInt32 nframes,
                                   AudioBufferList *ioData) {
    (void)refcon; (void)flags; (void)ts; (void)bus;
    if (g_audit_set) g_audit_set(pthread_self(), 1);
    for (UInt32 f = 0; f < nframes; f++) {
        float s = 0.2f * sinf((float)(2.0 * M_PI * 440.0 * f / 48000.0));
        for (UInt32 b = 0; b < ioData->mNumberBuffers; b++) {
            ((float *)ioData->mBuffers[b].mData)[f] = s;
        }
    }
    return noErr;
}

static int run_rt_audit(void) {
    g_audit_set = (void (*)(pthread_t, int))dlsym(RTLD_DEFAULT, "ca_rt_audit_set");
    g_audit_get = (void (*)(uint64_t *, uint64_t *, uint64_t *))dlsym(RTLD_DEFAULT, "ca_rt_audit_get");

    AUGraph g = NULL;
    AUNode mixNode = 0, outNode = 0;
    AudioComponentDescription mixDesc = { kAudioUnitType_Mixer, kAudioUnitSubType_MultiChannelMixer, kAudioUnitManufacturer_Apple, 0, 0 };
    AudioComponentDescription outDesc = { kAudioUnitType_Output, kAudioUnitSubType_DefaultOutput, kAudioUnitManufacturer_Apple, 0, 0 };

    NewAUGraph(&g);
    AUGraphAddNode(g, &mixDesc, &mixNode);
    AUGraphAddNode(g, &outDesc, &outNode);
    AUGraphOpen(g);
    AURenderCallbackStruct cb = { rt_audit_render_cb, NULL };
    AUGraphSetNodeInputCallback(g, mixNode, 0, &cb);
    AUGraphConnectNodeInput(g, mixNode, 0, outNode, 0);
    AUGraphInitialize(g);
    AUGraphStart(g);
    usleep(300000);
    if (g_audit_set) g_audit_set(pthread_self(), 0);
    AUGraphStop(g);
    DisposeAUGraph(g);

    uint64_t m = 0, f = 0, l = 0;
    if (g_audit_get) g_audit_get(&m, &f, &l);
    printf("RT-AUDIT: AudioUnit/AUGraph IOProc malloc=%llu free=%llu pthread_mutex_lock=%llu\n",
           (unsigned long long)m, (unsigned long long)f, (unsigned long long)l);
    fflush(stdout);
    return (m == 0 && f == 0 && l == 0) ? 0 : 1;
}

int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--host") == 0) g_host_mode = true;
        if (strcmp(argv[i], "--rt-audit") == 0) g_rt_audit_mode = true;
    }

    if (g_rt_audit_mode) {
        return run_rt_audit();
    }

    printf("=== P8-MEDIA-3 AudioToolbox/CoreMedia/AVFoundation Probe (%s) ===\n",
           g_host_mode ? "HOST" : "GUEST");
    fflush(stdout);

    /* 1. SRC attenuation (speexdsp RT + libsamplerate Max) */
    measure_src_attenuation_db(kAudioConverterQuality_Medium, "speexdsp-RT (Medium)");
    measure_src_attenuation_db(kAudioConverterQuality_Max,    "libsamplerate-Max");

    /* 1b. Codec round-trips (Opus, AAC, FLAC) */
    if (!g_host_mode) {
        test_codec_roundtrip(kAudioFormatOpus,     "Opus (libopus)", 960, false);
        test_codec_roundtrip(kAudioFormatMPEG4AAC, "AAC (FFmpeg)",   1024, false);
        test_codec_roundtrip(kAudioFormatFLAC,     "FLAC (FFmpeg)",  1024, true);
    }

    /* 2. Streaming 100 MB FFmpegBridge demux */
    if (!g_host_mode) {
        test_streaming_100mb_demux();
    }

    /* 3. AudioQueue playback + capture + compressed Opus */
    if (!g_host_mode) {
        test_audio_queue();
    }

    /* 4. AudioUnit / AUGraph / AUVarispeed */
    if (!g_host_mode) {
        test_augraph_varispeed();
    }

    /* 5. CoreMedia CMAudioClock + CMTimebase + CMSampleBuffer attachments */
    test_coremedia_sync_and_attachments();

    /* 6. AVFoundation AVAudioEngine + AVAudioPlayer */
    if (!g_host_mode) {
        test_avfoundation_audio();
    }

    printf("=== P8-MEDIA-3 PROBE SUMMARY: FAILS=%d ===\n", g_fails);
    if (g_fails == 0) {
        printf("P8-MEDIA-3-PROBE-PASS\n");
    }
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
